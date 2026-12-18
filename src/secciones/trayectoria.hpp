#pragma once
#include <vector>
#include "nucleo/bypass.hpp"

namespace mio {
    struct Segment {
        float fromX;
        float fromY;
        float toX;
        float toY;
        bool holding;
    };

    void installTrajectory(Report report);
    void trajectoryLayer(void* layer);
    void trajectoryClear();
    bool trajectoryPlayer(void* player);
    bool isSimulating();
    const std::vector<Segment>& trajectory();
}
