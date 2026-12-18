#pragma once
#include <string>

namespace mio {
    void shortcut(const std::string& name);
    bool uncompleteAsked(std::string& level);
    void answerUncomplete(bool accepted);
    const std::string& shortcutMessage();
    void* openLevel();
    void restartLevel();
    bool songCorner(float& x, float& y);
}
