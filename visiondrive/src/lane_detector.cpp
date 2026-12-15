#include "lane_detector.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace vd {

bool LaneDetector::fit_lane_line(const std::vector<std::pair<float, float>>& pts, LaneLine& out) {
    if (pts.size() < 3) return false;
    double sum_y = 0, sum_x = 0, sum_yy = 0, sum_xy = 0;
    const double n = static_cast<double>(pts.size());
    for (const auto& p : pts) {
        sum_x += p.first;
        sum_y += p.second;
        sum_yy += p.second * p.second;
        sum_xy += p.first * p.second;
    }
    const double denom = n * sum_yy - sum_y * sum_y;
    if (std::abs(denom) < 1e-6) return false;
    const double slope = (n * sum_xy - sum_x * sum_y) / denom; // dx/dy
    const double intercept = (sum_x - slope * sum_y) / n;

    const float x_bot = static_cast<float>(slope * 1.0 + intercept);
    const float x_top = static_cast<float>(slope * 0.56 + intercept);
    if (x_bot < -0.25f || x_bot > 1.25f || x_top < 0.05f || x_top > 0.95f) return false;

    out.valid = true;
    out.x_bottom = clampf(x_bot, 0.0f, 1.0f);
    out.x_top = clampf(x_top, 0.0f, 1.0f);
    out.confidence = std::min(1.0f, static_cast<float>(pts.size()) / 6.0f);
    return true;
}

LaneDrivableState LaneDetector::analyze(const Frame& frame, const std::vector<Track>& known_tracks) {
    LaneDrivableState state;

    const int y_start = static_cast<int>(kFrameHeight * 0.56f); // ~100
    const int y_end   = kFrameHeight - 4;                       // 176
    constexpr int kBands = 6;
    const int band_h = std::max(1, (y_end - y_start) / kBands);

    std::vector<std::pair<float, float>> left_pts;
    std::vector<std::pair<float, float>> right_pts;

    for (int b = 0; b < kBands; ++b) {
        const int by0 = y_start + b * band_h;
        const int by1 = std::min(y_end, by0 + band_h);
        const float y_norm = (0.5f * (by0 + by1)) / kFrameHeight;

        float best_l_score = 0.0f;
        int best_lx = -1;
        float best_r_score = 0.0f;
        int best_rx = -1;

        // Perspective search window widens toward the bottom
        const float t = static_cast<float>(b + 1) / kBands;
        const int x_left_min  = static_cast<int>(kFrameWidth * (0.30f - 0.25f * t));
        const int x_mid       = kFrameWidth / 2;
        const int x_right_max = static_cast<int>(kFrameWidth * (0.70f + 0.25f * t));

        for (int x = std::max(2, x_left_min); x < std::min(kFrameWidth - 2, x_right_max); ++x) {
            float score = 0.0f;
            for (int y = by0; y < by1; y += 2) {
                const unsigned char* p = &frame[(y * kFrameWidth + x) * 3];
                const unsigned char* pl = &frame[(y * kFrameWidth + (x - 2)) * 3];
                const unsigned char* pr = &frame[(y * kFrameWidth + (x + 2)) * 3];

                const int lum   = (p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8;
                const int lum_l = (pl[0] * 77 + pl[1] * 150 + pl[2] * 29) >> 8;
                const int lum_r = (pr[0] * 77 + pr[1] * 150 + pr[2] * 29) >> 8;
                const int grad  = std::abs(lum_r - lum_l);

                // White lane marking or yellow lane marking + strong edge
                const bool bright_white = lum > 165 && std::abs(p[0] - p[2]) < 35;
                const bool yellow_line  = p[0] > 140 && p[1] > 120 && p[2] < 95;
                if ((bright_white || yellow_line) && grad > 18) {
                    score += static_cast<float>(grad) * 1.4f;
                } else if (grad > 45) {
                    score += static_cast<float>(grad) * 0.45f;
                }
            }
            if (x < x_mid - 12 && score > best_l_score) {
                best_l_score = score;
                best_lx = x;
            } else if (x > x_mid + 12 && score > best_r_score) {
                best_r_score = score;
                best_rx = x;
            }
        }

        if (best_lx >= 0 && best_l_score > 90.0f) {
            left_pts.emplace_back(static_cast<float>(best_lx) / kFrameWidth, y_norm);
        }
        if (best_rx >= 0 && best_r_score > 90.0f) {
            right_pts.emplace_back(static_cast<float>(best_rx) / kFrameWidth, y_norm);
        }
    }

    LaneLine cur_left, cur_right;
    if (fit_lane_line(left_pts, cur_left)) {
        if (has_prev_left_) {
            cur_left.x_bottom = 0.65f * prev_left_.x_bottom + 0.35f * cur_left.x_bottom;
            cur_left.x_top    = 0.65f * prev_left_.x_top    + 0.35f * cur_left.x_top;
        }
        prev_left_ = cur_left;
        has_prev_left_ = true;
        state.left_lane = cur_left;
    } else if (has_prev_left_) {
        state.left_lane = prev_left_;
        state.left_lane.confidence *= 0.5f;
    }

    if (fit_lane_line(right_pts, cur_right)) {
        if (has_prev_right_) {
            cur_right.x_bottom = 0.65f * prev_right_.x_bottom + 0.35f * cur_right.x_bottom;
            cur_right.x_top    = 0.65f * prev_right_.x_top    + 0.35f * cur_right.x_top;
        }
        prev_right_ = cur_right;
        has_prev_right_ = true;
        state.right_lane = cur_right;
    } else if (has_prev_right_) {
        state.right_lane = prev_right_;
        state.right_lane.confidence *= 0.5f;
    }

    if (state.left_lane.valid && state.right_lane.valid &&
        (state.right_lane.x_bottom - state.left_lane.x_bottom) > 0.22f) {
        state.lane_valid = true;
        const float lane_mid = 0.5f * (state.left_lane.x_bottom + state.right_lane.x_bottom);
        const float half_w   = 0.5f * (state.right_lane.x_bottom - state.left_lane.x_bottom);
        state.lane_offset_norm = clampf((0.5f - lane_mid) / std::max(0.1f, half_w), -1.0f, 1.0f);
        state.lane_departure = std::abs(state.lane_offset_norm) > 0.42f;
    }

    // Drivable-area & unknown-obstacle analysis on 8x8 grid inside lower corridor
    // Sample nominal road patch at bottom-center (x: 0.40..0.60, y: 0.86..0.96)
    int road_r = 0, road_g = 0, road_b = 0, road_n = 0;
    for (int y = kFrameHeight * 86 / 100; y < kFrameHeight * 96 / 100; y += 2) {
        for (int x = kFrameWidth * 40 / 100; x < kFrameWidth * 60 / 100; x += 2) {
            const unsigned char* p = &frame[(y * kFrameWidth + x) * 3];
            road_r += p[0]; road_g += p[1]; road_b += p[2];
            ++road_n;
        }
    }
    if (road_n > 0) {
        road_r /= road_n; road_g /= road_n; road_b /= road_n;
    }

    constexpr int kCell = 8;
    constexpr int kCols = kFrameWidth / kCell;   // 40
    constexpr int kRows = kFrameHeight / kCell;  // 22
    const int row_start = (kFrameHeight * 60 / 100) / kCell; // ~13
    const int row_end   = (kFrameHeight * 95 / 100) / kCell; // ~21

    std::array<bool, kCols * kRows> anomaly{};
    int corridor_cells = 0;
    int drivable_cells = 0;

    for (int gy = row_start; gy < row_end; ++gy) {
        const float y_norm = (gy + 0.5f) * kCell / kFrameHeight;
        const float t = clampf((y_norm - 0.56f) / 0.44f, 0.0f, 1.0f);
        const float x_l = state.lane_valid
            ? state.left_lane.x_top + t * (state.left_lane.x_bottom - state.left_lane.x_top)
            : (0.36f - 0.16f * t);
        const float x_r = state.lane_valid
            ? state.right_lane.x_top + t * (state.right_lane.x_bottom - state.right_lane.x_top)
            : (0.64f + 0.16f * t);

        const int gx0 = std::max(0, static_cast<int>(x_l * kFrameWidth) / kCell);
        const int gx1 = std::min(kCols - 1, static_cast<int>(x_r * kFrameWidth) / kCell);

        for (int gx = gx0; gx <= gx1; ++gx) {
            ++corridor_cells;
            int diff_sum = 0, px_n = 0;
            for (int dy = 0; dy < kCell; dy += 2) {
                const int y = gy * kCell + dy;
                for (int dx = 0; dx < kCell; dx += 2) {
                    const int x = gx * kCell + dx;
                    const unsigned char* p = &frame[(y * kFrameWidth + x) * 3];
                    const int d = std::abs(p[0] - road_r) + std::abs(p[1] - road_g) + std::abs(p[2] - road_b);
                    diff_sum += d;
                    ++px_n;
                }
            }
            const float mean_diff = static_cast<float>(diff_sum) / std::max(1, px_n);
            if (mean_diff < 85.0f) {
                ++drivable_cells;
            } else {
                // Check if covered by a known TFLite track
                const float cx = (gx + 0.5f) * kCell / kFrameWidth;
                const float cy = (gy + 0.5f) * kCell / kFrameHeight;
                bool covered = false;
                for (const auto& tr : known_tracks) {
                    if (tr.missed == 0 && cx >= tr.l && cx <= tr.r && cy >= tr.t && cy <= tr.b) {
                        covered = true;
                        break;
                    }
                }
                if (!covered) {
                    anomaly[gy * kCols + gx] = true;
                }
            }
        }
    }

    state.drivable_ratio = corridor_cells > 0
        ? static_cast<float>(drivable_cells) / corridor_cells
        : 1.0f;
    state.drivable_ok = state.drivable_ratio >= 0.65f;

    // Group contiguous anomaly cells into unknown obstacles
    std::array<bool, kCols * kRows> visited{};
    for (int gy = row_start; gy < row_end; ++gy) {
        for (int gx = 0; gx < kCols; ++gx) {
            if (!anomaly[gy * kCols + gx] || visited[gy * kCols + gx]) continue;
            std::vector<int> stack{gy * kCols + gx};
            visited[gy * kCols + gx] = true;
            int min_x = gx, max_x = gx, min_y = gy, max_y = gy, cnt = 0;
            while (!stack.empty()) {
                int idx = stack.back();
                stack.pop_back();
                int cy = idx / kCols, cx = idx % kCols;
                min_x = std::min(min_x, cx); max_x = std::max(max_x, cx);
                min_y = std::min(min_y, cy); max_y = std::max(max_y, cy);
                ++cnt;
                const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
                for (const auto& d : dirs) {
                    int nx = cx + d[0], ny = cy + d[1];
                    if (nx >= 0 && nx < kCols && ny >= row_start && ny < row_end) {
                        int nidx = ny * kCols + nx;
                        if (!visited[nidx] && anomaly[nidx]) {
                            visited[nidx] = true;
                            stack.push_back(nidx);
                        }
                    }
                }
            }
            if (cnt >= 4) {
                UnknownObstacle obs;
                obs.l = static_cast<float>(min_x * kCell) / kFrameWidth;
                obs.t = static_cast<float>(min_y * kCell) / kFrameHeight;
                obs.r = static_cast<float>((max_x + 1) * kCell) / kFrameWidth;
                obs.b = static_cast<float>((max_y + 1) * kCell) / kFrameHeight;
                obs.score = std::min(1.0f, static_cast<float>(cnt) / 12.0f);
                state.unknown_obstacles.push_back(obs);
            }
        }
    }

    return state;
}

} // namespace vd
