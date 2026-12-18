#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace mio {

    inline FARPROC cocosSymbol(const char* name) {
        const HMODULE cocos = GetModuleHandleW(L"libcocos2d.dll");
        return cocos ? GetProcAddress(cocos, name) : nullptr;
    }

    inline void writeJump(uint8_t* at, const void* target) {
        const uint8_t jump[6] = {0xFF, 0x25, 0, 0, 0, 0};
        std::memcpy(at, jump, sizeof(jump));
        std::memcpy(at + sizeof(jump), &target, sizeof(target));
    }

    inline uint8_t* allocateNear(uint8_t* target) {
        auto start = reinterpret_cast<uintptr_t>(target) & ~uintptr_t{0xFFFF};
        for (uintptr_t distance = 0x10000; distance < 0x70000000; distance += 0x10000) {
            auto memory = VirtualAlloc(reinterpret_cast<void*>(start - distance), 0x1000, MEM_COMMIT | MEM_RESERVE,
                                       PAGE_EXECUTE_READWRITE);
            if (memory) return static_cast<uint8_t*>(memory);
        }
        return nullptr;
    }

    template <class Function, size_t N>
    bool hook(uintptr_t rva, const uint8_t (&expected)[N], Function detour, Function& original, HMODULE module = nullptr) {
        static_assert(N >= 5);
        auto target = reinterpret_cast<uint8_t*>(module ? module : GetModuleHandleW(nullptr)) + rva;
        if (std::memcmp(target, expected, N) != 0) return false;

        uint8_t* memory = allocateNear(target);
        if (!memory) return false;
        writeJump(memory, reinterpret_cast<const void*>(detour));
        uint8_t* trampoline = memory + 32;
        std::memcpy(trampoline, target, N);
        writeJump(trampoline + N, target + N);
        original = reinterpret_cast<Function>(trampoline);

        DWORD old;
        if (!VirtualProtect(target, N, PAGE_EXECUTE_READWRITE, &old)) return false;
        auto offset = static_cast<int32_t>(memory - (target + 5));
        target[0] = 0xE9;
        std::memcpy(target + 1, &offset, sizeof(offset));
        std::memset(target + 5, 0x90, N - 5);
        VirtualProtect(target, N, old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, N);
        return true;
    }

    template <class Function>
    bool hookNullChecked(uintptr_t rva, const uint8_t (&expected)[9], Function detour, Function& original) {
        auto target = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)) + rva;
        if (std::memcmp(target, expected, sizeof(expected)) != 0) return false;
        uint8_t* memory = allocateNear(target);
        if (!memory) return false;
        writeJump(memory, reinterpret_cast<const void*>(detour));
        writeJump(memory + 32, target + sizeof(expected));
        original = reinterpret_cast<Function>(memory + 32);
        DWORD old;
        if (!VirtualProtect(target, sizeof(expected), PAGE_EXECUTE_READWRITE, &old)) return false;
        const auto offset = static_cast<int32_t>(memory - (target + 5));
        target[0] = 0xE9;
        std::memcpy(target + 1, &offset, sizeof(offset));
        std::memset(target + 5, 0x90, sizeof(expected) - 5);
        VirtualProtect(target, sizeof(expected), old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, sizeof(expected));
        return true;
    }

    inline bool replaceImport(HMODULE module, const char* library, const char* function, void* replacement, void** original) {
        auto base = reinterpret_cast<BYTE*>(module);
        auto headers = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
        auto directory = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        for (auto entry = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); entry->Name; ++entry) {
            if (_stricmp(reinterpret_cast<char*>(base + entry->Name), library) != 0) continue;
            auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + entry->OriginalFirstThunk);
            auto slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + entry->FirstThunk);
            for (; names->u1.AddressOfData; ++names, ++slots) {
                if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
                auto name = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
                if (std::strcmp(name->Name, function) != 0) continue;
                DWORD old;
                VirtualProtect(&slots->u1.Function, sizeof(void*), PAGE_READWRITE, &old);
                *original = reinterpret_cast<void*>(slots->u1.Function);
                slots->u1.Function = reinterpret_cast<ULONGLONG>(replacement);
                VirtualProtect(&slots->u1.Function, sizeof(void*), old, &old);
                return true;
            }
        }
        return false;
    }

}
