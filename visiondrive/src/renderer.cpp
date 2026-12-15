#include "renderer.hpp"
#include "../../include/visiondrive_telemetry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
struct Glyph { unsigned offset; int x, y, w, h, advance; };
struct Font { const Glyph* glyphs; int first, count, ascent; };
#include "../../src/cockpit_font.h"
} // namespace

namespace vd {

void Renderer::blend_pixel(Frame& frame, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha) {
    if (x < 0 || x >= kFrameWidth || y < 0 || y >= kFrameHeight) return;
    unsigned char* p = &frame[(y * kFrameWidth + x) * 3];
    const int inv = 255 - alpha;
    p[0] = static_cast<uint8_t>((p[0] * inv + r * alpha) >> 8);
    p[1] = static_cast<uint8_t>((p[1] * inv + g * alpha) >> 8);
    p[2] = static_cast<uint8_t>((p[2] * inv + b * alpha) >> 8);
}

void Renderer::fill_rect(Frame& frame, int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha) {
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(kFrameWidth, x + w);
    const int y1 = std::min(kFrameHeight, y + h);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            blend_pixel(frame, px, py, r, g, b, alpha);
        }
    }
}

void Renderer::draw_line(Frame& frame, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b, int thickness) {
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        for (int oy = -thickness / 2; oy <= thickness / 2; ++oy) {
            for (int ox = -thickness / 2; ox <= thickness / 2; ++ox) {
                blend_pixel(frame, x0 + ox, y0 + oy, r, g, b, 230);
            }
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void Renderer::draw_box(Frame& frame, int l, int t, int r, int b, uint8_t cr, uint8_t cg, uint8_t cb) {
    l = std::clamp(l, 0, kFrameWidth - 1);
    r = std::clamp(r, 0, kFrameWidth - 1);
    t = std::clamp(t, 0, kFrameHeight - 1);
    b = std::clamp(b, 0, kFrameHeight - 1);
    for (int x = l; x <= r; ++x) {
        blend_pixel(frame, x, t, cr, cg, cb, 255);
        blend_pixel(frame, x, b, cr, cg, cb, 255);
    }
    for (int y = t; y <= b; ++y) {
        blend_pixel(frame, l, y, cr, cg, cb, 255);
        blend_pixel(frame, r, y, cr, cg, cb, 255);
    }
}

void Renderer::draw_text(Frame& frame, int x, int baseline, const std::string& text, uint8_t r, uint8_t g, uint8_t b) {
    const Font& font = faces[0];
    for (unsigned char ch : text) {
        if (ch < font.first || ch >= font.first + font.count) continue;
        const auto& glyph = font.glyphs[ch - font.first];
        unsigned i = 0;
        const unsigned char* encoded = font_pixels + glyph.offset;
        while (i < static_cast<unsigned>(glyph.w * glyph.h)) {
            unsigned run = *encoded++;
            const unsigned count = 1u + (run >> 4);
            const unsigned cov = run & 15u;
            for (unsigned n = 0; n < count; ++n, ++i) {
                if (cov < 6) continue;
                const int tx = x + (glyph.x + static_cast<int>(i % glyph.w)) / 2;
                const int ty = baseline + (glyph.y + static_cast<int>(i / glyph.w)) / 2;
                blend_pixel(frame, tx, ty, r, g, b, 255);
            }
        }
        x += std::max(1, glyph.advance / 2);
    }
}

void Renderer::draw(Frame& frame,
                    const std::vector<Track>& tracks,
                    const LaneDrivableState& lane_state,
                    const std::vector<SignCandidate>& signs,
                    const AdasSummary& summary,
                    const RuntimeStats& stats) const {
    // 1. Drivable-area subtle tint between ego lane boundaries
    const int y_top = static_cast<int>(kFrameHeight * 0.58f);
    const int y_bot = kFrameHeight - 2;
    for (int y = y_top; y < y_bot; y += 2) {
        const float t = static_cast<float>(y - y_top) / std::max(1, y_bot - y_top);
        const float xl = lane_state.lane_valid
            ? lane_state.left_lane.x_top + t * (lane_state.left_lane.x_bottom - lane_state.left_lane.x_top)
            : (0.36f - 0.16f * t);
        const float xr = lane_state.lane_valid
            ? lane_state.right_lane.x_top + t * (lane_state.right_lane.x_bottom - lane_state.right_lane.x_top)
            : (0.64f + 0.16f * t);
        const int x0 = std::clamp(static_cast<int>(xl * kFrameWidth), 0, kFrameWidth - 1);
        const int x1 = std::clamp(static_cast<int>(xr * kFrameWidth), 0, kFrameWidth - 1);
        for (int x = x0; x <= x1; x += 2) {
            if (lane_state.drivable_ok) blend_pixel(frame, x, y, 40, 190, 110, 32);
            else blend_pixel(frame, x, y, 220, 130, 40, 36);
        }
    }

    // 2. Lane lines & road edges
    if (lane_state.left_lane.valid) {
        draw_line(frame,
                  static_cast<int>(lane_state.left_lane.x_top * kFrameWidth), y_top,
                  static_cast<int>(lane_state.left_lane.x_bottom * kFrameWidth), y_bot,
                  lane_state.lane_departure ? 255 : 64,
                  lane_state.lane_departure ? 160 : 220, 90, 2);
    }
    if (lane_state.right_lane.valid) {
        draw_line(frame,
                  static_cast<int>(lane_state.right_lane.x_top * kFrameWidth), y_top,
                  static_cast<int>(lane_state.right_lane.x_bottom * kFrameWidth), y_bot,
                  lane_state.lane_departure ? 255 : 64,
                  lane_state.lane_departure ? 160 : 220, 90, 2);
    }

    // 3. Unknown road obstacles
    for (const auto& obs : lane_state.unknown_obstacles) {
        const int l = static_cast<int>(obs.l * (kFrameWidth - 1));
        const int t = static_cast<int>(obs.t * (kFrameHeight - 1));
        const int r = static_cast<int>(obs.r * (kFrameWidth - 1));
        const int b = static_cast<int>(obs.b * (kFrameHeight - 1));
        draw_box(frame, l, t, r, b, 255, 165, 40);
        fill_rect(frame, l, std::max(0, t - 10), 62, 10, 20, 20, 20, 200);
        draw_text(frame, l + 2, std::max(8, t - 2), "OBSTACLE", 255, 190, 80);
    }

    // 4. Traffic signs
    for (const auto& s : signs) {
        const int l = static_cast<int>(s.l * (kFrameWidth - 1));
        const int t = static_cast<int>(s.t * (kFrameHeight - 1));
        const int r = static_cast<int>(s.r * (kFrameWidth - 1));
        const int b = static_cast<int>(s.b * (kFrameHeight - 1));
        draw_box(frame, l, t, r, b, 255, 220, 60);
        fill_rect(frame, l, std::max(0, t - 10), 74, 10, 20, 20, 20, 200);
        draw_text(frame, l + 2, std::max(8, t - 2), s.label, 255, 230, 90);
    }

    // 5. Tracked objects with persistent IDs, confidence, and distance
    int label_row = 0;
    for (const auto& tr : tracks) {
        if (tr.missed > 0) continue;
        const int l = static_cast<int>(tr.l * (kFrameWidth - 1));
        const int t = static_cast<int>(tr.t * (kFrameHeight - 1));
        const int r = static_cast<int>(tr.r * (kFrameWidth - 1));
        const int b = static_cast<int>(tr.b * (kFrameHeight - 1));

        const bool is_alert = (tr.est_distance_m < 9.0f || tr.ttc_sec < 2.5f);
        uint8_t cr = 54, cg = 220, cb = 110;
        if (is_alert) { cr = 255; cg = 75; cb = 75; }
        else if (tr.cls == 0) { cr = 80; cg = 190; cb = 255; }
        else if (tr.motion == MotionState::Approaching) { cr = 255; cg = 185; cb = 55; }

        draw_box(frame, l, t, r, b, cr, cg, cb);

        char tag[64];
        std::snprintf(tag, sizeof(tag), "%s #%d %.0f%%",
                      coco_label(tr.cls), tr.id, 100.0f * tr.score);
        const int box_x = std::min(l, kFrameWidth - 122);
        const int box_y = 18 + (label_row++ % 10) * 12;
        fill_rect(frame, box_x, box_y, 122, 10, 16, 18, 22, 210);
        draw_text(frame, box_x + 2, box_y + 8, tag, 255, 255, 255);
    }

    // 6. Top HUD bar
    const bool crit = (summary.alert_flags & (VD_ALERT_FCW_CRIT | VD_ALERT_PEDESTRIAN)) != 0;
    const bool warn = (summary.alert_flags & (VD_ALERT_FCW_WARN | VD_ALERT_LANE_DRIFT | VD_ALERT_OBSTACLE)) != 0;
    fill_rect(frame, 0, 0, kFrameWidth, 12,
              crit ? 140 : (warn ? 110 : 18),
              crit ? 22  : (warn ? 65  : 22),
              26, 220);
    char hud[96];
    std::snprintf(hud, sizeof(hud), "%.1f FPS / %.0f ms",
                  stats.fps, stats.inference_ms);
    draw_text(frame, 4, 9, hud, 255, 255, 255);
}

} // namespace vd
