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

    void collectShapes(void* layer, const std::vector<void*>& list) {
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
        const auto screen = [&](float x, float y, float& outX, float& outY) {
            const float origin[2] = {x, y};
            float placed[2]{};
            toWorld(node, placed, origin);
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
            for (void* object : list) {
                float placed[2]{};
                const float origin[2] = {method<Position>(object, 0xC8)(object)[0], method<Position>(object, 0xC8)(object)[1]};
                toWorld(node, placed, origin);
                if (placed[0] < -window[0] * 0.25f || placed[0] > window[0] * 1.25f || placed[1] < -window[1] * 0.25f ||
                    placed[1] > window[1] * 1.25f)
                    continue;
                add(object);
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

    void viewClear() {
        undeafen();
        objects.clear();
        hidden.clear();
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
        if (autoDeafen && !deafened && percent >= deafenPercent) {
            deafened = true;
            sendDeafen();
        }
        const ULONGLONG now = GetTickCount64();
        if (showHitboxes && layer == objectLayer) {
            if (now - lastShapes >= 8) {
                lastShapes = now;
                collectShapes(layer, objects);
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
            reinterpret_cast<ResetLevel>(game() + 0x518C00)(activeLayer);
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
        reinterpret_cast<ResetLevel>(game() + 0x518C00)(activeLayer);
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
        collectShapes(layer, editorObjects);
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

    bool startPosLabel(char* text, size_t size) {
        if (!startPosSwitcher || !switcherLabel || !inLevel || !startPosCount) return false;
        std::snprintf(text, size, "StartPos %d/%d", startPosIndex + 1, startPosCount);
        return true;
    }

    void installView(Report report) {
        const uint8_t rect[] = {0x48, 0x89, 0x5C, 0x24, 0x18};
        report("tamano de cajas", hook(0x294840, rect, &objectRect, originalObjectRect));

        const uint8_t visibility[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("modo estructura", hook(0x50DE00, visibility, &updateVisibility, originalVisibility));
    }

}
