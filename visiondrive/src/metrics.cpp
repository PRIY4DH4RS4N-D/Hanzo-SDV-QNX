#define _POSIX_C_SOURCE 200809L
#include "metrics.hpp"
#include "../../include/visiondrive_telemetry.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <sys/resource.h>
#include <sys/stat.h>

namespace vd {

MetricsLogger::MetricsLogger(const std::string& output_prefix)
    : prefix_(output_prefix),
      csv_(output_prefix + ".csv"),
      jsonl_(output_prefix + ".jsonl"),
      start_time_(std::chrono::steady_clock::now()) {
    if (!csv_ || !jsonl_) {
        throw std::runtime_error("Cannot open CSV/JSONL event logs for prefix: " + output_prefix);
    }
    csv_ << "video_seconds,id,class,confidence,event,severity,distance_m,ttc_sec,growth_per_frame\n";

    if (const char* p = std::getenv("VISIONDRIVE_PREVIEW")) {
        if (*p) preview_path_ = p;
    }
    if (const char* t = std::getenv("VISIONDRIVE_TELEMETRY")) {
        if (*t) telemetry_path_ = t;
    } else if (!preview_path_.empty()) {
        // Derive telemetry.bin in the same directory as preview.rgb
        const size_t slash = preview_path_.find_last_of('/');
        telemetry_path_ = (slash == std::string::npos)
            ? "telemetry.bin"
            : preview_path_.substr(0, slash + 1) + "telemetry.bin";
    }
}

RuntimeStats MetricsLogger::sample_runtime(uint32_t frame_index,
                                           double inference_ms,
                                           double frame_ms) {
    RuntimeStats s;
    s.frame_index = frame_index;
    s.inference_ms = static_cast<float>(inference_ms);
    s.total_frame_ms = static_cast<float>(frame_ms);

    const double elapsed = std::max(1e-4,
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time_).count());
    s.fps = static_cast<float>(static_cast<double>(++frames_sampled_) / elapsed);

    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
        const double cpu_s = static_cast<double>(usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) +
                             static_cast<double>(usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
        s.cpu_percent = static_cast<float>(100.0 * cpu_s / elapsed);
        s.ram_mb = static_cast<float>(usage.ru_maxrss) / 1024.0f;
    }
    if (s.ram_mb <= 0.0f) {
        struct stat st{};
        if (::stat("/proc/self/as", &st) == 0 && st.st_size > 0) {
            s.ram_mb = static_cast<float>(st.st_size) / (1024.0f * 1024.0f);
        }
    }
    return s;
}

void MetricsLogger::log_events(const AdasSummary& summary) {
    for (const auto& ev : summary.events) {
        csv_ << ev.seconds << ',' << ev.track_id << ',' << ev.object_class << ','
             << ev.confidence << ',' << ev.event_type << ',' << ev.severity << ','
             << ev.distance_m << ',' << ev.ttc_sec << ',' << ev.growth_per_frame << '\n';

        jsonl_ << "{\"seconds\":" << ev.seconds
               << ",\"id\":" << ev.track_id
               << ",\"class\":\"" << ev.object_class
               << "\",\"confidence\":" << ev.confidence
               << ",\"event\":\"" << ev.event_type
               << "\",\"severity\":\"" << ev.severity
               << "\",\"distance_m\":" << ev.distance_m
               << ",\"ttc_sec\":" << ev.ttc_sec
               << "}\n";
    }
}

void MetricsLogger::write_atomic(const std::string& path, const void* data, size_t bytes) {
    const std::string tmp = path + ".tmp";
    std::ofstream out(tmp, std::ios::binary);
    if (!out) return;
    out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(bytes));
    out.close();
    if (out) {
        std::rename(tmp.c_str(), path.c_str());
    }
}

void MetricsLogger::publish_preview_and_telemetry(const Frame& frame,
                                                  const RuntimeStats& stats,
                                                  const LaneDrivableState& lane_state,
                                                  const AdasSummary& summary,
                                                  uint32_t active_tracks) {
    if (!preview_path_.empty()) {
        write_atomic(preview_path_, frame.data(), frame.size());
    }
    if (!telemetry_path_.empty()) {
        VisionDriveTelemetry tel{};
        tel.magic = VISIONDRIVE_TELEM_MAGIC;
        tel.version = VISIONDRIVE_TELEM_VERSION;
        tel.frame_index = stats.frame_index;
        tel.active_tracks = active_tracks;
        tel.vehicle_count = summary.vehicle_count;
        tel.pedestrian_count = summary.pedestrian_count;
        tel.cyclist_count = summary.cyclist_count;
        tel.sign_count = summary.sign_count;
        tel.unknown_obstacles = static_cast<uint32_t>(lane_state.unknown_obstacles.size());
        tel.alert_flags = summary.alert_flags;
        tel.fps = stats.fps;
        tel.inference_ms = stats.inference_ms;
        tel.total_frame_ms = stats.total_frame_ms;
        tel.cpu_percent = stats.cpu_percent;
        tel.ram_mb = stats.ram_mb;
        tel.closest_distance_m = summary.closest_distance_m;
        tel.min_ttc_sec = summary.min_ttc_sec;
        tel.lane_offset_norm = lane_state.lane_offset_norm;
        tel.lane_valid = lane_state.lane_valid ? 1u : 0u;
        tel.drivable_ok = lane_state.drivable_ok ? 1u : 0u;
        std::snprintf(tel.primary_alert, sizeof(tel.primary_alert), "%s", summary.primary_alert.c_str());
        std::snprintf(tel.detected_sign, sizeof(tel.detected_sign), "%s", summary.detected_sign.c_str());
        write_atomic(telemetry_path_, &tel, sizeof(tel));
    }
}

void MetricsLogger::write_summary(uint32_t total_frames,
                                  double total_elapsed_s,
                                  double total_inference_ms,
                                  const RuntimeStats& last_stats) {
    csv_.flush();
    jsonl_.flush();
    std::ofstream sum(prefix_ + "_summary.json");
    if (!sum) return;
    const double fps = total_frames / std::max(1e-4, total_elapsed_s);
    const double mean_inf = total_frames ? total_inference_ms / total_frames : 0.0;
    sum << "{\n"
        << "  \"frames\": " << total_frames << ",\n"
        << "  \"elapsed_sec\": " << total_elapsed_s << ",\n"
        << "  \"fps\": " << fps << ",\n"
        << "  \"mean_inference_ms\": " << mean_inf << ",\n"
        << "  \"process_cpu_percent\": " << last_stats.cpu_percent << ",\n"
        << "  \"peak_ram_mb\": " << last_stats.ram_mb << "\n"
        << "}\n";
}

} // namespace vd
