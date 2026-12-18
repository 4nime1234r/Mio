#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <typeinfo>
#include <unordered_set>
#include <vector>
#include "secciones/vista.hpp"
#include "secciones/detalles.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

#pragma comment(lib, "comdlg32.lib")

namespace {

    constexpr uintptr_t managerRva = 0x90BFD0;
    constexpr uintptr_t playLayerOffset = 0x230;
    constexpr uintptr_t editorLayerOffset = 568;
    constexpr uintptr_t animationsOffset = 384;
    constexpr uintptr_t player1Offset = 0xDB8;
    constexpr uintptr_t player2Offset = 0xDC0;
    constexpr uintptr_t objectsOffset = 0xDD0;
    constexpr uintptr_t settingsOffset = 3528;
    constexpr uintptr_t gravityOffset = 458;
    constexpr uintptr_t doNotOffset = 15056;
    constexpr uintptr_t attemptLabelOffset = 0x3A88;
    constexpr uintptr_t percentLabelOffset = 14992;
    constexpr uintptr_t popupLayerOffset = 584;
    constexpr uintptr_t editorFlagOffset = 653;
    constexpr uintptr_t objectIdOffset = 0x40C;
    constexpr uintptr_t objectTypeOffset = 928;
    constexpr uintptr_t classTypeOffset = 1256;
    constexpr uintptr_t touchTriggerOffset = 1488;
    constexpr uintptr_t sectionOffset = 632;
    constexpr uintptr_t songIdOffset = 344;
    constexpr uintptr_t songChangedOffset = 349;
    constexpr uintptr_t filtersOffset = 848;
    constexpr uintptr_t upsideOffset = 2503;
    constexpr uintptr_t leftOffset = 2506;
    constexpr uintptr_t sidewaysOffset = 2507;
    constexpr uintptr_t ballOffset = 2499;
    constexpr uintptr_t dartOffset = 2500;
    constexpr uintptr_t rotationSpeedOffset = 1832;
    constexpr uintptr_t mainLayerOffset = 1368;
    constexpr uintptr_t waveTrailOffset = 1976;
    constexpr uintptr_t gameLayerOffset = 3112;
    constexpr uintptr_t positionOffset = 2712;
    constexpr uintptr_t currentPointOffset = 424;
    constexpr uintptr_t pulseSizeOffset = 436;
    constexpr uintptr_t drawStreakOffset = 442;
    constexpr uintptr_t colorProtocolOffset = 320;
    constexpr uintptr_t maxPointsOffset = 388;
    constexpr uintptr_t fastModeOffset = 352;
    constexpr uintptr_t cellLayerOffset = 544;
    constexpr uintptr_t cellLevelOffset = 568;
    constexpr uintptr_t levelNameOffset = 344;
    constexpr uintptr_t levelTypeOffset = 0x4C4;
    constexpr uintptr_t completedPacksOffset = 824;

    constexpr int modifierType = 20;
    constexpr int effectClass = 1;
    constexpr int ballPortal = 16;
    constexpr int cubePortal = 6;
    constexpr int robotPortal = 27;

    struct Point {
        float x;
        float y;
    };

    struct Color4 {
        float r;
        float g;
        float b;
        float a;
    };

    using Customize = void (*)(void* object);
    using AddGroups = void (*)(void* layer, void* object, uint8_t duplicate);
    using Layer = void (*)(void* layer);
    using Destroy = void (*)(void* object, void* layer);
    using Visibility = void (*)(void* layer, float dt);
    using Sender = void (*)(void* node, void* sender);
    using SelectSong = void (*)(void* layer, int song);
    using UniqueCoin = bool (*)(void* layer, void* object);
    using Stroke = void (*)(void* streak, float dt);
    using Polygon = bool (*)(void* node, Point* points, unsigned count, const Color4* fill, float width,
                             const Color4* border, int alignment);
    using Spin = void (*)(void* player, float speed);
    using Mode = void (*)(void* player, int type);
    using Motion = bool (*)(void* streak, float fade, float segment, float stroke, const void* color, void* texture);
    using ListView = void* (*)(void* entries, void* delegate, float height, float width, int page, int type, float y);
    using LocalCell = void (*)(void* cell);

    Customize originalCustomize;
    AddGroups originalGroups;
    Layer originalPlaytest;
    Sender originalPlaytestButton;
    Visibility originalVisibility;
    Sender originalSongNext;
    Sender originalSongPrevious;
    Sender originalFilterNext;
    Sender originalFilterPrevious;
    SelectSong originalSelectSong;
    UniqueCoin originalUniqueCoin;
    Destroy originalDestroyAnimation;
    Stroke originalStroke;
    Polygon originalPolygon;
    Spin originalSpin;
    Mode originalMode;
    Motion originalMotion;
    ListView originalListView;
    Sender originalCellClick;
    LocalCell originalLocalCell;

    void* queuedTrigger = nullptr;
    int queuedSection = 0;
    std::vector<void*> editorTriggers;
    bool skipCoin = false;
    bool coinsShown = false;
    void* secretFrames = nullptr;
    void* userFrames = nullptr;
    void* gravityLayer = nullptr;
    bool gravityOriginal = false;
    void* outlined[2] = {nullptr, nullptr};

    struct BallState {
        void* player = nullptr;
        double started = 0;
        double duration = 0;
        float base = 0;
        float delta = 0;
        void* node = nullptr;
        float restore = 0;
        bool extra = false;
    } balls[2];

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

    template <class Function>
    Function library(const wchar_t* dll, const char* name) {
        const HMODULE module = GetModuleHandleW(dll);
        return module ? reinterpret_cast<Function>(GetProcAddress(module, name)) : nullptr;
    }

    template <class Function>
    Function cocos(const char* name) {
        return library<Function>(L"libcocos2d.dll", name);
    }

    void* manager() {
        return *reinterpret_cast<void**>(game() + managerRva);
    }

    void* playLayer() {
        return manager() ? field<void*>(manager(), playLayerOffset) : nullptr;
    }

    void* editorLayer() {
        return manager() ? field<void*>(manager(), editorLayerOffset) : nullptr;
    }

    unsigned countOf(void* array) {
        static const auto count = cocos<unsigned (*)(void*)>("?count@CCArray@cocos2d@@QEBAIXZ");
        return array && count ? count(array) : 0;
    }

    void* itemOf(void* array, unsigned index) {
        static const auto item = cocos<void* (*)(void*, unsigned)>(
            "?objectAtIndex@CCArray@cocos2d@@QEAAPEAVCCObject@2@I@Z");
        return item ? item(array, index) : nullptr;
    }

    float rotationOf(void* node) {
        static const auto get = cocos<float (*)(void*)>("?getRotation@CCNode@cocos2d@@UEAAMXZ");
        return get ? get(node) : 0.f;
    }

    void rotate(void* node, float value) {
        static const auto set = cocos<void (*)(void*, float)>("?setRotation@CCNode@cocos2d@@UEAAXM@Z");
        if (set) set(node, value);
    }

    void visible(void* node, bool value) {
        static const auto set = cocos<void (*)(void*, bool)>("?setVisible@CCNode@cocos2d@@UEAAX_N@Z");
        if (set) set(node, value);
    }

    double seconds() {
        return GetTickCount64() / 1000.0;
    }

    bool isTriggerId(int id) {
        static const std::unordered_set<int> ids = {
            22,   23,   24,   25,   26,   27,   28,   29,   30,   31,   32,   33,   55,   56,   57,   58,   59,   105,
            744,  899,  900,  901,  915,  1006, 1007, 1049, 1268, 1346, 1347, 1520, 1585, 1595, 1611, 1612, 1613, 1616,
            1811, 1812, 1814, 1815, 1817, 1818, 1819, 1912, 1913, 1914, 1915, 1916, 1917, 1931, 1932, 1934, 1935, 2015,
            2016, 2062, 2066, 2067, 2068, 2899, 2900, 2901, 2903, 2904, 2905, 2907, 2909, 2910, 2911, 2912, 2913, 2914,
            2915, 2916, 2917, 2919, 2920, 2921, 2922, 2923, 2924, 2925, 2999, 3006, 3007, 3008, 3009, 3010, 3011, 3012,
            3013, 3014, 3015, 3016, 3017, 3018, 3019, 3020, 3021, 3022, 3023, 3024, 3029, 3030, 3031, 3033, 3600, 3602,
            3603, 3604, 3605, 3606, 3607, 3608, 3609, 3612, 3613, 3614, 3615, 3617, 3618, 3619, 3620, 3640, 3641, 3642,
            3643, 3655, 3660, 3661, 3662};
        return ids.count(id) != 0;
    }

    void customize(void* object) {
        bool& editor = field<bool>(object, editorFlagOffset);
        const bool previous = editor;
        if (mio::showTriggers && isTriggerId(field<int>(object, objectIdOffset))) editor = true;
        originalCustomize(object);
        editor = previous;
    }

    void addGroups(void* layer, void* object, uint8_t duplicate) {
        if (object && object == queuedTrigger) {
            field<int>(object, sectionOffset) = queuedSection;
            reinterpret_cast<void (*)(void*, void*)>(game() + 0x32F280)(layer, object);
            queuedTrigger = nullptr;
        }
        originalGroups(layer, object, duplicate);
    }

    void playtestButton(void* ui, void* sender) {
        originalPlaytestButton(ui, sender);
        void* editor = editorLayer();
        editorTriggers.clear();
        if (!editor || !mio::hideTriggers) return;
        void* objects = field<void*>(editor, objectsOffset);
        for (unsigned index = 0, total = countOf(objects); index < total; ++index) {
            void* object = itemOf(objects, index);
            if (!object || field<int>(object, objectTypeOffset) != modifierType) continue;
            const int id = field<int>(object, objectIdOffset);
            if ((id >= 200 && id <= 203) || id == 1334 || id == 2063) continue;
            editorTriggers.push_back(object);
        }
    }

    void updateVisibility(void* editor, float dt) {
        originalVisibility(editor, dt);
        mio::viewEditor(editor);
        if (mio::hideTriggers)
            for (void* object : editorTriggers) visible(object, false);
    }

    void songStep(void* node, int step) {
        int& song = field<int>(node, songIdOffset);
        field<bool>(node, songChangedOffset) = true;
        song = std::max(-1, song + step);
        at<void (*)(void*)>(0x1686F0)(node);
    }

    void songNext(void* node, void* sender) {
        if (mio::songBypass) songStep(node, 1);
        else originalSongNext(node, sender);
    }

    void songPrevious(void* node, void* sender) {
        if (mio::songBypass) songStep(node, -1);
        else originalSongPrevious(node, sender);
    }

    int filterSong() {
        void* levels = at<void* (*)()>(0x219280)();
        void* filters = levels ? field<void*>(levels, filtersOffset) : nullptr;
        static const auto value = cocos<void* (*)(void*, const std::string&)>(
            "?valueForKey@CCDictionary@cocos2d@@QEAAPEBVCCString@2@AEBV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Z");
        static const auto number = cocos<int (*)(void*)>("?intValue@CCString@cocos2d@@QEBAHXZ");
        if (!filters || !value || !number) return 0;
        return number(value(filters, std::string("song_filter")));
    }

    void filterNext(void* layer, void* sender) {
        if (mio::songBypass) at<void (*)(void*, int)>(0x43FBF0)(layer, std::max(0, filterSong() + 1));
        else originalFilterNext(layer, sender);
    }

    void filterPrevious(void* layer, void* sender) {
        if (mio::songBypass) at<void (*)(void*, int)>(0x43FBF0)(layer, std::max(0, filterSong() - 1));
        else originalFilterPrevious(layer, sender);
    }

    bool uniqueCoin(void* layer, void* object) {
        if (!originalUniqueCoin(layer, object)) return false;
        return !(mio::showCoins && skipCoin);
    }

    void destroyAnimation(void* object, void* layer) {
        if (!layer) return;
        skipCoin = true;
        originalDestroyAnimation(object, layer);
        skipCoin = false;
    }

    void swapCoins(bool shown) {
        void* owner = manager();
        void* frames = owner ? field<void*>(owner, animationsOffset) : nullptr;
        if (!frames) return;
        static const auto get = cocos<void* (*)(void*, intptr_t)>(
            "?objectForKey@CCDictionary@cocos2d@@QEAAPEAVCCObject@2@_J@Z");
        static const auto set = cocos<void (*)(void*, void*, intptr_t)>(
            "?setObject@CCDictionary@cocos2d@@QEAAXPEAVCCObject@2@_J@Z");
        static const auto copy = cocos<void* (*)(void*)>("?copy@CCObject@cocos2d@@QEAAPEAV12@XZ");
        static const auto retain = cocos<void (*)(void*)>("?retain@CCObject@cocos2d@@QEAAXXZ");
        if (!get || !set || !copy || !retain) return;
        if (!secretFrames) {
            void* secret = get(frames, -142);
            void* user = get(frames, -1329);
            if (!secret || !user) return;
            secretFrames = copy(secret);
            userFrames = copy(user);
            retain(secretFrames);
            retain(userFrames);
        }
        if (shown) {
            void* secret = get(frames, 142);
            void* user = get(frames, 1329);
            if (!secret || !user) return;
            set(frames, copy(secret), -142);
            set(frames, copy(user), -1329);
        } else {
            set(frames, secretFrames, -142);
            set(frames, userFrames, -1329);
        }
        coinsShown = shown;
    }

    Color4 toColor(const float* rgb, float alpha) {
        return {rgb[0], rgb[1], rgb[2], alpha};
    }

    void paint(void* streak, float r, float g, float b) {
        const uint8_t color[3] = {static_cast<uint8_t>(r * 255.f), static_cast<uint8_t>(g * 255.f),
                                  static_cast<uint8_t>(b * 255.f)};
        void* protocol = static_cast<char*>(streak) + colorProtocolOffset;
        reinterpret_cast<void (*)(void*, const uint8_t*)>((*static_cast<void***>(protocol))[0])(protocol, color);
    }

    void rainbow(void* streak) {
        const float hue = std::fmod(static_cast<float>(seconds()) * mio::waveSpeed / 10.f, 1.f) * 6.f;
        const float saturation = std::clamp(mio::waveSaturation / 100.f, 0.f, 1.f);
        const float value = std::clamp(mio::waveValue / 100.f, 0.f, 1.f);
        const float chroma = value * saturation;
        const float middle = chroma * (1.f - std::fabs(std::fmod(hue, 2.f) - 1.f));
        const float floor = value - chroma;
        float r = 0.f, g = 0.f, b = 0.f;
        if (hue < 1.f) r = chroma, g = middle;
        else if (hue < 2.f) r = middle, g = chroma;
        else if (hue < 3.f) g = chroma, b = middle;
        else if (hue < 4.f) g = middle, b = chroma;
        else if (hue < 5.f) r = middle, b = chroma;
        else r = chroma, b = middle;
        paint(streak, r + floor, g + floor, b + floor);
    }

    void stroke(void* streak, float dt) {
        if (mio::editorWave && editorLayer() && !playLayer()) field<bool>(streak, drawStreakOffset) = true;
        void* layer = playLayer();
        outlined[0] = outlined[1] = nullptr;
        if (layer) {
            const uintptr_t owners[2] = {player1Offset, player2Offset};
            for (int index = 0; index < 2; ++index)
                if (void* player = field<void*>(layer, owners[index])) outlined[index] = field<void*>(player, waveTrailOffset);
        }
        float& size = field<float>(streak, pulseSizeOffset);
        const float previous = size;
        if (mio::customWave) {
            if (mio::waveRainbow) rainbow(streak);
            else if (mio::waveOwnColor) paint(streak, mio::waveColor[0], mio::waveColor[1], mio::waveColor[2]);
            size = mio::wavePulse ? previous * mio::waveScale : mio::waveScale;
        }
        originalStroke(streak, dt);
        if (mio::customWave && mio::wavePulse) size = previous;
    }

    bool polygon(void* node, Point* points, unsigned count, const Color4* fill, float width, const Color4* border,
                 int alignment) {
        static const auto segment = cocos<bool (*)(void*, const Point*, const Point*, float, const Color4*)>(
            "?drawSegment@CCDrawNode@cocos2d@@QEAA_NAEBVCCPoint@2@0MAEBU_ccColor4F@2@@Z");
        static const auto blend = cocos<void (*)(void*, const uint32_t*)>(
            "?setBlendFunc@CCDrawNode@cocos2d@@QEAAXAEBU_ccBlendFunc@2@@Z");
        static const auto order = cocos<void (*)(void*, int)>("?setZOrder@CCNode@cocos2d@@UEAAXH@Z");
        const bool own = node && (node == outlined[0] || node == outlined[1]);
        const bool glow = fill && fill->r == 1.f && fill->g == 1.f && fill->b == 1.f && fill->a != 1.f;
        if (mio::customWave && mio::waveOutline && own && !glow && count >= 4 && segment && blend && order) {
            const uint32_t normal[2] = {1u, 0x303u};
            blend(node, normal);
            order(node, -1);
            const int layers = std::max(0, mio::waveBlur);
            for (int layer = 0; layer < std::max(1, layers); ++layer) {
                const float thickness = layers ? mio::waveStroke * (1.f + layer * 0.8f) : mio::waveStroke;
                Color4 color = toColor(mio::waveOutlineColor, 1.f);
                if (layers) color.a = std::max(0.05f, 0.8f * std::pow(0.7f, static_cast<float>(layer)));
                const float shift = thickness + thickness / count;
                Point moved[4] = {points[0], points[1], points[2], points[3]};
                moved[0].y -= shift;
                moved[3].y -= shift;
                moved[1].y += shift;
                moved[2].y += shift;
                segment(node, &moved[0], &moved[3], thickness, &color);
                segment(node, &moved[1], &moved[2], thickness, &color);
            }
        }
        return originalPolygon(node, points, count, fill, width, border, alignment);
    }

    BallState* ballOf(void* player) {
        void* layer = playLayer();
        if (!layer) return nullptr;
        if (player == field<void*>(layer, player1Offset)) return &balls[0];
        if (player == field<void*>(layer, player2Offset)) return &balls[1];
        return nullptr;
    }

    void spin(void* player, float multiplier) {
        originalSpin(player, multiplier);
        if (!mio::ballRotation || !mio::ballVariation) return;
        BallState* state = ballOf(player);
        void* node = field<void*>(player, mainLayerOffset);
        if (!state || !node) return;
        float numerator = 120.f;
        if (field<bool>(player, upsideOffset)) numerator = -numerator;
        if (field<bool>(player, leftOffset)) numerator = -numerator;
        if (field<bool>(player, sidewaysOffset)) numerator = -numerator;
        const float speed = field<float>(player, rotationSpeedOffset);
        const float duration = speed != 0.f ? numerator / speed : 0.f;
        if (duration <= 0.f) return;
        *state = {player, seconds(), duration, rotationOf(node), numerator * multiplier, nullptr, 0.f, false};
    }

    void runSpinSequence(void* node, float amount) {
        static const auto delay = cocos<void* (*)(float)>("?create@CCDelayTime@cocos2d@@SAPEAV12@M@Z");
        static const auto turn = cocos<void* (*)(float, float)>("?create@CCRotateBy@cocos2d@@SAPEAV12@MM@Z");
        static const auto ease = cocos<void* (*)(void*)>(
            "?create@CCEaseExponentialOut@cocos2d@@SAPEAV12@PEAVCCActionInterval@2@@Z");
        static const auto sequence = cocos<void* (*)(void*, ...)>(
            "?create@CCSequence@cocos2d@@SAPEAV12@PEAVCCFiniteTimeAction@2@ZZ");
        static const auto run = cocos<void* (*)(void*, void*)>(
            "?runAction@CCNode@cocos2d@@QEAAPEAVCCAction@2@PEAV32@@Z");
        if (!delay || !turn || !ease || !sequence || !run) return;
        void* wait = delay(0.05f);
        void* first = turn(0.85f, amount * 0.7f);
        void* last = ease(turn(0.1f, amount * 0.3f));
        run(node, sequence(wait, first, last, static_cast<void*>(nullptr)));
    }

    void switchMode(void* player, int type) {
        const bool wasBall = field<bool>(player, ballOffset);
        originalMode(player, type);
        if (!mio::ballRotation || type == cubePortal || type == robotPortal || type == ballPortal || !wasBall) return;
        void* node = field<void*>(player, mainLayerOffset);
        if (!node) return;
        if (!mio::ballVariation) {
            runSpinSequence(node, -360.f - rotationOf(player));
            return;
        }
        BallState* state = ballOf(player);
        if (!state || state->player != player) return;
        state->node = node;
        state->restore = rotationOf(node);
    }

    void stepBalls() {
        for (BallState& state : balls) {
            if (!state.player) continue;
            if (!mio::ballRotation || !mio::ballVariation || !playLayer()) {
                state = {};
                continue;
            }
            float progress = static_cast<float>((seconds() - state.started) / state.duration);
            if (progress >= 1.f && !state.extra) {
                state.extra = state.node != nullptr;
                state.base += state.delta;
                state.started += state.duration;
                progress = static_cast<float>((seconds() - state.started) / state.duration);
            }
            if (!state.node) continue;
            if (progress >= 1.f && state.extra) {
                rotate(state.node, state.restore);
                state = {};
                continue;
            }
            rotate(state.node, state.base + state.delta * std::min(progress, 1.f));
        }
    }

    void resizeStreak(void* streak, unsigned wanted) {
        unsigned& points = field<unsigned>(streak, maxPointsOffset);
        if (wanted > points) {
            constexpr uintptr_t offsets[5] = {408, 400, 416, 432, 424};
            const size_t sizes[5] = {sizeof(float), 8, 16, 16, 8};
            void* fresh[5] = {};
            bool complete = true;
            for (int index = 0; index < 5; ++index) {
                fresh[index] = std::calloc(wanted, sizes[index]);
                complete = complete && fresh[index];
            }
            if (!complete) {
                for (void* memory : fresh) std::free(memory);
                return;
            }
            for (int index = 0; index < 5; ++index) {
                std::free(field<void*>(streak, offsets[index]));
                field<void*>(streak, offsets[index]) = fresh[index];
            }
        }
        points = wanted;
    }

    bool motion(void* streak, float fade, float segment, float stroke, const void* color, void* texture) {
        const bool result = originalMotion(streak, fade, segment, stroke, color, texture);
        if (result && mio::legacyTrail) {
            resizeStreak(streak, static_cast<unsigned>(std::max(2, mio::trailPoints)));
            field<bool>(streak, fastModeOffset) = true;
        }
        return result;
    }

    void* listView(void* entries, void* delegate, float height, float width, int page, int type, float y) {
        if (type == 5 && mio::compactEditor) type = 29;
        else if (type == 15 && mio::compactComments) type = 7;
        return originalListView(entries, delegate, height, width, page, type, y);
    }

    void cellClick(void* cell, void* sender) {
        void* level = field<void*>(cell, cellLevelOffset);
        if (!mio::compactEditor || !level || field<int>(level, levelTypeOffset) != 2) {
            originalCellClick(cell, sender);
            return;
        }
        static const auto director = cocos<void* (*)()>("?sharedDirector@CCDirector@cocos2d@@SAPEAV12@XZ");
        static const auto replace = cocos<bool (*)(void*, void*)>(
            "?replaceScene@CCDirector@cocos2d@@QEAA_NPEAVCCScene@2@@Z");
        static const auto transition = cocos<void* (*)(float, void*)>(
            "?create@CCTransitionFade@cocos2d@@SAPEAV12@MPEAVCCScene@2@@Z");
        if (!director || !replace || !transition) return;
        void* scene = at<void* (*)(void*)>(0x1782C0)(level);
        if (scene) replace(director(), transition(0.5f, scene));
    }

    void localCell(void* cell) {
        originalLocalCell(cell);
        if (!mio::compactEditor) return;
        static const auto move = cocos<void (*)(void*, float)>("?setPositionY@CCNode@cocos2d@@UEAAXM@Z");
        void* layer = field<void*>(cell, cellLayerOffset);
        if (layer && move) move(layer, -3.5f);
    }

    void* childrenOf(void* node) {
        static const auto children = cocos<void* (*)(void*)>("?getChildren@CCNode@cocos2d@@UEAAPEAVCCArray@2@XZ");
        return children ? children(node) : nullptr;
    }

    struct Named {
        virtual ~Named() = default;
    };

    bool isClass(void* object, const char* name) {
        return std::strcmp(typeid(*static_cast<Named*>(object)).name(), name) == 0;
    }

    int statOf(void* stats, const char* key) {
        return at<int (*)(void*, const char*)>(0x2DB160)(stats, key);
    }

    bool hasCoin(void* stats, const char* key) {
        return at<bool (*)(void*, const char*)>(0x2E38A0)(stats, key);
    }

    int officialCoins(void* stats, void* levels, int first, int end) {
        int total = 0;
        for (int id = first; id < end; ++id) {
            void* level = at<void* (*)(void*, int, bool)>(0x21BBA0)(levels, id, true);
            if (!level || !at<bool (*)(void*, int)>(0x2E1660)(stats, id)) continue;
            for (int coin = 1; coin <= 3; ++coin)
                if (hasCoin(stats, at<const char* (*)(void*, int)>(0x264610)(level, coin))) ++total;
        }
        return total;
    }

}

namespace mio {

    void detailsSetup(void* layer) {
        void* label = field<void*>(layer, attemptLabelOffset);
        static const auto scale = cocos<void (*)(void*, float)>("?setScaleY@CCNode@cocos2d@@UEAAXM@Z");
        if (noDoNotFlip && field<bool>(layer, doNotOffset) && label && scale) scale(label, 1.f);
    }

    void detailsEndScreen(void* layer) {
        void* play = playLayer();
        if (!noDoNotFlip || !play || !field<bool>(play, doNotOffset)) return;
        void* main = field<void*>(layer, popupLayerOffset);
        void* children = main ? childrenOf(main) : nullptr;
        static const auto flip = cocos<void (*)(void*, bool)>("?setFlipX@CCSprite@cocos2d@@QEAAX_N@Z");
        int sprites = 0;
        for (unsigned index = 0, total = countOf(children); index < total; ++index) {
            void* child = itemOf(children, index);
            if (!child || !isClass(child, "class cocos2d::CCSprite")) continue;
            if (sprites++ == 2) {
                if (flip) flip(child, false);
                return;
            }
        }
    }

    void detailsLabels(void* layer) {
        if (!matchFonts) return;
        void* attempt = field<void*>(layer, attemptLabelOffset);
        void* percent = field<void*>(layer, percentLabelOffset);
        static const auto get = cocos<const char* (*)(void*)>("?getFntFile@CCLabelBMFont@cocos2d@@QEAAPEBDXZ");
        static const auto set = cocos<void (*)(void*, const char*)>(
            "?setFntFile@CCLabelBMFont@cocos2d@@QEAAXPEBD@Z");
        if (!attempt || !percent || !get || !set) return;
        const char* wanted = get(attempt);
        const char* current = get(percent);
        if (wanted && current && std::strcmp(current, "bigFont.fnt") == 0 && std::strcmp(wanted, "bigFont.fnt") != 0)
            set(percent, std::string(wanted).c_str());
    }

    void detailsPulse(void* engine) {
        if (!legacyPulse || !engine) return;
        static const auto update = library<int (*)(void*)>(L"fmod.dll", "?update@System@FMOD@@QEAA?AW4FMOD_RESULT@@XZ");
        static const auto meter = library<int (*)(void*, void*, void*)>(
            L"fmod.dll", "?getMeteringInfo@DSP@FMOD@@QEAA?AW4FMOD_RESULT@@PEAUFMOD_DSP_METERING_INFO@@0@Z");
        static double next = 0;
        if (legacyPulseFixed) {
            const double now = seconds();
            if (now < next) return;
            next = now + 1.0 / std::max(1.f, legacyPulseRate);
        }
        void* system = field<void*>(engine, 560);
        void* dsp = field<void*>(engine, 568);
        if (system && update) update(system);
        if (!field<bool>(engine, 544) || !dsp || !meter) return;
        struct Metering {
            int samples;
            float peak[32];
            float rms[32];
            short channels;
        } info{};
        meter(dsp, nullptr, &info);
        if (info.channels != 2) return;
        const float volume = field<float>(engine, 512);
        float left = info.peak[0];
        float right = info.peak[1];
        if (volume > 0.f) {
            left /= volume;
            right /= volume;
        }
        const float average = (left + right) * 0.5f + 0.1f;
        float& pulse = field<float>(engine, 528);
        float& previousPulse = field<float>(engine, 532);
        float& previousAverage = field<float>(engine, 536);
        int& counter = field<int>(engine, 540);
        if (counter < 3 || average < previousPulse * 1.1f ||
            (average < previousAverage * 0.95f && previousAverage * 0.2f < previousPulse)) {
            pulse = previousPulse * 0.93f;
        } else {
            previousAverage = average;
            counter = 0;
            pulse = average * 1.1f;
        }
        if (pulse <= 0.1f) previousAverage = 0.f;
        ++counter;
        previousPulse = pulse;
    }

    void detailsPlayerUpdate(void* player) {
        if (!editorWave || playLayer() || !editorLayer() || !field<bool>(player, dartOffset)) return;
        void* trail = field<void*>(player, waveTrailOffset);
        if (!trail) return;
        const Point position = field<Point>(player, positionOffset);
        field<Point>(trail, currentPointOffset) = position;
        at<void (*)(void*, Point)>(0x3C0710)(trail, position);
    }

    void detailsAddObject(void* object) {
        queuedTrigger = nullptr;
        if (!showTriggers || !object || field<int>(object, objectTypeOffset) != modifierType) return;
        const int id = field<int>(object, objectIdOffset);
        if (id == 3613 || id == 3662 || id == 2063) return;
        if (field<int>(object, classTypeOffset) == effectClass && field<bool>(object, touchTriggerOffset)) return;
        queuedSection = field<int>(object, sectionOffset);
        queuedTrigger = object;
    }

    void detailsStopPlaytest() {
        for (void* object : editorTriggers) visible(object, true);
        editorTriggers.clear();
    }

    void detailsFrame() {
        if (showCoins != coinsShown) swapCoins(showCoins);
        void* layer = playLayer();
        if (!layer) {
            gravityLayer = nullptr;
            balls[0] = balls[1] = {};
            outlined[0] = outlined[1] = nullptr;
            return;
        }
        void* settings = field<void*>(layer, settingsOffset);
        if (settings) {
            bool& fixed = field<bool>(settings, gravityOffset);
            if (legacyReverse && gravityLayer != layer) {
                gravityLayer = layer;
                gravityOriginal = fixed;
            }
            if (gravityLayer == layer) {
                fixed = legacyReverse ? false : gravityOriginal;
                if (!legacyReverse) gravityLayer = nullptr;
            }
        }
        stepBalls();
    }

    std::string recountCoins() {
        void* stats = at<void* (*)()>(0x2D6890)();
        void* levels = at<void* (*)()>(0x219280)();
        if (!stats || !levels) return "No disponible";
        int total = officialCoins(stats, levels, 1, 23) + officialCoins(stats, levels, 5001, 5005);
        void* packs = at<void* (*)(void*)>(0x2E2A70)(stats);
        void* completed = field<void*>(stats, completedPacksOffset);
        static const auto text = cocos<void* (*)(void*, unsigned)>(
            "?stringAtIndex@CCArray@cocos2d@@QEAAPEAVCCString@2@I@Z");
        static const auto number = cocos<int (*)(void*)>("?intValue@CCString@cocos2d@@QEBAHXZ");
        static const auto value = cocos<void* (*)(void*, const std::string&)>(
            "?valueForKey@CCDictionary@cocos2d@@QEAAPEBVCCString@2@AEBV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Z");
        if (!packs || !completed || !text || !number || !value) return "No disponible";
        for (unsigned index = 0, count = countOf(packs); index < count; ++index) {
            void* key = text(packs, index);
            if (!key) continue;
            const std::string pack = "pack_" + std::to_string(number(key));
            total += number(value(completed, pack)) == 10 ? 2 : 1;
        }
        for (const char* key : {"secret04", "secret06", "secretB03"})
            if (hasCoin(stats, key)) ++total;
        const int current = statOf(stats, "8");
        if (current == total) return "Las monedas secretas ya est\xC3\xA1n bien: " + std::to_string(current);
        if (current > total)
            return "No se cambia: tienes " + std::to_string(current) + " y el recuento da " + std::to_string(total);
        at<void (*)(void*, const char*, int)>(0x2DB290)(stats, "8", total);
        return "Monedas secretas: de " + std::to_string(current) + " a " + std::to_string(total);
    }

    void pressJump(bool down, bool first) {
        void* layer = playLayer();
        if (layer) at<void (*)(void*, bool, int, bool)>(0x33C5B0)(layer, down, 1, first);
    }

    std::string injectLibrary() {
        wchar_t path[MAX_PATH] = {};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = GetForegroundWindow();
        dialog.lpstrFilter = L"Archivos DLL\0*.dll\0";
        dialog.lpstrFile = path;
        dialog.nMaxFile = MAX_PATH;
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&dialog)) return "";
        return LoadLibraryW(path) ? "DLL cargada" : "No se pudo cargar la DLL";
    }

    void installDetails(Report report) {
        const uint8_t custom[] = {0x4C, 0x8B, 0xDC, 0x55, 0x56};
        report("triggers visibles", hook(0x28E020, custom, &customize, originalCustomize));
        const uint8_t shifted[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("botón de prueba del editor", hook(0x1B4770, shifted, &playtestButton, originalPlaytestButton));
        const uint8_t shown[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("ocultar triggers", hook(0x3F63B0, shown, &updateVisibility, originalVisibility));
        const uint8_t song[] = {0x8B, 0x81, 0x58, 0x01, 0x00, 0x00};
        report("canción siguiente", hook(0x1687E0, song, &songNext, originalSongNext));
        report("canción anterior", hook(0x168820, song, &songPrevious, originalSongPrevious));
        report("monedas siempre visibles", hook(0x31DC20, shifted, &uniqueCoin, originalUniqueCoin));
        const uint8_t checked[9] = {0x48, 0x85, 0xD2, 0x0F, 0x84, 0x08, 0x12, 0x00, 0x00};
        report("animación de moneda", hookNullChecked(0x2A7830, checked, &destroyAnimation, originalDestroyAnimation));
        const uint8_t grouped[] = {0x40, 0x53, 0x41, 0x56, 0x41, 0x57};
        report("grupos de triggers", hook(0x32BBC0, grouped, &addGroups, originalGroups));
        const uint8_t stroked[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("onda personalizada", hook(0x3BFB60, stroked, &stroke, originalStroke));
        const uint8_t spinning[] = {0x80, 0xB9, 0xEC, 0x09, 0x00, 0x00, 0x00};
        report("rotación de la bola", hook(0x4EB600, spinning, &spin, originalSpin));
        const uint8_t mode[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        report("cambio de modo de la bola", hook(0x4FA150, mode, &switchMode, originalMode));
        report("lista compacta", hook(0x144910, mode, &listView, originalListView));
        report("celda compacta", hook(0x14D200, shifted, &cellClick, originalCellClick));
        report("celda local compacta", hook(0x14C7F0, shown, &localCell, originalLocalCell));
        const HMODULE engine = GetModuleHandleW(L"libcocos2d.dll");
        const uint8_t outline[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("borde de la onda", engine && hook(0x13270, outline, &polygon, originalPolygon, engine));
        const uint8_t streak[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x50};
        report("estela antigua", engine && hook(0x5EEF0, streak, &motion, originalMotion, engine));
    }

}
