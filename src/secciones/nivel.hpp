#pragma once
#include "nucleo/bypass.hpp"

namespace mio {
    void installLevel(Report report);
    void installCheats(Report report);
    void levelStep(void* layer);
    void levelReset();
    void levelStart();
    void levelRevert(void* layer);
    void confirmExit(bool accepted);
}
