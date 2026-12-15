#ifndef VISIONDRIVE_ADAS_ANALYZER_HPP
#define VISIONDRIVE_ADAS_ANALYZER_HPP

#include "types.hpp"
#include <vector>

namespace vd {

class AdasAnalyzer {
public:
    explicit AdasAnalyzer(int target_fps = 10);

    AdasSummary evaluate(double video_seconds,
                         std::vector<Track>& tracks,
                         const LaneDrivableState& lane_state,
                         const std::vector<SignCandidate>& signs);

private:
    int fps_;

    static float estimate_distance_m(const Track& t);
    bool in_ego_corridor(const Track& t, const LaneDrivableState& lane_state) const;
};

} // namespace vd

#endif
