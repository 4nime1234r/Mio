#pragma once
#include "nucleo/bypass.hpp"

namespace mio {
    void installPrecision(Report report);
    void precisionStep(void* layer, bool halfStep);
    float stepScale();
    void beforeFrame(void* layer);
    void afterFrame(void* layer);
    void precisionClear();
}
