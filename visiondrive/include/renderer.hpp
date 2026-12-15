#ifndef VISIONDRIVE_RENDERER_HPP
#define VISIONDRIVE_RENDERER_HPP

#include "types.hpp"
#include <vector>

namespace vd {

class Renderer {
public:
    void draw(Frame& frame,
              const std::vector<Track>& tracks,
              const LaneDrivableState& lane_state,
              const std::vector<SignCandidate>& signs,
              const AdasSummary& summary,
              const RuntimeStats& stats) const;

private:
    static void blend_pixel(Frame& frame, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha);
    static void draw_line(Frame& frame, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b, int thickness = 1);
    static void draw_box(Frame& frame, int l, int t, int r, int b, uint8_t cr, uint8_t cg, uint8_t cb);
    static void fill_rect(Frame& frame, int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha);
    static void draw_text(Frame& frame, int x, int baseline, const std::string& text, uint8_t r = 255, uint8_t g = 255, uint8_t b = 255);
};

} // namespace vd

#endif
