#include <windows.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include "secciones/precision.hpp"
#include "nucleo/enganche.hpp"
#include "secciones/detalles.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"
#include "macros/macros.hpp"
#include "secciones/trayectoria.hpp"

namespace {

    using Buttons = void (*)(void* layer, float dt, uint8_t all);
    using Update = void (*)(void* player, float dt);
    using Position = const float* (*)(void* node);
    using Move = void (*)(void* node, const float* point);
    using Clock = std::chrono::steady_clock;

    Buttons originalButtons;
    Update originalUpdate;

    constexpr uintptr_t player1Offset = 0xDB8;
    constexpr uintptr_t player2Offset = 0xDC0;
    constexpr uintptr_t objectLayerOffset = 0x10C8;
    constexpr uintptr_t queueBeginOffset = 0x3400;
    constexpr uintptr_t queueEndOffset = 0x3408;
    constexpr uintptr_t clockOffset = 0x38E8;
    constexpr uintptr_t substepsOffset = 0x38F1;
    constexpr uintptr_t entrySize = 0x18;
    constexpr uintptr_t entryTimeOffset = 0x10;
    constexpr double stepsPerSecond = 240.0;

    struct Node {
        float previous[2];
        float velocity[2];
        float real[2];
        bool moved;
    };

    int piece = -1;
    float scale = 1.f;
    double clickTime = -1.0;
    double previousClock = 0.0;
    double stepLength = 1.0 / stepsPerSecond;
    bool previousNormal = false;
    void* forcedLayer = nullptr;
    uint8_t forcedValue = 0;
    unsigned long long steps = 0;
    unsigned long long seenSteps = 0;
    Clock::time_point stepTime;
    Node nodes[3] = {};
    bool logged = false;

    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    template <class Function>
    Function method(void* object, uintptr_t offset) {
        return reinterpret_cast<Function>((*static_cast<void***>(object))[offset / sizeof(void*)]);
    }

    double firstClick(void* layer, double from, double length) {
        char* entry = field<char*>(layer, queueBeginOffset);
        char* end = field<char*>(layer, queueEndOffset);
        for (; entry && entry < end; entry += entrySize) {
            if (field<int>(entry, 0) != 1) continue;
            const double time = field<double>(entry, entryTimeOffset);
            if (time >= from && time < from + length) return time;
        }
        return -1.0;
    }

    void splitButtons(void* layer, float dt, uint8_t all) {
        if (!mio::clickBetweenFrames || mio::macroActive || all || piece < 0) {
            originalButtons(layer, dt, all);
            return;
        }
        if (piece == 0) {
            originalButtons(layer, 0.f, 0);
            return;
        }
        if (clickTime >= 0.0) {
            const float needed = static_cast<float>(clickTime - field<double>(layer, clockOffset) + 0.0001);
            if (needed > dt) dt = needed;
        }
        originalButtons(layer, dt, 0);
    }

    void buttons(void* layer, float dt, uint8_t all) {
        mio::macroBefore(layer);
        splitButtons(layer, dt, all);
        mio::macroAfter(layer);
    }

    void update(void* player, float dt) {
        originalUpdate(player, mio::isSimulating() ? dt : dt * scale);
        if (!mio::isSimulating()) mio::detailsPlayerUpdate(player);
    }

    void* nodeFor(void* layer, int index) {
        const uintptr_t offsets[3] = {player1Offset, player2Offset, objectLayerOffset};
        return field<void*>(layer, offsets[index]);
    }

}

namespace mio {

    void precisionStep(void* layer, bool halfStep) {
        ++steps;
        if (!clickBetweenFrames || macroActive || !halfStep) {
            const double now = field<double>(layer, clockOffset);
            if (previousNormal && !halfStep) {
                const double length = now - previousClock;
                if (length > 0.0 && length < 0.05) stepLength = length;
            }
            previousClock = now;
            previousNormal = !halfStep;
            piece = -1;
            scale = 1.f;
            return;
        }
        previousNormal = false;
        piece = piece == 0 ? 1 : 0;
        if (piece == 1) {
            scale = 2.f - scale;
            return;
        }
        const double start = field<double>(layer, clockOffset);
        clickTime = firstClick(layer, start, stepLength);
        double part = 0.5;
        if (clickTime >= 0.0) part = (clickTime - start) / stepLength;
        if (part < 0.02) part = 0.02;
        if (part > 0.98) part = 0.98;
        scale = static_cast<float>(2.0 * part);
        if (!logged) {
            logged = true;
            log("clic entre cuadros: primer paso dividido en %.0f%% / %.0f%%", part * 100.0, (1.0 - part) * 100.0);
        }
    }

    float stepScale() {
        return scale;
    }

    void beforeFrame(void* layer) {
        for (int index = 0; index < 3; ++index) {
            if (!nodes[index].moved) continue;
            nodes[index].moved = false;
            if (void* node = nodeFor(layer, index)) method<Move>(node, 0xB8)(node, nodes[index].real);
        }
        if (clickBetweenFrames && !macroActive) {
            if (forcedLayer != layer) {
                forcedLayer = layer;
                forcedValue = field<uint8_t>(layer, substepsOffset);
            }
            field<uint8_t>(layer, substepsOffset) = 1;
        } else if (forcedLayer == layer) {
            field<uint8_t>(layer, substepsOffset) = forcedValue;
            forcedLayer = nullptr;
            piece = -1;
            scale = 1.f;
        }
    }

    void afterFrame(void* layer) {
        piece = -1;
        scale = 1.f;
        if (!frameExtrapolation) return;
        const bool stepped = steps != seenSteps;
        const unsigned long long count = steps - seenSteps;
        seenSteps = steps;
        const auto now = Clock::now();
        float ahead = 0.f;
        if (!stepped) {
            ahead = static_cast<float>(std::chrono::duration<double>(now - stepTime).count() * stepsPerSecond);
            if (ahead > 1.f) ahead = 1.f;
        }
        for (int index = 0; index < 3; ++index) {
            void* node = nodeFor(layer, index);
            if (!node) continue;
            Node& state = nodes[index];
            const float* current = method<Position>(node, 0xC8)(node);
            if (stepped) {
                for (int axis = 0; axis < 2; ++axis) {
                    const float change = (current[axis] - state.previous[axis]) / static_cast<float>(count);
                    state.velocity[axis] = std::fabs(change) < 40.f ? change : 0.f;
                    state.previous[axis] = current[axis];
                }
                continue;
            }
            state.real[0] = current[0];
            state.real[1] = current[1];
            const float guessed[2] = {state.real[0] + state.velocity[0] * ahead, state.real[1] + state.velocity[1] * ahead};
            method<Move>(node, 0xB8)(node, guessed);
            state.moved = true;
        }
        if (stepped) stepTime = now;
    }

    void precisionClear() {
        piece = -1;
        scale = 1.f;
        forcedLayer = nullptr;
        previousNormal = false;
        logged = false;
        for (Node& node : nodes) node = {};
    }

    void installPrecision(Report report) {
        const uint8_t buttonStart[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("clic entre cuadros: pulsaciones", hook(0x33A9A0, buttonStart, &buttons, originalButtons));

        const uint8_t updateStart[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        report("clic entre cuadros: jugador", hook(0x4E6FC0, updateStart, &update, originalUpdate));
    }

}
