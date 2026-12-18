#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "secciones/apariencia.hpp"
#include "secciones/cuadros.hpp"
#include "nucleo/enganche.hpp"
#include "secciones/detalles.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

namespace {

    struct NativeOption {
        const char* name;
        const char* key;
        const char* extra;
    };

    constexpr NativeOption native[] = {
        {"Hide Attempts", "0135", "0134"},
        {"Hide Playtest Text", "0174", nullptr},
        {"Hide Practice Buttons", "0071", nullptr},
        {"Legacy Pause Progress", "0249", nullptr},
        {"Mini Cube Icon", "0060", nullptr},
        {"Disable Orb Scale", "0140", "0141"},
        {"Disable Gravity Effect", "0072", nullptr},
        {"Auto Load Comments", "0090", nullptr},
        {"Accurate Percentage", "0126", nullptr},
        {"Click Between Steps", "0177", nullptr},
        {"Click On Steps", "0176", nullptr},
        {"Legacy Move Menu", "0191", nullptr},
    };

    using SharedManager = void* (*)();
    using GetVariable = bool (*)(void* manager, const char* key);
    using SetVariable = void (*)(void* manager, const char* key, bool value);
    using SetVisible = void (*)(void* node, bool visible);
    using UiInit = bool (*)(void* layer, void* game);
    using PauseSetup = void (*)(void* layer);

    using NewBest = void (*)(void* layer, uint8_t isNew, int orbs, int diamonds, uint8_t keys, uint8_t noReward, uint8_t noTitle);
    using DeathMarker = void (*)(void* layer, void* data);

    using Zoom = void (*)(void* layer, float zoom, float duration, int easing, float rate, int unique, int control);
    using CameraTrigger = void (*)(void* trigger, void* layer, uintptr_t order, uintptr_t remap);
    using Mirror = void (*)(void* layer, uint8_t flipped, uint8_t instant);
    using Lightning = void (*)(void* layer, uintptr_t from, uintptr_t to, uintptr_t color, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d, uintptr_t e);
    using Glow = void (*)(void* object, void* frame);
    using Tower = void (*)(void* page, void* sender);
    using ReleaseString = void (*)(void* text);
    using SharedDirector = void* (*)();
    using GetScheduler = void* (*)(void* director);
    using SetTimeScale = void (*)(void* scheduler, float scale);
    using ChestInit = uintptr_t (*)(void* layer, uintptr_t a, uintptr_t b, uintptr_t c);

    ChestInit originalChestInit;
    ULONGLONG speedEnd;

    constexpr unsigned chestSpeedTime = 2500;

    Zoom originalZoom;
    CameraTrigger originalCameraTrigger;
    Mirror originalMirror;
    Lightning originalLightning;
    Glow originalGlow;
    Tower originalTower;
    ULONGLONG towerPressed;

    constexpr uintptr_t objectIdOffset = 0x40C;
    constexpr int staticCameraId = 1914;
    constexpr int offsetCameraId = 1916;
    constexpr ULONGLONG towerWindow = 3000;

    NewBest originalNewBest;
    DeathMarker originalDeathMarker;
    void (*originalFireVisit)(void* node);
    void* robotFires[2];
    bool robotParticlesHidden;
    bool dashParticlesHidden;

    constexpr uintptr_t robotFireOffset = 0xC18;
    constexpr uintptr_t robotParticlesOffset = 0x8E8;
    constexpr uintptr_t dashSpriteOffset = 0x668;
    constexpr uintptr_t dashingOffset = 0x9EC;
    constexpr uintptr_t dashParticlesOffset = 0x8F0;
    constexpr uintptr_t fireTableRva = 0x7D4308;
    constexpr int visitSlot = 93;

    UiInit originalUiInit;
    PauseSetup originalPauseSetup;

    constexpr uintptr_t pauseButtonOffset = 0x238;

    template <class Function>
    Function gameFunction(uintptr_t rva) {
        return reinterpret_cast<Function>(reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)) + rva);
    }

    const NativeOption* find(const char* name) {
        for (const NativeOption& option : native)
            if (std::strcmp(option.name, name) == 0) return &option;
        return nullptr;
    }

    using CircleCreate = void* (*)(float start, float end, float duration, uint8_t fade, uint8_t ease);
    using RingCircle = void (*)(void* ring);
    using PortalCircle = void (*)(void* player, void* color, float size);
    using ExitDual = void (*)(void* layer, void* player);
    using Notify = void (*)(void* notifier, void* title, void* text, void* icon, uintptr_t quest);
    using Visit = void (*)(void* node);
    using AddParticle = bool (*)(void* system);
    using LayerSetup = void (*)(void* layer);
    using Children = void* (*)(void* node);
    using Count = unsigned (*)(void* array);
    using At = void* (*)(void* array, unsigned index);

    CircleCreate originalCircle;
    RingCircle originalRing;
    PortalCircle originalPortalCircle;
    ExitDual originalExitDual;
    Notify originalNotify;
    Visit originalShaderVisit;
    Visit baseVisit;
    AddParticle originalParticle;
    LayerSetup originalEndSetup;

    template <class Function>
    Function cocosFunction(const char* name) {
        return reinterpret_cast<Function>(mio::cocosSymbol(name));
    }

    void setVisible(void* node, bool visible) {
        static const int slot = [] {
            auto table = reinterpret_cast<void**>(mio::cocosSymbol("??_7CCNode@cocos2d@@6B@"));
            auto target = reinterpret_cast<void*>(mio::cocosSymbol("?setVisible@CCNode@cocos2d@@UEAAX_N@Z"));
            if (table && target)
                for (int index = 0; index < 256; ++index)
                    if (table[index] == target) return index;
            return -1;
        }();
        if (!node || slot < 0) return;
        reinterpret_cast<SetVisible>((*static_cast<void***>(node))[slot])(node, visible);
    }

    void hide(void* node) {
        setVisible(node, false);
    }

    void show(void* node) {
        setVisible(node, true);
    }

    void* circle(float start, float end, float duration, uint8_t fade, uint8_t ease) {
        void* wave = originalCircle(start, end, duration, fade, ease);
        if (mio::noCircles) hide(wave);
        return wave;
    }

    void ringCircle(void* ring) {
        if (!mio::noOrbRing && !mio::noEffectCircles) originalRing(ring);
    }

    void portalCircle(void* player, void* color, float size) {
        if (!mio::noPortalCircle && !mio::noEffectCircles) originalPortalCircle(player, color, size);
    }

    void exitDual(void* layer, void* player) {
        if (!mio::noExitDual) originalExitDual(layer, player);
    }

    void notify(void* notifier, void* title, void* text, void* icon, uintptr_t quest) {
        if (!mio::hideAchievements) originalNotify(notifier, title, text, icon, quest);
    }

    void shaderVisit(void* node) {
        if (mio::noShaders) baseVisit(node);
        else originalShaderVisit(node);
    }

    bool addParticle(void* system) {
        if ((mio::noParticles && (!mio::particlesOnlyInLevel || mio::inLevel)) || (mio::noParticlesClassic && mio::classicLevel)) return false;
        return originalParticle(system);
    }

    using AudioUpdate = void (*)(void* engine, float dt);
    AudioUpdate originalAudioUpdate;

    constexpr uintptr_t pulseTimerOffset = 0x290;
    constexpr uintptr_t pulseOffset = 0x210;
    constexpr uintptr_t meteringOffset = 0x220;

    void audioUpdate(void* engine, float dt) {
        originalAudioUpdate(engine, dt);
        mio::detailsPulse(engine);
        char* audio = static_cast<char*>(engine);
        if (mio::dspPulse && audio[meteringOffset] && *reinterpret_cast<float*>(audio + pulseTimerOffset) == 0.f)
            *reinterpret_cast<float*>(audio + pulseOffset) *= mio::dspStrength / 100.f;
    }

    using Progress = void (*)(void* layer);
    using SetString = void (*)(void* protocol, const char* text);
    using Percent = float (*)(void* layer);
    Progress originalProgress;

    constexpr uintptr_t percentLabelOffset = 0x3A90;
    constexpr uintptr_t decimalFlagOffset = 0x3A98;
    constexpr uintptr_t labelProtocolOffset = 0x168;

    void preciseProgress(void* layer) {
        char* data = static_cast<char*>(layer);
        if (!data[decimalFlagOffset]) return;
        if (data[0x317E]) {
            char* clock = *reinterpret_cast<char**>(data + percentLabelOffset);
            if (!mio::showMinutes || !clock) return;
            const double played = *reinterpret_cast<double*>(data + 13920);
            const int minutes = static_cast<int>(played / 60.0);
            char shown[32];
            std::snprintf(shown, sizeof(shown), "%d:%06.3f", minutes, played - minutes * 60.0);
            void* target = clock + labelProtocolOffset;
            reinterpret_cast<SetString>((*static_cast<void***>(target))[0])(target, shown);
            return;
        }
        if (mio::accurateDecimals == 2) return;
        char* label = *reinterpret_cast<char**>(data + percentLabelOffset);
        if (!label) return;
        float percent = gameFunction<Percent>(0x512300)(layer);
        percent = percent < 0.f ? 0.f : percent > 100.f ? 100.f : percent;
        char text[32];
        std::snprintf(text, sizeof(text), "%.*f%%", mio::accurateDecimals, percent);
        void* protocol = label + labelProtocolOffset;
        reinterpret_cast<SetString>((*static_cast<void***>(protocol))[0])(protocol, text);
    }

    void progress(void* layer) {
        mio::fixProgress(layer, true);
        originalProgress(layer);
        preciseProgress(layer);
        mio::fixProgress(layer, false);
        mio::detailsLabels(layer);
    }

    void newBest(void* layer, uint8_t isNew, int orbs, int diamonds, uint8_t keys, uint8_t noReward, uint8_t noTitle) {
        if (!mio::noNewBest) originalNewBest(layer, isNew, orbs, diamonds, keys, noReward, noTitle);
    }

    void deathMarker(void* layer, void* data) {
        if (!mio::noDeathMarkers) originalDeathMarker(layer, data);
    }

    void fireVisit(void* node) {
        if (mio::noRobotFire && (node == robotFires[0] || node == robotFires[1])) return;
        originalFireVisit(node);
    }

    bool hookFireVisit() {
        auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        auto slot = reinterpret_cast<void**>(base + fireTableRva) + visitSlot;
        const auto code = static_cast<const uint8_t*>(*slot);
        if (code[0] != 0xFF || code[1] != 0x25) return false;
        DWORD protection;
        if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &protection)) return false;
        originalFireVisit = reinterpret_cast<void (*)(void*)>(*slot);
        *slot = reinterpret_cast<void*>(&fireVisit);
        VirtualProtect(slot, sizeof(void*), protection, &protection);
        return true;
    }

    void zoom(void* layer, float value, float duration, int easing, float rate, int unique, int control) {
        if (!mio::noCameraZoom) originalZoom(layer, value, duration, easing, rate, unique, control);
    }

    void cameraTrigger(void* trigger, void* layer, uintptr_t order, uintptr_t remap) {
        const int id = *reinterpret_cast<int*>(static_cast<char*>(trigger) + objectIdOffset);
        if (mio::noCameraMove && (id == staticCameraId || id == offsetCameraId)) return;
        originalCameraTrigger(trigger, layer, order, remap);
    }

    void mirror(void* layer, uint8_t flipped, uint8_t instant) {
        if (mio::noMirror && flipped) return;
        originalMirror(layer, flipped, mio::instantMirror ? 1 : instant);
    }

    void lightning(void* layer, uintptr_t from, uintptr_t to, uintptr_t color, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d, uintptr_t e) {
        if (!mio::noPortalLighting) originalLightning(layer, from, to, color, a, b, c, mio::noBackgroundFlash ? 0 : d, e);
    }

    void glow(void* object, void* frame) {
        if (!mio::noGlow) {
            originalGlow(object, frame);
            return;
        }
        gameFunction<ReleaseString>(0x3D310)(frame);
    }

    void tower(void* page, void* sender) {
        if (mio::towerGuard) {
            const ULONGLONG now = GetTickCount64();
            const bool confirmed = towerPressed && now - towerPressed <= towerWindow;
            towerPressed = confirmed ? 0 : now;
            if (!confirmed) return;
        }
        originalTower(page, sender);
    }

    void setSpeed(float scale) {
        static const auto director = cocosFunction<SharedDirector>("?sharedDirector@CCDirector@cocos2d@@SAPEAV12@XZ");
        static const auto scheduler = cocosFunction<GetScheduler>("?getScheduler@CCDirector@cocos2d@@UEAAPEAVCCScheduler@2@XZ");
        static const auto timeScale = cocosFunction<SetTimeScale>("?setTimeScale@CCScheduler@cocos2d@@QEAAXM@Z");
        if (!director || !scheduler || !timeScale) return;
        if (void* instance = director()) timeScale(scheduler(instance), scale);
    }

    uintptr_t chestInit(void* layer, uintptr_t a, uintptr_t b, uintptr_t c) {
        const uintptr_t result = originalChestInit(layer, a, b, c);
        if (mio::fastChest) mio::speedUp(chestSpeedTime);
        return result;
    }

    void endSetup(void* layer) {
        originalEndSetup(layer);
        mio::detailsEndScreen(layer);
        if (!mio::hideComplete) return;
        static const auto children = cocosFunction<Children>("?getChildren@CCNode@cocos2d@@UEAAPEAVCCArray@2@XZ");
        static const auto count = cocosFunction<Count>("?count@CCArray@cocos2d@@QEBAIXZ");
        static const auto at = cocosFunction<At>("?objectAtIndex@CCArray@cocos2d@@QEAAPEAVCCObject@2@I@Z");
        if (!children || !count || !at) return;
        void* list = children(layer);
        if (!list) return;
        for (unsigned index = 0, total = count(list); index < total; ++index) hide(at(list, index));
    }

    bool uiInit(void* layer, void* game) {
        const bool result = originalUiInit(layer, game);
        if (result && mio::hidePauseButton)
            hide(*reinterpret_cast<void**>(static_cast<char*>(layer) + pauseButtonOffset));
        return result;
    }

    void pauseSetup(void* layer) {
        originalPauseSetup(layer);
        if (mio::hidePauseMenu) hide(layer);
    }

}

namespace mio {

    void hidePlayers(void* first, void* second, bool& hidden) {
        void* players[2] = {first, second};
        const bool robot = noRobotFire;
        const bool dash = noDashFire;
        for (int index = 0; index < 2; ++index) {
            char* player = static_cast<char*>(players[index]);
            robotFires[index] = player ? *reinterpret_cast<void**>(player + robotFireOffset) : nullptr;
            if (!player) continue;
            if (robot || robotParticlesHidden) setVisible(*reinterpret_cast<void**>(player + robotParticlesOffset), !robot);
            if (dash || dashParticlesHidden) setVisible(*reinterpret_cast<void**>(player + dashParticlesOffset), !dash);
            if (dash) hide(*reinterpret_cast<void**>(player + dashSpriteOffset));
            else if (dashParticlesHidden && player[dashingOffset]) show(*reinterpret_cast<void**>(player + dashSpriteOffset));
        }
        robotParticlesHidden = robot;
        dashParticlesHidden = dash;
        if (hidePlayer) {
            hide(first);
            hide(second);
            hidden = true;
            return;
        }
        if (!hidden) return;
        show(first);
        show(second);
        hidden = false;
    }

    void speedUp(unsigned milliseconds) {
        speedEnd = GetTickCount64() + milliseconds;
        setSpeed(mio::completeSpeed);
    }

    void restoreSpeed(bool now) {
        if (!speedEnd || (!now && GetTickCount64() < speedEnd)) return;
        speedEnd = 0;
        setSpeed(1.0f);
    }

    bool isGameOption(const char* name) {
        return find(name) != nullptr;
    }

    bool gameOption(const char* name) {
        const NativeOption* option = find(name);
        if (!option) return false;
        void* manager = gameFunction<SharedManager>(0x2762C0)();
        return manager && gameFunction<GetVariable>(0x27E5C0)(manager, option->key);
    }

    void setGameOption(const char* name, bool enabled) {
        const NativeOption* option = find(name);
        if (!option) return;
        void* manager = gameFunction<SharedManager>(0x2762C0)();
        if (!manager) return;
        auto set = gameFunction<SetVariable>(0x27E320);
        set(manager, option->key, enabled);
        if (option->extra) set(manager, option->extra, enabled);
        gameChoices[option - native] = enabled ? 1 : 0;
    }

    bool setGameKey(const char* key, bool enabled) {
        for (const NativeOption& option : native) {
            if (std::strcmp(option.key, key) != 0) continue;
            setGameOption(option.name, enabled);
            return true;
        }
        return false;
    }

    void syncGameOptions() {
        static bool restored = false;
        static int frames = 0;
        if (restored && ++frames < 60) return;
        frames = 0;
        for (const NativeOption& option : native) {
            int& choice = gameChoices[&option - native];
            if (choice < 0) {
                choice = gameOption(option.name) ? 1 : 0;
                continue;
            }
            const bool current = gameOption(option.name);
            if (restored) {
                choice = current ? 1 : 0;
            } else if (current != (choice == 1)) {
                setGameOption(option.name, choice == 1);
                log("opcion del juego restaurada: %s = %d", option.name, choice);
            }
        }
        restored = true;
        saveSettings();
    }

    void installAppearance(Report report) {
        const uint8_t ui[] = {0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x08};
        report("ocultar boton de pausa", hook(0x66FF70, ui, &uiInit, originalUiInit));

        const uint8_t pause[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("ocultar menu de pausa", hook(0x4D68E0, pause, &pauseSetup, originalPauseSetup));

        const uint8_t wave[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x70};
        report("sin circulos", hook(0x464D0, wave, &circle, originalCircle));

        const uint8_t ring[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("sin anillo de orbes", hook(0x643A80, ring, &ringCircle, originalRing));

        const uint8_t portal[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("sin circulo de portal", hook(0x4F5A00, portal, &portalCircle, originalPortalCircle));

        const uint8_t dual[] = {0x40, 0x55, 0x53, 0x56, 0x57};
        report("sin efecto al salir del dual", hook(0x31E430, dual, &exitDual, originalExitDual));

        const uint8_t achievement[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("ocultar logros", hook(0x3D640, achievement, &notify, originalNotify));

        const uint8_t shader[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0x70};
        baseVisit = cocosFunction<Visit>("?visit@CCNode@cocos2d@@UEAAXXZ");
        if (baseVisit) report("sin shaders", hook(0x629B10, shader, &shaderVisit, originalShaderVisit));

        const uint8_t particle[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20};
        report("sin particulas", hook(0x67DC0, particle, &addParticle, originalParticle, GetModuleHandleW(L"libcocos2d.dll")));

        const uint8_t audio[] = {0x4C, 0x8B, 0xDC, 0x57, 0x48, 0x81, 0xEC, 0xD0, 0x01, 0x00, 0x00};
        report("pulso de audio", hook(0x5E180, audio, &audioUpdate, originalAudioUpdate));

        const uint8_t end[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("ocultar ventana final", hook(0x203D90, end, &endSetup, originalEndSetup));

        const uint8_t bar[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("decimales del porcentaje", hook(0x510E50, bar, &progress, originalProgress));

        const uint8_t best[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("sin aviso de record", hook(0x507E20, best, &newBest, originalNewBest));

        const uint8_t marker[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        report("sin marcas de muerte", hook(0x116CA0, marker, &deathMarker, originalDeathMarker));

        report("sin fuego de robot", hookFireVisit());

        const uint8_t zoomStart[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("sin zoom", hook(0x33EAC0, zoomStart, &zoom, originalZoom));

        const uint8_t camera[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("sin mover camara", hook(0x65E690, camera, &cameraTrigger, originalCameraTrigger));

        const uint8_t flip[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        report("sin espejo", hook(0x350B00, flip, &mirror, originalMirror));

        const uint8_t bolt[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("sin rayos de portal", hook(0x351030, bolt, &lightning, originalLightning));

        const uint8_t shine[] = {0x48, 0x89, 0x5C, 0x24, 0x18};
        report("sin brillo", hook(0x28B0D0, shine, &glow, originalGlow));

        const uint8_t towerStart[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("confirmar The Tower", hook(0x445240, towerStart, &tower, originalTower));

        const uint8_t chest[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        report("cofres rapidos", hook(0x5636C0, chest, &chestInit, originalChestInit));
    }

}
