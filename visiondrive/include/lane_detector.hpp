#ifndef VISIONDRIVE_LANE_DETECTOR_HPP
#define VISIONDRIVE_LANE_DETECTOR_HPP

#include "types.hpp"
#include <vector>

namespace vd {

class LaneDetector {
public:
    LaneDrivableState analyze(const Frame& frame, const std::vector<Track>& known_tracks);

private:
    bool has_prev_left_ = false;
    bool has_prev_right_ = false;
    LaneLine prev_left_{};
    LaneLine prev_right_{};

    static bool fit_lane_line(const std::vector<std::pair<float, float>>& pts,
                              LaneLine& out);
};

} // namespace vd

#endif
