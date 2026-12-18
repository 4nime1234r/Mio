#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "secciones/sonidos.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

namespace {

    constexpr uintptr_t engineRva = 0x90BF60;
    constexpr uintptr_t systemOffset = 560;
    constexpr uintptr_t songIdOffset = 680;
    constexpr uintptr_t trackOffset = 676;
    constexpr const char* songsFile = "Mio\\canciones.txt";

    using SongPath = std::string* (*)(void* manager, std::string* result, int id);
    using TrackPath = std::string* (*)(std::string* result, int track);

    SongPath originalSong;
    TrackPath originalTrack;

    std::map<std::string, std::string> songs;
    std::map<std::string, std::vector<std::string>> shelf;
    constexpr const char* shelfFile = "Mio\\lista_canciones.txt";
    bool songsLoaded = false;
    std::vector<void*> presses;
    std::vector<void*> releases;
    bool soundsLoaded = false;

    template <class Function>
    Function sound(const char* name) {
        const HMODULE module = GetModuleHandleW(L"fmod.dll");
        return module ? reinterpret_cast<Function>(GetProcAddress(module, name)) : nullptr;
    }

    void* soundSystem() {
        auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        void* engine = *reinterpret_cast<void**>(base + engineRva);
        return engine ? *reinterpret_cast<void**>(static_cast<char*>(engine) + systemOffset) : nullptr;
    }

    std::string narrow(const wchar_t* text) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
        std::string out(size > 0 ? size - 1 : 0, 0);
        if (size > 1) WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
        return out;
    }

    void loadSounds(const std::wstring& pattern, std::vector<void*>& out) {
        static const auto create = sound<int (*)(void*, const char*, unsigned, void*, void**)>(
            "?createSound@System@FMOD@@QEAA?AW4FMOD_RESULT@@PEBDIPEAUFMOD_CREATESOUNDEXINFO@@PEAPEAVSound@2@@Z");
        void* system = soundSystem();
        if (!system || !create) return;
        WIN32_FIND_DATAW found{};
        const HANDLE search = FindFirstFileW((L"Mio\\sonidos_clic\\" + pattern).c_str(), &found);
        if (search == INVALID_HANDLE_VALUE) return;
        do {
            const std::string path = "Mio\\sonidos_clic\\" + narrow(found.cFileName);
            void* handle = nullptr;
            if (create(system, path.c_str(), 0x108, nullptr, &handle) == 0 && handle) out.push_back(handle);
        } while (FindNextFileW(search, &found));
        FindClose(search);
    }

    void play(void* handle) {
        static const auto start = sound<int (*)(void*, void*, void*, bool, void**)>(
            "?playSound@System@FMOD@@QEAA?AW4FMOD_RESULT@@PEAVSound@2@PEAVChannelGroup@2@_NPEAPEAVChannel@2@@Z");
        static const auto volume = sound<int (*)(void*, float)>(
            "?setVolume@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@M@Z");
        static const auto pause = sound<int (*)(void*, bool)>(
            "?setPaused@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@_N@Z");
        void* system = soundSystem();
        void* channel = nullptr;
        if (!system || !start || !volume || !pause || start(system, handle, nullptr, true, &channel) != 0 || !channel) return;
        volume(channel, mio::clickVolume / 100.f);
        pause(channel, false);
    }

    void loadSongs() {
        if (songsLoaded) return;
        songsLoaded = true;
        FILE* handle = nullptr;
        if (fopen_s(&handle, songsFile, "rb") != 0 || !handle) return;
        char line[2048];
        while (std::fgets(line, sizeof(line), handle)) {
            line[std::strcspn(line, "\r\n")] = 0;
            char* split = std::strchr(line, '|');
            if (!split) continue;
            *split = 0;
            songs[line] = split + 1;
        }
        std::fclose(handle);
        if (fopen_s(&handle, shelfFile, "rb") == 0 && handle) {
            while (std::fgets(line, sizeof(line), handle)) {
                line[std::strcspn(line, "\r\n")] = 0;
                char* split = std::strchr(line, '|');
                if (!split) continue;
                *split = 0;
                shelf[line].push_back(split + 1);
            }
            std::fclose(handle);
        }
        for (const auto& [key, path] : songs) {
            bool known = false;
            for (const std::string& entry : shelf[key]) known = known || entry == path;
            if (!known) shelf[key].push_back(path);
        }
    }

    void shelve(const std::string& key, const std::string& path) {
        std::vector<std::string>& list = shelf[key];
        for (const std::string& known : list)
            if (known == path) return;
        list.push_back(path);
    }

    void saveShelf() {
        CreateDirectoryW(L"Mio", nullptr);
        FILE* handle = nullptr;
        if (fopen_s(&handle, shelfFile, "wb") != 0 || !handle) return;
        for (const auto& [key, list] : shelf)
            for (const std::string& path : list) std::fprintf(handle, "%s|%s\n", key.c_str(), path.c_str());
        std::fclose(handle);
    }

    void saveSongs() {
        CreateDirectoryW(L"Mio", nullptr);
        FILE* handle = nullptr;
        if (fopen_s(&handle, songsFile, "wb") != 0 || !handle) return;
        for (const auto& [key, path] : songs) std::fprintf(handle, "%s|%s\n", key.c_str(), path.c_str());
        std::fclose(handle);
    }

    void replace(std::string* result, const std::string& key) {
        loadSongs();
        const auto found = songs.find(key);
        if (found != songs.end()) *result = found->second;
    }

    std::string* songPath(void* manager, std::string* result, int id) {
        originalSong(manager, result, id);
        replace(result, "c" + std::to_string(id));
        return result;
    }

    std::string* trackPath(std::string* result, int track) {
        originalTrack(result, track);
        replace(result, "o" + std::to_string(track));
        return result;
    }

    std::string keyOf(void* level) {
        const int id = *reinterpret_cast<int*>(static_cast<char*>(level) + songIdOffset);
        if (id > 0) return "c" + std::to_string(id);
        return "o" + std::to_string(*reinterpret_cast<int*>(static_cast<char*>(level) + trackOffset));
    }

}

namespace mio {

    void clickSound(bool down) {
        if (!clickSounds || (!down && !clickReleases)) return;
        if (!soundsLoaded) {
            soundsLoaded = true;
            loadSounds(L"*press*.*", presses);
            loadSounds(L"*release*.*", releases);
        }
        const std::vector<void*>& list = down ? presses : releases;
        if (list.empty()) return;
        static unsigned seed = GetTickCount();
        seed = seed * 1103515245u + 12345u;
        play(list[(seed >> 16) % list.size()]);
    }

    void reloadClickSounds() {
        static const auto drop = sound<int (*)(void*)>("?release@Sound@FMOD@@QEAA?AW4FMOD_RESULT@@XZ");
        if (drop) {
            for (void* handle : presses) drop(handle);
            for (void* handle : releases) drop(handle);
        }
        presses.clear();
        releases.clear();
        soundsLoaded = false;
    }

    void openClickFolder() {
        CreateDirectoryW(L"Mio", nullptr);
        CreateDirectoryW(L"Mio\\sonidos_clic", nullptr);
        ShellExecuteW(nullptr, L"open", L"Mio\\sonidos_clic", nullptr, nullptr, SW_SHOWNORMAL);
    }

    bool changeIcon() {
        wchar_t path[MAX_PATH] = {};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = GetForegroundWindow();
        dialog.lpstrFilter = L"Im\u00e1genes\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0";
        dialog.lpstrFile = path;
        dialog.nMaxFile = MAX_PATH;
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&dialog)) return false;
        CreateDirectoryW(L"Mio", nullptr);
        return CopyFileW(path, L"Mio\\icono_canciones.png", FALSE) != 0;
    }

    std::string changeSong(void* level) {
        if (!level) return "Abre o juega un nivel";
        const std::string key = keyOf(level);
        wchar_t path[MAX_PATH] = {};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = GetForegroundWindow();
        dialog.lpstrFilter = L"M\u00fasica\0*.mp3;*.ogg;*.wav;*.flac\0";
        dialog.lpstrFile = path;
        dialog.nMaxFile = MAX_PATH;
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&dialog)) return "";
        loadSongs();
        songs[key] = narrow(path);
        shelve(key, songs[key]);
        saveSongs();
        saveShelf();
        return "Canci\xC3\xB3n cambiada; vuelve a entrar al nivel";
    }

    std::string restoreSong(void* level) {
        if (!level) return "Abre o juega un nivel";
        loadSongs();
        if (!songs.erase(keyOf(level))) return "Este nivel usa su canci\xC3\xB3n original";
        saveSongs();
        return "Canci\xC3\xB3n original recuperada";
    }

    std::string songKey(void* level) {
        return level ? keyOf(level) : "";
    }

    std::vector<std::string> songList(const std::string& key) {
        loadSongs();
        const auto found = shelf.find(key);
        return found == shelf.end() ? std::vector<std::string>{} : found->second;
    }

    std::string songActive(const std::string& key) {
        loadSongs();
        const auto found = songs.find(key);
        return found == songs.end() ? "" : found->second;
    }

    void songSelect(const std::string& key, const std::string& path) {
        loadSongs();
        if (path.empty()) songs.erase(key);
        else songs[key] = path;
        saveSongs();
    }

    void songRemove(const std::string& key, const std::string& path) {
        loadSongs();
        std::erase(shelf[key], path);
        if (songActive(key) == path) songSelect(key, "");
        saveShelf();
    }

    void installSounds(Report report) {
        const uint8_t song[] = {0x48, 0x89, 0x5C, 0x24, 0x20};
        report("canciones propias", hook(0x484830, song, &songPath, originalSong));
        const uint8_t track[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30};
        report("canciones oficiales propias", hook(0x4633D0, track, &trackPath, originalTrack));
    }

}
