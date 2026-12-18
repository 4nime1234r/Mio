#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <typeinfo>
#include "secciones/accesos.hpp"
#include "secciones/detalles.hpp"
#include "secciones/sonidos.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/registro.hpp"

namespace {

    constexpr uintptr_t managerRva = 0x90BFD0;
    constexpr uintptr_t playLayerOffset = 0x230;
    constexpr uintptr_t levelOffset = 0x878;
    constexpr uintptr_t pageLevelOffset = 0x1F8;
    constexpr uintptr_t practiceOffset = 0x32E0;

    constexpr uintptr_t optionsRva = 0x474C40;
    constexpr uintptr_t videoOptionsRva = 0x4CC770;
    constexpr uintptr_t questsRva = 0x9D810;
    constexpr uintptr_t mobileUiRva = 0x3AB7C0;
    constexpr uintptr_t resetLevelRva = 0x518C00;
    constexpr uintptr_t togglePracticeRva = 0x519FF0;
    constexpr uintptr_t menuMusicRva = 0x2766C0;
    constexpr uintptr_t saveGameRva = 0x98AD0;
    constexpr uintptr_t engineRva = 0x90BF60;

    constexpr uintptr_t statsRva = 0x2D6890;
    constexpr uintptr_t levelsRva = 0x219280;
    constexpr uintptr_t getStatRva = 0x2DB160;
    constexpr uintptr_t setStatRva = 0x2DB290;
    constexpr uintptr_t completedRva = 0x2E17A0;
    constexpr uintptr_t userCoinRva = 0x2E3630;
    constexpr uintptr_t pendingCoinRva = 0x2E37D0;
    constexpr uintptr_t levelKeyRva = 0x2E1530;
    constexpr uintptr_t coinKeyRva = 0x264610;
    constexpr uintptr_t saveLevelRva = 0x2209A0;

    constexpr int mainLevel = 1;
    constexpr int savedLevel = 3;

    std::string message;
    int pendingId = 0;
    std::string pendingName;
    bool pending = false;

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
    Function cocos(const char* name) {
        return reinterpret_cast<Function>(mio::cocosSymbol(name));
    }

    struct Polymorphic {
        virtual ~Polymorphic() = default;
    };

    void* runningScene() {
        static const auto director = cocos<void* (*)()>("?sharedDirector@CCDirector@cocos2d@@SAPEAV12@XZ");
        static const auto scene = cocos<void* (*)(void*)>("?getRunningScene@CCDirector@cocos2d@@QEAAPEAVCCScene@2@XZ");
        return director && scene ? scene(director()) : nullptr;
    }

    void* childOfType(void* node, const char* type) {
        static const auto children = cocos<void* (*)(void*)>("?getChildren@CCNode@cocos2d@@UEAAPEAVCCArray@2@XZ");
        static const auto count = cocos<unsigned (*)(void*)>("?count@CCArray@cocos2d@@QEBAIXZ");
        static const auto item = cocos<void* (*)(void*, unsigned)>(
            "?objectAtIndex@CCArray@cocos2d@@QEAAPEAVCCObject@2@I@Z");
        if (!node || !children || !count || !item) return nullptr;
        void* list = children(node);
        if (!list) return nullptr;
        for (unsigned index = 0; index < count(list); ++index) {
            void* child = item(list, index);
            if (child && std::strcmp(typeid(*static_cast<Polymorphic*>(child)).name(), type) == 0) return child;
        }
        return nullptr;
    }

    void* playLayer() {
        void* manager = *reinterpret_cast<void**>(game() + managerRva);
        return manager ? field<void*>(manager, playLayerOffset) : nullptr;
    }

    void* currentLevel() {
        if (void* layer = playLayer()) return field<void*>(layer, levelOffset);
        void* page = childOfType(runningScene(), "class LevelInfoLayer");
        return page ? field<void*>(page, pageLevelOffset) : nullptr;
    }

    int seeded(void* level, uintptr_t offset) {
        return field<int>(level, offset) - field<int>(level, offset + 4);
    }

    void zeroRsv(void* level, uintptr_t offset) {
        field<int>(level, offset) = field<int>(level, offset + 4);
        field<int>(level, offset + 8) = 0;
    }

    void zeroVsr(void* level, uintptr_t offset) {
        field<int>(level, offset) = 0;
        field<int>(level, offset + 8) = field<int>(level, offset + 4);
    }

    void removeKey(void* dictionary, const std::string& key) {
        static const auto remove = cocos<void (*)(void*, const std::string&)>(
            "?removeObjectForKey@CCDictionary@cocos2d@@QEAAXAEBV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Z");
        if (dictionary && remove) remove(dictionary, key);
    }

    void uncomplete(void* level) {
        void* stats = at<void* (*)()>(statsRva)();
        void* levels = at<void* (*)()>(levelsRva)();
        if (!stats || !levels) return;
        const auto stat = at<int (*)(void*, const char*)>(getStatRva);
        const auto setStat = at<void (*)(void*, const char*, int)>(setStatRva);
        const auto userCoin = at<bool (*)(void*, const char*)>(userCoinRva);
        const auto pendingCoin = at<bool (*)(void*, const char*)>(pendingCoinRva);
        const auto coinKey = at<const char* (*)(void*, int)>(coinKeyRva);

        const int id = seeded(level, 0x148);
        const int normal = field<int>(level, 0x39C + 8) - field<int>(level, 0x39C + 4);
        const int daily = seeded(level, 0x3E0);
        const int stars = seeded(level, 0x3FC);
        const int demon = seeded(level, 0x3EC);
        const int coins = field<int>(level, 0x40C);
        const int verified = seeded(level, 0x410);
        const bool gauntlet = field<bool>(level, 0x2D1);
        const bool platformer = field<int>(level, 0x3CC) == 5;

        if (normal >= 100 && at<bool (*)(void*, void*)>(completedRva)(stats, level)) {
            setStat(stats, "4", stat(stats, "4") - 1);
            void* completed = field<void*>(stats, 0x2C8);
            std::string key;
            at<std::string* (*)(void*, std::string*, int, bool, bool, bool, bool)>(levelKeyRva)(
                stats, &(key = std::string()), id, field<int>(level, 0x4C4) != mainLevel && daily <= 0, daily > 0,
                gauntlet, daily > 200000);
            removeKey(completed, key);
            if (stars > 0) {
                const std::string star = daily > 0 ? "dstar_" + std::to_string(daily)
                                                   : (gauntlet ? "gstar_" : "star_") + std::to_string(id);
                removeKey(completed, star);
                removeKey(completed, "demon_" + std::to_string(id));
                const char* kind = platformer ? "28" : "6";
                setStat(stats, kind, stat(stats, kind) - stars);
                if (demon > 0) setStat(stats, "5", stat(stats, "5") - 1);
                for (int coin = 0; coin < coins; ++coin) {
                    const std::string name = coinKey(level, coin + 1);
                    if (userCoin(stats, name.c_str()) && verified > 0) setStat(stats, "12", stat(stats, "12") - 1);
                }
            }
            for (int coin = 0; coin < coins; ++coin) {
                const std::string name = coinKey(level, coin + 1);
                if (verified > 0 && userCoin(stats, name.c_str())) removeKey(field<void*>(stats, 0x2D0), name);
                else if (pendingCoin(stats, name.c_str())) removeKey(field<void*>(stats, 0x2D8), name);
            }
        }

        field<int>(level, 0x3C0) = 0;
        zeroVsr(level, 0x39C);
        zeroRsv(level, 0x3B4);
        zeroRsv(level, 0x3A8);
        field<int>(level, 0x5E8) = 0;
        field<int>(level, 0x5B8) = 0;
        field<int>(level, 0x588) = 0;
        zeroRsv(level, 0x37C);
        zeroRsv(level, 0x388);
        field<std::string>(level, 0x518).clear();
        at<void (*)(void*, void*)>(saveLevelRva)(levels, level);
    }

    void show(void* layer) {
        if (!layer) return;
        using Show = void (*)(void*);
        reinterpret_cast<Show>((*static_cast<void***>(layer))[0x428 / 8])(layer);
    }

    void resetVolume() {
        void* engine = *reinterpret_cast<void**>(game() + engineRva);
        if (!engine) return;
        const HMODULE fmod = GetModuleHandleW(L"fmod.dll");
        const auto volume = fmod ? reinterpret_cast<int (*)(void*, float)>(GetProcAddress(
                                       fmod, "?setVolume@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@M@Z"))
                                 : nullptr;
        if (!volume) return;
        const float music = field<float>(engine, 0x200);
        field<float>(engine, 0x200) = 1.f;
        field<float>(engine, 0x204) = 1.f;
        if (void* channel = field<void*>(engine, 0x228)) volume(channel, 1.f);
        if (void* channel = field<void*>(engine, 0x248)) volume(channel, 1.f);
        void* manager = *reinterpret_cast<void**>(game() + managerRva);
        if (music <= 0.f && manager && !playLayer()) at<void (*)(void*)>(menuMusicRva)(manager);
    }

    std::wstring gameFolder() {
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        std::wstring folder = path;
        return folder.substr(0, folder.find_last_of(L'\\'));
    }

    void openFolder(const std::wstring& folder) {
        CreateDirectoryW(folder.c_str(), nullptr);
        ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void restart() {
        static const auto application = cocos<void* (*)()>("?sharedApplication@CCApplication@cocos2d@@SAPEAV12@XZ");
        if (!application) return;
        at<void (*)(void*, bool)>(saveGameRva)(application(), true);
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(path, nullptr, nullptr, nullptr, FALSE, 0, nullptr, gameFolder().c_str(), &startup, &process)) {
            message = "No se pudo reiniciar el juego";
            return;
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        ExitProcess(0);
    }

}

namespace mio {

    void* openLevel() {
        return currentLevel();
    }

    bool songCorner(float& x, float& y) {
        static const auto children = cocos<void* (*)(void*)>("?getChildren@CCNode@cocos2d@@UEAAPEAVCCArray@2@XZ");
        static const auto count = cocos<unsigned (*)(void*)>("?count@CCArray@cocos2d@@QEBAIXZ");
        static const auto item = cocos<void* (*)(void*, unsigned)>("?objectAtIndex@CCArray@cocos2d@@QEAAPEAVCCObject@2@I@Z");
        static const auto seen = cocos<bool (*)(void*)>("?isVisible@CCNode@cocos2d@@UEAA_NXZ");
        static const auto extent = cocos<const float* (*)(void*)>("?getContentSize@CCNode@cocos2d@@UEBAAEBVCCSize@2@XZ");
        static const auto toWorld = cocos<float* (*)(void*, float*, const float*)>(
            "?convertToWorldSpace@CCNode@cocos2d@@QEAA?AVCCPoint@2@AEBV32@@Z");
        static const auto director = cocos<void* (*)()>("?sharedDirector@CCDirector@cocos2d@@SAPEAV12@XZ");
        static const auto winSize = cocos<float* (*)(void*, float*)>("?getWinSize@CCDirector@cocos2d@@QEAA?AVCCSize@2@XZ");
        if (!children || !count || !item || !seen || !extent || !toWorld || !director || !winSize) return false;
        void* scene = runningScene();
        void* page = childOfType(scene, "class LevelInfoLayer");
        if (!page) return false;
        void* above = children(scene);
        bool passed = false;
        for (unsigned index = 0; above && index < count(above); ++index) {
            void* child = item(above, index);
            if (child == page) passed = true;
            else if (passed && child && seen(child)) {
                const char* type = typeid(*static_cast<Polymorphic*>(child)).name();
                if (std::strstr(type, "Popup") || std::strstr(type, "Layer")) return false;
            }
        }
        void* widget = childOfType(page, "class CustomSongWidget");
        if (!widget || !seen(widget)) return false;
        void* panel = childOfType(widget, "class cocos2d::extension::CCScale9Sprite");
        if (!panel) return false;
        const float* size = extent(panel);
        const float corner[2] = {0.f, size[1]};
        float world[2]{};
        float window[2]{};
        toWorld(panel, world, corner);
        winSize(director(), window);
        if (window[0] <= 0.f || window[1] <= 0.f) return false;
        x = world[0] / window[0];
        y = 1.f - world[1] / window[1];
        return true;
    }

    void restartLevel() {
        if (void* layer = playLayer()) at<void (*)(void*)>(resetLevelRva)(layer);
    }

    void shortcut(const std::string& name) {
        message.clear();
        log("acceso: %s", name.c_str());
        void* layer = playLayer();
        if (name == "Options") {
            if (void* scene = runningScene()) at<void (*)(void*, bool)>(optionsRva)(scene, false);
        } else if (name == "Graphics Settings") show(at<void* (*)()>(videoOptionsRva)());
        else if (name == "Quests Page") show(at<void* (*)()>(questsRva)());
        else if (name == "Open Mobile UI") show(at<void* (*)()>(mobileUiRva)());
        else if (name == "Reset Level") {
            if (layer) at<void (*)(void*)>(resetLevelRva)(layer);
            else message = "Solo dentro de un nivel";
        } else if (name == "Practice Mode") {
            if (layer) at<void (*)(void*, bool)>(togglePracticeRva)(layer, !field<bool>(layer, practiceOffset));
            else message = "Solo dentro de un nivel";
        } else if (name == "Place Checkpoint" || name == "Remove Checkpoint") {
            if (!layer || !field<bool>(layer, practiceOffset)) message = "Solo en modo pr\xC3\xA1" "ctica";
            else if (name == "Place Checkpoint") at<void (*)(void*)>(0x516630)(layer);
            else at<void (*)(void*, bool)>(0x5170D0)(layer, false);
        } else if (name == "Level Password") {
            void* level = currentLevel();
            const int password = level ? seeded(level, 0x41C) : 0;
            if (!level) message = "Abre o juega un nivel";
            else if (password == 0 || password == 1) message = "Este nivel no tiene contrase\xC3\xB1" "a";
            else message = "Contrase\xC3\xB1" "a: " + std::to_string(password).substr(1);
        } else if (name == "Recount Secret Coins") message = recountCoins();
        else if (name == "Inject DLL") message = injectLibrary();
        else if (name == "Change Song") message = changeSong(currentLevel());
        else if (name == "Restore Song") message = restoreSong(currentLevel());
        else if (name == "Reset Volume") resetVolume();
        else if (name == "Uncomplete Level") {
            void* level = currentLevel();
            if (!level || field<int>(level, 0x4C4) != savedLevel) {
                message = "Abre o juega un nivel en l\xC3\xADnea guardado";
                return;
            }
            pendingId = seeded(level, 0x148);
            pendingName = field<std::string>(level, 0x158);
            pending = true;
        } else if (name == "Resources") openFolder(gameFolder() + L"\\Resources");
        else if (name == "AppData") {
            wchar_t local[MAX_PATH]{};
            if (GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH)) openFolder(std::wstring(local) + L"\\GeometryDash");
        } else if (name == "Mio AppData") openFolder(gameFolder() + L"\\Mio");
        else if (name == "Crash Game") RaiseException(EXCEPTION_ACCESS_VIOLATION, EXCEPTION_NONCONTINUABLE, 0, nullptr);
        else if (name == "Restart Game") restart();
    }

    bool uncompleteAsked(std::string& level) {
        if (pending) level = pendingName;
        return pending;
    }

    void answerUncomplete(bool accepted) {
        pending = false;
        if (!accepted) return;
        void* level = currentLevel();
        if (!level || seeded(level, 0x148) != pendingId) {
            message = "El nivel ya no est\xC3\xA1 abierto";
            return;
        }
        uncomplete(level);
        log("completado borrado del nivel %d", pendingId);
        message = "Completado borrado";
    }

    const std::string& shortcutMessage() {
        return message;
    }

}
