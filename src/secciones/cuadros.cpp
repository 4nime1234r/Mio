#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "secciones/grabador.hpp"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "secciones/cuadros.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

namespace {

    using SchedulerUpdate = void (*)(void* scheduler, float dt);

    constexpr uintptr_t levelTimeOffset = 0x3D0;
    constexpr uintptr_t currentProgressOffset = 0x3E8;
    constexpr uintptr_t levelOffset = 0x878;
    constexpr uintptr_t timestampOffset = 0x538;
    constexpr uintptr_t engineRva = 0x90BF60;
    constexpr uintptr_t musicChannelOffset = 0x228;
    constexpr uintptr_t systemOffset = 0x230;
    constexpr uintptr_t managerRva = 0x90BFD0;
    constexpr uintptr_t setVariableRva = 0x27E320;
    constexpr int pitchShiftType = 13;

    SchedulerUpdate originalSchedulerUpdate;
    double backlog = 0.0;
    int savedProgress = 0;

    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    uint8_t* game() {
        return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    }

    template <class Function>
    Function audio(const char* name) {
        const HMODULE module = GetModuleHandleW(L"fmod.dll");
        return module ? reinterpret_cast<Function>(GetProcAddress(module, name)) : nullptr;
    }

    float speed() {
        return mio::speedhack && mio::speedValue > 0.f ? mio::speedValue : 1.f;
    }

    void schedulerUpdate(void* scheduler, float dt) {
        if (const double fixed = mio::recorderStep(); fixed > 0.0) {
            backlog = 0.0;
            originalSchedulerUpdate(scheduler, static_cast<float>(fixed) * speed());
            return;
        }
        if (!mio::lockDelta || mio::lockValue < 1.f) {
            backlog = 0.0;
            originalSchedulerUpdate(scheduler, dt * speed());
            return;
        }
        const double step = 1.0 / mio::lockValue;
        if (!mio::realTime) {
            backlog = 0.0;
            originalSchedulerUpdate(scheduler, static_cast<float>(step) * speed());
            return;
        }
        backlog = std::min(backlog + static_cast<double>(dt) * speed(), 0.25);
        while (backlog >= step && mio::lockDelta) {
            backlog -= step;
            originalSchedulerUpdate(scheduler, static_cast<float>(step));
        }
    }

    void intervalFrame() {
        static const auto application = reinterpret_cast<void* (*)()>(
            mio::cocosSymbol("?sharedApplication@CCApplication@cocos2d@@SAPEAV12@XZ"));
        static const auto setInterval = reinterpret_cast<void (*)(void*, double)>(
            mio::cocosSymbol("?setAnimationInterval@CCApplication@cocos2d@@UEAAXN@Z"));
        static const auto director = reinterpret_cast<void* (*)()>(
            mio::cocosSymbol("?sharedDirector@CCDirector@cocos2d@@SAPEAV12@XZ"));
        static const auto interval = reinterpret_cast<double (*)(void*)>(
            mio::cocosSymbol("?getAnimationInterval@CCDirector@cocos2d@@QEAANXZ"));
        static bool forced = false;
        if (!application || !setInterval) return;
        if (mio::fpsBypass && mio::fpsValue >= 1.f) {
            forced = true;
            setInterval(application(), 1.0 / mio::fpsValue);
        } else if (forced && director && interval) {
            forced = false;
            setInterval(application(), interval(director()));
        }
    }

    void syncFrame() {
        static const auto application = reinterpret_cast<void* (*)()>(
            mio::cocosSymbol("?sharedApplication@CCApplication@cocos2d@@SAPEAV12@XZ"));
        static const auto enabled = reinterpret_cast<bool (*)(void*)>(
            mio::cocosSymbol("?getVerticalSyncEnabled@CCApplication@cocos2d@@QEBA_NXZ"));
        static const auto toggle = reinterpret_cast<void (*)(void*, bool)>(
            mio::cocosSymbol("?toggleVerticalSync@CCApplication@cocos2d@@QEAAX_N@Z"));
        static int seen = -1;
        static bool fpsBefore = false;
        if (!application || !enabled || !toggle) return;
        void* app = application();
        const bool current = enabled(app);
        const bool startedFps = mio::fpsBypass && !fpsBefore;
        fpsBefore = mio::fpsBypass;
        if (static_cast<int>(current) != seen) {
            mio::verticalSync = current;
            seen = current;
        }
        if (startedFps) mio::verticalSync = false;
        const bool wanted = mio::verticalSync;
        if (wanted == current) return;
        void* manager = *reinterpret_cast<void**>(game() + managerRva);
        if (!manager) return;
        reinterpret_cast<void (*)(void*, const char*, bool)>(game() + setVariableRva)(manager, "0030", wanted);
        toggle(app, wanted);
        seen = enabled(app);
        mio::verticalSync = seen != 0;
    }

    void audioFrame() {
        void* engine = *reinterpret_cast<void**>(game() + engineRva);
        if (!engine) return;
        void* system = field<void*>(engine, systemOffset);
        void* music = field<void*>(engine, musicChannelOffset);
        if (!system) return;

        static const auto master = audio<int (*)(void*, void**)>(
            "?getMasterChannelGroup@System@FMOD@@QEAA?AW4FMOD_RESULT@@PEAPEAVChannelGroup@2@@Z");
        static const auto setPitch = audio<int (*)(void*, float)>(
            "?setPitch@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@M@Z");
        static const auto create = audio<int (*)(void*, int, void**)>(
            "?createDSPByType@System@FMOD@@QEAA?AW4FMOD_RESULT@@W4FMOD_DSP_TYPE@@PEAPEAVDSP@2@@Z");
        static const auto add = audio<int (*)(void*, int, void*)>(
            "?addDSP@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@HPEAVDSP@2@@Z");
        static const auto remove = audio<int (*)(void*, void*)>(
            "?removeDSP@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@PEAVDSP@2@@Z");
        static const auto release = audio<int (*)(void*)>("?release@DSP@FMOD@@QEAA?AW4FMOD_RESULT@@XZ");
        static const auto parameter = audio<int (*)(void*, int, float)>(
            "?setParameterFloat@DSP@FMOD@@QEAA?AW4FMOD_RESULT@@HM@Z");

        static float appliedSpeed = 1.f;
        float wanted = 1.f;
        if (mio::audioSpeed) wanted = mio::audioValue;
        else if (mio::audioSync) wanted = speed();
        if ((wanted != 1.f || appliedSpeed != 1.f) && wanted > 0.f && master && setPitch) {
            void* group = nullptr;
            if (master(system, &group) == 0 && group) {
                setPitch(group, wanted);
                appliedSpeed = wanted;
            }
        }

        static void* shifter = nullptr;
        static void* shifted = nullptr;
        static float semitones = 0.f;
        const float tone = mio::pitchShift ? std::clamp(mio::pitchValue, -12.f, 12.f) : 0.f;
        if (tone == semitones && (!shifter || shifted == music)) return;
        if (!music || !create || !add || !remove || !release || !parameter) return;
        if (shifter) {
            remove(shifted, shifter);
            release(shifter);
            shifter = nullptr;
        }
        semitones = tone;
        if (tone == 0.f) return;
        if (create(system, pitchShiftType, &shifter) != 0 || !shifter) return;
        parameter(shifter, 1, 2048.f);
        parameter(shifter, 0, std::pow(2.f, tone / 12.f));
        add(music, 0, shifter);
        shifted = music;
    }

}

namespace mio {

    void fixProgress(void* layer, bool before) {
        static bool changed = false;
        if (!before) {
            if (changed) field<int>(layer, currentProgressOffset) = savedProgress;
            changed = false;
            return;
        }
        changed = false;
        if (!tpsBypass || tpsValue == 240.f) return;
        void* level = field<void*>(layer, levelOffset);
        if (!level) return;
        const int stamp = field<int>(level, timestampOffset);
        if (stamp <= 0) return;
        savedProgress = field<int>(layer, currentProgressOffset);
        const double percent = std::clamp(field<double>(layer, levelTimeOffset) * 240.0 / stamp * 100.0, 0.0, 100.0);
        field<int>(layer, currentProgressOffset) = static_cast<int>(stamp * percent * 2.0 / 100.0);
        changed = true;
    }

    void framerateFrame() {
        intervalFrame();
        syncFrame();
        audioFrame();
    }

    void installFramerate(Report report) {
        const HMODULE cocos = GetModuleHandleW(L"libcocos2d.dll");
        const uint8_t scheduler[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10};
        report("cuadros: velocidad y delta",
               cocos && hook(0xC6480, scheduler, &schedulerUpdate, originalSchedulerUpdate, cocos));
    }

}
