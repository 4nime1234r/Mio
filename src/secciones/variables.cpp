#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "nucleo/enganche.hpp"
#include "secciones/variables.hpp"

namespace {

    struct Point {
        float x;
        float y;
    };

    using SharedManager = void* (*)();
    using GetPosition = const Point& (*)(void* node);
    using SetPosition = void (*)(void* node, const Point& position);

    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    void* gameManager() {
        auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        return reinterpret_cast<SharedManager>(base + 0x2762C0)();
    }

    int virtualIndex(const char* function) {
        auto table = reinterpret_cast<void**>(mio::cocosSymbol("??_7CCNode@cocos2d@@6B@"));
        auto target = reinterpret_cast<void*>(mio::cocosSymbol(function));
        if (!table || !target) return -1;
        for (int index = 0; index < 256; ++index)
            if (table[index] == target) return index;
        return -1;
    }

    mio::Result position(void* player, int axis, int& value, bool write) {
        static const int getter = virtualIndex("?getPosition@CCNode@cocos2d@@UEAAAEBVCCPoint@2@XZ");
        static const int setter = virtualIndex("?setPosition@CCNode@cocos2d@@UEAAXAEBVCCPoint@2@@Z");
        if (getter < 0 || setter < 0) return {false, "No disponible en esta versión"};
        void** table = *static_cast<void***>(player);
        Point point = reinterpret_cast<GetPosition>(table[getter])(player);
        float& coordinate = axis == 0 ? point.x : point.y;
        if (write) {
            coordinate = static_cast<float>(value);
            reinterpret_cast<SetPosition>(table[setter])(player, point);
        } else {
            value = static_cast<int>(coordinate);
        }
        return {true, write ? "Aplicado" : "Leído"};
    }

    mio::Result access(int group, int item, int& value, bool write) {
        const mio::Result done{true, write ? "Aplicado" : "Leído"};
        void* manager = gameManager();
        if (!manager) return {false, "El juego no está listo"};

        if (group == 0) {
            void* editor = field<void*>(manager, 568);
            void* interface_ = editor ? field<void*>(editor, 14904) : nullptr;
            if (!interface_) return {false, "El editor no está abierto"};
            void* object = field<void*>(interface_, 1568);
            if (!object) return {false, "Selecciona un solo objeto"};
            if (write) field<int>(object, 1036) = value;
            else value = field<int>(object, 1036);
            return done;
        }

        void* play = field<void*>(manager, 560);
        if (!play) return {false, "No estás en un nivel"};

        if (group == 2) {
            void* player = field<void*>(play, 3512);
            if (!player) return {false, "No hay jugador o nivel"};
            return position(player, item, value, write);
        }

        void* level = field<void*>(play, 2168);
        if (!level) return {false, "No hay jugador o nivel"};
        if (item == 0) {
            int* seeded = &field<int>(level, 880);
            if (write) {
                seeded[2] = value;
                seeded[0] = value + seeded[1];
            } else {
                value = seeded[0] - seeded[1];
            }
        } else if (item == 1) {
            int* seeded = &field<int>(level, 924);
            if (write) {
                seeded[0] = value;
                seeded[2] = value + seeded[1];
            } else {
                value = seeded[2] - seeded[1];
            }
        } else {
            int& plain = field<int>(level, item == 2 ? 960 : 680);
            if (write) plain = value;
            else value = plain;
        }
        return done;
    }

}

namespace mio {

    Result readVariable(int group, int item, char* text, int size) {
        int value = 0;
        const Result result = access(group, item, value, false);
        if (result.ok) std::snprintf(text, size, "%d", value);
        return result;
    }

    Result writeVariable(int group, int item, const char* text) {
        char* end = nullptr;
        const long number = std::strtol(text, &end, 10);
        if (end == text || *end) return {false, "Escribe un número"};
        int value = static_cast<int>(number);
        return access(group, item, value, true);
    }

}
