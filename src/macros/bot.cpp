#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "macros/bot.hpp"
#include "macros/macros.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

namespace {

    using Checkpoint = void (*)(void* player);
    using Mark = void* (*)(void* layer);
    using Playtest = void (*)(void* editor);
    using Delta = double (*)(void* layer, float dt);
    using TryPlace = void (*)(void* player);

    Checkpoint originalCheckpoint;
    Mark originalMark;
    Playtest originalPlaytest;
    Delta originalDelta;

    constexpr uintptr_t editorTableRva = 0x78ADD0;
    constexpr uintptr_t stepInstructionRva = 0x340900;
    constexpr uintptr_t stepInstructionSize = 8;
    constexpr uintptr_t pausedFramesOffset = 0x33A4;
    constexpr uintptr_t warpOffset = 0x330;
    constexpr uintptr_t remainderOffset = 0x3350;
    constexpr uintptr_t progressOffset = 0x3E0;
    constexpr uintptr_t currentProgressOffset = 0x3E8;

    bool updating = false;
    void* deferred[2] = {};
    double* stepsPerFrame = nullptr;
    int32_t originalDisplacement = 0;
    double appliedRate = 240.0;

    uint8_t* game() {
        return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    }

    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    void checkButton(void*, void*) {
        uint8_t* manager = *reinterpret_cast<uint8_t**>(game() + 0x90BFD0);
        if (!manager) return;
        void* layer = *reinterpret_cast<void**>(manager + 0x230);
        if (!layer || !field<uint8_t>(layer, 0x32E0)) return;
        field<uint8_t>(layer, 0x3CBC) = 1;
        reinterpret_cast<TryPlace>(game() + 0x501800)(field<void*>(layer, 0xDB8));
        if (!mio::macroActive && !mio::noCheckpointDelay) return;
        field<uint8_t>(layer, 0x3CBC) = 0;
        reinterpret_cast<Mark>(game() + 0x516630)(layer);
    }

    bool replaceCheckButton() {
        uint8_t* target = game() + 0x673050;
        const uint8_t expected[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x0D, 0x75, 0x8F, 0x29, 0x00};
        if (std::memcmp(target, expected, sizeof(expected)) != 0) return false;
        DWORD old;
        if (!VirtualProtect(target, 14, PAGE_EXECUTE_READWRITE, &old)) return false;
        mio::writeJump(target, reinterpret_cast<const void*>(&checkButton));
        VirtualProtect(target, 14, old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, 14);
        return true;
    }

    bool recordingOrPlaying() {
        return mio::macroActive;
    }

    void tryCheckpoint(void* player) {
        if (updating && recordingOrPlaying()) {
            for (void*& slot : deferred) {
                if (slot == player) return;
                if (!slot) {
                    slot = player;
                    return;
                }
            }
            return;
        }
        originalCheckpoint(player);
    }

    void* markCheckpoint(void* layer) {
        if (mio::macroRecording() && mio::playerDead) return nullptr;
        return originalMark(layer);
    }

    void playtest(void* editor) {
        if (mio::macroActive) {
            field<int>(editor, progressOffset) = 0;
            field<int>(editor, currentProgressOffset) = 0;
            mio::macroReset();
        }
        originalPlaytest(editor);
    }

    double modifiedDelta(void* layer, float dt) {
        const double rate = mio::macroRate();
        if (rate == 240.0) return originalDelta(layer, dt);
        int& paused = field<int>(layer, pausedFramesOffset);
        if (paused > 0) {
            --paused;
            dt = 0.f;
        }
        const double step = static_cast<double>(std::min(field<float>(layer, warpOffset), 1.f)) / rate;
        double& remainder = field<double>(layer, remainderOffset);
        const double total = static_cast<double>(static_cast<float>(dt + remainder));
        const double count = std::round(total / step);
        remainder = total - count * step;
        return count * step;
    }

    void setDisplacement(int32_t value) {
        uint8_t* target = game() + stepInstructionRva + 4;
        DWORD old;
        if (!VirtualProtect(target, sizeof(value), PAGE_EXECUTE_READWRITE, &old)) return;
        std::memcpy(target, &value, sizeof(value));
        VirtualProtect(target, sizeof(value), old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, sizeof(value));
    }

    bool prepareSteps() {
        uint8_t* instruction = game() + stepInstructionRva;
        const uint8_t expected[] = {0xF2, 0x0F, 0x59, 0x0D, 0xE8, 0x49, 0x4F, 0x00};
        if (std::memcmp(instruction, expected, sizeof(expected)) != 0) return false;
        uint8_t* memory = mio::allocateNear(instruction);
        if (!memory) return false;
        stepsPerFrame = reinterpret_cast<double*>(memory);
        *stepsPerFrame = 4.0;
        std::memcpy(&originalDisplacement, instruction + 4, sizeof(originalDisplacement));
        return true;
    }

}

namespace mio {

    bool botEditor(void* layer) {
        return *static_cast<uint8_t**>(layer) == game() + editorTableRva;
    }

    void botUpdateBegin() {
        updating = true;
        deferred[0] = deferred[1] = nullptr;
    }

    void botUpdateEnd() {
        updating = false;
        for (void*& slot : deferred) {
            if (slot) originalCheckpoint(slot);
            slot = nullptr;
        }
    }

    void botFrame() {
        const double rate = macroRate();
        if (rate == appliedRate || !stepsPerFrame) return;
        appliedRate = rate;
        if (rate == 240.0) {
            setDisplacement(originalDisplacement);
        } else {
            *stepsPerFrame = rate / 60.0;
            const uint8_t* next = game() + stepInstructionRva + stepInstructionSize;
            setDisplacement(static_cast<int32_t>(reinterpret_cast<const uint8_t*>(stepsPerFrame) - next));
        }
        log("fisica del macro: %.0f pasos por segundo", rate);
    }

    void installBot(Report report) {
        const uint8_t checkpoint[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("macro: puntos de control automaticos", hook(0x501880, checkpoint, &tryCheckpoint, originalCheckpoint));

        const uint8_t mark[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20};
        report("macro: punto de control al morir", hook(0x516630, mark, &markCheckpoint, originalMark));

        const uint8_t test[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("macro: prueba en el editor", hook(0x3FE7E0, test, &playtest, originalPlaytest));

        const uint8_t delta[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40};
        report("macro: velocidad de fisica", hook(0x340630, delta, &modifiedDelta, originalDelta));
        report("macro: pasos por fotograma", prepareSteps());
        report("macro: boton de punto de control", replaceCheckButton());
    }

}
