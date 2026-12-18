#pragma once
#include <windows.h>
#include <string>

namespace mio {
    void recorderFrame(HWND window);
    void recorderShutdown();
    bool recorderActive();
    std::string recorderStatus();
    void openVideoFolder();
    void recorderLevelComplete();
    double recorderStep();
    std::string recorderFilters();
    void setRecorderFilters(const std::string& value);
}
