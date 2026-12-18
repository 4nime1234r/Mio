#pragma once
#include <string>
#include "nucleo/bypass.hpp"

namespace mio {
    void installExtras(Report report);
    void extrasFrame();
    void extrasBeforeCommands();
    float countdownLeft();
    void teleport(float x, float y);
    void extrasBeforeReset(void* layer);
    void extrasAfterReset(void* layer);
    void extrasBeforeComplete(void* layer);
    bool extrasBlockUpdate(void* layer);
    bool confirmAsked(std::string& question);
    void answerConfirm(bool accepted);
}
