#pragma once

namespace mio {
    void loadLabels();
    void labelsPanel(float scale);
    void labelsEditor(float scale);
    bool labelsVisible(bool menuOpen);
    void drawLabels(float scale);
    void labelStep(void* layer);
    void labelReset();
    void labelStart();
    void labelClick();
}
