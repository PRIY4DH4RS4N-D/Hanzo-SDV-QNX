#include "tracker.hpp"

#include <algorithm>
#include <cmath>

namespace vd {

Tracker::Tracker(float high_thresh, float low_thresh, float iou_thresh, int max_age)
    : high_thresh_(high_thresh),
      low_thresh_(low_thresh),
      iou_thresh_(iou_thresh),
      max_age_(max_age) {}

float Tracker::compute_iou_boxes(float l1, float t1, float r1, float b1,
                                 float l2, float t2, float r2, float b2) {
    const float ix = std::max(0.0f, std::min(r1, r2) - std::max(l1, l2));
    const float iy = std::max(0.0f, std::min(b1, b2) - std::max(t1, t2));
    const float inter = ix * iy;
    const float area1 = std::max(0.0f, r1 - l1) * std::max(0.0f, b1 - t1);
    const float area2 = std::max(0.0f, r2 - l2) * std::max(0.0f, b2 - t2);
    const float uni = std::max(1e-5f, area1 + area2 - inter);
    return inter / uni;
}

float Tracker::compute_iou(const Detection& a, const Track& b) {
    return compute_iou_boxes(a.l, a.t, a.r, a.b, b.l, b.t, b.r, b.b);
}

void Tracker::predict_tracks() {
    for (auto& t : tracks_) {
        // Constant-velocity Kalman prediction (dt = 1 frame)
        t.cx += t.vx;
        t.cy += t.vy;
        t.area = std::max(1e-4f, t.area + t.va);
        t.p_pos += t.p_vel + 0.05f;
        t.p_vel += 0.01f;

        const float h = std::sqrt(t.area / std::max(0.15f, t.aspect));
        const float w = t.aspect * h;
        t.l = clampf(t.cx - 0.5f * w, 0.0f, 1.0f);
        t.r = clampf(t.cx + 0.5f * w, 0.0f, 1.0f);
        t.t = clampf(t.cy - 0.5f * h, 0.0f, 1.0f);
        t.b = clampf(t.cy + 0.5f * h, 0.0f, 1.0f);

        ++t.age;
        ++t.missed;
    }
}

void Tracker::apply_match(Track& t, const Detection& d) {
    const float prev_h = std::max(1e-4f, t.b - t.t);
    const float det_w = std::max(1e-4f, d.r - d.l);
    const float det_h = std::max(1e-4f, d.b - d.t);
    const float det_cx = 0.5f * (d.l + d.r);
    const float det_cy = 0.5f * (d.t + d.b);
    const float det_area = det_w * det_h;
    const float det_aspect = det_w / det_h;

    // Scalar Kalman gain per state group
    const float r_meas = 0.25f;
    const float k_pos = t.p_pos / (t.p_pos + r_meas);
    const float k_vel = 0.35f;

    const float dx = det_cx - t.cx;
    const float dy = det_cy - t.cy;
    const float da = det_area - t.area;

    t.cx += k_pos * dx;
    t.cy += k_pos * dy;
    t.area = std::max(1e-4f, t.area + k_pos * da);
    t.aspect = 0.7f * t.aspect + 0.3f * det_aspect;

    const float dt = static_cast<float>(std::max(1, t.missed));
    t.vx = (1.0f - k_vel) * t.vx + k_vel * (dx / dt);
    t.vy = (1.0f - k_vel) * t.vy + k_vel * (dy / dt);
    t.va = (1.0f - k_vel) * t.va + k_vel * (da / dt);

    t.p_pos *= (1.0f - k_pos);
    t.p_vel = std::max(0.05f, t.p_vel * 0.9f);

    const float dh = (det_h - prev_h) / dt;
    t.growth = 0.65f * t.growth + 0.35f * dh;

    t.l = d.l;
    t.t = d.t;
    t.r = d.r;
    t.b = d.b;
    t.score = d.score;
    t.missed = 0;
    ++t.hits;

    // Classify relative motion
    if (t.growth > 0.008f) {
        t.motion = MotionState::Approaching;
    } else if (t.growth < -0.008f) {
        t.motion = MotionState::Receding;
    } else if (std::abs(t.vx) > 0.014f) {
        t.motion = MotionState::Crossing;
    } else {
        t.motion = MotionState::Stationary;
    }
}

void Tracker::spawn_track(const Detection& d) {
    const float w = std::max(1e-4f, d.r - d.l);
    const float h = std::max(1e-4f, d.b - d.t);
    Track t;
    t.id = next_id_++;
    t.cls = d.cls;
    t.score = d.score;
    t.cx = 0.5f * (d.l + d.r);
    t.cy = 0.5f * (d.t + d.b);
    t.area = w * h;
    t.aspect = w / h;
    t.l = d.l;
    t.t = d.t;
    t.r = d.r;
    t.b = d.b;
    tracks_.push_back(t);
}

const std::vector<Track>& Tracker::update(const std::vector<Detection>& detections) {
    predict_tracks();

    std::vector<const Detection*> high_dets;
    std::vector<const Detection*> low_dets;
    for (const auto& d : detections) {
        if (is_sign_class(d.cls)) continue; // signs handled separately
        if (d.score >= high_thresh_) high_dets.push_back(&d);
        else if (d.score >= low_thresh_) low_dets.push_back(&d);
    }

    std::vector<bool> track_matched(tracks_.size(), false);
    std::vector<bool> high_matched(high_dets.size(), false);

    // ByteTrack Stage 1: match high-confidence detections to all tracks (greedy best IoU)
    struct MatchPair { size_t det_idx; size_t trk_idx; float iou; };
    std::vector<MatchPair> pairs;
    for (size_t di = 0; di < high_dets.size(); ++di) {
        for (size_t ti = 0; ti < tracks_.size(); ++ti) {
            if (tracks_[ti].cls != high_dets[di]->cls) continue;
            float iou = compute_iou(*high_dets[di], tracks_[ti]);
            if (iou >= iou_thresh_) pairs.push_back({di, ti, iou});
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const MatchPair& a, const MatchPair& b) {
        return a.iou > b.iou;
    });
    for (const auto& p : pairs) {
        if (high_matched[p.det_idx] || track_matched[p.trk_idx]) continue;
        apply_match(tracks_[p.trk_idx], *high_dets[p.det_idx]);
        high_matched[p.det_idx] = true;
        track_matched[p.trk_idx] = true;
    }

    // ByteTrack Stage 2: match low-confidence detections to remaining unmatched tracks
    pairs.clear();
    std::vector<bool> low_matched(low_dets.size(), false);
    for (size_t di = 0; di < low_dets.size(); ++di) {
        for (size_t ti = 0; ti < tracks_.size(); ++ti) {
            if (track_matched[ti] || tracks_[ti].cls != low_dets[di]->cls) continue;
            float iou = compute_iou(*low_dets[di], tracks_[ti]);
            if (iou >= iou_thresh_) pairs.push_back({di, ti, iou});
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const MatchPair& a, const MatchPair& b) {
        return a.iou > b.iou;
    });
    for (const auto& p : pairs) {
        if (low_matched[p.det_idx] || track_matched[p.trk_idx]) continue;
        apply_match(tracks_[p.trk_idx], *low_dets[p.det_idx]);
        low_matched[p.det_idx] = true;
        track_matched[p.trk_idx] = true;
    }

    // Spawn new tracks for unmatched high-confidence detections
    for (size_t di = 0; di < high_dets.size(); ++di) {
        if (!high_matched[di]) {
            spawn_track(*high_dets[di]);
        }
    }

    // Prune stale tracks
    tracks_.erase(
        std::remove_if(tracks_.begin(), tracks_.end(),
                       [this](const Track& t) { return t.missed > max_age_; }),
        tracks_.end());

    return tracks_;
}

} // namespace vd
