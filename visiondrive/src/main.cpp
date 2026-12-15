#define _POSIX_C_SOURCE 200809L
#include "adas_analyzer.hpp"
#include "detector.hpp"
#include "lane_detector.hpp"
#include "metrics.hpp"
#include "renderer.hpp"
#include "tracker.hpp"
#include "types.hpp"
#include "video_io.hpp"

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

vd::CliConfig parse_args(int argc, char** argv) {
    if (argc < 5) {
        throw std::runtime_error(
            "Usage: visiondrive <libtensorflowlite_c.so> <detect.tflite> <input.mp4> <output-prefix> "
            "[--max-sec N] [--fps N] [--threads N] [--raw] [--no-encode] [--loop] [--pace]");
    }
    vd::CliConfig cfg;
    cfg.tflite_lib = argv[1];
    cfg.model_path = argv[2];
    cfg.input_video = argv[3];
    cfg.output_prefix = argv[4];

    for (int i = 5; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--max-sec" && i + 1 < argc) cfg.max_seconds = std::max(1, std::atoi(argv[++i]));
        else if (arg == "--fps" && i + 1 < argc) cfg.target_fps = std::max(1, std::atoi(argv[++i]));
        else if (arg == "--threads" && i + 1 < argc) cfg.num_threads = std::max(1, std::atoi(argv[++i]));
        else if (arg == "--raw") cfg.raw_input = true;
        else if (arg == "--no-encode") cfg.encode_output = false;
        else if (arg == "--loop") cfg.loop_forever = true;
        else if (arg == "--pace") cfg.paced_replay = true;
        else throw std::runtime_error("Unknown argument: " + arg);
    }
    return cfg;
}

} // namespace

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);
    try {
        const vd::CliConfig cfg = parse_args(argc, argv);

        vd::Detector detector(cfg.tflite_lib, cfg.model_path, cfg.num_threads);
        vd::LaneDetector lane_detector;
        vd::AdasAnalyzer adas(cfg.target_fps);
        vd::Renderer renderer;
        vd::MetricsLogger logger(cfg.output_prefix);

        uint32_t pass = 0;
        do {
            vd::Tracker tracker(0.45f, 0.25f, 0.25f, 6);
            vd::VideoReader reader(cfg.input_video, cfg.max_seconds, cfg.target_fps, cfg.raw_input);
            const bool write_mp4 = cfg.encode_output && (pass == 0);
            vd::VideoWriter writer(cfg.output_prefix + ".mp4", cfg.target_fps, write_mp4);

            vd::Frame frame{};
            uint32_t frame_idx = 0;
            double total_inf_ms = 0.0;
            vd::RuntimeStats last_stats{};
            const auto wall_start = std::chrono::steady_clock::now();

            while (reader.read_frame(frame)) {
                const auto f_begin = std::chrono::steady_clock::now();

                const auto inf_begin = std::chrono::steady_clock::now();
                auto dets = detector.run(frame, 0.25f);
                const double inf_ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - inf_begin).count();
                total_inf_ms += inf_ms;

                auto signs = detector.detect_signs(frame, dets);
                auto tracks = tracker.update(dets);
                auto lane_state = lane_detector.analyze(frame, tracks);

                const double video_sec = static_cast<double>(frame_idx) / cfg.target_fps;
                auto summary = adas.evaluate(video_sec, tracks, lane_state, signs);

                const double frame_ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - f_begin).count();
                last_stats = logger.sample_runtime(frame_idx, inf_ms, frame_ms);

                renderer.draw(frame, tracks, lane_state, signs, summary, last_stats);
                if (pass == 0) {
                    logger.log_events(summary);
                }
                if (cfg.paced_replay) {
                    std::this_thread::sleep_until(wall_start + std::chrono::duration<double>(video_sec));
                }

                uint32_t active_count = 0;
                for (const auto& t : tracks) {
                    if (t.missed == 0) ++active_count;
                }
                logger.publish_preview_and_telemetry(frame, last_stats, lane_state, summary, active_count);
                if (write_mp4) {
                    writer.write_frame(frame);
                }
                ++frame_idx;
            }

            const int dec_rc = reader.close();
            const int enc_rc = writer.close();
            if (frame_idx == 0 || dec_rc != 0 || enc_rc != 0) {
                throw std::runtime_error("Video pipeline did not complete cleanly (frames=" +
                                         std::to_string(frame_idx) + ")");
            }

            if (pass == 0) {
                const double elapsed_s = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - wall_start).count();
                logger.write_summary(frame_idx, elapsed_s, total_inf_ms, last_stats);

                std::cout << "frames=" << frame_idx
                          << " fps=" << (frame_idx / elapsed_s)
                          << " mean_inference_ms=" << (total_inf_ms / frame_idx)
                          << " process_cpu_percent=" << last_stats.cpu_percent
                          << " peak_ram_mb=" << last_stats.ram_mb << '\n';
            }
            ++pass;
        } while (cfg.loop_forever);
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "VisionDrive error: " << ex.what() << '\n';
        return 1;
    }
}
