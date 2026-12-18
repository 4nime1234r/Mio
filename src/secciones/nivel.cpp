#include <windows.h>
#include <intrin.h>
#include <cstdint>
#include "secciones/nivel.hpp"
#include "macros/macros.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/restaurar.hpp"
#include "nucleo/registro.hpp"

namespace {

    using ShouldExit = bool (*)(void* layer);
    using PlayInit = bool (*)(void* layer, void* level, uintptr_t useReplay, uintptr_t dontCreate);
    using TogglePractice = void (*)(void* layer, uint8_t enabled);
    using InfoInit = bool (*)(void* layer, void* level, uintptr_t challenge);
    using BackKey = void (*)(void* delegate);
    using LoadSettings = void (*)(void* layer);
    using DelayCreate = void* (*)(float duration);

    ShouldExit originalShouldExit;
    PlayInit originalPlayInit;
    InfoInit originalInfoInit;
    BackKey originalBackKey;
    LoadSettings originalLoadSettings;
    DelayCreate originalDelay;

    constexpr uintptr_t togglePracticeRva = 0x519FF0;
    constexpr uintptr_t destroyStart = 0x512390;
    constexpr uintptr_t destroyEnd = 0x51369C;
    constexpr uintptr_t playLoadStart = 0x50B770;
    constexpr uintptr_t playLoadEnd = 0x50BA20;
    constexpr uintptr_t levelSettingsOffset = 0xDC8;
    constexpr uintptr_t platformerOffset = 0x155;
    constexpr uintptr_t activePlatformerOffset = 0x317E;
    constexpr uintptr_t levelOffset = 0x878;
    constexpr uintptr_t controlsOffset = 0x3640;
    constexpr uintptr_t platformerControlsRva = 0x670FD0;
    constexpr uintptr_t lengthOffset = 0x3CC;
    constexpr uintptr_t lowDetailOffset = 0x349;
    constexpr uintptr_t disableShakeOffset = 0x34A;
    constexpr uintptr_t songWidgetOffset = 0x2E0;
    constexpr uintptr_t passwordOffset = 0x41C;
    constexpr uintptr_t downloadButtonOffset = 0x180;
    constexpr uintptr_t downloadSongRva = 0x16B890;

    bool practiced = false;

    uint8_t* game() {
        return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    }

    bool calledFrom(const void* address, uintptr_t start, uintptr_t end) {
        const uintptr_t rva = static_cast<const uint8_t*>(address) - game();
        return rva >= start && rva < end;
    }

    bool shouldExit(void* layer) {
        return !mio::antiKick && originalShouldExit(layer);
    }

    bool playInit(void* layer, void* level, uintptr_t useReplay, uintptr_t dontCreate) {
        mio::levelStart();
        mio::macroLevel(level);
        const bool result = originalPlayInit(layer, level, useReplay, dontCreate);
        practiced = result && mio::autoPractice;
        if (practiced) reinterpret_cast<TogglePractice>(game() + togglePracticeRva)(layer, 1);
        return result;
    }

    void downloadSong(void* layer) {
        void* widget = *reinterpret_cast<void**>(static_cast<char*>(layer) + songWidgetOffset);
        if (!widget) return;
        void* button = *reinterpret_cast<void**>(static_cast<char*>(widget) + downloadButtonOffset);
        static const auto visible = reinterpret_cast<bool (*)(void*)>(
            mio::cocosSymbol("?isVisible@CCNode@cocos2d@@UEAA_NXZ"));
        if (button && visible && visible(button))
            reinterpret_cast<void (*)(void*, void*)>(game() + downloadSongRva)(widget, button);
    }

    bool infoInit(void* layer, void* level, uintptr_t challenge) {
        if (level && mio::copyHack) {
            mio::remember(level, passwordOffset, 8, &mio::copyHack);
            int* password = reinterpret_cast<int*>(static_cast<char*>(level) + passwordOffset);
            password[0] = password[1] + 1;
        }
        if (level) {
            char* data = static_cast<char*>(level);
            if (mio::autoLdm) {
                mio::remember(level, lowDetailOffset, 1, &mio::autoLdm);
                data[lowDetailOffset] = 1;
            }
            if (mio::autoDisableShake) {
                mio::remember(level, disableShakeOffset, 1, &mio::autoDisableShake);
                data[disableShakeOffset] = 1;
            }
        }
        const bool result = originalInfoInit(layer, level, challenge);
        if (result && mio::autoSongDownload) downloadSong(layer);
        return result;
    }

    void backKey(void* delegate) {
        if (!mio::ignoreEsc) originalBackKey(delegate);
    }

    void loadAsPlatformer(void* layer, char* settings, bool platformer) {
        char* level = *reinterpret_cast<char**>(static_cast<char*>(layer) + levelOffset);
        int* length = level ? reinterpret_cast<int*>(level + lengthOffset) : nullptr;
        const int previousLength = length ? *length : 0;
        const char previousMode = settings[platformerOffset];
        settings[platformerOffset] = platformer ? 1 : 0;
        originalLoadSettings(layer);
        settings[platformerOffset] = previousMode;
        if (length) *length = previousLength;
    }

    void loadLevelSettings(void* layer) {
        char* settings = *reinterpret_cast<char**>(static_cast<char*>(layer) + levelSettingsOffset);
        if (!mio::forcePlatformer || !settings || !calledFrom(_ReturnAddress(), playLoadStart, playLoadEnd)) {
            originalLoadSettings(layer);
            return;
        }
        loadAsPlatformer(layer, settings, true);
    }

    void* delayCreate(float duration) {
        if (mio::respawnTime && calledFrom(_ReturnAddress(), destroyStart, destroyEnd))
            duration = mio::respawnSeconds;
        return originalDelay(duration);
    }

}

namespace mio {

    void levelSync(void* layer) {
        char* settings = *reinterpret_cast<char**>(static_cast<char*>(layer) + levelSettingsOffset);
        if (!settings || !originalLoadSettings) return;
        const bool wanted = settings[platformerOffset] != 0 || forcePlatformer;
        if (wanted == (static_cast<char*>(layer)[activePlatformerOffset] != 0)) return;
        loadAsPlatformer(layer, settings, wanted);
        void* controls = *reinterpret_cast<void**>(static_cast<char*>(layer) + controlsOffset);
        if (controls) reinterpret_cast<void (*)(void*, bool)>(game() + platformerControlsRva)(controls, wanted);
    }

    void levelRevert(void* layer) {
        if (!practiced || autoPractice) return;
        practiced = false;
        reinterpret_cast<TogglePractice>(game() + togglePracticeRva)(layer, 0);
        log("practica automatica desactivada: vuelta al modo normal");
    }

    void installLevel(Report report) {
        const uint8_t kick[] = {0x4C, 0x8B, 0xDC, 0x53, 0x56};
        report("sin expulsion del nivel", hook(0x311160, kick, &shouldExit, originalShouldExit));

        const uint8_t play[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("practica automatica", hook(0x5039E0, play, &playInit, originalPlayInit));

        const uint8_t info[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        report("detalle bajo y sin sacudidas", hook(0x41BE90, info, &infoInit, originalInfoInit));

        const uint8_t back[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20};
        report("ignorar ESC", hook(0x672E70, back, &backKey, originalBackKey));

        const uint8_t settings[] = {0x48, 0x8B, 0x81, 0xC8, 0x0D, 0x00, 0x00};
        report("forzar plataforma", hook(0x344C60, settings, &loadLevelSettings, originalLoadSettings));

        report("tiempo de reaparicion",
               replaceImport(GetModuleHandleW(nullptr), "libcocos2d.dll", "?create@CCDelayTime@cocos2d@@SAPEAV12@M@Z",
                             reinterpret_cast<void*>(&delayCreate), reinterpret_cast<void**>(&originalDelay)));
    }

}
