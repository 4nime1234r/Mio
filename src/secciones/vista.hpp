#pragma once
#include <vector>
#include "nucleo/bypass.hpp"

namespace mio {
    struct Shape {
        float left;
        float top;
        float right;
        float bottom;
        float radius;
        int kind;
        int corners = 0;
        float points[8] = {};
    };

    void installView(Report report);
    void viewObject(void* layer, void* object);
    void viewClear();
    void viewReset();
    void viewStep(void* layer, float percent);
    const std::vector<void*>& levelObjects();
    void viewBeforeReset(void* layer);
    void viewFrame();
    const std::vector<Shape>& hitboxShapes();
    bool startPosArrow(int side, float& x, float& y, float& halfWidth, float& halfHeight);
    void viewDeath(void* object);
    void viewEditor(void* layer);
    void startPosMove(int move);
    size_t levelObjectCount();
    float startPosChangedAgo();
}
