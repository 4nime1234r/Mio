#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>
#include "nucleo/bypass.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/restaurar.hpp"

namespace {

    uint8_t* base() {
        return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    }

    struct Patch {
        uintptr_t rva;
        uint8_t size;
        uint8_t original[7];
        uint8_t replacement[7];
        std::atomic<bool>* wanted;
        bool applied;
    };

    Patch patches[] = {
        {0x51655C, 5, {0xBE, 0xF4, 0x01, 0x00, 0x00}, {0xBE, 0xFF, 0xFF, 0xFF, 0x7F}, &mio::checkpointLimit},
        {0x4CBB4D, 2, {0x76, 0x03}, {0xEB, 0x03}, &mio::lowVolume},
        {0x18230F, 2, {0x76, 0x03}, {0xEB, 0x03}, &mio::lowVolume},
        {0x1823B1, 2, {0x76, 0x03}, {0xEB, 0x03}, &mio::lowVolume},
        {0x0845C4, 2, {0x76, 0x17}, {0xEB, 0x31}, &mio::sliderLimit},
        {0x111059, 7, {0x41, 0x81, 0xF8, 0x10, 0x27, 0x00, 0x00}, {0x41, 0x81, 0xF8, 0xFF, 0xFF, 0xFF, 0x7F}, &mio::noShortNumbers},
        {0x111083, 7, {0x41, 0x81, 0xF8, 0xE8, 0x03, 0x00, 0x00}, {0x41, 0x81, 0xF8, 0xFF, 0xFF, 0xFF, 0x7F}, &mio::noShortNumbers},
        {0x31CF9D, 6, {0x0F, 0x85, 0x07, 0xFE, 0xFF, 0xFF}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90}, &mio::coinsInPractice},
        {0x31D01A, 6, {0x0F, 0x85, 0x8A, 0xFD, 0xFF, 0xFF}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90}, &mio::coinsInPractice},
        {0x31C45F, 6, {0x0F, 0x85, 0x45, 0x09, 0x00, 0x00}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90}, &mio::allModesPlatformer},
        {0x31C61E, 6, {0x0F, 0x85, 0x86, 0x07, 0x00, 0x00}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90}, &mio::allModesPlatformer},
        {0x1F5AD7, 5, {0x3D, 0xE8, 0x03, 0x00, 0x00}, {0x3D, 0xFF, 0xFF, 0xFF, 0x7F}, &mio::customObjectBypass},
        {0x1F5C6E, 5, {0x3D, 0xC8, 0x00, 0x00, 0x00}, {0x3D, 0xFF, 0xFF, 0xFF, 0x7F}, &mio::customObjectBypass},
        {0x1F5E62, 5, {0x3D, 0xE8, 0x03, 0x00, 0x00}, {0x3D, 0xFF, 0xFF, 0xFF, 0x7F}, &mio::customObjectBypass},
        {0x400AE3, 6, {0x0F, 0x82, 0x0C, 0x01, 0x00, 0x00}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90}, &mio::smoothEditorTrail},
        {0x1C50D7, 2, {0x75, 0x12}, {0xEB, 0x12}, &mio::playtestZoom},
        {0x2C662B, 3, {0x83, 0xFA, 0x06}, {0x83, 0xFA, 0x01}, &mio::toolboxBypass},
        {0x2C6630, 3, {0x83, 0xFA, 0x0C}, {0x83, 0xFA, 0x7F}, &mio::toolboxBypass},
        {0x2C6635, 5, {0xBA, 0x0C, 0x00, 0x00, 0x00}, {0xBA, 0x7F, 0x00, 0x00, 0x00}, &mio::toolboxBypass},
        {0x2C663C, 5, {0xBA, 0x06, 0x00, 0x00, 0x00}, {0xBA, 0x01, 0x00, 0x00, 0x00}, &mio::toolboxBypass},
        {0x2C66BB, 3, {0x83, 0xFA, 0x02}, {0x83, 0xFA, 0x01}, &mio::toolboxBypass},
        {0x2C66C0, 3, {0x83, 0xFA, 0x03}, {0x83, 0xFA, 0x7F}, &mio::toolboxBypass},
        {0x2C66C5, 5, {0xBA, 0x03, 0x00, 0x00, 0x00}, {0xBA, 0x7F, 0x00, 0x00, 0x00}, &mio::toolboxBypass},
        {0x2C66CC, 5, {0xBA, 0x02, 0x00, 0x00, 0x00}, {0xBA, 0x01, 0x00, 0x00, 0x00}, &mio::toolboxBypass},
        {0x835C0C, 4, {0x80, 0x67, 0x6A, 0x48}, {0x28, 0x6B, 0x6E, 0x4E}, &mio::editorExtension},
        {0x4D6D08, 2, {0x74, 0x10}, {0xEB, 0x10}, &mio::levelEdit},
        {0x4DB0F6, 6, {0x0F, 0x84, 0x32, 0x01, 0x00, 0x00}, {0xE9, 0x33, 0x01, 0x00, 0x00, 0x90}, &mio::levelEdit},
        {0x4DB2B5, 2, {0x74, 0x14}, {0xEB, 0x14}, &mio::levelEdit},
    };

    using UpdateLabel = void (*)(void* input, void* text);
    using SetAllowedChars = void (*)(void* input, std::string characters);
    using GetUGV = bool (*)(void* manager, const char* key);
    using GetStat = int (*)(void* manager, const char* key);
    using LayerInit = bool (*)(void* layer);
    using Button = void (*)(void* layer, void* sender);
    using LayerAction = void (*)(void* layer);
    using MainLevel = void* (*)(void* manager, int id, bool noString);

    UpdateLabel originalUpdateLabel;
    GetUGV originalGetUGV;
    GetStat originalGetStat;
    LayerInit originalCreatorInit;
    Button originalCreatorVault;
    Button originalTreasureRoom;
    Button originalOptionsVault;
    Button originalDoor;
    LayerAction originalSecretDoor;
    MainLevel originalMainLevel;

    constexpr uintptr_t maxLengthOffset = 608;
    constexpr uintptr_t requiredCoinsOffset = 1188;

    const char* passKey = nullptr;
    const char* statKey = nullptr;
    int minimumStat = 0;

    void updateLabel(void* input, void* text) {
        if (mio::characterFilter) {
            reinterpret_cast<SetAllowedChars>(base() + 0x54D20)(
                input, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!@#$%^&*()-=_+`~[]{}/?.>,<\\|;:'\" ");
        }
        if (mio::textLength) {
            mio::remember(input, maxLengthOffset, sizeof(int), &mio::textLength);
            *reinterpret_cast<int*>(static_cast<char*>(input) + maxLengthOffset) = 0x7FFFFFFF;
        }
        originalUpdateLabel(input, text);
    }

    bool getUGV(void* manager, const char* key) {
        const bool result = originalGetUGV(manager, key);
        if (passKey && std::strcmp(key, passKey) == 0) {
            passKey = nullptr;
            return true;
        }
        if (result) return true;
        if (!mio::unlockShops) return false;
        for (const char* shop : {"11", "20", "34", "35"})
            if (std::strcmp(key, shop) == 0) return true;
        return false;
    }

    int getStat(void* manager, const char* key) {
        int value = originalGetStat(manager, key);
        if (statKey && std::strcmp(key, statKey) == 0) {
            if (minimumStat > value) value = minimumStat;
            statKey = nullptr;
        }
        return value;
    }

    void expectStat(const char* key, int minimum) {
        statKey = key;
        minimumStat = minimum;
    }

    void forget() {
        passKey = nullptr;
        statKey = nullptr;
    }

    bool creatorInit(void* layer) {
        if (mio::treasureRoom) passKey = "5";
        if (mio::unlockVaults) expectStat("13", 51);
        const bool result = originalCreatorInit(layer);
        forget();
        return result;
    }

    void creatorVault(void* layer, void* sender) {
        if (mio::unlockVaults) expectStat("13", 51);
        originalCreatorVault(layer, sender);
        forget();
    }

    void openTreasure(void* layer, void* sender) {
        if (mio::treasureRoom) passKey = "5";
        originalTreasureRoom(layer, sender);
        forget();
    }

    void optionsVault(void* layer, void* sender) {
        if (mio::unlockVaults) expectStat("12", 11);
        originalOptionsVault(layer, sender);
        forget();
    }

    void door(void* layer, void* sender) {
        if (mio::unlockVaults) passKey = "4";
        originalDoor(layer, sender);
        forget();
    }

    void secretDoor(void* layer) {
        if (mio::unlockVaults) passKey = "6";
        originalSecretDoor(layer);
        forget();
    }

    void* mainLevel(void* manager, int id, bool noString) {
        void* level = originalMainLevel(manager, id, noString);
        if (level && mio::mainLevels) {
            mio::remember(level, requiredCoinsOffset, sizeof(int), &mio::mainLevels);
            *reinterpret_cast<int*>(static_cast<char*>(level) + requiredCoinsOffset) = 0;
        }
        return level;
    }

}

namespace mio {

    void installBypass(Report report) {
        const uint8_t stack18[] = {0x48, 0x89, 0x5C, 0x24, 0x18};
        const uint8_t stack10[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        const uint8_t stack08[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
        const uint8_t stack20[] = {0x48, 0x89, 0x5C, 0x24, 0x20};
        const uint8_t frame[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};

        report("texto y letras", hook(0x55D20, stack18, &updateLabel, originalUpdateLabel));
        report("tiendas", hook(0x27E9C0, stack18, &getUGV, originalGetUGV));
        report("estadisticas de bovedas", hook(0x2DB160, stack18, &getStat, originalGetStat));
        report("menu de creador", hook(0x1356B0, frame, &creatorInit, originalCreatorInit));
        report("boveda del creador", hook(0x1384A0, stack10, &creatorVault, originalCreatorVault));
        report("sala del tesoro", hook(0x138CD0, stack10, &openTreasure, originalTreasureRoom));
        report("boveda de opciones", hook(0x4CBD30, stack10, &optionsVault, originalOptionsVault));
        report("puerta secreta", hook(0x57A3E0, stack10, &door, originalDoor));
        report("puerta de niveles", hook(0x446030, stack08, &secretDoor, originalSecretDoor));
        report("niveles principales", hook(0x21BBA0, stack20, &mainLevel, originalMainLevel));

        for (const Patch& patch : patches)
            report("parche", std::memcmp(base() + patch.rva, patch.original, patch.size) == 0);
    }

    void applyPatches() {
        for (Patch& patch : patches) {
            const bool wanted = patch.wanted->load();
            if (wanted == patch.applied) continue;
            uint8_t* target = base() + patch.rva;
            const uint8_t* expected = wanted ? patch.original : patch.replacement;
            if (std::memcmp(target, expected, patch.size) != 0) continue;
            DWORD old;
            if (!VirtualProtect(target, patch.size, PAGE_EXECUTE_READWRITE, &old)) continue;
            std::memcpy(target, wanted ? patch.replacement : patch.original, patch.size);
            VirtualProtect(target, patch.size, old, &old);
            FlushInstructionCache(GetCurrentProcess(), target, patch.size);
            patch.applied = wanted;
        }
    }

}
