#include <windows.h>
#include <algorithm>
#include <cstring>
#include <vector>
#include "nucleo/enganche.hpp"
#include "nucleo/restaurar.hpp"
#include "nucleo/registro.hpp"

namespace {

    using Reference = void (*)(void* object);

    struct Saved {
        void* object;
        uintptr_t offset;
        size_t size;
        unsigned char value[8];
        const std::atomic<bool>* option;
    };

    std::vector<Saved> values;

    Reference reference(const char* name) {
        return reinterpret_cast<Reference>(mio::cocosSymbol(name));
    }

}

namespace mio {

    void remember(void* object, uintptr_t offset, size_t size, const std::atomic<bool>* option) {
        static const Reference retain = reference("?retain@CCObject@cocos2d@@QEAAXXZ");
        if (!object || !retain || size > 8) return;
        for (const Saved& saved : values)
            if (saved.object == object && saved.offset == offset) return;
        Saved saved{object, offset, size, {}, option};
        std::memcpy(saved.value, static_cast<char*>(object) + offset, size);
        retain(object);
        values.push_back(saved);
    }

    void restoreValues() {
        static const Reference release = reference("?release@CCObject@cocos2d@@QEAAXXZ");
        if (!release) return;
        int restored = 0;
        values.erase(std::remove_if(values.begin(), values.end(),
                                    [&](const Saved& saved) {
                                        if (saved.option->load()) return false;
                                        std::memcpy(static_cast<char*>(saved.object) + saved.offset, saved.value, saved.size);
                                        release(saved.object);
                                        ++restored;
                                        return true;
                                    }),
                     values.end());
        if (restored) log("valores originales restaurados: %d", restored);
    }

}
