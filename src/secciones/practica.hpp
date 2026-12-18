#pragma once
#include <vector>
#include "nucleo/bypass.hpp"

namespace mio {
    void installPractice(Report report);
    void applyStartPos(void* layer, const std::vector<void*>& objects);
    void reverbFrame();
}
