#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ui {

    struct Vec {
        float x = 0.f;
        float y = 0.f;
    };

    struct Rgba {
        float r;
        float g;
        float b;
        float a;
    };

    struct Theme {
        Rgba window;
        Rgba popup;
        Rgba text;
        Rgba textDisabled;
        Rgba frame;
        Rgba frameHovered;
        Rgba frameActive;
        Rgba check;
        Rgba button;
        Rgba buttonHovered;
        Rgba buttonActive;
        Rgba buttonText;
    };

    constexpr uint32_t rgba(int r, int g, int b, int a) {
        return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) |
               (static_cast<uint32_t>(a) << 24);
    }

    uint32_t pack(const Rgba& color);

    struct Vertex {
        float x;
        float y;
        float u;
        float v;
        uint32_t color;
    };

    struct Command {
        float clip[4];
        size_t first;
        size_t count;
        unsigned texture = 0;
    };

    class Canvas {
    public:
        std::vector<Vertex> vertices;
        std::vector<Command> commands;
        float clip[4] = {0.f, 0.f, 100000.f, 100000.f};

        void clear();
        void setClip(float left, float top, float right, float bottom);
        void triangle(Vec a, Vec b, Vec c, uint32_t color);
        void quad(Vec a, Vec b, Vec c, Vec d, uint32_t color);
        void image(Vec low, Vec high, Vec uvLow, Vec uvHigh, uint32_t color);
        void picture(Vec low, Vec high, unsigned texture);
        void rectFilled(Vec low, Vec high, uint32_t color, float rounding = 0.f);
        void rect(Vec low, Vec high, uint32_t color, float thickness = 1.f);
        void line(Vec from, Vec to, uint32_t color, float thickness = 1.f);
        void circleFilled(Vec center, float radius, uint32_t color);
        void circle(Vec center, float radius, uint32_t color, float thickness = 1.f);
        void text(Vec position, uint32_t color, const char* value, const char* end = nullptr, float size = 1.f);
        void styled(Vec position, uint32_t color, const char* value, float size, const char* face);
    };

    void init(HWND window, float scale, const Theme& theme);
    void setFace(const char* face);
    void rebuild(HWND window, float scale, const Theme& theme);
    void message(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    void newFrame(HWND window, bool cursor);
    void render();
    unsigned loadPicture(const wchar_t* path, float& aspect);
    void forgetPicture();
    void setBlur(float radius);

    Vec screen();
    Vec measure(const char* value, float size = 1.f);
    Vec styledSize(const char* value, float size, const char* face);
    Canvas& background();
    Canvas& foreground();
    bool matches(const char* filter, const char* value);

    bool window(const char* id, const char* title, Vec position, Vec size);
    bool covers(const char* id, Vec point);
    bool overWindow(Vec point);
    void dialog(const char* title);
    void end();

    void pushId(const char* id);
    void popId();
    void sameLine();
    void separator();
    void nextWidth(float width);
    float available();
    float spacing();

    void text(const char* value);
    void textDisabled(const char* value);
    void dot(uint32_t color);
    bool checkbox(const char* label, bool* value, uint32_t color = 0);
    void radio(const char* label, bool active);
    bool button(const char* label, float width = 0.f, bool plain = false);
    bool arrow(const char* id);
    bool drag(const char* id, float& value, float step, float low, float high, const char* format);
    bool drag(const char* id, int& value, float step, int low, int high, const char* format);
    bool combo(const char* id, int& value, const char* const* items, int count);
    bool combo(const char* id, int& value, const char* zeroSeparated);
    bool input(const char* id, char* buffer, size_t size, const char* hint, bool decimal = false);
    void color(const char* label, float* rgb);

    void openPopup(const char* id);
    bool beginPopup(const char* id);
    void endPopup();

    bool itemHovered();
    bool typing();
    void setTheme(const Theme& colors);
    void resetWindows();
    void centerWindows();
    void beginTooltip(float wrap);
    void endTooltip();

}
