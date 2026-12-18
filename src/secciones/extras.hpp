#pragma once
#include <windows.h>
#include <string>
#include "nucleo/bypass.hpp"

namespace mio {
    void installExtras(Report report);
    bool steerPlatformer(UINT message, WPARAM key, bool blocked);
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
