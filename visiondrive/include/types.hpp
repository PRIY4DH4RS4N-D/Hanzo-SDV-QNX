#ifndef VISIONDRIVE_TYPES_HPP
#define VISIONDRIVE_TYPES_HPP

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace vd {

constexpr int kFrameWidth  = 320;
constexpr int kFrameHeight = 180;
constexpr int kModelSide   = 300;
constexpr int kFrameBytes  = kFrameWidth * kFrameHeight * 3;

using Frame = std::array<unsigned char, kFrameBytes>;

enum class MotionState {
    Stationary = 0,
    Approaching,
    Receding,
    Crossing
};

struct Detection {
    float l = 0.0f;
    float t = 0.0f;
    float r = 0.0f;
    float b = 0.0f;
    float score = 0.0f;
    int cls = -1; // COCO class ID (0=person,1=bicycle,2=car,3=motorcycle,5=bus,7=truck,9=traffic_light,12=stop_sign)
};

struct Track {
    int id = 0;
    int cls = -1;
    float score = 0.0f;
    // Kalman state: [cx, cy, area, aspect, vx, vy, va]
    float cx = 0.0f;
    float cy = 0.0f;
    float area = 0.0f;
    float aspect = 1.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float va = 0.0f;
    // Covariance diagonal (lightweight decoupled Kalman for embedded ARM64)
    float p_pos = 1.0f;
    float p_vel = 10.0f;

    float l = 0.0f, t = 0.0f, r = 0.0f, b = 0.0f;
    int age = 1;
    int hits = 1;
    int missed = 0;
    float growth = 0.0f; // normalized height growth per frame
    float est_distance_m = 99.0f;
    float ttc_sec = 99.0f;
    MotionState motion = MotionState::Stationary;
};

struct LaneLine {
    bool valid = false;
    float x_bottom = 0.0f; // normalized [0..1] at y = 1.0
    float x_top = 0.0f;    // normalized [0..1] at horizon y = 0.56
    float confidence = 0.0f;
};

struct UnknownObstacle {
    float l = 0.0f, t = 0.0f, r = 0.0f, b = 0.0f;
    float score = 0.0f;
};

struct LaneDrivableState {
    LaneLine left_lane;
    LaneLine right_lane;
    bool lane_valid = false;
    bool lane_departure = false;
    float lane_offset_norm = 0.0f; // -1 (left) .. 0 (center) .. +1 (right)
    bool drivable_ok = true;
    float drivable_ratio = 0.0f;
    std::vector<UnknownObstacle> unknown_obstacles;
};

struct SignCandidate {
    float l = 0.0f, t = 0.0f, r = 0.0f, b = 0.0f;
    float score = 0.0f;
    std::string label;
};

struct SafetyEvent {
    double seconds = 0.0;
    int track_id = 0;
    std::string object_class;
    float confidence = 0.0f;
    std::string event_type;
    std::string severity; // "INFO", "WARNING", "CRITICAL"
    float distance_m = 99.0f;
    float ttc_sec = 99.0f;
    float growth_per_frame = 0.0f;
};

struct AdasSummary {
    uint32_t alert_flags = 0;
    std::string primary_alert = "CLEAR";
    std::string detected_sign = "NONE";
    float closest_distance_m = 99.0f;
    float min_ttc_sec = 99.0f;
    uint32_t vehicle_count = 0;
    uint32_t pedestrian_count = 0;
    uint32_t cyclist_count = 0;
    uint32_t sign_count = 0;
    std::vector<SafetyEvent> events;
};

struct RuntimeStats {
    uint32_t frame_index = 0;
    float fps = 0.0f;
    float inference_ms = 0.0f;
    float total_frame_ms = 0.0f;
    float cpu_percent = 0.0f;
    float ram_mb = 0.0f;
};

struct CliConfig {
    std::string tflite_lib;
    std::string model_path;
    std::string input_video;
    std::string output_prefix;
    int max_seconds = 60;
    int target_fps = 10;
    int num_threads = 3;
    bool raw_input = false;
    bool encode_output = true;
    bool loop_forever = false;
    bool paced_replay = false;
};

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline const char* coco_label(int cls) {
    switch (cls) {
        case 0: return "person";
        case 1: return "bicycle";
        case 2: return "car";
        case 3: return "motorcycle";
        case 5: return "bus";
        case 7: return "truck";
        case 9: return "traffic_light";
        case 12: return "stop_sign";
        default: return "object";
    }
}

inline bool is_vehicle_class(int cls) {
    return cls == 2 || cls == 3 || cls == 5 || cls == 7;
}

inline bool is_cyclist_class(int cls) {
    return cls == 1 || cls == 3;
}

inline bool is_sign_class(int cls) {
    return cls == 9 || cls == 12;
}

} // namespace vd

#endif
