#pragma once
#include <string>
#include <vector>
#include "nucleo/bypass.hpp"

namespace mio {
    void installSounds(Report report);
    void clickSound(bool down);
    void reloadClickSounds();
    void openClickFolder();
    bool changeIcon();
    std::string changeSong(void* level);
    std::string restoreSong(void* level);
    std::string songKey(void* level);
    std::vector<std::string> songList(const std::string& key);
    std::string songActive(const std::string& key);
    void songSelect(const std::string& key, const std::string& path);
    void songRemove(const std::string& key, const std::string& path);
}
