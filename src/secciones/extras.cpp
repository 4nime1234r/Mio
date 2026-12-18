#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <new>
#include <string>
#include <utility>
#include <vector>
#include "secciones/extras.hpp"
#include "secciones/detalles.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

namespace {

    using LoadComment = void (*)(void* cell, void* comment);
    using Layer = void (*)(void* layer);
    using Trigger = void (*)(void* object, void* layer, int uniqueId, const void* remap);
    using FadeMusic = void (*)(void* engine, float duration, int channel);
    using PlayEffect = int (*)(void* engine, std::string* path, float speed, float unknown, float volume);
    using Squish = void (*)(void* player, float power);
    using PauseButton = void (*)(void* pause, void* sender);
    using ColorInit = bool (*)(void* node, const uint8_t* color);
    using SizedColorInit = bool (*)(void* node, const uint8_t* color, float width, float height);
    using Destroyed = void (*)(void* player, uint8_t second);
    using ShortNumber = std::string* (*)(std::string* result, int value, bool decimal);
    using Streak = void (*)(void* streak);
    using Ghost = void (*)(void* player, int type);
    using Dart = void (*)(void* player, uint8_t enabled, uint8_t quiet);
    using Blend = void (*)(void* player, uint8_t blend);
    using FadeStreak = void (*)(void* player, float duration);

    constexpr uintptr_t managerRva = 0x90BFD0;
    constexpr uintptr_t engineRva = 0x90BF60;
    constexpr uintptr_t playLayerOffset = 0x230;
    constexpr uintptr_t levelOffset = 0x878;
    constexpr uintptr_t objectsOffset = 0xDD0;
    constexpr uintptr_t player1Offset = 0xDB8;
    constexpr uintptr_t player2Offset = 0xDC0;
    constexpr uintptr_t attemptLabelOffset = 0x3A88;
    constexpr uintptr_t labelProtocolOffset = 0x168;
    constexpr uintptr_t practiceOffset = 0x32E0;
    constexpr uintptr_t practiceSyncOffset = 0x32E1;
    constexpr uintptr_t platformerOffset = 0x317E;
    constexpr uintptr_t pausedOffset = 0x3C47;
    constexpr uintptr_t progressOffset = 0x3E8;
    constexpr uintptr_t shakeOffset = 1312;
    constexpr size_t shakeBytes = 32;
    constexpr uintptr_t deadOffset = 2504;
    constexpr uintptr_t passableOffset = 0x515;
    constexpr uintptr_t objectIdOffset = 0x40C;
    constexpr uintptr_t levelTypeOffset = 0x4C4;
    constexpr uintptr_t normalPercentOffset = 0x39C;
    constexpr uintptr_t attemptsOffset = 0x364;
    constexpr uintptr_t musicChannelOffset = 0x228;
    constexpr int editorLevel = 2;
    constexpr uintptr_t waveTrailOffset = 1976;
    constexpr uintptr_t regularTrailOffset = 1960;
    constexpr uintptr_t dartOffset = 2500;
    constexpr uintptr_t solidOffset = 440;
    constexpr uintptr_t cameraPositionOffset = 1040;
    constexpr uintptr_t cameraZoomOffset = 424;
    constexpr uintptr_t cameraAngleOffset = 804;
    constexpr uintptr_t dualOffset = 0x422;
    constexpr uintptr_t completedOffset = 15317;
    constexpr uintptr_t positionOffset = 2712;
    constexpr uintptr_t seedRva = 0x90BF68;
    constexpr uintptr_t particleOffsets[] = {2240, 2272, 2288, 2280, 2248, 2256, 2264, 2320, 2328, 2296, 2304};

    LoadComment originalComment;
    Layer originalSaveLevel;
    Layer originalSetup;
    Trigger originalTrigger;
    Layer originalCompleteEffect;
    FadeMusic originalFadeMusic;
    PlayEffect originalEffect;
    Squish originalSquish;
    PauseButton originalRestart;
    PauseButton originalPractice;
    PauseButton originalNormal;
    PauseButton originalRestartFull;
    Layer originalUpdateAttempts;
    Layer originalQuit;
    Layer originalCreatePlayer;
    ColorInit originalColorInit;
    SizedColorInit originalSizedColorInit;
    Destroyed originalDestroyed;
    ShortNumber originalShort;
    Streak originalResume;
    Streak originalStop;
    Ghost originalGhost;
    Dart originalDart;
    Layer originalSetupStreak;
    Blend originalBlend;
    FadeStreak originalFadeStreak;
    Layer originalFadeDart;

    bool dying = false;
    bool trailHidden = false;
    bool solidApplied = false;
    bool ghostForced = false;
    bool ghostRemoved = false;
    bool wasPaused = false;
    float waiting = 0.f;
    ULONGLONG lastTick = 0;
    int ghostType[2] = {0, 0};

    std::vector<std::pair<void*, bool>> passables;
    void* passableLayer = nullptr;
    bool passablesApplied = false;
    bool particlesHidden = false;
    bool startedFromZero = true;
    bool musicPaused = false;
    int totalAttempts = -1;

    struct Confirm {
        PauseButton action = nullptr;
        void* pause = nullptr;
        void* sender = nullptr;
        const char* question = "";
    } confirm;

    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    uint8_t* game() {
        return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    }

    template <class Function>
    Function at(uintptr_t rva) {
        return reinterpret_cast<Function>(game() + rva);
    }

    void* playLayer() {
        void* manager = *reinterpret_cast<void**>(game() + managerRva);
        return manager ? field<void*>(manager, playLayerOffset) : nullptr;
    }

    void* engine() {
        return *reinterpret_cast<void**>(game() + engineRva);
    }

    template <class Function>
    Function audio(const char* name) {
        const HMODULE module = GetModuleHandleW(L"fmod.dll");
        return module ? reinterpret_cast<Function>(GetProcAddress(module, name)) : nullptr;
    }

    bool deadInLevel(void* layer) {
        void* first = layer ? field<void*>(layer, player1Offset) : nullptr;
        return first && field<bool>(first, deadOffset);
    }

    void setStat(const char* key, int value) {
        void* stats = at<void* (*)()>(0x2D6890)();
        if (stats) at<void (*)(void*, const char*, int)>(0x2DB290)(stats, key, value);
    }

    int getStat(const char* key) {
        void* stats = at<void* (*)()>(0x2D6890)();
        return stats ? at<int (*)(void*, const char*)>(0x2DB160)(stats, key) : 0;
    }

    void loadComment(void* cell, void* comment) {
        originalComment(cell, comment);
        if (mio::showSpamComments) at<void (*)(void*, void*)>(0x1550B0)(cell, nullptr);
    }

    void saveLevel(void* editor) {
        void* level = field<void*>(editor, levelOffset);
        if (mio::resetPercentOnSave && level && field<int>(level, levelTypeOffset) == editorLevel) {
            field<int>(level, normalPercentOffset) = 0;
            field<int>(level, normalPercentOffset + 8) = field<int>(level, normalPercentOffset + 4);
        }
        originalSaveLevel(editor);
    }

    void restorePassables() {
        for (const auto& [object, value] : passables) field<bool>(object, passableOffset) = value;
        passablesApplied = false;
    }

    void collectPassables(void* layer) {
        static const auto count = reinterpret_cast<unsigned (*)(void*)>(mio::cocosSymbol("?count@CCArray@cocos2d@@QEBAIXZ"));
        static const auto item = reinterpret_cast<void* (*)(void*, unsigned)>(
            mio::cocosSymbol("?objectAtIndex@CCArray@cocos2d@@QEAAPEAVCCObject@2@I@Z"));
        passables.clear();
        passablesApplied = false;
        passableLayer = layer;
        void* objects = field<void*>(layer, objectsOffset);
        if (!objects || !count || !item) return;
        for (unsigned index = 0; index < count(objects); ++index)
            if (void* object = item(objects, index)) passables.push_back({object, field<bool>(object, passableOffset)});
    }

    void setup(void* layer) {
        originalSetup(layer);
        collectPassables(layer);
        mio::detailsSetup(layer);
    }

    void trigger(void* object, void* layer, int uniqueId, const void* remap) {
        const int id = field<int>(object, objectIdOffset);
        void* play = playLayer();
        if (play) {
            if (mio::muteLevelSfx && (id == 3602 || id == 3603)) return;
            if (mio::muteDeathAudio && deadInLevel(play) && (id == 3602 || id == 1934)) return;
        }
        originalTrigger(object, layer, uniqueId, remap);
    }

    void completeEffect(void* layer) {
        if (!mio::noEndShake) {
            originalCompleteEffect(layer);
            return;
        }
        char saved[shakeBytes];
        std::memcpy(saved, static_cast<char*>(layer) + shakeOffset, shakeBytes);
        originalCompleteEffect(layer);
        std::memcpy(static_cast<char*>(layer) + shakeOffset, saved, shakeBytes);
    }

    void fadeMusic(void* sound, float duration, int channel) {
        if (!mio::noMusicFadeOut) originalFadeMusic(sound, duration, channel);
    }

    int playEffect(void* sound, std::string* path, float speed, float unknown, float volume) {
        void* layer = playLayer();
        if (mio::muteRewards && path && layer && deadInLevel(layer) && !field<bool>(layer, pausedOffset) &&
            (*path == "achievement_01.ogg" || *path == "magicExplosion.ogg" || *path == "gold02.ogg" ||
             *path == "secretKey.ogg")) {
            path->~basic_string();
            return 0;
        }
        return originalEffect(sound, path, speed, unknown, volume);
    }

    void squish(void* player, float power) {
        if (!mio::noSquish) originalSquish(player, power);
    }

    bool ask(PauseButton action, void* pause, void* sender, const char* question) {
        if (confirm.action) return true;
        confirm = {action, pause, sender, question};
        return true;
    }

    void restart(void* pause, void* sender) {
        if (mio::confirmRestart) ask(originalRestart, pause, sender, "\xC2\xBFSeguro que quieres reiniciar?");
        else originalRestart(pause, sender);
    }

    void practiceMode(void* pause, void* sender) {
        if (mio::confirmPractice) ask(originalPractice, pause, sender, "\xC2\xBF" "Entrar en el modo pr\xC3\xA1" "ctica?");
        else originalPractice(pause, sender);
    }

    void normalMode(void* pause, void* sender) {
        if (mio::confirmPractice && mio::confirmExitPractice)
            ask(originalNormal, pause, sender, "\xC2\xBFSalir del modo pr\xC3\xA1" "ctica?");
        else originalNormal(pause, sender);
    }

    void restartFull(void* pause, void* sender) {
        if (mio::confirmFullReset) ask(originalRestartFull, pause, sender, "\xC2\xBF" "Borrar el progreso actual y reiniciar?");
        else originalRestartFull(pause, sender);
    }

    void updateAttempts(void* layer) {
        if (!mio::freezeAttempts) originalUpdateAttempts(layer);
    }

    void quit(void* layer) {
        if (mio::freezeAttempts && totalAttempts >= 0) setStat("2", totalAttempts);
        restorePassables();
        passables.clear();
        passableLayer = nullptr;
        confirm = {};
        originalQuit(layer);
    }

    void setParticles(void* layer, bool visible) {
        static const auto show = reinterpret_cast<void (*)(void*, bool)>(
            mio::cocosSymbol("?setVisible@CCNode@cocos2d@@UEAAX_N@Z"));
        if (!show) return;
        for (const uintptr_t owner : {player1Offset, player2Offset}) {
            void* player = field<void*>(layer, owner);
            if (!player) continue;
            for (const uintptr_t offset : particleOffsets)
                if (void* particles = field<void*>(player, offset)) show(particles, visible);
        }
    }

    void createPlayer(void* layer) {
        originalCreatePlayer(layer);
        if (mio::noVehicleParticles) setParticles(layer, false);
    }

    bool listColor(const uint8_t* color) {
        return color && color[3] == 255 &&
               ((color[0] == 161 && color[1] == 88 && color[2] == 44) || (color[0] == 194 && color[1] == 114 && color[2] == 62));
    }

    void hideNode(void* node) {
        static const auto show = reinterpret_cast<void (*)(void*, bool)>(
            mio::cocosSymbol("?setVisible@CCNode@cocos2d@@UEAAX_N@Z"));
        if (show) show(node, false);
    }

    bool colorInit(void* node, const uint8_t* color) {
        const bool hidden = mio::transparentLists && listColor(color);
        const bool result = originalColorInit(node, color);
        if (hidden) hideNode(node);
        return result;
    }

    bool sizedColorInit(void* node, const uint8_t* color, float width, float height) {
        const bool hidden = mio::transparentLists && listColor(color);
        const bool result = originalSizedColorInit(node, color, width, height);
        if (hidden) hideNode(node);
        return result;
    }

    std::string* shortNumber(std::string* result, int value, bool decimal) {
        if (!mio::noShortNumbers) return originalShort(result, value, decimal);
        std::string text = std::to_string(value);
        if (mio::shortThousands)
            for (int at = static_cast<int>(text.size()) - 3; at > (value < 0 ? 1 : 0); at -= 3) text.insert(at, ",");
        return new (result) std::string(std::move(text));
    }

    void destroyed(void* player, uint8_t second) {
        void* layer = playLayer();
        void* sound = engine();
        if (mio::muteDeathAudio && layer && sound &&
            (player == field<void*>(layer, player1Offset) || player == field<void*>(layer, player2Offset)) &&
            !(field<bool>(layer, practiceOffset) && !field<bool>(layer, practiceSyncOffset))) {
            if (field<bool>(layer, platformerOffset)) {
                static const auto pause = audio<int (*)(void*, bool)>(
                    "?setPaused@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@_N@Z");
                void* music = field<void*>(sound, musicChannelOffset);
                if (pause && music) {
                    pause(music, true);
                    musicPaused = true;
                }
            } else at<void (*)(void*, bool)>(0x629A0)(sound, true);
            at<void (*)(void*)>(0x62520)(sound);
        }
        const bool own = layer && (player == field<void*>(layer, player1Offset) || player == field<void*>(layer, player2Offset));
        if (own) dying = true;
        originalDestroyed(player, second);
        if (own && mio::waveOnDeath) {
            static const auto stopTag = reinterpret_cast<void (*)(void*, int)>(
                mio::cocosSymbol("?stopActionByTag@CCNode@cocos2d@@QEAAXH@Z"));
            void* trail = field<void*>(player, waveTrailOffset);
            if (stopTag && trail) stopTag(trail, 8);
        }
        dying = false;
    }

    void resumeStreak(void* streak) {
        if (!mio::noTrail) originalResume(streak);
    }

    void stopStreak(void* streak) {
        if (!mio::alwaysTrail) originalStop(streak);
    }

    void ghost(void* player, int type) {
        void* layer = playLayer();
        if (layer) {
            if (player == field<void*>(layer, player1Offset)) ghostType[0] = type;
            if (player == field<void*>(layer, player2Offset)) ghostType[1] = type;
        }
        if (mio::noGhost) type = 0;
        else if (mio::forceGhost && layer && !field<bool>(player, deadOffset)) type = 1;
        originalGhost(player, type);
    }

    void dart(void* player, uint8_t enabled, uint8_t quiet) {
        originalDart(player, enabled, quiet);
        if (mio::noTrailBehindWave && field<bool>(player, dartOffset))
            if (void* trail = field<void*>(player, regularTrailOffset)) originalStop(trail);
    }

    void makeSolid(void* player, bool solid) {
        static const auto blend = reinterpret_cast<void (*)(void*, const uint32_t*)>(
            mio::cocosSymbol("?setBlendFunc@CCDrawNode@cocos2d@@QEAAXAEBU_ccBlendFunc@2@@Z"));
        void* trail = player ? field<void*>(player, waveTrailOffset) : nullptr;
        if (!trail || !blend) return;
        const uint32_t function[2] = {0x302u, solid ? 0x303u : 1u};
        field<bool>(trail, solidOffset) = solid;
        blend(trail, function);
    }

    void setupStreak(void* player) {
        originalSetupStreak(player);
        if (mio::solidWave) makeSolid(player, true);
    }

    void streakBlend(void* player, uint8_t blend) {
        originalBlend(player, blend);
        if (mio::solidWave) makeSolid(player, true);
    }

    void fadeStreak(void* player, float duration) {
        if (mio::waveOnDeath && (dying || mio::wavePersist)) return;
        originalFadeStreak(player, duration);
    }

    void fadeDart(void* player) {
        if (mio::waveOnDeath && (dying || mio::wavePersist)) return;
        originalFadeDart(player);
    }

    void refreshPlayers(void* layer) {
        void* players[2] = {field<void*>(layer, player1Offset), field<void*>(layer, player2Offset)};
        if (mio::noTrail != trailHidden) {
            trailHidden = mio::noTrail;
            for (void* player : players)
                if (void* trail = player ? field<void*>(player, regularTrailOffset) : nullptr) {
                    if (trailHidden) originalStop(trail);
                    else originalResume(trail);
                }
        }
        if (mio::solidWave != solidApplied) {
            solidApplied = mio::solidWave;
            for (void* player : players) makeSolid(player, solidApplied);
        }
        if (mio::forceGhost != ghostForced || mio::noGhost != ghostRemoved) {
            ghostForced = mio::forceGhost;
            ghostRemoved = mio::noGhost;
            if (players[0]) ghost(players[0], ghostType[0]);
            if (players[1] && field<bool>(layer, dualOffset)) ghost(players[1], ghostType[1]);
        }
    }

    void countPause(void* layer) {
        const bool paused = field<bool>(layer, pausedOffset);
        const ULONGLONG now = GetTickCount64();
        const float passed = lastTick ? (now - lastTick) / 1000.f : 0.f;
        lastTick = now;
        if (wasPaused && !paused && mio::pauseCountdown && field<int>(layer, progressOffset) > 0) waiting = mio::pauseSeconds;
        else if (!paused && waiting > 0.f) waiting -= passed;
        if (!mio::pauseCountdown || paused) waiting = 0.f;
        wasPaused = paused;
    }

    void keepCursor(void* layer) {
        if (!mio::lockCursor || mio::menuOpen || field<bool>(layer, pausedOffset) || field<bool>(layer, completedOffset)) return;
        const HWND window = WindowFromDC(wglGetCurrentDC());
        if (!window || GetForegroundWindow() != window) return;
        RECT area{};
        GetWindowRect(window, &area);
        SetCursorPos((area.left + area.right) / 2, (area.top + area.bottom) / 2);
    }

}

namespace mio {

    void extrasFrame() {
        void* layer = playLayer();
        if (!layer) {
            particlesHidden = trailHidden = solidApplied = ghostForced = ghostRemoved = wasPaused = false;
            waiting = 0.f;
            lastTick = 0;
            return;
        }
        refreshPlayers(layer);
        countPause(layer);
        keepCursor(layer);
        if (layer == passableLayer) {
            if (allPassable && !passablesApplied) {
                for (const auto& [object, value] : passables) field<bool>(object, passableOffset) = true;
                passablesApplied = true;
            } else if (!allPassable && passablesApplied) restorePassables();
        }
        if (noVehicleParticles != particlesHidden) {
            particlesHidden = noVehicleParticles;
            setParticles(layer, !particlesHidden);
        }
    }

    void extrasBeforeCommands() {
        if (randomSeed && seedConstant) *reinterpret_cast<uint64_t*>(game() + seedRva) = static_cast<uint64_t>(seedValue);
    }

    float countdownLeft() {
        return waiting;
    }

    void teleport(float x, float y) {
        void* layer = playLayer();
        if (!layer || field<bool>(layer, pausedOffset)) return;
        void* player = field<void*>(layer, player1Offset);
        static const auto director = reinterpret_cast<void* (*)()>(
            mio::cocosSymbol("?sharedDirector@CCDirector@cocos2d@@SAPEAV12@XZ"));
        static const auto size = reinterpret_cast<void (*)(void*, float*)>(
            mio::cocosSymbol("?getWinSize@CCDirector@cocos2d@@QEAA?AVCCSize@2@XZ"));
        if (!player || !director || !size) return;
        float window[2] = {};
        size(director(), window);
        const float pointX = x * window[0];
        const float pointY = (1.f - y) * window[1];
        const double angle = field<float>(layer, cameraAngleOffset) * 3.14159265358979 / 180.0;
        const float zoom = field<float>(layer, cameraZoomOffset);
        if (zoom == 0.f) return;
        const float* camera = &field<float>(layer, cameraPositionOffset);
        float* position = &field<float>(player, positionOffset);
        position[0] = camera[0] + static_cast<float>(pointX * std::cos(angle) - pointY * std::sin(angle)) / zoom;
        position[1] = camera[1] + static_cast<float>(pointX * std::sin(angle) + pointY * std::cos(angle)) / zoom;
    }

    void extrasBeforeReset(void* layer) {
        if (randomSeed) *reinterpret_cast<uint64_t*>(game() + seedRva) = static_cast<uint64_t>(seedValue);
        waiting = 0.f;
        if (totalAttempts < 0 || !freezeAttempts) totalAttempts = getStat("2");
        void* level = field<void*>(layer, levelOffset);
        if (freezeAttempts && level) {
            const int value = field<int>(level, attemptsOffset) - field<int>(level, attemptsOffset + 4) - 1;
            field<int>(level, attemptsOffset) = value + field<int>(level, attemptsOffset + 4);
            field<int>(level, attemptsOffset + 8) = value;
        }
    }

    void extrasAfterReset(void* layer) {
        startedFromZero = field<int>(layer, progressOffset) == 0;
        if (musicPaused) {
            static const auto pause = audio<int (*)(void*, bool)>(
                "?setPaused@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@_N@Z");
            void* sound = engine();
            if (pause && sound) pause(field<void*>(sound, musicChannelOffset), false);
            musicPaused = false;
        }
        void* level = field<void*>(layer, levelOffset);
        void* label = field<void*>(layer, attemptLabelOffset);
        if (!showTotalAttempts || !level || !label) return;
        char text[48];
        std::snprintf(text, sizeof(text), "Attempt %d",
                      field<int>(level, attemptsOffset) - field<int>(level, attemptsOffset + 4));
        void* protocol = static_cast<char*>(label) + labelProtocolOffset;
        reinterpret_cast<void (*)(void*, const char*)>((*static_cast<void***>(protocol))[0])(protocol, text);
    }

    void extrasBeforeComplete(void* layer) {
        if (zeroPractice && startedFromZero && field<bool>(layer, practiceOffset)) field<bool>(layer, practiceOffset) = false;
    }

    bool extrasBlockUpdate(void* layer) {
        if (layer != playLayer()) return false;
        if (waiting > 0.f) return true;
        if (!stopOnDeath) return false;
        if (field<bool>(layer, platformerOffset) && !stopOnDeathPlatformer) return false;
        void* first = field<void*>(layer, player1Offset);
        void* second = field<void*>(layer, player2Offset);
        return (first && field<bool>(first, deadOffset)) || (second && field<bool>(second, deadOffset));
    }

    bool confirmAsked(std::string& question) {
        if (confirm.action) question = confirm.question;
        return confirm.action != nullptr;
    }

    void answerConfirm(bool accepted) {
        const Confirm pending = confirm;
        confirm = {};
        if (accepted && pending.action) pending.action(pending.pause, pending.sender);
    }

    void installExtras(Report report) {
        const uint8_t comment[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        report("comentarios spam", hook(0x151EA0, comment, &loadComment, originalComment));
        const uint8_t save[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("porcentaje al guardar", hook(0x3FF1F0, save, &saveLevel, originalSaveLevel));
        const uint8_t completed[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("todo atravesable", hook(0x504710, completed, &setup, originalSetup));
        const uint8_t effect[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        report("efectos del nivel", hook(0x647BF0, effect, &trigger, originalTrigger));
        const uint8_t end[] = {0x48, 0x8B, 0xC4, 0x55, 0x53};
        report("sin temblor final", hook(0x507800, end, &completeEffect, originalCompleteEffect));
        const uint8_t fade[] = {0x44, 0x89, 0x44, 0x24, 0x18};
        report("sin fundido de musica", hook(0x654A0, fade, &fadeMusic, originalFadeMusic));
        const uint8_t sound[] = {0x4C, 0x8B, 0xDC, 0x53, 0x57};
        report("silenciar recompensas", hook(0x5FA00, sound, &playEffect, originalEffect));
        const uint8_t jump[] = {0x48, 0x8B, 0xC4, 0x56, 0x48, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00};
        report("sin aplastamiento al saltar", hook(0x4EAF30, jump, &squish, originalSquish));
        const uint8_t pause[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("confirmar reinicio", hook(0x4DAE30, pause, &restart, originalRestart));
        const uint8_t enter[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("confirmar practica", hook(0x4DAAC0, enter, &practiceMode, originalPractice));
        const uint8_t leave[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20};
        report("confirmar salir de practica", hook(0x4DAB90, leave, &normalMode, originalNormal));
        report("confirmar reinicio total", hook(0x4DAF60, pause, &restartFull, originalRestartFull));
        const uint8_t attempts[] = {0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x20};
        report("congelar intentos", hook(0x519D30, attempts, &updateAttempts, originalUpdateAttempts));
        report("salida de nivel", hook(0x51B0B0, leave, &quit, originalQuit));
        const uint8_t create[] = {0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x40};
        report("particulas de vehiculo", hook(0x311420, create, &createPlayer, originalCreatePlayer));
        const uint8_t death[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("silenciar al morir", hook(0x4F5FF0, death, &destroyed, originalDestroyed));
        const uint8_t shortened[] = {0x48, 0x89, 0x5C, 0x24, 0x18};
        report("miles en los numeros", hook(0x73FF0, shortened, &shortNumber, originalShort));
        const HMODULE cocos = GetModuleHandleW(L"libcocos2d.dll");
        const uint8_t color[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        const uint8_t resume[] = {0xC6, 0x81, 0x62, 0x01, 0x00, 0x00, 0x01};
        report("sin estela", cocos && hook(0x5F160, resume, &resumeStreak, originalResume, cocos));
        const uint8_t halt[] = {0xC6, 0x81, 0x62, 0x01, 0x00, 0x00, 0x00};
        report("estela siempre", cocos && hook(0x5F1F0, halt, &stopStreak, originalStop, cocos));
        const uint8_t third[] = {0x48, 0x89, 0x5C, 0x24, 0x18};
        report("rastro fantasma", hook(0x4FD180, third, &ghost, originalGhost));
        report("estela tras la onda", hook(0x4F9230, third, &dart, originalDart));
        report("onda solida", hook(0x4E6A00, pause, &setupStreak, originalSetupStreak));
        report("onda solida mezcla", hook(0x4E6EE0, pause, &streakBlend, originalBlend));
        const uint8_t fading[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0x30};
        report("onda al morir", hook(0x4FE600, fading, &fadeStreak, originalFadeStreak));
        report("onda al morir final", hook(0x4F69A0, pause, &fadeDart, originalFadeDart));
        report("listas transparentes", cocos && hook(0x51EC0, color, &colorInit, originalColorInit, cocos));
        const uint8_t sized[] = {0x48, 0x89, 0x74, 0x24, 0x10};
        report("listas transparentes con tamano", cocos && hook(0x51F10, sized, &sizedColorInit, originalSizedColorInit, cocos));
    }

}

namespace {

    constexpr int moveKeys[] = {'W', VK_UP, 'A', VK_LEFT, 'D', VK_RIGHT, VK_SPACE, VK_LBUTTON};
    constexpr int moveButtons[] = {1, 1, 2, 2, 3, 3, 1, 1};
    constexpr int moveCount = 8;
    bool moveHeld[moveCount] = {};

    void sendMove(void* layer, int button, bool down) {
        at<void (*)(void*, bool, int, bool)>(0x33C5B0)(layer, down, button, true);
    }

    bool buttonHeld(int button) {
        for (int index = 0; index < moveCount; ++index)
            if (moveHeld[index] && moveButtons[index] == button) return true;
        return false;
    }

    void releaseMove(int index) {
        if (!moveHeld[index]) return;
        moveHeld[index] = false;
        void* layer = playLayer();
        if (layer && !buttonHeld(moveButtons[index])) sendMove(layer, moveButtons[index], false);
    }

    bool forcedPlatformer(void* layer) {
        if (!mio::forcePlatformer || !layer || field<bool>(layer, pausedOffset) || field<bool>(layer, completedOffset))
            return false;
        void* settings = field<void*>(layer, 0xDC8);
        return settings && !field<bool>(settings, 0x155) && field<bool>(layer, platformerOffset);
    }

}

namespace mio {

    bool steerPlatformer(UINT message, WPARAM key, bool blocked) {
        if (message == WM_KILLFOCUS) {
            for (int index = 0; index < moveCount; ++index) releaseMove(index);
            return false;
        }
        const bool click = message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK || message == WM_LBUTTONUP;
        if (click) key = VK_LBUTTON;
        const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN || message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK;
        if (!click && !down && message != WM_KEYUP && message != WM_SYSKEYUP) return false;
        for (int index = 0; index < moveCount; ++index) {
            if (static_cast<int>(key) != moveKeys[index]) continue;
            if (!down) {
                const bool was = moveHeld[index];
                releaseMove(index);
                return was && !click;
            }
            void* layer = playLayer();
            if (blocked || !forcedPlatformer(layer)) return false;
            if (moveHeld[index]) return !click;
            const bool already = buttonHeld(moveButtons[index]);
            moveHeld[index] = true;
            if (!already) sendMove(layer, moveButtons[index], true);
            return !click;
        }
        return false;
    }

}

namespace mio {
    int gameStat(const char* key) {
        return getStat(key);
    }
}
