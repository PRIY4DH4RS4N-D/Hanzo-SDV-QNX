#ifndef VISIONDRIVE_TELEMETRY_H
#define VISIONDRIVE_TELEMETRY_H

#include <stdint.h>

#define VISIONDRIVE_TELEM_MAGIC 0x56445431u /* "VDT1" */
#define VISIONDRIVE_TELEM_VERSION 1u

enum {
    VD_ALERT_NONE          = 0u,
    VD_ALERT_LANE_DRIFT    = 1u << 0,
    VD_ALERT_OBSTACLE      = 1u << 1,
    VD_ALERT_FCW_WARN      = 1u << 2,
    VD_ALERT_FCW_CRIT      = 1u << 3,
    VD_ALERT_PEDESTRIAN    = 1u << 4,
    VD_ALERT_STOP_SIGN     = 1u << 5,
    VD_ALERT_TRAFFIC_LIGHT = 1u << 6
};

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t frame_index;
    uint32_t active_tracks;
    uint32_t vehicle_count;
    uint32_t pedestrian_count;
    uint32_t cyclist_count;
    uint32_t sign_count;
    uint32_t unknown_obstacles;
    uint32_t alert_flags;
    float fps;
    float inference_ms;
    float total_frame_ms;
    float cpu_percent;
    float ram_mb;
    float closest_distance_m;
    float min_ttc_sec;
    float lane_offset_norm;   /* -1.0 (left) .. 0.0 (center) .. +1.0 (right) */
    uint8_t lane_valid;
    uint8_t drivable_ok;
    uint8_t reserved[2];
    char primary_alert[48];
    char detected_sign[32];
} VisionDriveTelemetry;

#endif
