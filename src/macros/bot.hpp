#pragma once
#include "nucleo/bypass.hpp"

namespace mio {
    void installBot(Report report);
    void botUpdateBegin();
    void botUpdateEnd();
    bool botEditor(void* layer);
    void botFrame();
}
