#pragma once

namespace mio {
    using Report = void (*)(const char* name, bool ok);
    void installBypass(Report report);
    void applyPatches();
}
