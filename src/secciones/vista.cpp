#include <windows.h>
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <deque>
#include <cstdio>
#include <vector>
#include "secciones/vista.hpp"
#include "secciones/nivel.hpp"
#include "secciones/practica.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

namespace {

    using ObjectRect = float* (*)(void* object, float* result, float width, float height);
    using CachedRect = const float* (*)(void* object);
    using Position = const float* (*)(void* object);
    using Parent = void* (*)(void* node);
    using ToWorld = float* (*)(void* node, float* result, const float* point);
    using Director = void* (*)();
    using WinSize = float* (*)(void* director, float* result);
    using ResetLevel = void (*)(void* layer);

    using Visibility = void (*)(void* layer, float dt);
    using SetVisible = void (*)(void* node, bool visible);

    ObjectRect originalObjectRect;
    Visibility originalVisibility;

    constexpr uintptr_t typeOffset = 0x3A0;
    constexpr uintptr_t radiusOffset = 0x38C;
    constexpr uintptr_t player1Offset = 0xDB8;
    constexpr uintptr_t player2Offset = 0xDC0;
    constexpr uintptr_t startPosOffset = 0x3270;
    constexpr uintptr_t startPosArrayOffset = 0x3278;
    constexpr uintptr_t testModeOffset = 0x3328;
    constexpr int solidType = 0;
    constexpr int hazardType = 2;
    constexpr int animatedHazardType = 0x2F;
    constexpr int decorationType = 7;

    std::vector<void*> objects;
    std::vector<void*> hidden;
    float appliedSolid = 1.f;
    float appliedHazard = 1.f;
    constexpr uintptr_t rectDirtyOffset = 0x368;
    std::vector<mio::Shape> shapes;
    void* objectLayer = nullptr;
    void* activeLayer = nullptr;
    int startPosIndex = -1;
    int startPosCount = 0;
    int pendingSwitch = 0;
    ULONGLONG switchDue = 0;
    ULONGLONG changedAt = 0;
    void* culprit = nullptr;
    bool editorSeen = false;
    std::vector<void*> editorObjects;
    struct Trace {
        float outer[4];
        float inner[4];
    };
    std::deque<Trace> traces;
    constexpr uintptr_t passableOffset = 0x515;
    constexpr uintptr_t boxOffset = 0x2E0;
    constexpr uintptr_t disabledOffset = 0x28E;
    constexpr uintptr_t touchOffset = 0x5D0;
    constexpr uintptr_t slopeOffset = 0x444;
    constexpr uintptr_t identifierOffset = 0x40C;
    constexpr uintptr_t cornersOffset = 0x140;
    constexpr uintptr_t settingsOffset = 0x740;
    constexpr uintptr_t resetCameraOffset = 0x1C0;
    constexpr int slopeType = 25;
    constexpr int modifierType = 20;
    constexpr int collisionType = 39;
    bool stepped = false;
    bool previousDown = false;
    bool nextDown = false;
    bool deafened = false;
    bool switched = false;
    void* switchedLayer = nullptr;
    ULONGLONG lastShapes = 0;

    uint8_t* game() {
        return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    }

    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    template <class Function>
    Function cocos(const char* name) {
        return reinterpret_cast<Function>(mio::cocosSymbol(name));
    }

    template <class Function>
    Function method(void* object, uintptr_t offset) {
        return reinterpret_cast<Function>((*static_cast<void***>(object))[offset / sizeof(void*)]);
    }

    bool keyDown(int key) {
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        return process == GetCurrentProcessId() && (GetAsyncKeyState(key) & 0x8000);
    }

    struct Point {
        float x;
        float y;
    };
    struct Tint {
        uint8_t r;
        uint8_t g;
        uint8_t b;
    };
    constexpr int labelTag = 0x4D100;
    constexpr int arrowTag = 0x4D101;
    bool arrowsReady = false;
    float arrowSpot[2][2]{};
    float arrowReach[2]{};

    void* face(void* object, const char* table) {
        const auto wanted = reinterpret_cast<void*>(mio::cocosSymbol(table));
        if (!wanted) return nullptr;
        for (uintptr_t offset = 0; offset < 0x400; offset += sizeof(void*))
            if (field<void*>(object, offset) == wanted) return static_cast<char*>(object) + offset;
        return nullptr;
    }

    void updateStartPosHud(void* layer) {
        static const auto child = cocos<void* (*)(void*, int)>("?getChildByTag@CCNode@cocos2d@@UEAAPEAV12@H@Z");
        static const auto attach = cocos<void (*)(void*, void*, int, int)>("?addChild@CCNode@cocos2d@@UEAAXPEAV12@HH@Z");
        static const auto label = cocos<void* (*)(const char*, const char*)>("?create@CCLabelBMFont@cocos2d@@SAPEAV12@PEBD0@Z");
        static const auto sprite = cocos<void* (*)(const char*)>("?createWithSpriteFrameName@CCSprite@cocos2d@@SAPEAV12@PEBD@Z");
        static const auto write = cocos<void (*)(void*, const char*)>("?setString@CCLabelBMFont@cocos2d@@UEAAXPEBD@Z");
        static const auto move = cocos<void (*)(void*, const Point&)>("?setPosition@CCNode@cocos2d@@UEAAXAEBVCCPoint@2@@Z");
        static const auto resize = cocos<void (*)(void*, float)>("?setScale@CCNode@cocos2d@@UEAAXM@Z");
        static const auto show = cocos<SetVisible>("?setVisible@CCNode@cocos2d@@UEAAX_N@Z");
        static const auto flip = cocos<void (*)(void*, bool)>("?setFlipX@CCSprite@cocos2d@@QEAAX_N@Z");
        static const auto labelAlpha = cocos<void (*)(void*, uint8_t)>("?setOpacity@CCLabelBMFont@cocos2d@@UEAAXE@Z");
        static const auto spriteAlpha = cocos<void (*)(void*, uint8_t)>("?setOpacity@CCSprite@cocos2d@@UEAAXE@Z");
        static const auto labelTint = cocos<void (*)(void*, const Tint&)>("?setColor@CCLabelBMFont@cocos2d@@UEAAXAEBU_ccColor3B@2@@Z");
        static const auto spriteTint = cocos<void (*)(void*, const Tint&)>("?setColor@CCSprite@cocos2d@@UEAAXAEBU_ccColor3B@2@@Z");
        static const auto director = cocos<Director>("?sharedDirector@CCDirector@cocos2d@@SAPEAV12@XZ");
        static const auto winSize = cocos<WinSize>("?getWinSize@CCDirector@cocos2d@@QEAA?AVCCSize@2@XZ");
        arrowsReady = false;
        if (!child || !attach || !label || !sprite || !write || !move || !resize || !show || !flip || !labelAlpha ||
            !spriteAlpha || !labelTint || !spriteTint || !director || !winSize)
            return;

        const bool wanted = mio::startPosSwitcher && startPosCount > 0;
        const bool text = wanted && mio::switcherLabel;
        const bool arrows = wanted && mio::startButtons;
        void* title = child(layer, labelTag);
        if (!title) {
            if (!wanted) return;
            title = label("0/0", "bigFont.fnt");
            if (!title) return;
            attach(layer, title, 1000, labelTag);
        }
        void* sides[2]{};
        for (int side = 0; side < 2; ++side) {
            sides[side] = child(layer, arrowTag + side);
            if (sides[side]) continue;
            sides[side] = sprite("GJ_arrow_02_001.png");
            if (!sides[side]) return;
            flip(sides[side], side == 1);
            attach(layer, sides[side], 1000, arrowTag + side);
        }

        float window[2]{};
        winSize(director(), window);
        if (window[0] <= 0.f || window[1] <= 0.f) return;
        const float size = 0.7f * mio::startLabelScale;
        const float faded = std::clamp((mio::startPosChangedAgo() - 3.f) / 0.5f, 0.f, 1.f);
        const float rest = 1.f - faded * (1.f - mio::startLabelFade);
        const auto byte = [](float value) { return static_cast<uint8_t>(std::clamp(value, 0.f, 1.f) * 255.f); };
        const uint8_t opacity = byte(mio::startLabelAlpha * rest);
        const Tint tint{byte(mio::startLabelColor[0]), byte(mio::startLabelColor[1]), byte(mio::startLabelColor[2])};
        const float height = 30.f * size;

        char value[64]{};
        std::snprintf(value, sizeof(value), "%d/%d", startPosIndex + 1, startPosCount);
        void* words = face(title, "??_7CCLabelBMFont@cocos2d@@6BCCLabelProtocol@1@@");
        void* paint = face(title, "??_7CCLabelBMFont@cocos2d@@6BCCRGBAProtocol@1@@");
        if (!words || !paint) return;
        write(words, value);
        move(title, {window[0] * 0.5f, height});
        resize(title, size);
        labelTint(paint, tint);
        labelAlpha(paint, opacity);
        show(title, text);

        for (int side = 0; side < 2; ++side) {
            const float x = window[0] * 0.5f + (side ? 1.f : -1.f) * 65.f * size;
            move(sides[side], {x, height});
            resize(sides[side], size);
            if (void* shade = face(sides[side], "??_7CCSprite@cocos2d@@6BCCRGBAProtocol@1@@")) {
                spriteTint(shade, tint);
                spriteAlpha(shade, opacity);
            }
            show(sides[side], arrows);
            arrowSpot[side][0] = x / window[0];
            arrowSpot[side][1] = 1.f - height / window[1];
        }
        arrowReach[0] = 24.f * size / window[0];
        arrowReach[1] = 34.f * size / window[1];
        arrowsReady = arrows;
    }

    float* objectRect(void* object, float* result, float width, float height) {
        if (mio::hitboxMultiplier) {
            const int type = field<int>(object, typeOffset);
            float scale = 1.f;
            if (type == solidType) scale = mio::hitboxSolid;
            else if (type == hazardType || type == animatedHazardType) scale = mio::hitboxHazard;
            width *= scale;
            height *= scale;
        }
        return originalObjectRect(object, result, width, height);
    }

    int visibleSlot() {
        static const int slot = [] {
            auto table = reinterpret_cast<void**>(mio::cocosSymbol("??_7CCNode@cocos2d@@6B@"));
            auto target = reinterpret_cast<void*>(mio::cocosSymbol("?setVisible@CCNode@cocos2d@@UEAAX_N@Z"));
            if (table && target)
                for (int index = 0; index < 256; ++index)
                    if (table[index] == target) return index;
            return -1;
        }();
        return slot;
    }

    void updateVisibility(void* layer, float dt) {
        originalVisibility(layer, dt);
        if (!mio::layoutMode || layer != objectLayer || visibleSlot() < 0) return;
        for (void* object : objects) {
            if (field<int>(object, typeOffset) != decorationType) continue;
            method<SetVisible>(object, visibleSlot() * sizeof(void*))(object, false);
            if (std::find(hidden.begin(), hidden.end(), object) == hidden.end()) hidden.push_back(object);
        }
    }

    void sendDeafen() {
        INPUT inputs[6]{};
        const WORD keys[3] = {VK_CONTROL, VK_SHIFT, 'D'};
        for (int index = 0; index < 3; ++index) {
            inputs[index].type = INPUT_KEYBOARD;
            inputs[index].ki.wVk = keys[index];
            inputs[5 - index] = inputs[index];
            inputs[5 - index].ki.dwFlags = KEYEVENTF_KEYUP;
        }
        SendInput(6, inputs, sizeof(INPUT));
    }

    void undeafen() {
        if (!deafened) return;
        deafened = false;
        sendDeafen();
    }

    void restoreVisuals(void* layer) {
        if (layer != objectLayer) return;
        if (!mio::layoutMode && !hidden.empty() && visibleSlot() >= 0) {
            for (void* object : hidden) method<SetVisible>(object, visibleSlot() * sizeof(void*))(object, true);
            mio::log("modo layout desactivado: decoracion visible de nuevo");
            hidden.clear();
        }
        const float solid = mio::hitboxMultiplier ? mio::hitboxSolid : 1.f;
        const float hazard = mio::hitboxMultiplier ? mio::hitboxHazard : 1.f;
        if (solid != appliedSolid || hazard != appliedHazard) {
            appliedSolid = solid;
            appliedHazard = hazard;
            for (void* object : objects) field<uint8_t>(object, rectDirtyOffset) = 1;
        }
    }

    constexpr uintptr_t sectionsOffset = 0x36B0;
    constexpr uintptr_t sectionSizesOffset = 0x3758;
    constexpr uintptr_t looseOffset = 0x36E0;
    constexpr uintptr_t looseCountOffset = 0x36F8;
    constexpr uintptr_t sectionFactorOffset = 0x37A0;

    template <class T>
    struct Array {
        T* first;
        T* last;
        int size() const {
            return static_cast<int>(last - first);
        }
    };

    template <class Visit>
    void nearObjects(void* layer, const float* low, const float* high, const Visit& visit) {
        const auto& columns = field<Array<Array<Array<void*>*>*>>(layer, sectionsOffset);
        const auto& sizes = field<Array<Array<int>*>>(layer, sectionSizesOffset);
        const float factorX = field<float>(layer, sectionFactorOffset);
        const float factorY = field<float>(layer, sectionFactorOffset + sizeof(float));
        const auto index = [](float value, int limit) {
            return static_cast<int>(std::clamp(value, 0.f, static_cast<float>(limit)));
        };
        const int width = (std::min)(columns.size(), sizes.size());
        const int left = index(low[0] * factorX - 1.f, width);
        const int right = index(high[0] * factorX + 1.f, width - 1);
        for (int x = left; x <= right; ++x) {
            const auto* column = columns.first[x];
            const auto* counts = sizes.first[x];
            if (!column || !counts) continue;
            const int height = (std::min)(column->size(), counts->size());
            const int bottom = index(low[1] * factorY - 1.f, height);
            const int top = index(high[1] * factorY + 1.f, height - 1);
            for (int y = bottom; y <= top; ++y) {
                const auto* cell = column->first[y];
                if (!cell) continue;
                for (int item = 0; item < counts->first[y]; ++item)
                    if (void* object = cell->first[item]) visit(object);
            }
        }
        void** loose = field<void**>(layer, looseOffset);
        for (int item = 0; item < field<int>(layer, looseCountOffset); ++item)
            if (loose[item]) visit(loose[item]);
    }

    void collectShapes(void* layer, const std::vector<void*>* list) {
        static const auto parent = cocos<Parent>("?getParent@CCNode@cocos2d@@UEAAPEAV12@XZ");
        static const auto toWorld = cocos<ToWorld>("?convertToWorldSpace@CCNode@cocos2d@@QEAA?AVCCPoint@2@AEBV32@@Z");
        static const auto director = cocos<Director>("?sharedDirector@CCDirector@cocos2d@@SAPEAV12@XZ");
        static const auto winSize = cocos<WinSize>("?getWinSize@CCDirector@cocos2d@@QEAA?AVCCSize@2@XZ");
        if (!parent || !toWorld || !director || !winSize) return;

        void* first = field<void*>(layer, player1Offset);
        if (!first) return;
        void* node = parent(first);
        if (!node) return;
        float window[2]{};
        winSize(director(), window);
        if (window[0] <= 0.f || window[1] <= 0.f) return;

        shapes.clear();
        constexpr float span = 1000.f;
        const float samples[3][2] = {{0.f, 0.f}, {span, 0.f}, {0.f, span}};
        float base[2]{}, alongX[2]{}, alongY[2]{};
        toWorld(node, base, samples[0]);
        toWorld(node, alongX, samples[1]);
        toWorld(node, alongY, samples[2]);
        const float matrix[4] = {(alongX[0] - base[0]) / span, (alongX[1] - base[1]) / span, (alongY[0] - base[0]) / span,
                                 (alongY[1] - base[1]) / span};
        const auto world = [&](float x, float y, float* placed) {
            placed[0] = matrix[0] * x + matrix[2] * y + base[0];
            placed[1] = matrix[1] * x + matrix[3] * y + base[1];
        };
        const auto screen = [&](float x, float y, float& outX, float& outY) {
            float placed[2]{};
            world(x, y, placed);
            outX = placed[0] / window[0];
            outY = 1.f - placed[1] / window[1];
        };
        const auto box = [&](const float* rect, int kind, float radius) {
            mio::Shape shape{};
            screen(rect[0], rect[1] + rect[3], shape.left, shape.top);
            screen(rect[0] + rect[2], rect[1], shape.right, shape.bottom);
            if (radius > 0.f && rect[2] > 0.f) shape.radius = (shape.right - shape.left) / rect[2] * radius;
            shape.kind = kind;
            shapes.push_back(shape);
        };
        const auto polygon = [&](const float* points, int corners, int kind) {
            mio::Shape shape{};
            shape.kind = kind;
            shape.corners = corners;
            for (int index = 0; index < corners; ++index)
                screen(points[index * 2], points[index * 2 + 1], shape.points[index * 2], shape.points[index * 2 + 1]);
            shapes.push_back(shape);
        };
        const auto oriented = [&](void* object, int kind) {
            char* shape = static_cast<char*>(field<void*>(object, boxOffset));
            if (!shape) return false;
            polygon(reinterpret_cast<const float*>(shape + cornersOffset), 4, kind);
            return true;
        };
        const auto add = [&](void* object) {
            const int type = field<int>(object, typeOffset);
            if (type == decorationType || type == collisionType || field<uint8_t>(object, disabledOffset)) return;
            const bool solid = type == solidType || type == slopeType;
            const bool hazard = type == hazardType || type == animatedHazardType;
            int kind = solid ? 0 : hazard ? 1 : 2;
            if (solid && mio::boxPassable && field<uint8_t>(object, passableOffset)) kind = 4;
            const int identifier = field<int>(object, identifierOffset);
            const bool speedPortal = (identifier >= 200 && identifier <= 203) || identifier == 1334;
            if (type == modifierType && !speedPortal) {
                if (!mio::boxTriggers || !field<uint8_t>(object, touchOffset)) return;
                kind = 5;
            }
            const float radius = hazard ? field<float>(object, radiusOffset) : 0.f;
            if (radius <= 0.f && !solid && oriented(object, kind)) return;
            const float* rect = method<CachedRect>(object, 0x4A0)(object);
            if (type == slopeType) {
                const float left = rect[0], bottom = rect[1], right = rect[0] + rect[2], top = rect[1] + rect[3];
                float points[6] = {left, bottom, left, top, right, bottom};
                const int direction = field<int>(object, slopeOffset);
                if (direction == 0 || direction == 7) points[2] = right, points[3] = top;
                else if (direction == 1 || direction == 5) points[0] = right, points[1] = top;
                else if (direction == 3 || direction == 6) points[4] = right, points[5] = top;
                polygon(points, 3, kind);
                return;
            }
            box(rect, kind, radius);
        };

        if (mio::boxOnlyDeath && mio::boxCulprit) {
            if (culprit) add(culprit);
        } else {
            const auto visit = [&](void* object) {
                const int type = field<int>(object, typeOffset);
                if (type == decorationType || type == collisionType) return;
                float placed[2]{};
                const float* origin = method<Position>(object, 0xC8)(object);
                world(origin[0], origin[1], placed);
                if (placed[0] < -window[0] * 0.25f || placed[0] > window[0] * 1.25f || placed[1] < -window[1] * 0.25f ||
                    placed[1] > window[1] * 1.25f)
                    return;
                add(object);
            };
            const float determinant = matrix[0] * matrix[3] - matrix[2] * matrix[1];
            if (list) {
                for (void* object : *list) visit(object);
            } else if (determinant != 0.f) {
                float low[2]{}, high[2]{};
                for (int corner = 0; corner < 4; ++corner) {
                    const float x = window[0] * (corner & 1 ? 1.25f : -0.25f) - base[0];
                    const float y = window[1] * (corner & 2 ? 1.25f : -0.25f) - base[1];
                    const float point[2] = {(matrix[3] * x - matrix[2] * y) / determinant,
                                            (matrix[0] * y - matrix[1] * x) / determinant};
                    for (int axis = 0; axis < 2; ++axis) {
                        low[axis] = corner ? (std::min)(low[axis], point[axis]) : point[axis];
                        high[axis] = corner ? (std::max)(high[axis], point[axis]) : point[axis];
                    }
                }
                nearObjects(layer, low, high, visit);
            }
        }

        const float* outer = method<CachedRect>(first, 0x4A0)(first);
        float inner[4]{};
        originalObjectRect(first, inner, 0.3f, 0.3f);
        if (mio::boxTrail) {
            Trace trace{};
            std::memcpy(trace.outer, outer, sizeof(trace.outer));
            std::memcpy(trace.inner, inner, sizeof(trace.inner));
            if (!mio::playerDead) traces.push_back(trace);
            while (traces.size() > static_cast<size_t>((std::max)(1, mio::boxTrailLength))) traces.pop_front();
            for (const Trace& past : traces) {
                box(past.outer, 3, 0.f);
                if (mio::boxInner) box(past.inner, 6, 0.f);
            }
        } else traces.clear();
        if (mio::boxRotated) oriented(first, 7);
        box(outer, 3, 0.f);
        if (mio::boxInner) box(inner, 6, 0.f);
    }

}

namespace mio {

    void viewObject(void* layer, void* object) {
        if (layer != objectLayer) {
            objectLayer = layer;
            objects.clear();
        }
        objects.push_back(object);
    }

    void restartAtStartPos(void* layer) {
        using Step = void (*)(void* layer, float delta);
        reinterpret_cast<ResetLevel>(game() + 0x518A50)(layer);
        const auto table = *reinterpret_cast<uintptr_t**>(layer);
        reinterpret_cast<Step>(table[0x430 / sizeof(uintptr_t)])(layer, 0.f);
        reinterpret_cast<Step>(game() + 0x345C60)(layer, 0.f);
        reinterpret_cast<ResetLevel>(game() + 0x505ED0)(layer);
        reinterpret_cast<ResetLevel>(game() + 0x51AED0)(layer);
    }

    void viewClear() {
        undeafen();
        objects.clear();
        hidden.clear();
        arrowsReady = false;
        switched = false;
        shapes.clear();
        traces.clear();
        culprit = nullptr;
        objectLayer = nullptr;
        activeLayer = nullptr;
        startPosIndex = -1;
        startPosCount = 0;
        pendingSwitch = 0;
        stepped = false;
    }

    void viewBeforeReset(void* layer) {
        if (layer == objectLayer) applyStartPos(layer, objects);
        traces.clear();
        culprit = nullptr;
        void* array = field<void*>(layer, startPosArrayOffset);
        if (!array || !startResetCamera || !startPosSwitcher) return;
        static const auto total = cocos<unsigned (*)(void*)>("?count@CCArray@cocos2d@@QEBAIXZ");
        static const auto item = cocos<void* (*)(void*, unsigned)>("?objectAtIndex@CCArray@cocos2d@@QEAAPEAVCCObject@2@I@Z");
        if (!total || !item) return;
        for (unsigned index = 0; index < total(array); ++index)
            if (void* settings = field<void*>(item(array, index), settingsOffset)) field<uint8_t>(settings, resetCameraOffset) = 1;
    }

    void viewReset() {
        undeafen();
    }

    const std::vector<void*>& levelObjects() {
        return objects;
    }

    void viewStep(void* layer, float percent) {
        activeLayer = layer;
        stepped = true;
        restoreVisuals(layer);
        updateStartPosHud(layer);
        if (autoDeafen && !deafened && percent >= deafenPercent) {
            deafened = true;
            sendDeafen();
        }
        const ULONGLONG now = GetTickCount64();
        if (showHitboxes && layer == objectLayer) {
            if (now - lastShapes >= 8) {
                lastShapes = now;
                collectShapes(layer, nullptr);
            }
        } else {
            shapes.clear();
        }
    }

    void viewFrame() {
        const int keys = switcherKeys;
        const bool previous = keyDown(keys == 1 ? VK_LEFT : keys == 2 ? 'Z' : 'Q');
        const bool next = keyDown(keys == 1 ? VK_RIGHT : keys == 2 ? 'X' : 'E');
        if (startPosSwitcher && !menuOpen) {
            const int move = (next && !nextDown ? 1 : 0) - (previous && !previousDown ? 1 : 0);
            if (move) {
                pendingSwitch += move;
                switchDue = GetTickCount64() + static_cast<ULONGLONG>((std::max)(0.f, startDelay) * 1000.f);
                changedAt = GetTickCount64();
            }
        }
        previousDown = previous;
        nextDown = next;

        if (!inLevel) {
            if (!editorSeen) shapes.clear();
            undeafen();
        }
        editorSeen = false;
        if (!stepped || !activeLayer) return;
        stepped = false;
        levelRevert(activeLayer);
        if (switched && !startPosSwitcher && activeLayer == switchedLayer) {
            switched = false;
            using Release = void (*)(void* object);
            static const auto drop = cocos<Release>("?release@CCObject@cocos2d@@QEAAXXZ");
            void*& chosen = field<void*>(activeLayer, startPosOffset);
            if (chosen && drop) drop(chosen);
            chosen = nullptr;
            field<uint8_t>(activeLayer, testModeOffset) = 0;
            restartAtStartPos(activeLayer);
            mio::log("cambiar startpos desactivado: nivel desde el principio");
        }

        void* array = field<void*>(activeLayer, startPosArrayOffset);
        if (!array) return;
        using Count = unsigned (*)(void* array);
        using At = void* (*)(void* array, unsigned index);
        static const auto count = cocos<Count>("?count@CCArray@cocos2d@@QEBAIXZ");
        static const auto at = cocos<At>("?objectAtIndex@CCArray@cocos2d@@QEAAPEAVCCObject@2@I@Z");
        static const auto retain = cocos<ResetLevel>("?retain@CCObject@cocos2d@@QEAAXXZ");
        static const auto release = cocos<ResetLevel>("?release@CCObject@cocos2d@@QEAAXXZ");
        if (!count || !at || !retain || !release) return;

        startPosCount = static_cast<int>(count(array));
        void*& current = field<void*>(activeLayer, startPosOffset);
        startPosIndex = -1;
        for (int index = 0; index < startPosCount; ++index)
            if (at(array, index) == current) startPosIndex = index;

        if (!pendingSwitch || !startPosSwitcher || !startPosCount) {
            pendingSwitch = 0;
            return;
        }
        if (GetTickCount64() < switchDue) return;
        const int span = startPosCount + 1;
        const int index = ((startPosIndex + 1 + pendingSwitch) % span + span) % span - 1;
        pendingSwitch = 0;
        changedAt = GetTickCount64();
        void* target = index < 0 ? nullptr : at(array, index);
        if (target) retain(target);
        if (current) release(current);
        current = target;
        startPosIndex = index;
        switched = true;
        switchedLayer = activeLayer;
        field<uint8_t>(activeLayer, testModeOffset) = target != nullptr;
        restartAtStartPos(activeLayer);
    }

    void viewEditor(void* layer) {
        if (!showHitboxes || !boxEditor) return;
        void* array = field<void*>(layer, 3536);
        static const auto total = cocos<unsigned (*)(void*)>("?count@CCArray@cocos2d@@QEBAIXZ");
        static const auto item = cocos<void* (*)(void*, unsigned)>("?objectAtIndex@CCArray@cocos2d@@QEAAPEAVCCObject@2@I@Z");
        if (!array || !total || !item) return;
        editorSeen = true;
        const ULONGLONG now = GetTickCount64();
        if (now - lastShapes < 16) return;
        lastShapes = now;
        editorObjects.clear();
        for (unsigned index = 0; index < total(array); ++index) editorObjects.push_back(item(array, index));
        collectShapes(layer, &editorObjects);
    }

    size_t levelObjectCount() {
        return objects.size();
    }

    void startPosMove(int move) {
        pendingSwitch += move;
        switchDue = GetTickCount64() + static_cast<ULONGLONG>((std::max)(0.f, startDelay) * 1000.f);
        changedAt = GetTickCount64();
    }

    void viewDeath(void* object) {
        if (object) culprit = object;
    }

    float startPosChangedAgo() {
        return static_cast<float>(GetTickCount64() - changedAt) / 1000.f;
    }

    const std::vector<Shape>& hitboxShapes() {
        return shapes;
    }

    bool startPosArrow(int side, float& x, float& y, float& halfWidth, float& halfHeight) {
        if (!arrowsReady) return false;
        x = arrowSpot[side][0];
        y = arrowSpot[side][1];
        halfWidth = arrowReach[0];
        halfHeight = arrowReach[1];
        return true;
    }

    void installView(Report report) {
        const uint8_t rect[] = {0x48, 0x89, 0x5C, 0x24, 0x18};
        report("tamano de cajas", hook(0x294840, rect, &objectRect, originalObjectRect));

        const uint8_t visibility[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("modo estructura", hook(0x50DE00, visibility, &updateVisibility, originalVisibility));
    }

}
