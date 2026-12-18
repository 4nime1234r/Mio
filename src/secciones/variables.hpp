#pragma once

namespace mio {
    struct Result {
        bool ok;
        const char* message;
    };

    Result readVariable(int group, int item, char* text, int size);
    Result writeVariable(int group, int item, const char* text);
}
