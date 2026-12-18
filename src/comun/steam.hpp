#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

namespace mio {

    inline bool genuineSteamApi(const std::wstring& path) {
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        std::vector<unsigned char> data(319128 + 1);
        DWORD got = 0;
        const BOOL read = ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &got, nullptr);
        CloseHandle(file);
        if (!read || got != 319128) return false;
        uint64_t hash = 0xcbf29ce484222325ull;
        for (DWORD i = 0; i < got; ++i) hash = (hash ^ data[i]) * 0x100000001b3ull;
        return hash == 0x92CB4298189174A5ull;
    }

    inline bool steamCopy(const std::wstring& folder) {
        const std::wstring manifest = folder + L"\\..\\..\\appmanifest_322170.acf";
        return GetFileAttributesW(manifest.c_str()) != INVALID_FILE_ATTRIBUTES && genuineSteamApi(folder + L"\\steam_api64.dll");
    }

}
