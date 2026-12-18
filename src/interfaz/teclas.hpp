#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace mio {
    struct KeyBind {
        std::string id;
        int key = 0;
        int mods = 0;
    };

    enum class KeyResult { pass, used, menu };

    void loadKeys();
    void saveKeys();
    KeyResult keyMessage(UINT message, WPARAM wparam, LPARAM lparam, bool menuTyping, std::vector<std::string>& fired);
    bool bindClick(const std::string& id);
    void askKey(const std::string& id);
    void cancelKey();
    const std::string& askedKey();
    const std::vector<KeyBind>& keyBinds();
    KeyBind findKey(const std::string& id);
    std::string keyText(int key, int mods);
}
