#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include "secciones/nivel.hpp"
#include "secciones/vista.hpp"
#include "nucleo/registro.hpp"
#include "secciones/trayectoria.hpp"
#include "secciones/extras.hpp"
#include "secciones/detalles.hpp"
#include "secciones/sonidos.hpp"
#include "secciones/precision.hpp"
#include "secciones/editor.hpp"
#include "interfaz/etiquetas.hpp"
#include "macros/macros.hpp"
#include "macros/bot.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"

namespace {

    using HandleButton = void (*)(void* layer, uint8_t down, int button, uint8_t player1);
    using PushButton = uintptr_t (*)(void* player, int button);
    using UpdateJump = void (*)(void* player, float dt);
    using FlipGravity = void (*)(void* player, uint8_t upsideDown, uint8_t noEffects);
    using Update = void (*)(void* layer, float dt);
    using Percent = float (*)(void* layer);
    using Destroy = void (*)(void* layer, void* player, void* object);
    using EndAnimation = void (*)(void* layer, const float* point);
    using PlatformerEnd = void (*)(void* layer, const float* point, uint8_t instant);
    using PauseGame = void (*)(void* layer, uint8_t unfocused);
    using Quit = void (*)(void* pauseLayer, void* sender);
    using MenuAction = void (*)(void* layer);
    using MenuUpdate = void (*)(void* layer, float dt);
    using AddObject = void (*)(void* layer, void* object);
    using ResetLevel = void (*)(void* layer);
    using ObjectAction = void (*)(void* layer, void* object);
    using HasCoin = bool (*)(void* layer, void* object);
    using Trigger = void (*)(void* object, void* layer, int id, uintptr_t extra);
    using Activate = void (*)(void* object, uintptr_t value);

    HandleButton originalHandleButton;
    PushButton originalPush;
    PushButton originalRelease;
    UpdateJump originalUpdateJump;
    Update originalUpdate;
    PauseGame originalPauseGame;
    Quit originalQuit;
    MenuAction originalTryJump;
    MenuUpdate originalMenuUpdate;
    AddObject addObjectTail;

    constexpr uintptr_t holdingOffset = 0x98D;
    constexpr uintptr_t onGroundOffset = 0x9C9;
    constexpr uintptr_t upsideOffset = 0x9C7;
    constexpr uintptr_t swingOffset = 0x9CC;
    constexpr uintptr_t platformerOffset = 0x317E;
    constexpr uintptr_t practiceOffset = 0x32E0;
    constexpr uintptr_t endingOffset = 0x3670;
    constexpr uintptr_t completedOffset = 0x3BD5;
    constexpr uintptr_t player1Offset = 0xDB8;
    constexpr uintptr_t player2Offset = 0xDC0;
    constexpr uintptr_t settingsOffset = 0xDC8;
    constexpr uintptr_t twoPlayerOffset = 0x154;
    constexpr uintptr_t uniqueIdOffset = 0x39C;
    constexpr uintptr_t objectIdOffset = 0x40C;
    constexpr uintptr_t menuPlayerOffset = 0x1B0;
    constexpr int secretCoin = 142;
    constexpr int userCoin = 1329;

    std::vector<void*> coins;
    void* coinLayer = nullptr;
    void* pendingJump[2] = {};
    bool finished = false;
    bool killed = false;
    bool coinsTaken = false;
    bool stepKeyDown = false;
    ULONGLONG stepSince = 0;
    int stepTicks = 0;
    bool menuHolding = false;
    bool clicking = false;
    int clickTimer = 0;
    int frozenFrames = 0;
    bool wasMirrored = false;
    bool pausing = false;
    bool pauseHidden = false;
    constexpr uintptr_t interfaceOffset = 0x3640;
    constexpr uintptr_t pauseButtonOffset = 0x238;
    void* quitLayer = nullptr;
    bool quitAccepted = false;

    void setVisibleNode(void* node, bool visible) {
        static const auto change = reinterpret_cast<void (*)(void*, bool)>(
            mio::cocosSymbol("?setVisible@CCNode@cocos2d@@UEAAX_N@Z"));
        if (change) change(node, visible);
    }

    uint8_t* game() {
        return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    }

    template <class Function>
    Function at(uintptr_t rva) {
        return reinterpret_cast<Function>(game() + rva);
    }

    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    bool focused() {
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        return process == GetCurrentProcessId();
    }

    bool keyDown(int key) {
        return focused() && (GetAsyncKeyState(key) & 0x8000);
    }

    void handleButton(void* layer, uint8_t down, int button, uint8_t player1) {
        if (mio::macroFeeding()) {
            originalHandleButton(layer, down, button, player1);
            mio::clickSound(down != 0);
            return;
        }
        if ((layer == coinLayer || mio::botEditor(layer)) && !pausing && !mio::macroButton(layer, down, button, player1)) return;
        originalHandleButton(layer, down, button, player1);
        mio::clickSound(down != 0);
        if (down && button == 1) mio::labelClick();
        if (!mio::dualClicks) return;
        void* settings = field<void*>(layer, settingsOffset);
        if (settings && field<uint8_t>(settings, twoPlayerOffset))
            originalHandleButton(layer, mio::dualInvert ? !down : down, button, player1 ? 0 : 1);
    }

    uintptr_t pushButton(void* player, int button) {
        if (mio::jumpHack && button == 1) {
            if (pendingJump[0] != player) {
                pendingJump[1] = pendingJump[0];
                pendingJump[0] = player;
            }
        }
        const uintptr_t result = originalPush(player, button);
        return result;
    }

    uintptr_t releaseButton(void* player, int button) {
        const bool held = field<uint8_t>(player, holdingOffset) != 0;
        const uintptr_t result = originalRelease(player, button);
        if (mio::shipcopter && button == 1 && held && field<uint8_t>(player, swingOffset))
            at<FlipGravity>(0x4F8440)(player, field<uint8_t>(player, upsideOffset) ? 0 : 1, 1);
        return result;
    }

    void updateJump(void* player, float dt) {
        for (void*& pending : pendingJump) {
            if (pending != player) continue;
            pending = nullptr;
            if (mio::jumpHack) field<uint8_t>(player, onGroundOffset) = 1;
        }
        originalUpdateJump(player, dt);
    }

    void update(void* layer, float dt) {
        if (mio::extrasBlockUpdate(layer)) return;
        if (frozenFrames > 0 && layer == coinLayer) {
            --frozenFrames;
            dt = 0.f;
        }
        if (mio::frameStepper && layer == coinLayer && !field<uint8_t>(layer, endingOffset)) {
            const bool down = keyDown(mio::stepKey);
            const bool pressed = down && !stepKeyDown;
            stepKeyDown = down;
            bool advance = pressed;
            if (mio::stepHold) {
                if (pressed) {
                    stepSince = GetTickCount64();
                    stepTicks = 0;
                }
                if (down) {
                    if (!advance && ++stepTicks >= mio::stepSpeed) {
                        stepTicks = 0;
                        advance = GetTickCount64() - stepSince >= static_cast<ULONGLONG>(mio::stepDelay * 1000.f);
                    }
                } else stepTicks = 0;
            }
            dt = advance ? 1.f / 240.f : 0.f;
        }
        const bool inGame = layer == coinLayer;
        if (inGame) mio::beforeFrame(layer);
        mio::botUpdateBegin();
        originalUpdate(layer, dt);
        mio::botUpdateEnd();
        if (inGame) mio::afterFrame(layer);
        else mio::editorFrame(layer);
    }

    void pauseInner(void* layer, uint8_t unfocused) {
        if (!mio::pauseDuringComplete) {
            originalPauseGame(layer, unfocused);
            return;
        }
        const uint8_t ending = field<uint8_t>(layer, endingOffset);
        field<uint8_t>(layer, endingOffset) = 0;
        originalPauseGame(layer, unfocused);
        field<uint8_t>(layer, endingOffset) = ending;
    }

    void pauseGame(void* layer, uint8_t unfocused) {
        pausing = true;
        pauseInner(layer, unfocused);
        pausing = false;
        mio::macroPause(layer);
    }

    void quit(void* pauseLayer, void* sender) {
        if (mio::confirmExitEnabled && !quitAccepted) {
            quitLayer = pauseLayer;
            mio::exitAsked = true;
            return;
        }
        coinLayer = nullptr;
        coins.clear();
        mio::viewClear();
        mio::trajectoryClear();
        originalQuit(pauseLayer, sender);
    }

    void tryJump(void* layer) {
        if (!mio::menuGameplay) originalTryJump(layer);
    }

    void menuUpdate(void* layer, float dt) {
        coinLayer = nullptr;
        void* player = field<void*>(layer, menuPlayerOffset);
        if (mio::menuGameplay && player) {
            const bool down = keyDown(VK_SPACE) || keyDown(VK_UP) || keyDown('W');
            if (down != menuHolding) {
                menuHolding = down;
                if (down) originalPush(player, 1);
                else originalRelease(player, 1);
            }
        }
        originalMenuUpdate(layer, dt);
    }

    void addObject(void* layer, void* object) {
        if (!object) return;
        if (layer != coinLayer) {
            coinLayer = layer;
            coins.clear();
        }
        const int id = field<int>(object, objectIdOffset);
        if (id == secretCoin || id == userCoin) coins.push_back(object);
        mio::viewObject(layer, object);
        mio::detailsAddObject(object);
        addObjectTail(layer, object);
    }

    void takeCoin(void* layer, void* coin) {
        void** table = *static_cast<void***>(coin);
        reinterpret_cast<Trigger>(table[0x478 / 8])(coin, layer, field<int>(field<void*>(layer, player1Offset), uniqueIdOffset), 0);
        reinterpret_cast<Activate>(table[0x538 / 8])(coin, 0);
        at<ObjectAction>(0x31D460)(layer, coin);
        at<ObjectAction>(0x31D670)(layer, coin);
        if (!at<HasCoin>(0x31DC20)(layer, coin)) at<ObjectAction>(0x31D580)(layer, coin);
    }

}

namespace mio {

    void levelStart() {
        mio::log("abriendo nivel");
        inLevel = true;
        coinLayer = nullptr;
        coins.clear();
        pauseHidden = false;
        viewClear();
        labelStart();
        macroStart();
        trajectoryClear();
        precisionClear();
    }

    void levelReset() {
        viewReset();
        labelReset();
        macroReset();
        playerDead = false;
        frozenFrames = respawnLagFix ? respawnLagFrames : 0;
        finished = false;
        killed = false;
        coinsTaken = false;
        clicking = false;
        clickTimer = 0;
        pendingJump[0] = pendingJump[1] = nullptr;
    }

    void levelStep(void* layer) {
        inLevel = true;
        trajectoryLayer(layer);
        labelStep(layer);
        if (cheating()) attemptCheated = true;
        if (field<uint8_t>(layer, completedOffset) || field<uint8_t>(layer, endingOffset)) return;

        if (autoPickupCoins && !coinsTaken && layer == coinLayer) {
            coinsTaken = true;
            for (void* coin : coins) takeCoin(layer, coin);
        }

        if (!autoClicker && clicking) {
            clicking = false;
            clickTimer = 0;
            originalHandleButton(layer, 0, 1, 1);
            originalHandleButton(layer, 0, 1, 0);
        }
        const bool mirrored = dualClicks;
        if (wasMirrored && !mirrored) originalHandleButton(layer, 0, 1, 0);
        wasMirrored = mirrored;
        void* hud = field<void*>(layer, interfaceOffset);
        if (hud && hidePauseButton != pauseHidden) {
            pauseHidden = hidePauseButton;
            if (void* button = field<void*>(hud, pauseButtonOffset)) setVisibleNode(button, !pauseHidden);
        }

        if (autoClicker) {
            ++clickTimer;
            const int limit = clicking ? clickReleaseSteps : clickHoldSteps;
            if (clickTimer >= limit) {
                clickTimer = 0;
                clicking = !clicking;
                if (clickPlayer1) originalHandleButton(layer, clicking, 1, 1);
                if (clickPlayer2) originalHandleButton(layer, clicking, 1, 0);
            }
        }

        const bool platformer = field<uint8_t>(layer, platformerOffset) != 0;
        viewStep(layer, platformer ? 0.f : at<Percent>(0x512300)(layer));
        if (autoKill && !killed &&
            ((autoKillByPercent && !platformer && at<Percent>(0x512300)(layer) >= autoKillPercent) ||
             (autoKillByTime && field<double>(layer, 0x3D0) >= autoKillTime))) {
            killed = true;
            forcedDeath = true;
            at<Destroy>(0x512390)(layer, field<void*>(layer, player1Offset), nullptr);
            forcedDeath = false;
            return;
        }

        if (instantComplete && !finished) {
            finished = true;
            if (platformer) {
                const float point[2] = {0.f, 105.f};
                at<PlatformerEnd>(0x50ACE0)(layer, point, 1);
            } else {
                const float point[2] = {2.f, 2.f};
                at<EndAnimation>(0x50A2A0)(layer, point);
            }
        }
    }

    void confirmExit(bool accepted) {
        exitAsked = false;
        void* layer = quitLayer;
        quitLayer = nullptr;
        if (!accepted || !layer) return;
        quitAccepted = true;
        quit(layer, nullptr);
        quitAccepted = false;
    }

    void installCheats(Report report) {
        const uint8_t button[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("clics dobles", hook(0x33C5B0, button, &handleButton, originalHandleButton));

        const uint8_t push[] = {0x40, 0x53, 0x57, 0x48, 0x83, 0xEC, 0x28};
        report("salto infinito al pulsar", hook(0x4F6200, push, &pushButton, originalPush));

        const uint8_t release[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("shipcopter", hook(0x4F64C0, release, &releaseButton, originalRelease));

        const uint8_t jump[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        report("salto infinito", hook(0x4E9B80, jump, &updateJump, originalUpdateJump));

        const uint8_t frame[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        report("avance por pasos", hook(0x3406D0, frame, &update, originalUpdate));

        const uint8_t pause[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("pausa al completar", hook(0x51A370, pause, &pauseGame, originalPauseGame));

        const uint8_t exitStart[] = {0x48, 0x89, 0x54, 0x24, 0x10};
        report("confirmar salida", hook(0x4DB760, exitStart, &quit, originalQuit));

        const uint8_t tryStart[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0x30};
        report("menu jugable, salto automatico", hook(0x470570, tryStart, &tryJump, originalTryJump));

        const uint8_t menu[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("menu jugable", hook(0x470860, menu, &menuUpdate, originalMenuUpdate));

        const uint8_t add[] = {0x48, 0x85, 0xD2, 0x0F, 0x84, 0xDB, 0x0D, 0x00, 0x00};
        report("lista de objetos", hookNullChecked(0x50C690, add, &addObject, addObjectTail));
    }

}
