#ifndef VISIONDRIVE_TRACKER_HPP
#define VISIONDRIVE_TRACKER_HPP

#include "types.hpp"
#include <vector>

namespace vd {

// SORT Kalman + ByteTrack two-stage IoU association tracker
class Tracker {
public:
    explicit Tracker(float high_thresh = 0.45f,
                     float low_thresh = 0.25f,
                     float iou_thresh = 0.25f,
                     int max_age = 6);

    const std::vector<Track>& update(const std::vector<Detection>& detections);
    const std::vector<Track>& tracks() const { return tracks_; }

    static float compute_iou(const Detection& a, const Track& b);
    static float compute_iou_boxes(float l1, float t1, float r1, float b1,
                                   float l2, float t2, float r2, float b2);

private:
    float high_thresh_;
    float low_thresh_;
    float iou_thresh_;
    int max_age_;
    int next_id_ = 1;
    std::vector<Track> tracks_;

    void predict_tracks();
    void apply_match(Track& t, const Detection& d);
    void spawn_track(const Detection& d);
};

} // namespace vd

#endif
