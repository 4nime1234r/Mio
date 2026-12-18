#pragma once
#include <cstdint>

namespace mio {
    void macroBefore(void* layer);
    void macroAfter(void* layer);
    bool macroButton(void* layer, uint8_t down, int button, uint8_t player1);
    void macroPause(void* layer);
    bool macroFeeding();
    void macroReset();
    void macroStart();
    void macroLevel(void* level);
    bool macroRecording();
    double macroRate();
    void macroPanel(float scale);
    void macroAction(int action);
    const char* macroActionName(int action);
}
