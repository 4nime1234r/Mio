#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <vector>
#include "secciones/trayectoria.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"
#include "secciones/vista.hpp"
#include "secciones/precision.hpp"

namespace {

    using Camera = void (*)(void* layer, float dt);
    using Collisions = int (*)(void* layer, void* player, float dt, uint8_t ignoreDamage);
    using CheckObjects = void (*)(void* layer, void* player, void* list, int count, float dt);
    using Create = void* (*)(int cube, int ship, void* layer, void* parent, uint8_t playLayer);
    using Copy = void (*)(void* target, void* source);
    using Button = uintptr_t (*)(void* player, int button);
    using Point = void (*)(void* streak, void* point);
    using Spider = void (*)(void* player, uintptr_t from, uintptr_t to);
    using GameEvent = void (*)(void* layer, uintptr_t event, uintptr_t first, uintptr_t second);
    using Update = void (*)(void* player, float dt);
    using Position = const float* (*)(void* object);
    using AddChild = void (*)(void* parent, void* child, int order);
    using SetVisible = void (*)(void* node, bool visible);
    using ToWorld = float* (*)(void* node, float* result, const float* point);
    using Director = void* (*)();
    using WinSize = float* (*)(void* director, float* result);

    struct List {
        void** first;
        void** last;
        void** capacity;
    };

    using Toggle = void (*)(void* player, uint8_t enabled, uint8_t noEffects);
    using SetSpeed = void (*)(void* player, float speed, uint8_t noEffects);
    using Propel = void (*)(void* player, float force, int type, uint8_t flag, void* object);
    using PadBoost = void (*)(void* player, float force, uint8_t flag, int type);
    using Ring = void (*)(void* player, void* ring, uint8_t flag);
    using ClearTouched = void (*)(void* map);
    using Rect = const float* (*)(void* object);
    using SizedRect = float* (*)(void* object, float* result, float width, float height);

    Camera originalCamera;
    Collisions originalCollisions;
    CheckObjects originalCheckObjects;
    Point originalPoint;
    Spider originalSpider;
    GameEvent originalEvent;

    constexpr uintptr_t player1Offset = 0xDB8;
    constexpr uintptr_t player2Offset = 0xDC0;
    constexpr uintptr_t dualOffset = 0x422;
    constexpr uintptr_t objectLayerOffset = 0x10C8;
    constexpr uintptr_t typeOffset = 0x3A0;
    constexpr uintptr_t uniqueIdOffset = 0x39C;
    constexpr uintptr_t holdingOffset = 0x98D;
    constexpr uintptr_t onGroundOffset = 0x9C9;
    constexpr uintptr_t gravityOffset = 0x9F8;

    void* levelLayer = nullptr;
    void* simulated[2] = {};
    bool simulating = false;
    bool dead = false;
    float stepDt = 0.f;
    std::vector<mio::Segment> segments;
    std::vector<void*> filtered;
    std::vector<void*> specials;
    std::vector<void*> used;

    constexpr uintptr_t objectIdOffset = 0x40C;
    constexpr uintptr_t objectFlagOffset = 0x41C;
    constexpr uintptr_t touchedRingsOffset = 0x850;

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

    template <class Function>
    Function method(void* object, uintptr_t offset) {
        return reinterpret_cast<Function>((*static_cast<void***>(object))[offset / sizeof(void*)]);
    }

    template <class Function>
    Function cocos(const char* name) {
        return reinterpret_cast<Function>(mio::cocosSymbol(name));
    }

    void* createPlayer(void* layer) {
        void* parent = field<void*>(layer, objectLayerOffset);
        if (!parent) return nullptr;
        void* player = at<Create>(0x4E4940)(1, 1, layer, parent, 1);
        if (!player) return nullptr;
        method<AddChild>(parent, 0x1C8)(parent, player, 0x3B);
        static const auto setVisible = cocos<SetVisible>("?setVisible@CCNode@cocos2d@@UEAAX_N@Z");
        if (setVisible) setVisible(player, false);
        static int nextId = 90;
        field<int>(player, uniqueIdOffset) = nextId++;
        mio::log("trayectoria: jugador de simulacion creado");
        return player;
    }

    void toScreen(void* node, const float* world, const float* window, float& x, float& y) {
        static const auto toWorld = cocos<ToWorld>("?convertToWorldSpace@CCNode@cocos2d@@QEAA?AVCCPoint@2@AEBV32@@Z");
        float out[2]{};
        toWorld(node, out, world);
        x = out[0] / window[0];
        y = 1.f - out[1] / window[1];
    }

    float speedFor(int id) {
        switch (id) {
            case 200: return 0.7f;
            case 201: return 0.9f;
            case 202: return 1.1f;
            case 203: return 1.3f;
            case 1334: return 1.6f;
            default: return 0.f;
        }
    }

    bool isRing(int type) {
        return type == 11 || type == 12 || type == 13 || type == 29 || type == 32 || type == 35 || type == 37 ||
               type == 38 || type == 43;
    }

    bool isSpecial(void* object) {
        const int type = field<int>(object, typeOffset);
        if (isRing(type) || speedFor(field<int>(object, objectIdOffset)) > 0.f) return true;
        return type == 3 || type == 4 || type == 5 || type == 6 || type == 8 || type == 9 || type == 10 || type == 16 ||
               type == 17 || type == 18 || type == 19 || type == 26 || type == 27 || type == 33 || type == 34 ||
               type == 41 || type == 42;
    }

    float constant(uintptr_t rva) {
        return *reinterpret_cast<const float*>(game() + rva);
    }

    float padForce(void* player, int type) {
        const bool ship = field<uint8_t>(player, 0x9C1) != 0;
        const bool ufo = field<uint8_t>(player, 0x9C2) != 0;
        const bool ball = field<uint8_t>(player, 0x9C3) != 0;
        const bool spider = field<uint8_t>(player, 0x9C6) != 0;
        const bool mini = field<float>(player, gravityOffset + 0) < 1.f;
        if (type == 9) return constant(ship ? 0x834EC0 : ufo ? 0x834EDC : ball || spider ? 0x834FAC : 0x834F94);
        if (type == 34) {
            if (ship) return constant(mini ? 0x83504C : 0x834F88);
            if (ufo) return constant(mini ? 0x835068 : 0x834F64);
            return constant(0x8350E8);
        }
        return constant(0x835080);
    }

    void changeMode(void* player, int type) {
        at<void (*)(void*, int)>(0x4FA150)(player, type);
        uintptr_t rva = 0;
        if (type == 5) rva = 0x4F8790;
        else if (type == 19) rva = 0x4F8AD0;
        else if (type == 16) rva = 0x4F9840;
        else if (type == 26) rva = 0x4F9230;
        else if (type == 27) rva = 0x4F99D0;
        else if (type == 33) rva = 0x4F9D80;
        else if (type == 41) rva = 0x4F8DD0;
        if (rva) at<Toggle>(rva)(player, 1, 0);
    }

    void interact(void* player, void* object, bool hold) {
        const int type = field<int>(object, typeOffset);
        const uint8_t flag = field<uint8_t>(object, objectFlagOffset);
        const bool upside = field<uint8_t>(player, 0x9C7) != 0;
        if (isRing(type)) {
            if (hold) at<Ring>(0x4F6F50)(player, object, 0);
            return;
        }
        if (std::find(used.begin(), used.end(), object) != used.end()) return;
        used.push_back(object);

        const float speed = speedFor(field<int>(object, objectIdOffset));
        if (speed > 0.f) at<SetSpeed>(0x4FF370)(player, speed, 0);
        else if (type == 3) at<Toggle>(0x4F8440)(player, 1, 1);
        else if (type == 4) at<Toggle>(0x4F8440)(player, 0, 1);
        else if (type == 42) at<Toggle>(0x4F8440)(player, upside ? 0 : 1, 1);
        else if (type == 17) at<Toggle>(0x4FECB0)(player, 0, 0);
        else if (type == 18) at<Toggle>(0x4FECB0)(player, 1, 0);
        else if (type == 8 || type == 9 || type == 34)
            at<Propel>(0x4FDAE0)(player, padForce(player, type), type, flag, object);
        else if (type == 10) {
            at<PadBoost>(0x4FDC90)(player, constant(0x834FE8), flag, 10);
            at<Toggle>(0x4F8440)(player, upside ? 0 : 1, 1);
        } else changeMode(player, type);
    }

    void touch(void* player, bool hold) {
        const float* rect = method<Rect>(player, 0x4A0)(player);
        const float left = rect[0], bottom = rect[1], right = rect[0] + rect[2], top = rect[1] + rect[3];
        for (void* object : specials) {
            const float x = method<Position>(object, 0xC8)(object)[0];
            if (x < left - 90.f || x > right + 90.f) continue;
            const float* other = method<Rect>(object, 0x4A0)(object);
            if (other[0] > right || other[0] + other[2] < left || other[1] > top || other[1] + other[3] < bottom) continue;
            interact(player, object, hold);
        }
    }

    void box(void* node, const float* rect, const float* window, bool green) {
        const float corners[4][2] = {{rect[0], rect[1]}, {rect[0] + rect[2], rect[1]},
                                     {rect[0] + rect[2], rect[1] + rect[3]}, {rect[0], rect[1] + rect[3]}};
        float x[4]{}, y[4]{};
        for (int index = 0; index < 4; ++index) toScreen(node, corners[index], window, x[index], y[index]);
        for (int index = 0; index < 4; ++index) {
            const int next = (index + 1) % 4;
            segments.push_back({x[index], y[index], x[next], y[next], green});
        }
    }

    void drawBoxes(void* node, void* player, const float* window) {
        box(node, method<Rect>(player, 0x4A0)(player), window, false);
        float inner[4]{};
        method<SizedRect>(player, 0x498)(player, inner, 0.25f, 0.25f);
        box(node, inner, window, true);
    }

    void run(void* layer, void* player, void* source, bool hold, const float* window) {
        void* node = field<void*>(layer, objectLayerOffset);
        at<Copy>(0x4FEA30)(player, source);
        field<float>(player, gravityOffset) = field<float>(source, gravityOffset);
        field<uint8_t>(player, onGroundOffset) = field<uint8_t>(source, onGroundOffset);
        at<ClearTouched>(0x3EB60)(static_cast<char*>(player) + touchedRingsOffset);
        for (const uintptr_t offset : {uintptr_t{0x991}, uintptr_t{0x992}, uintptr_t{0x993}})
            field<uint8_t>(player, offset) = field<uint8_t>(source, offset);
        used.clear();
        const bool held = field<uint8_t>(source, holdingOffset) != 0;
        if (hold && !held) at<Button>(0x4F6200)(player, 1);
        if (!hold && held) at<Button>(0x4F64C0)(player, 1);
        dead = false;

        const int steps = mio::trajectorySteps;
        float previousX = 0.f, previousY = 0.f;
        toScreen(node, method<Position>(player, 0xC8)(player), window, previousX, previousY);
        for (int step = 0; step < steps; ++step) {
            originalCollisions(layer, player, stepDt, 0);
            if (dead) break;
            method<Update>(player, 0x20)(player, stepDt);
            touch(player, hold);
            float x = 0.f, y = 0.f;
            toScreen(node, method<Position>(player, 0xC8)(player), window, x, y);
            segments.push_back({previousX, previousY, x, y, hold});
            previousX = x;
            previousY = y;
        }
        drawBoxes(node, player, window);
    }

    void simulate(void* layer) {
        static const auto director = cocos<Director>("?sharedDirector@CCDirector@cocos2d@@SAPEAV12@XZ");
        static const auto winSize = cocos<WinSize>("?getWinSize@CCDirector@cocos2d@@QEAA?AVCCSize@2@XZ");
        float window[2]{};
        winSize(director(), window);
        if (window[0] <= 0.f || window[1] <= 0.f) return;

        const int count = field<uint8_t>(layer, dualOffset) ? 2 : 1;
        const uintptr_t offsets[2] = {player1Offset, player2Offset};
        specials.clear();
        for (void* object : mio::levelObjects())
            if (isSpecial(object)) specials.push_back(object);
        simulating = true;
        for (int index = 0; index < count; ++index) {
            void* source = field<void*>(layer, offsets[index]);
            if (!source) continue;
            for (int path = 0; path < 2; ++path) {
                if (!simulated[path]) simulated[path] = createPlayer(layer);
                if (simulated[path]) run(layer, simulated[path], source, path == 0, window);
            }
        }
        simulating = false;
    }

    bool guardedSimulate(void* layer) {
        __try {
            simulate(layer);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            simulating = false;
            return false;
        }
    }

    void camera(void* layer, float dt) {
        if (mio::showTrajectory && layer == levelLayer && stepDt > 0.f && !simulating) {
            segments.clear();
            if (!guardedSimulate(layer)) {
                mio::showTrajectory = false;
                segments.clear();
                mio::log("ERROR trayectoria: fallo la simulacion, opcion desactivada");
            }
        } else if (!mio::showTrajectory) {
            segments.clear();
        }
        originalCamera(layer, dt);
    }

    int collisions(void* layer, void* player, float dt, uint8_t ignoreDamage) {
        if (simulating) return originalCollisions(layer, player, dt, ignoreDamage);
        if (mio::stepScale() == 1.f && layer == levelLayer && player == field<void*>(layer, player1Offset)) stepDt = dt;
        return originalCollisions(layer, player, dt * mio::stepScale(), ignoreDamage);
    }

    void checkObjects(void* layer, void* player, void* list, int count, float dt) {
        if (!simulating) {
            originalCheckObjects(layer, player, list, count, dt);
            return;
        }
        void** objects = static_cast<List*>(list)->first;
        filtered.clear();
        for (int index = 0; index < count; ++index) {
            const int type = field<int>(objects[index], typeOffset);
            if (type == 0 || type == 2 || type == 0x2F || type == 25) filtered.push_back(objects[index]);
        }
        const int size = static_cast<int>(filtered.size());
        List copy{filtered.data(), filtered.data() + size, filtered.data() + size};
        originalCheckObjects(layer, player, &copy, size, dt);
    }

    void addPoint(void* streak, void* point) {
        if (!simulating) originalPoint(streak, point);
    }

    void spiderEffect(void* player, uintptr_t from, uintptr_t to) {
        if (simulating) return;
        bool& effects = *reinterpret_cast<bool*>(static_cast<char*>(player) + 2028);
        const bool previous = effects;
        if (mio::noSpiderDash) effects = false;
        originalSpider(player, from, to);
        effects = previous;
    }

    void gameEvent(void* layer, uintptr_t event, uintptr_t first, uintptr_t second) {
        if (!simulating) originalEvent(layer, event, first, second);
    }

}

namespace mio {

    void trajectoryLayer(void* layer) {
        levelLayer = layer;
    }

    void trajectoryClear() {
        levelLayer = nullptr;
        simulated[0] = simulated[1] = nullptr;
        stepDt = 0.f;
        segments.clear();
    }

    bool trajectoryPlayer(void* player) {
        if (!simulating || (player != simulated[0] && player != simulated[1])) return false;
        dead = true;
        return true;
    }

    bool isSimulating() {
        return simulating;
    }

    const std::vector<Segment>& trajectory() {
        return segments;
    }

    void installTrajectory(Report report) {
        const uint8_t cameraStart[] = {0x48, 0x8B, 0xC4, 0xF3, 0x0F, 0x11, 0x48, 0x10};
        report("trayectoria: camara", hook(0x345C60, cameraStart, &camera, originalCamera));

        const uint8_t collisionStart[] = {0x48, 0x8B, 0xC4, 0x44, 0x88, 0x48, 0x20};
        report("trayectoria: colisiones", hook(0x31AAE0, collisionStart, &collisions, originalCollisions));

        const uint8_t objectStart[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08};
        report("trayectoria: objetos", hook(0x31BCE0, objectStart, &checkObjects, originalCheckObjects));

        const uint8_t pointStart[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("trayectoria: estela", hook(0x3C0710, pointStart, &addPoint, originalPoint));
        report("trayectoria: efecto de arana", hook(0x4F3370, pointStart, &spiderEffect, originalSpider));

        const uint8_t eventStart[] = {0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x10};
        report("trayectoria: eventos", hook(0x33AC80, eventStart, &gameEvent, originalEvent));
    }

}
