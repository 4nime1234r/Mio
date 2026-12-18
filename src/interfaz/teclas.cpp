#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "interfaz/teclas.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

namespace {

    constexpr const char* file = "Mio\\teclas.txt";
    constexpr int control = 1;
    constexpr int alt = 2;
    constexpr int shift = 4;

    std::vector<mio::KeyBind> binds;
    std::string asked;
    bool loaded = false;
    int swallow = 0;
    bool swallowChar = false;

    mio::KeyBind* find(const std::string& id) {
        for (mio::KeyBind& bind : binds)
            if (bind.id == id) return &bind;
        return nullptr;
    }

    void remove(const std::string& id) {
        for (size_t index = 0; index < binds.size(); ++index)
            if (binds[index].id == id) {
                binds.erase(binds.begin() + index);
                return;
            }
    }

    void set(const std::string& id, int key, int mods) {
        if (mio::KeyBind* bind = find(id)) {
            bind->key = key;
            bind->mods = mods;
        } else {
            binds.push_back({id, key, mods});
        }
    }

    void applyFixed() {
        if (!find("menu")) set("menu", VK_TAB, 0);
        if (!find("paso")) set("paso", 'V', 0);
        mio::stepKey = find("paso")->key;
    }

    bool isModifier(int key) {
        return key == VK_CONTROL || key == VK_SHIFT || key == VK_MENU || key == VK_LCONTROL || key == VK_RCONTROL ||
               key == VK_LSHIFT || key == VK_RSHIFT || key == VK_LMENU || key == VK_RMENU;
    }

    int modifiers(int key) {
        if (isModifier(key)) return 0;
        int mods = 0;
        if (GetKeyState(VK_CONTROL) & 0x8000) mods |= control;
        if (GetKeyState(VK_MENU) & 0x8000) mods |= alt;
        if (GetKeyState(VK_SHIFT) & 0x8000) mods |= shift;
        return mods;
    }

    int pressedKey(UINT message, WPARAM wparam, LPARAM lparam) {
        if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN)
            return (lparam & (1 << 30)) ? 0 : static_cast<int>(wparam);
        if (message == WM_MBUTTONDOWN) return VK_MBUTTON;
        if (message == WM_XBUTTONDOWN) return GET_XBUTTON_WPARAM(wparam) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
        return 0;
    }

    bool gameTyping() {
        static const HMODULE cocos = GetModuleHandleW(L"libcocos2d.dll");
        if (!cocos) return false;
        static const auto shared = reinterpret_cast<void* (*)()>(
            mio::cocosSymbol("?sharedDispatcher@CCIMEDispatcher@cocos2d@@SAPEAV12@XZ"));
        static const auto busy = reinterpret_cast<bool (*)(void*)>(
            mio::cocosSymbol("?hasDelegate@CCIMEDispatcher@cocos2d@@QEAA_NXZ"));
        return shared && busy && busy(shared());
    }

    bool insideLevel() {
        uint8_t* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        uint8_t* manager = *reinterpret_cast<uint8_t**>(base + 0x90BFD0);
        return manager && *reinterpret_cast<void**>(manager + 0x230);
    }

}

namespace mio {

    void loadKeys() {
        if (loaded) return;
        loaded = true;
        FILE* handle = std::fopen(file, "rb");
        if (handle) {
            char line[256];
            while (std::fgets(line, sizeof(line), handle)) {
                line[std::strcspn(line, "\r\n")] = 0;
                int key = 0, mods = 0, at = 0;
                if (std::sscanf(line, "solo_nivel %d", &key) == 1) keysInLevel = key != 0;
                else if (std::sscanf(line, "%d %d %n", &key, &mods, &at) >= 2 && at > 0 && line[at]) set(line + at, key, mods);
            }
            std::fclose(handle);
        }
        applyFixed();
    }

    void saveKeys() {
        CreateDirectoryW(L"Mio", nullptr);
        FILE* handle = std::fopen(file, "wb");
        if (!handle) return;
        std::fprintf(handle, "solo_nivel %d\n", keysInLevel ? 1 : 0);
        for (const KeyBind& bind : binds) std::fprintf(handle, "%d %d %s\n", bind.key, bind.mods, bind.id.c_str());
        std::fclose(handle);
    }

    KeyResult keyMessage(UINT message, WPARAM wparam, LPARAM lparam, bool menuTyping, std::vector<std::string>& fired) {
        loadKeys();
        if (swallow && (message == WM_KEYUP || message == WM_SYSKEYUP) && static_cast<int>(wparam) == swallow) {
            swallow = 0;
            return KeyResult::used;
        }
        if (message == WM_CHAR || message == WM_SYSCHAR) {
            if (!swallowChar) return KeyResult::pass;
            swallowChar = false;
            return KeyResult::used;
        }
        if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) {
            swallowChar = false;
            if (swallow == static_cast<int>(wparam) && (lparam & (1 << 30))) {
                swallowChar = true;
                return KeyResult::used;
            }
        }
        const int key = pressedKey(message, wparam, lparam);
        if (!key) return KeyResult::pass;

        if (!asked.empty()) {
            if (isModifier(key) && asked != "paso") return KeyResult::pass;
            swallow = key;
            swallowChar = true;
            const bool fixed = asked == "menu" || asked == "paso";
            if (key == VK_ESCAPE) {
            } else if (key == VK_DELETE && !fixed) {
                remove(asked);
                saveKeys();
            } else {
                set(asked, key, asked == "paso" ? 0 : modifiers(key));
                applyFixed();
                saveKeys();
                log("tecla de %s: %s", asked.c_str(), keyText(key, find(asked)->mods).c_str());
            }
            asked.clear();
            return KeyResult::used;
        }

        const int mods = modifiers(key);
        const KeyBind menu = findKey("menu");
        if (menu.key == key && menu.mods == mods) {
            swallow = key;
            swallowChar = true;
            return KeyResult::menu;
        }
        if (menuTyping || gameTyping() || (keysInLevel && !insideLevel())) return KeyResult::pass;
        for (const KeyBind& bind : binds)
            if (bind.key == key && bind.mods == mods && bind.id != "menu" && bind.id != "paso") fired.push_back(bind.id);
        return KeyResult::pass;
    }

    bool bindClick(const std::string& id) {
        if (!keyMode) return false;
        askKey(id);
        return true;
    }

    void askKey(const std::string& id) {
        loadKeys();
        asked = id;
    }

    void cancelKey() {
        asked.clear();
    }

    const std::string& askedKey() {
        return asked;
    }

    const std::vector<KeyBind>& keyBinds() {
        loadKeys();
        return binds;
    }

    KeyBind findKey(const std::string& id) {
        loadKeys();
        const KeyBind* bind = find(id);
        return bind ? *bind : KeyBind{};
    }

    std::string keyText(int key, int mods) {
        std::string result;
        if (mods & control) result += "Ctrl+";
        if (mods & alt) result += "Alt+";
        if (mods & shift) result += "Shift+";
        if (!key) return result + "sin tecla";
        if (key == VK_MBUTTON) return result + "Mouse central";
        if (key == VK_XBUTTON1) return result + "Mouse 4";
        if (key == VK_XBUTTON2) return result + "Mouse 5";
        UINT code = MapVirtualKeyW(static_cast<UINT>(key), MAPVK_VK_TO_VSC) << 16;
        if ((key >= VK_PRIOR && key <= VK_DOWN) || key == VK_INSERT || key == VK_DELETE) code |= 1u << 24;
        wchar_t wideName[48] = L"";
        char name[96] = "";
        if (GetKeyNameTextW(static_cast<LONG>(code), wideName, 48))
            WideCharToMultiByte(CP_UTF8, 0, wideName, -1, name, sizeof(name), nullptr, nullptr);
        else
            std::snprintf(name, sizeof(name), "tecla %d", key);
        return result + name;
    }

}
