#ifndef VISIONDRIVE_METRICS_HPP
#define VISIONDRIVE_METRICS_HPP

#include "types.hpp"
#include <chrono>
#include <fstream>
#include <string>

namespace vd {

class MetricsLogger {
public:
    explicit MetricsLogger(const std::string& output_prefix);

    RuntimeStats sample_runtime(uint32_t frame_index,
                                double inference_ms,
                                double frame_ms);

    void log_events(const AdasSummary& summary);

    void publish_preview_and_telemetry(const Frame& frame,
                                       const RuntimeStats& stats,
                                       const LaneDrivableState& lane_state,
                                       const AdasSummary& summary,
                                       uint32_t active_tracks);

    void write_summary(uint32_t total_frames,
                       double total_elapsed_s,
                       double total_inference_ms,
                       const RuntimeStats& last_stats);

private:
    std::string prefix_;
    std::ofstream csv_;
    std::ofstream jsonl_;
    std::chrono::steady_clock::time_point start_time_;
    uint64_t frames_sampled_ = 0;
    std::string preview_path_;
    std::string telemetry_path_;

    static void write_atomic(const std::string& path, const void* data, size_t bytes);
};

} // namespace vd

#endif
