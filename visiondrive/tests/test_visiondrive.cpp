#include "adas_analyzer.hpp"
#include "lane_detector.hpp"
#include "tracker.hpp"
#include "../../include/visiondrive_telemetry.h"

#include <cassert>
#include <cstring>
#include <iostream>

namespace {

void test_tracker_bytetrack_and_growth() {
    vd::Tracker tracker(0.45f, 0.25f, 0.25f, 5);

    // Frame 1: high-confidence car
    auto t1 = tracker.update({{0.40f, 0.55f, 0.55f, 0.72f, 0.88f, 2}});
    assert(t1.size() == 1);
    const int id1 = t1[0].id;
    assert(id1 == 1);

    // Frame 2: low-confidence (0.31) car slightly closer -> ByteTrack stage 2 keeps ID
    auto t2 = tracker.update({{0.39f, 0.54f, 0.57f, 0.76f, 0.31f, 2}});
    assert(t2.size() == 1);
    assert(t2[0].id == id1);
    assert(t2[0].missed == 0);

    // Frame 3: growing closer -> Approaching
    auto t3 = tracker.update({{0.37f, 0.52f, 0.60f, 0.82f, 0.90f, 2}});
    assert(t3.size() == 1);
    assert(t3[0].id == id1);
    assert(t3[0].motion == vd::MotionState::Approaching);
    assert(t3[0].growth > 0.0f);
}

void test_lane_and_obstacle_detection() {
    vd::Frame frame{};
    // Fill sky (top) and dark asphalt (bottom)
    for (int y = 0; y < vd::kFrameHeight; ++y) {
        for (int x = 0; x < vd::kFrameWidth; ++x) {
            unsigned char* p = &frame[(y * vd::kFrameWidth + x) * 3];
            if (y < vd::kFrameHeight * 55 / 100) {
                p[0] = 110; p[1] = 140; p[2] = 180;
            } else {
                p[0] = 55; p[1] = 55; p[2] = 60;
            }
        }
    }

    // Draw crisp white left & right lane lines
    for (int y = vd::kFrameHeight * 56 / 100; y < vd::kFrameHeight - 2; ++y) {
        const float t = static_cast<float>(y - vd::kFrameHeight * 56 / 100) / (vd::kFrameHeight * 44 / 100);
        const int xl = static_cast<int>((0.38f - 0.22f * t) * vd::kFrameWidth);
        const int xr = static_cast<int>((0.62f + 0.22f * t) * vd::kFrameWidth);
        for (int dx = -1; dx <= 1; ++dx) {
            for (int x : {xl + dx, xr + dx}) {
                if (x >= 0 && x < vd::kFrameWidth) {
                    unsigned char* p = &frame[(y * vd::kFrameWidth + x) * 3];
                    p[0] = 240; p[1] = 240; p[2] = 240;
                }
            }
        }
    }

    // Place a bright orange unknown obstacle inside the road corridor
    for (int y = 128; y < 152; ++y) {
        for (int x = 148; x < 174; ++x) {
            unsigned char* p = &frame[(y * vd::kFrameWidth + x) * 3];
            p[0] = 235; p[1] = 120; p[2] = 30;
        }
    }

    vd::LaneDetector lane_det;
    std::vector<vd::Track> empty_tracks;
    auto ls = lane_det.analyze(frame, empty_tracks);
    assert(ls.left_lane.valid);
    assert(ls.right_lane.valid);
    assert(ls.lane_valid);
    assert(!ls.unknown_obstacles.empty());
}

void test_adas_alerts() {
    vd::AdasAnalyzer adas(10);
    vd::Track ped;
    ped.id = 7;
    ped.cls = 0; // person
    ped.score = 0.85f;
    ped.l = 0.44f; ped.t = 0.56f; ped.r = 0.54f; ped.b = 0.88f;
    ped.growth = 0.02f;

    std::vector<vd::Track> tracks{ped};
    vd::LaneDrivableState ls;
    ls.lane_valid = true;
    ls.left_lane = {true, 0.20f, 0.38f, 1.0f};
    ls.right_lane = {true, 0.80f, 0.62f, 1.0f};
    ls.lane_departure = true;

    auto summary = adas.evaluate(1.0, tracks, ls, {{0.1f, 0.1f, 0.2f, 0.2f, 0.9f, "STOP_SIGN"}});
    assert((summary.alert_flags & VD_ALERT_PEDESTRIAN) != 0);
    assert((summary.alert_flags & VD_ALERT_LANE_DRIFT) != 0);
    assert((summary.alert_flags & VD_ALERT_STOP_SIGN) != 0);
    assert(summary.pedestrian_count == 1);
    assert(summary.closest_distance_m < 10.0f);
}

} // namespace

int main() {
    test_tracker_bytetrack_and_growth();
    test_lane_and_obstacle_detection();
    test_adas_alerts();
    std::cout << "VisionDrive unit tests passed (3/3).\n";
    return 0;
}
