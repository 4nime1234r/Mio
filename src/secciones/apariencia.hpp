#pragma once
#include "nucleo/bypass.hpp"

namespace mio {
    bool isGameOption(const char* name);
    bool gameOption(const char* name);
    void setGameOption(const char* name, bool enabled);
    void installAppearance(Report report);
    void syncGameOptions();
    bool setGameKey(const char* key, bool enabled);
    void speedUp(unsigned milliseconds);
    void restoreSpeed(bool now);
    void hidePlayers(void* first, void* second, bool& hidden);
}
