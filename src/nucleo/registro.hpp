#pragma once

namespace mio {
    void openLog();
    void log(const char* format, ...);
    void watchCrashes();
}
