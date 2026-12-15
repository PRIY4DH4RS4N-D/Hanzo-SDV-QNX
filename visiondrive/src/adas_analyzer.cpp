#include "adas_analyzer.hpp"
#include "../../include/visiondrive_telemetry.h"

#include <algorithm>
#include <cmath>

namespace vd {

AdasAnalyzer::AdasAnalyzer(int target_fps)
    : fps_(std::max(1, target_fps)) {}

float AdasAnalyzer::estimate_distance_m(const Track& t) {
    // Uncalibrated monocular pinhole approximation using nominal object height
    const float h = std::max(0.02f, t.b - t.t);
    float nominal_h_m = 1.50f; // car
    if (t.cls == 0) nominal_h_m = 1.70f;       // person
    else if (t.cls == 1) nominal_h_m = 1.45f;  // bicycle
    else if (t.cls == 3) nominal_h_m = 1.40f;  // motorcycle
    else if (t.cls == 5 || t.cls == 7) nominal_h_m = 2.85f; // bus/truck

    // Approximate vertical FOV ~ 48 deg -> focal_norm ~ 1.12
    const float dist = (nominal_h_m * 1.12f) / h;
    return clampf(dist, 1.0f, 80.0f);
}

bool AdasAnalyzer::in_ego_corridor(const Track& t, const LaneDrivableState& lane_state) const {
    if (t.b < 0.56f) return false;
    const float cx = 0.5f * (t.l + t.r);
    if (lane_state.lane_valid) {
        const float rel_t = clampf((t.b - 0.56f) / 0.44f, 0.0f, 1.0f);
        const float xl = lane_state.left_lane.x_top +
                         rel_t * (lane_state.left_lane.x_bottom - lane_state.left_lane.x_top);
        const float xr = lane_state.right_lane.x_top +
                         rel_t * (lane_state.right_lane.x_bottom - lane_state.right_lane.x_top);
        return cx >= (xl - 0.04f) && cx <= (xr + 0.04f);
    }
    return t.r > 0.34f && t.l < 0.66f && t.b > 0.62f;
}

AdasSummary AdasAnalyzer::evaluate(double video_seconds,
                                   std::vector<Track>& tracks,
                                   const LaneDrivableState& lane_state,
                                   const std::vector<SignCandidate>& signs) {
    AdasSummary summary;
    summary.sign_count = static_cast<uint32_t>(signs.size());

    for (auto& tr : tracks) {
        if (tr.missed > 0) continue;

        if (is_vehicle_class(tr.cls)) ++summary.vehicle_count;
        if (tr.cls == 0) ++summary.pedestrian_count;
        if (is_cyclist_class(tr.cls)) ++summary.cyclist_count;

        tr.est_distance_m = estimate_distance_m(tr);
        const float h = std::max(0.02f, tr.b - tr.t);
        if (tr.growth > 0.002f) {
            const float dh_dt = tr.growth * static_cast<float>(fps_);
            tr.ttc_sec = clampf(h / dh_dt, 0.2f, 30.0f);
        } else {
            tr.ttc_sec = 99.0f;
        }

        const bool in_path = in_ego_corridor(tr, lane_state);
        if (in_path) {
            summary.closest_distance_m = std::min(summary.closest_distance_m, tr.est_distance_m);
            summary.min_ttc_sec = std::min(summary.min_ttc_sec, tr.ttc_sec);
        }

        // Pedestrian Proximity Warning (PCW)
        if (tr.cls == 0 && in_path && (h > 0.24f || tr.est_distance_m < 10.0f)) {
            const bool crit = (tr.est_distance_m < 6.0f || tr.ttc_sec < 1.5f);
            summary.alert_flags |= VD_ALERT_PEDESTRIAN;
            summary.events.push_back({
                video_seconds, tr.id, coco_label(tr.cls), tr.score,
                "pedestrian_proximity", crit ? "CRITICAL" : "WARNING",
                tr.est_distance_m, tr.ttc_sec, tr.growth
            });
        }
        // Forward Collision Warning (FCW)
        else if (in_path && !is_sign_class(tr.cls) &&
                 (tr.ttc_sec < 2.5f || tr.growth > 0.014f || tr.est_distance_m < 8.5f)) {
            const bool crit = (tr.ttc_sec < 1.3f || tr.est_distance_m < 5.0f);
            summary.alert_flags |= crit ? VD_ALERT_FCW_CRIT : VD_ALERT_FCW_WARN;
            summary.events.push_back({
                video_seconds, tr.id, coco_label(tr.cls), tr.score,
                crit ? "fcw_critical" : "closing_in_path",
                crit ? "CRITICAL" : "WARNING",
                tr.est_distance_m, tr.ttc_sec, tr.growth
            });
        }
    }

    if (lane_state.lane_departure) {
        summary.alert_flags |= VD_ALERT_LANE_DRIFT;
        summary.events.push_back({
            video_seconds, 0, "ego_lane", 1.0f,
            "lane_departure", "WARNING",
            0.0f, 99.0f, lane_state.lane_offset_norm
        });
    }

    if (!lane_state.unknown_obstacles.empty()) {
        summary.alert_flags |= VD_ALERT_OBSTACLE;
        summary.events.push_back({
            video_seconds, 0, "road_obstacle", lane_state.unknown_obstacles[0].score,
            "unknown_road_obstacle", "WARNING",
            8.0f, 99.0f, 0.0f
        });
    }

    for (const auto& s : signs) {
        if (s.label == "STOP_SIGN") {
            summary.alert_flags |= VD_ALERT_STOP_SIGN;
            summary.detected_sign = "STOP";
        } else if (s.label == "TRAFFIC_LIGHT") {
            summary.alert_flags |= VD_ALERT_TRAFFIC_LIGHT;
            if (summary.detected_sign == "NONE") summary.detected_sign = "SIGNAL";
        } else if (summary.detected_sign == "NONE") {
            summary.detected_sign = s.label;
        }
    }

    // Priority order for primary alert banner
    if (summary.alert_flags & VD_ALERT_FCW_CRIT) {
        summary.primary_alert = "FCW CRITICAL";
    } else if (summary.alert_flags & VD_ALERT_PEDESTRIAN) {
        summary.primary_alert = "PEDESTRIAN PROXIMITY";
    } else if (summary.alert_flags & VD_ALERT_FCW_WARN) {
        summary.primary_alert = "FCW WARNING";
    } else if (summary.alert_flags & VD_ALERT_OBSTACLE) {
        summary.primary_alert = "ROAD OBSTACLE";
    } else if (summary.alert_flags & VD_ALERT_LANE_DRIFT) {
        summary.primary_alert = "LANE DEPARTURE";
    } else if (summary.alert_flags & VD_ALERT_STOP_SIGN) {
        summary.primary_alert = "STOP SIGN";
    } else {
        summary.primary_alert = "CLEAR";
    }

    return summary;
}

} // namespace vd
