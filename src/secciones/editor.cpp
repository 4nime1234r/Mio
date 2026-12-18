#include <windows.h>
#include <cmath>
#include <cstdint>
#include <vector>
#include "secciones/editor.hpp"
#include "nucleo/enganche.hpp"
#include "secciones/detalles.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

namespace {

    using Position = const float* (*)(void* object);
    using CreateObject = void* (*)(void* editor, int id, const float* point, uint8_t noUndo);
    using StopPlaytest = void (*)(void* editor);

    struct Point {
        float x;
        float y;
    };

    StopPlaytest originalStop;

    constexpr uintptr_t editorTableRva = 0x78ADD0;
    constexpr uintptr_t createObjectRva = 0x3F0820;
    constexpr uintptr_t player1Offset = 0xDB8;
    constexpr uintptr_t holdingOffset = 0x98D;
    constexpr uintptr_t groundOffset = 0x9C9;
    constexpr int spikeId = 8;

    std::vector<Point> spikes;
    void* currentEditor = nullptr;
    Point takeoff{};
    bool jumping = false;
    bool wasGround = false;

    uint8_t* game() {
        return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    }

    bool otherMode(const char* player) {
        for (const uintptr_t offset : {uintptr_t{0x9C1}, uintptr_t{0x9C2}, uintptr_t{0x9C3}, uintptr_t{0x9C4},
                                       uintptr_t{0x9C6}, uintptr_t{0x9CC}})
            if (player[offset]) return true;
        return false;
    }

    void stopPlaytest(void* editor) {
        originalStop(editor);
        mio::detailsStopPlaytest();
        if (editor != currentEditor) return;
        jumping = false;
        wasGround = false;
        if (!mio::macroBuff || spikes.empty()) {
            spikes.clear();
            return;
        }
        for (const Point& spike : spikes) {
            const float point[2] = {spike.x, spike.y};
            reinterpret_cast<CreateObject>(game() + createObjectRva)(editor, spikeId, point, 0);
        }
        mio::log("mejora de macros: %d pinchos colocados", static_cast<int>(spikes.size()));
        spikes.clear();
    }

}

namespace mio {

    void editorFrame(void* layer) {
        if (!macroBuff || *static_cast<uint8_t**>(layer) != game() + editorTableRva) return;
        if (layer != currentEditor) {
            currentEditor = layer;
            spikes.clear();
            jumping = false;
            wasGround = false;
        }
        const char* player = *reinterpret_cast<char**>(static_cast<char*>(layer) + player1Offset);
        if (!player) return;
        const float* position = reinterpret_cast<Position>((*reinterpret_cast<void***>(const_cast<char*>(player)))[0xC8 / sizeof(void*)])(const_cast<char*>(player));
        const bool ground = player[groundOffset] != 0;

        if (wasGround && !ground && player[holdingOffset] && !otherMode(player)) {
            jumping = true;
            takeoff = {position[0], position[1]};
        } else if (jumping && ground) {
            jumping = false;
            const float length = position[0] - takeoff.x;
            if (std::fabs(position[1] - takeoff.y) < 5.f && length > 0.f)
                spikes.push_back({(takeoff.x + position[0]) * 0.5f, takeoff.y});
        }
        wasGround = ground;
    }

    void installEditor(Report report) {
        const uint8_t stop[] = {0x40, 0x53, 0x55, 0x56, 0x57};
        report("mejora de macros", hook(0x3FFEB0, stop, &stopPlaytest, originalStop));
    }

}
