#pragma once
#include <string>
#include "nucleo/bypass.hpp"

namespace mio {
    void installDetails(Report report);
    void detailsFrame();
    void detailsSetup(void* layer);
    void detailsEndScreen(void* layer);
    void detailsLabels(void* layer);
    void detailsPulse(void* engine);
    void detailsPlayerUpdate(void* player);
    void detailsAddObject(void* object);
    void detailsStopPlaytest();
    std::string recountCoins();
    void pressJump(bool down, bool first);
    std::string injectLibrary();
}
