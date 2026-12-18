#pragma once
#include "nucleo/bypass.hpp"

namespace mio {
    void installFramerate(Report report);
    void framerateFrame();
    void fixProgress(void* layer, bool before);
}
