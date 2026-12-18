#include <windows.h>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <unordered_set>
#include <unordered_map>
#include <vector>
#include "secciones/practica.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/restaurar.hpp"
#include "macros/macros.hpp"

namespace {

    using Store = void (*)(void* layer, void* checkpoint);
    using Load = void (*)(void* layer, void* checkpoint);
    using Position = const float* (*)(void* object);
    using Count = unsigned (*)(void* array);
    using At = void* (*)(void* array, unsigned index);
    using SetReverb = int (*)(void* system, int instance, const float* properties);

    constexpr uintptr_t player1Offset = 0xDB8;
    constexpr uintptr_t player2Offset = 0xDC0;
    constexpr uintptr_t settingsOffset = 0xDC8;
    constexpr uintptr_t startPosArrayOffset = 0x3278;
    constexpr uintptr_t dualModeOffset = 0x422;
    constexpr uintptr_t practiceOffset = 0x32E0;
    constexpr uintptr_t objectIdOffset = 0x40C;
    constexpr uintptr_t startSettingsOffset = 0x740;
    constexpr uintptr_t modeOffset = 0x148;
    constexpr uintptr_t speedOffset = 0x14C;
    constexpr uintptr_t miniOffset = 0x150;
    constexpr uintptr_t dualOffset = 0x151;
    constexpr uintptr_t engineRva = 0x90BF60;
    constexpr uintptr_t systemOffset = 0x230;

    struct Field {
        uint32_t offset;
        uint32_t size;
    };

    #include "datos/practica_campos.inc"
    #include "datos/practica_memoria.inc"

    struct PointDouble { uint64_t words[2]; };
    struct Physics { uint64_t words[6]; };

    using ArrayCount = unsigned (*)(void* array);
    using ArrayAt = void* (*)(void* array, unsigned index);
    using ArrayClear = void (*)(void* array);
    using ArrayAdd = void (*)(void* array, void* object);

    struct PlayerState {
        std::vector<uint8_t> plain;
        std::map<int, bool> holdingButtons;
        std::map<int, bool> touchedForceIds;
        std::unordered_map<int, PointDouble> rotateObjectsRelated;
        std::unordered_map<int, void*> potentialSlopeMap;
        std::unordered_set<int> usedRings;
        std::unordered_set<int> touchedRings;
        std::vector<float> playerFollowFloats;
        std::string currentRobotAnimation;
        std::vector<void*> touchingRings;
        float position[2] = {};
        float rotation = 0.f;
        bool present = false;
    };

    struct State {
        std::vector<uint8_t> layer;
        std::vector<uint8_t> memory[2];
        std::unordered_map<int, Physics> gameObjectPhysics;
        PlayerState players[2];
    };

    Store originalStore;
    Load originalLoad;
    std::unordered_map<void*, State> states;
    int reverbApplied = -1;

    uint8_t* game() {
        return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    }

    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    bool fixing() {
        if (mio::macroRecording()) return mio::macroFix == 0;
        return mio::practiceFix;
    }

    bool byMemory() {
        return mio::macroRecording() && mio::macroFix == 1;
    }

    void* method(void* object, size_t offset) {
        return (*static_cast<void***>(object))[offset / sizeof(void*)];
    }

    void* cocos(const char* symbol) {
        return reinterpret_cast<void*>(mio::cocosSymbol(symbol));
    }

    template <size_t N>
    void copyOut(void* object, const Field (&fields)[N], std::vector<uint8_t>& data) {
        data.clear();
        for (const Field& item : fields) {
            const auto from = static_cast<uint8_t*>(object) + item.offset;
            data.insert(data.end(), from, from + item.size);
        }
    }

    template <size_t N>
    void copyBack(void* object, const Field (&fields)[N], const std::vector<uint8_t>& data) {
        size_t at = 0;
        for (const Field& item : fields) {
            if (at + item.size > data.size()) return;
            std::memcpy(static_cast<uint8_t*>(object) + item.offset, data.data() + at, item.size);
            at += item.size;
        }
    }

    void savePlayer(void* player, PlayerState& state) {
        state.present = true;
        copyOut(player, playerFields, state.plain);
        state.holdingButtons = field<std::map<int, bool>>(player, at_holdingButtons);
        state.touchedForceIds = field<std::map<int, bool>>(player, at_touchedForceIds);
        state.rotateObjectsRelated = field<std::unordered_map<int, PointDouble>>(player, at_rotateObjectsRelated);
        state.potentialSlopeMap = field<std::unordered_map<int, void*>>(player, at_potentialSlopeMap);
        state.usedRings = field<std::unordered_set<int>>(player, at_usedRings);
        state.touchedRings = field<std::unordered_set<int>>(player, at_touchedRings);
        state.playerFollowFloats = field<std::vector<float>>(player, at_playerFollowFloats);
        state.currentRobotAnimation = field<std::string>(player, at_currentRobotAnimation);
        const float* position = reinterpret_cast<Position>(method(player, 0xC8))(player);
        state.position[0] = position[0];
        state.position[1] = position[1];
        state.rotation = reinterpret_cast<float (*)(void*)>(method(player, 0x168))(player);
        state.touchingRings.clear();
        static const auto count = reinterpret_cast<ArrayCount>(cocos("?count@CCArray@cocos2d@@QEBAIXZ"));
        static const auto at = reinterpret_cast<ArrayAt>(cocos("?objectAtIndex@CCArray@cocos2d@@QEAAPEAVCCObject@2@I@Z"));
        void* rings = field<void*>(player, at_touchingRings);
        if (rings && count && at)
            for (unsigned index = 0, total = count(rings); index < total; ++index) state.touchingRings.push_back(at(rings, index));
    }

    void loadPlayer(void* player, const PlayerState& state) {
        copyBack(player, playerFields, state.plain);
        field<std::map<int, bool>>(player, at_holdingButtons) = state.holdingButtons;
        field<std::map<int, bool>>(player, at_touchedForceIds) = state.touchedForceIds;
        field<std::unordered_map<int, PointDouble>>(player, at_rotateObjectsRelated) = state.rotateObjectsRelated;
        field<std::unordered_map<int, void*>>(player, at_potentialSlopeMap) = state.potentialSlopeMap;
        field<std::unordered_set<int>>(player, at_usedRings) = state.usedRings;
        field<std::unordered_set<int>>(player, at_touchedRings) = state.touchedRings;
        field<std::vector<float>>(player, at_playerFollowFloats) = state.playerFollowFloats;
        field<std::string>(player, at_currentRobotAnimation) = state.currentRobotAnimation;
        reinterpret_cast<void (*)(void*, const float*)>(method(player, 0xB8))(player, state.position);
        reinterpret_cast<void (*)(void*, float)>(method(player, 0x160))(player, state.rotation);
        static const auto clear = reinterpret_cast<ArrayClear>(cocos("?removeAllObjects@CCArray@cocos2d@@QEAAXXZ"));
        static const auto add = reinterpret_cast<ArrayAdd>(cocos("?addObject@CCArray@cocos2d@@QEAAXPEAVCCObject@2@@Z"));
        void* rings = field<void*>(player, at_touchingRings);
        if (!rings || !clear || !add) return;
        clear(rings);
        for (void* object : state.touchingRings) add(rings, object);
    }

    void store(void* layer, void* checkpoint) {
        if (checkpoint && fixing()) {
            State& state = states[checkpoint];
            state.memory[0].clear();
            state.memory[1].clear();
            copyOut(layer, layerFields, state.layer);
            state.gameObjectPhysics = field<std::unordered_map<int, Physics>>(layer, at_gameObjectPhysics);
            void* first = field<void*>(layer, player1Offset);
            void* second = field<void*>(layer, player2Offset);
            state.players[0].present = state.players[1].present = false;
            if (first) savePlayer(first, state.players[0]);
            if (second && field<uint8_t>(layer, dualModeOffset)) savePlayer(second, state.players[1]);
        } else if (checkpoint && byMemory()) {
            State& state = states[checkpoint];
            state.layer.clear();
            const uintptr_t offsets[2] = {player1Offset, player2Offset};
            for (int index = 0; index < 2; ++index) {
                state.memory[index].clear();
                if (void* player = field<void*>(layer, offsets[index])) copyOut(player, memoryFields, state.memory[index]);
            }
        } else if (checkpoint) {
            states.erase(checkpoint);
        }
        originalStore(layer, checkpoint);
    }

    void load(void* layer, void* checkpoint) {
        originalLoad(layer, checkpoint);
        if (!field<uint8_t>(layer, practiceOffset)) return;
        const auto found = states.find(checkpoint);
        if (found == states.end()) return;
        const State& state = found->second;
        if (byMemory()) {
            const uintptr_t offsets[2] = {player1Offset, player2Offset};
            for (int index = 0; index < 2; ++index) {
                void* player = field<void*>(layer, offsets[index]);
                if (!player || state.memory[index].empty()) continue;
                copyBack(player, memoryFields, state.memory[index]);
                const float* at = reinterpret_cast<Position>(method(player, 0xC8))(player);
                const float position[2] = {at[0], at[1]};
                reinterpret_cast<void (*)(void*, const float*)>(method(player, 0xB8))(player, position);
            }
            return;
        }
        if (!fixing() || state.layer.empty()) return;
        copyBack(layer, layerFields, state.layer);
        field<std::unordered_map<int, Physics>>(layer, at_gameObjectPhysics) = state.gameObjectPhysics;
        const uintptr_t offsets[2] = {player1Offset, player2Offset};
        for (int index = 0; index < 2; ++index) {
            void* player = field<void*>(layer, offsets[index]);
            if (player && state.players[index].present) loadPlayer(player, state.players[index]);
        }
    }

    float positionX(void* object) {
        return reinterpret_cast<Position>((*static_cast<void***>(object))[0xC8 / sizeof(void*)])(object)[0];
    }

    int modeFor(int id) {
        switch (id) {
            case 12: return 0;
            case 13: return 1;
            case 47: return 2;
            case 111: return 3;
            case 660: return 4;
            case 745: return 5;
            case 1331: return 6;
            case 1933: return 7;
            default: return -1;
        }
    }

    int speedFor(int id) {
        switch (id) {
            case 200: return 1;
            case 201: return 0;
            case 202: return 2;
            case 203: return 3;
            case 1334: return 4;
            default: return -1;
        }
    }

}

namespace mio {

    void applyStartPos(void* layer, const std::vector<void*>& objects) {
        if (!smartStartPos) return;
        void* level = field<void*>(layer, settingsOffset);
        void* array = field<void*>(layer, startPosArrayOffset);
        if (!level || !array) return;
        static const auto count = reinterpret_cast<Count>(mio::cocosSymbol("?count@CCArray@cocos2d@@QEBAIXZ"));
        static const auto at = reinterpret_cast<At>(mio::cocosSymbol("?objectAtIndex@CCArray@cocos2d@@QEAAPEAVCCObject@2@I@Z"));
        if (!count || !at) return;

        for (unsigned index = 0, total = count(array); index < total; ++index) {
            void* startPos = at(array, index);
            void* settings = field<void*>(startPos, startSettingsOffset);
            if (!settings) continue;
            const float limit = positionX(startPos) + 10.f;
            int mode = field<int>(level, modeOffset);
            int speed = field<int>(level, speedOffset);
            uint8_t mini = field<uint8_t>(level, miniOffset);
            uint8_t dual = field<uint8_t>(level, dualOffset);
            float modeAt = -1e9f, speedAt = -1e9f, miniAt = -1e9f, dualAt = -1e9f;

            for (void* object : objects) {
                const int id = field<int>(object, objectIdOffset);
                const int nextMode = modeFor(id);
                const int nextSpeed = speedFor(id);
                const bool isMini = id == 101 || id == 99;
                const bool isDual = id == 286 || id == 287;
                if (nextMode < 0 && nextSpeed < 0 && !isMini && !isDual) continue;
                const float x = positionX(object);
                if (x >= limit) continue;
                if (nextMode >= 0 && x >= modeAt) { modeAt = x; mode = nextMode; }
                if (nextSpeed >= 0 && x >= speedAt) { speedAt = x; speed = nextSpeed; }
                if (isMini && x >= miniAt) { miniAt = x; mini = id == 101; }
                if (isDual && x >= dualAt) { dualAt = x; dual = id == 286; }
            }

            remember(settings, modeOffset, 4, &smartStartPos);
            remember(settings, speedOffset, 4, &smartStartPos);
            remember(settings, miniOffset, 2, &smartStartPos);
            if (smartMode) field<int>(settings, modeOffset) = mode;
            if (smartSpeed) field<int>(settings, speedOffset) = speed;
            if (smartMini) field<uint8_t>(settings, miniOffset) = mini;
            if (smartDual) field<uint8_t>(settings, dualOffset) = dual;
        }
    }

    void reverbFrame() {
        const int wanted = reverbEffect ? reverbPreset : -1;
        if (wanted == reverbApplied) return;
        void* engine = *reinterpret_cast<void**>(game() + engineRva);
        if (!engine) return;
        void* system = field<void*>(engine, systemOffset);
        static const auto setReverb = reinterpret_cast<SetReverb>(GetProcAddress(
            GetModuleHandleW(L"fmod.dll"),
            "?setReverbProperties@System@FMOD@@QEAA?AW4FMOD_RESULT@@HPEBUFMOD_REVERB_PROPERTIES@@@Z"));
        if (!system || !setReverb) return;
        reverbApplied = wanted;
        const float presets[3][12] = {
            {1100.f, 7.f, 11.f, 5000.f, 83.f, 100.f, 100.f, 250.f, 0.f, 6050.f, 88.f, -9.f},
            {3900.f, 20.f, 29.f, 5000.f, 70.f, 100.f, 100.f, 250.f, 0.f, 5600.f, 50.f, -6.f},
            {2900.f, 15.f, 22.f, 5000.f, 100.f, 100.f, 100.f, 250.f, 0.f, 20000.f, 59.f, -5.f},
        };
        const float none[12] = {1000.f, 7.f, 11.f, 5000.f, 100.f, 100.f, 100.f, 250.f, 0.f, 20.f, 96.f, -80.f};
        setReverb(system, 0, wanted < 0 || wanted > 2 ? none : presets[wanted]);
    }

    void installPractice(Report report) {
        const uint8_t storeStart[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("guardar punto de practica", hook(0x516510, storeStart, &store, originalStore));

        const uint8_t loadStart[] = {0x48, 0x85, 0xD2, 0x0F, 0x84, 0xA0, 0x08, 0x00, 0x00};
        report("cargar punto de practica", hookNullChecked(0x516820, loadStart, &load, originalLoad));
    }

}
