#include <windows.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include "../comun/steam.hpp"
#include "secciones/apariencia.hpp"
#include "nucleo/bypass.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"
#include "secciones/trayectoria.hpp"
#include "secciones/precision.hpp"
#include "secciones/editor.hpp"
#include "nucleo/restaurar.hpp"
#include "macros/macros.hpp"
#include "macros/bot.hpp"
#include "secciones/cuadros.hpp"
#include "secciones/extras.hpp"
#include "secciones/detalles.hpp"
#include "secciones/sonidos.hpp"
#include "secciones/grabador.hpp"
#include "interfaz/etiquetas.hpp"
#include "secciones/nivel.hpp"
#include "secciones/vista.hpp"
#include "secciones/practica.hpp"
#include "secciones/creador.hpp"
#include "instalador/version.hpp"

namespace {

    using DestroyPlayer = void (*)(void* playLayer, void* player, void* object);
    using PlayerEffect = void (*)(void* player);
    using IsUnlocked = bool (*)(void* manager, int key, int type);
    using FadeCreate = void* (*)(float duration, void* scene);

    DestroyPlayer originalDestroyPlayer;
    PlayerEffect originalDeathEffect;
    PlayerEffect originalSpawnEffect;
    IsUnlocked originalColorUnlocked;
    IsUnlocked originalIconUnlocked;
    FadeCreate originalFade;

    using LevelComplete = void (*)(void* playLayer);
    using IncrementStat = void (*)(void* manager, const char* key, int amount);
    using SharedManager = void* (*)();
    using ToggleItem = void (*)(void* manager, int type, int key, bool enabled);

    using ProcessCommands = void (*)(void* layer, float dt, bool halfTick, bool lastTick);
    using ResetLevel = void (*)(void* playLayer);

    constexpr uintptr_t testModeOffset = 13096;
    constexpr uintptr_t levelOffset = 2168;
    constexpr uintptr_t attemptsOffset = 868;
    constexpr uintptr_t player1Offset = 3512;
    constexpr uintptr_t player2Offset = 3520;
    constexpr uintptr_t completedOffset = 15317;
    constexpr uintptr_t endAnimationOffset = 13936;
    constexpr uintptr_t antiCheatOffset = 14560;
    constexpr uintptr_t levelSettingsOffset = 0xDC8;
    constexpr uintptr_t platformerOffset = 0x155;
    constexpr int itemType = 0xC;
    constexpr int practiceMusicItem = 17;
    constexpr int musicCustomizerItem = 16;
    constexpr uintptr_t pauseCounterOffset = 424 + 1732;

    LevelComplete originalLevelComplete;
    IncrementStat originalIncrementStat;
    PlayerEffect originalIncrementJumps;
    IsUnlocked originalItemUnlocked;

    bool practiceMusicApplied = false;
    bool musicCustomizerApplied = false;

    using Pause = void (*)(void* uiLayer, void* sender);
    Pause originalPause;

    using Touches = void (*)(void* dispatcher, void* touches, void* event, unsigned int type);
    using Scroll = bool (*)(void* dispatcher, float x, float y);

    Touches originalTouches;
    Scroll originalScroll;

    void touches(void* dispatcher, void* set, void* event, unsigned int type) {
        if (mio::menuOpen && type == 0) return;
        originalTouches(dispatcher, set, event, type);
    }

    bool scroll(void* dispatcher, float x, float y) {
        return mio::menuOpen || originalScroll(dispatcher, x, y);
    }

    ProcessCommands originalProcessCommands;
    ResetLevel originalResetLevel;

    void* currentLayer = nullptr;
    void* playVtable = nullptr;
    bool wouldDie = false;
    bool deadThisStep = false;
    bool deadLastStep = false;
    int noclipDeaths = 0;
    long long stepCount = 0;
    long long deadSteps = 0;
    std::chrono::steady_clock::time_point lastDeath;
    float tintLevel = 0.f;
    int framesWithoutSteps = 0;
    int renderedFrames = 0;
    bool playersHidden = false;

    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    void resetNoclip() {
        wouldDie = false;
        deadThisStep = deadLastStep = false;
        noclipDeaths = 0;
        stepCount = deadSteps = 0;
        tintLevel = 0.f;
        mio::tintAlpha = 0.f;
    }

    bool ignoresDeath(void* playLayer, void* player) {
        if (!mio::noclip || mio::forcedDeath) return false;
        if (mio::noclipDeathOn && !deadLastStep && !deadThisStep && noclipDeaths + 1 >= mio::noclipDeathLimit) return false;
        if (mio::noclipAccuracyOn && stepCount > 0 &&
            (stepCount - deadSteps) * 100.0 / stepCount < mio::noclipAccuracyLimit) return false;
        return (mio::noclipPlayer1 && player == field<void*>(playLayer, player1Offset)) ||
               (mio::noclipPlayer2 && player == field<void*>(playLayer, player2Offset));
    }

    void destroyPlayer(void* playLayer, void* player, void* object) {
        if (mio::trajectoryPlayer(player)) return;
        if (object && object == field<void*>(playLayer, antiCheatOffset)) {
            originalDestroyPlayer(playLayer, player, object);
            return;
        }
        if (ignoresDeath(playLayer, player)) {
            wouldDie = true;
            deadThisStep = true;
            lastDeath = std::chrono::steady_clock::now();
            return;
        }
        bool& testMode = field<bool>(playLayer, testModeOffset);
        const bool previous = testMode;
        if (mio::safeActive()) testMode = true;
        mio::playerDead = true;
        mio::viewDeath(object);
        mio::fixProgress(playLayer, true);
        originalDestroyPlayer(playLayer, player, object);
        mio::fixProgress(playLayer, false);
        testMode = previous;
    }

    void updateTint() {
        if (!mio::tintOnDeath) {
            mio::tintAlpha = 0.f;
            return;
        }
        const float opacity = mio::tintOpacity;
        if (mio::tintFade <= 0.f) {
            if (wouldDie && tintLevel < 1.f) tintLevel += 0.25f;
            else if (!wouldDie && tintLevel > 0.f) tintLevel -= 0.25f;
            wouldDie = false;
            mio::tintAlpha = tintLevel * opacity / 255.f;
            return;
        }
        if (!wouldDie) return;
        const float progress = std::chrono::duration<float>(std::chrono::steady_clock::now() - lastDeath).count() / mio::tintFade;
        if (progress >= 1.f) {
            wouldDie = false;
            mio::tintAlpha = 0.f;
        } else {
            mio::tintAlpha = (opacity / 100.f) * (1.f - progress);
        }
    }

    void processCommands(void* layer, float dt, bool halfTick, bool lastTick) {
        mio::precisionStep(layer, halfTick);
        mio::extrasBeforeCommands();
        originalProcessCommands(layer, dt, halfTick, lastTick);
        if (layer != currentLayer || *static_cast<void**>(layer) != playVtable) return;
        framesWithoutSteps = 0;
        ++stepCount;
        if (deadThisStep) {
            ++deadSteps;
            if (!deadLastStep) ++noclipDeaths;
        }
        deadLastStep = deadThisStep;
        deadThisStep = false;
        void* settings = field<void*>(layer, levelSettingsOffset);
        mio::classicLevel = settings && !field<bool>(settings, platformerOffset);
        mio::levelStep(layer);
        mio::hidePlayers(field<void*>(layer, player1Offset), field<void*>(layer, player2Offset), playersHidden);
        if (field<bool>(layer, completedOffset) || field<bool>(layer, endAnimationOffset)) {
            mio::tintAlpha = 0.f;
            return;
        }
        updateTint();
    }

    void restoreAttempts(void* playLayer) {
        void* level = field<void*>(playLayer, levelOffset);
        if (!level) return;
        int* attempts = &field<int>(level, attemptsOffset);
        const int previous = attempts[0] - attempts[1] - 1;
        attempts[2] = previous;
        attempts[0] = previous + attempts[1];
    }

    void resetLevel(void* playLayer) {
        currentLayer = playLayer;
        playVtable = *static_cast<void**>(playLayer);
        mio::viewBeforeReset(playLayer);
        mio::extrasBeforeReset(playLayer);
        mio::levelSync(playLayer);
        originalResetLevel(playLayer);
        mio::extrasAfterReset(playLayer);
        if (mio::safeActive() && mio::safeFreezeAttempts) restoreAttempts(playLayer);
        mio::attemptCheated = false;
        mio::levelReset();
        resetNoclip();
        playersHidden = false;
        mio::restoreSpeed(true);
    }

    void levelComplete(void* playLayer) {
        bool& testMode = *reinterpret_cast<bool*>(static_cast<char*>(playLayer) + testModeOffset);
        const bool previous = testMode;
        if (mio::safeActive()) testMode = true;
        int& commands = *reinterpret_cast<int*>(static_cast<char*>(playLayer) + 0x3E0);
        const int stored = commands;
        if (mio::tpsBypass && mio::tpsValue != 240.f)
            commands = static_cast<int>(*reinterpret_cast<double*>(static_cast<char*>(playLayer) + 0x3D0) * 480.0 + 0.5);
        mio::extrasBeforeComplete(playLayer);
        originalLevelComplete(playLayer);
        mio::detailsLabels(playLayer);
        mio::recorderLevelComplete();
        commands = stored;
        testMode = previous;
        if (mio::fastComplete) mio::speedUp(1500);
    }

    void incrementJumps(void* player) {
        if (mio::isSimulating()) return;
        if (!mio::safeActive() || !mio::safeFreezeJumps) originalIncrementJumps(player);
    }

    void incrementStat(void* manager, const char* key, int amount) {
        if (mio::safeActive() && ((mio::safeFreezeJumps && std::strcmp(key, "1") == 0) ||
                                  (mio::safeFreezeAttempts && std::strcmp(key, "2") == 0))) return;
        originalIncrementStat(manager, key, amount);
    }

    bool itemUnlocked(void* manager, int type, int key) {
        if (originalItemUnlocked(manager, type, key)) return true;
        if (type != itemType) return false;
        if (key == practiceMusicItem) return mio::practiceMusic;
        if (key == musicCustomizerItem) return mio::musicCustomizer;
        if (key >= 1 && key <= 4) return mio::unlockVaults;
        if (key >= 6 && key <= 15) return mio::unlockPaths;
        return mio::unlockIcons && key >= 18 && key <= 20;
    }

    void deathEffect(void* player) {
        if (!mio::noDeathEffect) originalDeathEffect(player);
    }

    void spawnEffect(void* player) {
        if (!mio::noRespawnBlink) originalSpawnEffect(player);
    }

    bool colorUnlocked(void* manager, int key, int type) {
        return mio::unlockIcons || originalColorUnlocked(manager, key, type);
    }

    bool iconUnlocked(void* manager, int key, int type) {
        return mio::unlockIcons || originalIconUnlocked(manager, key, type);
    }

    void pause(void* uiLayer, void* sender) {
        if (!mio::pauseBuffering || !currentLayer || *static_cast<void**>(currentLayer) != playVtable) {
            originalPause(uiLayer, sender);
            return;
        }
        int& counter = field<int>(currentLayer, pauseCounterOffset);
        const int previous = counter;
        counter = 0;
        originalPause(uiLayer, sender);
        counter = previous;
    }

    void* fade(float duration, void* scene) {
        return originalFade(mio::noTransition ? 0.f : mio::transitionSpeed ? mio::transitionValue : duration, scene);
    }

    int installed = 0;
    int failed = 0;

    void report(const char* name, bool ok) {
        if (ok) ++installed;
        else ++failed;
        mio::log("%s: %s", name, ok ? "listo" : "ERROR no coincide, no se toca");
    }

    bool supportedGame() {
        const auto base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto header = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        const bool same = header->FileHeader.TimeDateStamp == 0x6AD2D987 && header->OptionalHeader.SizeOfImage == 0xC9D000;
        if (!same)
            mio::log("juego: marca %08lX y tamano %08lX, se esperaba 6AD2D987 y 00C9D000 (Geometry Dash %s)",
                     static_cast<unsigned long>(header->FileHeader.TimeDateStamp),
                     static_cast<unsigned long>(header->OptionalHeader.SizeOfImage), mio::gameVersion);
        return same;
    }

    DWORD WINAPI warnVersion(LPVOID) {
        MessageBoxW(nullptr,
                    L"Mio todav\u00eda no es compatible con esta versi\u00f3n de Geometry Dash, as\u00ed que qued\u00f3 "
                    L"desactivado. Se activar\u00e1 cuando haya una actualizaci\u00f3n de Mio.",
                    L"Mio", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
        return 0;
    }

    bool steamGame() {
        wchar_t path[MAX_PATH] = {};
        const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (!length || length >= MAX_PATH) return false;
        const std::wstring exe = path;
        return mio::steamCopy(exe.substr(0, exe.find_last_of(L'\\')));
    }

    DWORD WINAPI warnCopy(LPVOID) {
        MessageBoxW(nullptr, L"Mio solo funciona con la copia original de Geometry Dash de Steam, as\u00ed que qued\u00f3 desactivado.",
                    L"Mio", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
        return 0;
    }

    void install() {

        const uint8_t destroy[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18, 0x55, 0x56, 0x57,
                                   0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57};
        report("noclip", mio::hook(0x512390, destroy, &destroyPlayer, originalDestroyPlayer));

        const uint8_t death[] = {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x41, 0x55, 0x48, 0x8D,
                                 0x68, 0x88, 0x48, 0x81, 0xEC, 0x58, 0x01, 0x00, 0x00};
        report("sin efecto de muerte", mio::hook(0x4DD160, death, &deathEffect, originalDeathEffect));

        const uint8_t spawn[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x30};
        report("sin parpadeo al reaparecer", mio::hook(0x4F5710, spawn, &spawnEffect, originalSpawnEffect));

        const uint8_t unlocked[] = {0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x50};
        report("colores desbloqueados", mio::hook(0x2777A0, unlocked, &colorUnlocked, originalColorUnlocked));
        report("iconos desbloqueados", mio::hook(0x2773D0, unlocked, &iconUnlocked, originalIconUnlocked));

        const uint8_t complete[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("modo seguro al completar", mio::hook(0x5061B0, complete, &levelComplete, originalLevelComplete));

        const uint8_t jumps[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("modo seguro en saltos", mio::hook(0x4EAE50, jumps, &incrementJumps, originalIncrementJumps));

        const uint8_t stat[] = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x55};
        report("modo seguro en estadisticas", mio::hook(0x2DA460, stat, &incrementStat, originalIncrementStat));

        const uint8_t item[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57};
        report("objetos desbloqueados", mio::hook(0x2E9470, item, &itemUnlocked, originalItemUnlocked));

        const uint8_t commands[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("limites y tinte de noclip", mio::hook(0x342870, commands, &processCommands, originalProcessCommands));

        const uint8_t reset[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("reinicio de nivel", mio::hook(0x518C00, reset, &resetLevel, originalResetLevel));

        const HMODULE cocos = GetModuleHandleW(L"libcocos2d.dll");
        const uint8_t touchBytes[] = {0x48, 0x8B, 0xC4, 0x44, 0x89, 0x48, 0x20, 0x48, 0x89, 0x50, 0x10};
        report("bloqueo de clics", mio::hook(0xB6EC0, touchBytes, &touches, originalTouches, cocos));

        const uint8_t scrollBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x20};
        report("bloqueo de rueda", mio::hook(0x63070, scrollBytes, &scroll, originalScroll, cocos));

        const uint8_t pauseBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20};
        report("bufer de pausa", mio::hook(0x672F30, pauseBytes, &pause, originalPause));

        mio::installBypass(&report);
        mio::installAppearance(&report);
        mio::installLevel(&report);
        mio::installCheats(&report);
        mio::installView(&report);
        mio::installPractice(&report);
        mio::installTrajectory(&report);
        mio::installPrecision(&report);
        mio::installEditor(&report);
        mio::installBot(&report);
        mio::installFramerate(&report);
        mio::installExtras(&report);
        mio::installDetails(&report);
        mio::installSounds(&report);
        mio::installCreator(&report);

        report("sin transicion",
            mio::replaceImport(GetModuleHandleW(nullptr), "libcocos2d.dll",
                               "?create@CCTransitionFade@cocos2d@@SAPEAV12@MPEAVCCScene@2@@Z",
                               reinterpret_cast<void*>(&fade), reinterpret_cast<void**>(&originalFade)));
        mio::log("Enganches: %d listos, %d con error", installed, failed);
    }

}

namespace {

    void syncItem(bool wanted, bool& applied, int item) {
        if (wanted == applied) return;
        applied = wanted;
        auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        auto manager = reinterpret_cast<SharedManager>(base + 0x2D6890)();
        reinterpret_cast<ToggleItem>(base + 0x2E9810)(manager, itemType, item, wanted);
    }

}

void mio::gameFrame() {
    mio::restoreSpeed(false);
    if (++framesWithoutSteps > 30) {
        mio::tintAlpha = 0.f;
        mio::classicLevel = false;
        mio::inLevel = false;
    }
    mio::viewFrame();
    mio::restoreValues();
    mio::creatorFrame();
    mio::botFrame();
    mio::framerateFrame();
    mio::extrasFrame();
    mio::detailsFrame();
    mio::reverbFrame();
    if (renderedFrames < 600) {
        ++renderedFrames;
        return;
    }
    applyPatches();
    syncGameOptions();
    syncItem(practiceMusic, practiceMusicApplied, practiceMusicItem);
    syncItem(musicCustomizer, musicCustomizerApplied, musicCustomizerItem);
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        mio::openLog();
        mio::watchCrashes();
        mio::log("Mio arrancando");
        if (!steamGame()) {
            mio::log("no es la copia de Steam: Mio no se activa");
            if (const HANDLE thread = CreateThread(nullptr, 0, warnCopy, nullptr, 0, nullptr)) CloseHandle(thread);
            return TRUE;
        }
        if (!supportedGame()) {
            mio::log("version de Geometry Dash no compatible: Mio no se activa");
            if (const HANDLE thread = CreateThread(nullptr, 0, warnVersion, nullptr, 0, nullptr)) CloseHandle(thread);
            return TRUE;
        }
        mio::loadSettings();
        mio::loadLabels();
        install();
        mio::startMenu();
    }
    return TRUE;
}

namespace mio {
    void noclipStats(int& deaths, double& accuracy) {
        deaths = noclipDeaths;
        accuracy = stepCount > 0 ? (stepCount - deadSteps) * 100.0 / stepCount : 100.0;
    }
}
