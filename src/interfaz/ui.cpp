#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <algorithm>
#include <objidl.h>
#include <GL/gl.h>
namespace Gdiplus {
    using std::max;
    using std::min;
}
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "interfaz/ui.hpp"

#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "opengl32.lib")

namespace ui {
    namespace {

        constexpr int atlasSize = 4096;
        constexpr float labelBase = 48.f;
        constexpr int firstGlyph = 32;
        constexpr int glyphCount = 224;

        struct Glyph {
            float u0, v0, u1, v1;
            float width;
            float advance;
        };

        struct Win {
            std::string title;
            Vec position;
            Vec size;
            float scroll = 0.f;
            float contentHeight = 0.f;
            bool collapsed = false;
            bool visible = false;
            bool fixed = false;
            int order = 0;
            unsigned key = 0;
            Canvas canvas;
        };

        struct Layout {
            Canvas* canvas = nullptr;
            unsigned layer = 0;
            float left = 0.f;
            float width = 0.f;
            Vec cursor;
            Vec previousEnd;
            float previousHeight = 0.f;
            float lineY = 0.f;
            float lineHeight = 0.f;
            float maxX = 0.f;
        };

        struct Popup {
            unsigned id = 0;
            Vec position;
            Vec size;
            Canvas canvas;
            float first = 0.f;
        };

        Theme theme;
        float zoom = 1.f;
        float lineSize = 16.f;
        Glyph glyphs[glyphCount];
        struct Font {
            std::string name;
            GLuint texture = 0;
            float line = 16.f;
            Glyph glyphs[glyphCount]{};
        };

        std::map<std::string, Font> fonts;
        float whiteU = 0.f;
        float whiteV = 0.f;
        GLuint atlas = 0;

        Vec display;
        Vec mouse;
        bool mouseDown = false;
        bool pressLatch = false;
        bool releaseLatch = false;
        bool pressed = false;
        bool released = false;
        float wheelLatch = 0.f;
        float wheel = 0.f;
        std::string typedLatch;
        std::string typed;
        int backspaceLatch = 0;
        int backspaces = 0;
        bool escapeLatch = false;
        bool enterLatch = false;
        bool entered = false;
        bool escaped = false;
        unsigned editId = 0;
        unsigned lastPressId = 0;
        ULONGLONG lastPressTime = 0;
        std::string editText;
        bool editFresh = false;
        bool showCursor = false;

        Canvas back;
        Canvas front;
        Canvas tip;
        std::map<unsigned, Win> windows;
        std::vector<Win*> drawOrder;
        std::vector<Layout> layouts;
        std::vector<unsigned> ids;
        std::vector<Popup> popups;
        size_t popupDepth = 0;
        int orderCounter = 0;
        bool resetPending = false;
        bool centerPending = false;
        unsigned hoveredLayer = 0;
        unsigned activeId = 0;
        unsigned focusId = 0;
        float dragOrigin = 0.f;
        float dragValue = 0.f;
        Vec grab;
        float itemWidth = 0.f;
        bool lastHovered = false;
        float wrapWidth = 0.f;
        bool tooltipOpen = false;
        Vec tooltipSize;
        Vec tooltipOrigin;

        unsigned hash(const char* text, unsigned seed) {
            unsigned value = seed ? seed : 2166136261u;
            const char* start = std::strstr(text, "###");
            for (const char* at = start ? start + 3 : text; *at; ++at) value = (value ^ static_cast<unsigned char>(*at)) * 16777619u;
            return value ? value : 1u;
        }

        unsigned idFor(const char* text) {
            return hash(text, ids.empty() ? 0 : ids.back());
        }

        const char* visibleEnd(const char* text) {
            const char* mark = std::strstr(text, "##");
            return mark ? mark : text + std::strlen(text);
        }

        unsigned decode(const char*& at, const char* end) {
            const auto first = static_cast<unsigned char>(*at++);
            if (first < 0x80) return first;
            int extra = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : 1;
            unsigned value = first & (0x3F >> extra);
            while (extra-- && at < end) value = (value << 6) | (static_cast<unsigned char>(*at++) & 0x3F);
            return value;
        }

        const Glyph& glyph(unsigned code) {
            if (code < firstGlyph || code >= firstGlyph + glyphCount) code = '?';
            return glyphs[code - firstGlyph];
        }

        float textWidth(const char* text, const char* end) {
            float width = 0.f;
            while (text < end) width += glyph(decode(text, end)).advance;
            return width;
        }

        std::vector<std::string> wrap(const char* text, float width) {
            std::vector<std::string> lines;
            std::string line, word;
            auto flush = [&] {
                if (word.empty()) return;
                const std::string joined = line.empty() ? word : line + " " + word;
                if (!line.empty() && textWidth(joined.c_str(), joined.c_str() + joined.size()) > width) {
                    lines.push_back(line);
                    line = word;
                } else {
                    line = joined;
                }
                word.clear();
            };
            for (const char* at = text; *at; ++at) {
                if (*at == ' ') flush();
                else if (*at == '\n') {
                    flush();
                    lines.push_back(line);
                    line.clear();
                } else word += *at;
            }
            flush();
            if (!line.empty()) lines.push_back(line);
            return lines;
        }

        bool buildFont(const std::string& face, float height, GLuint& texture, float& line, Glyph* table, bool white) {
            const bool custom = AddFontResourceExW(L"Mio\\fuentes\\Rubik.ttf", FR_PRIVATE, nullptr) > 0;
            wchar_t name[64] = L"";
            if (face.empty()) wcscpy_s(name, custom ? L"Rubik" : L"Segoe UI");
            else MultiByteToWideChar(CP_UTF8, 0, face.c_str(), -1, name, 63);
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = atlasSize;
            info.bmiHeader.biHeight = -atlasSize;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            void* bits = nullptr;
            HDC context = CreateCompatibleDC(nullptr);
            HBITMAP bitmap = CreateDIBSection(context, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (!context || !bitmap) return false;
            HFONT font = CreateFontW(static_cast<int>(height), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, name);
            HGDIOBJ oldBitmap = SelectObject(context, bitmap);
            HGDIOBJ oldFont = SelectObject(context, font);
            SetBkMode(context, TRANSPARENT);
            SetTextColor(context, RGB(255, 255, 255));
            TEXTMETRICW metrics{};
            GetTextMetricsW(context, &metrics);
            line = static_cast<float>(metrics.tmHeight);

            const int pad = static_cast<int>(height / 16.f) + 1;
            int x = 8, y = 1;
            for (int index = 0; index < glyphCount; ++index) {
                const wchar_t character = static_cast<wchar_t>(firstGlyph + index);
                SIZE size{};
                GetTextExtentPoint32W(context, &character, 1, &size);
                const int cell = size.cx + pad * 2;
                if (x + cell + 2 >= atlasSize) {
                    x = 8;
                    y += metrics.tmHeight + 2;
                }
                if (y + metrics.tmHeight >= atlasSize) break;
                TextOutW(context, x + pad, y, &character, 1);
                table[index] = {x / float(atlasSize), y / float(atlasSize), (x + cell) / float(atlasSize),
                                (y + metrics.tmHeight) / float(atlasSize), float(cell), float(size.cx)};
                x += cell + 2;
            }
            GdiFlush();

            std::vector<uint32_t> pixels(static_cast<size_t>(atlasSize) * atlasSize);
            const auto* source = static_cast<const uint32_t*>(bits);
            for (size_t index = 0; index < pixels.size(); ++index)
                pixels[index] = 0x00FFFFFFu | ((source[index] & 0xFFu) << 24);
            for (int row = 0; row < 4; ++row)
                for (int column = 0; column < 4; ++column) pixels[row * atlasSize + column] = 0xFFFFFFFFu;
            if (white) whiteU = whiteV = 2.f / atlasSize;

            GLint previous = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            GLint alignment = 4, rowLength = 0;
            glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
            glGetIntegerv(GL_UNPACK_ROW_LENGTH, &rowLength);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, atlasSize, atlasSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, rowLength);
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous));

            SelectObject(context, oldFont);
            SelectObject(context, oldBitmap);
            DeleteObject(font);
            DeleteObject(bitmap);
            DeleteDC(context);
            return true;
        }

        const Font& labelFont(const char* face) {
            const std::string key = face ? face : "";
            auto found = fonts.find(key);
            if (found != fonts.end()) return found->second;
            Font& font = fonts[key];
            font.name = key;
            buildFont(key, std::round(labelBase * zoom), font.texture, font.line, font.glyphs, false);
            return font;
        }

        bool inside(Vec low, Vec size) {
            return mouse.x >= low.x && mouse.y >= low.y && mouse.x < low.x + size.x && mouse.y < low.y + size.y;
        }

        void append(unsigned code) {
            if (code < 0x80) typedLatch += static_cast<char>(code);
            else if (code < 0x800) {
                typedLatch += static_cast<char>(0xC0 | (code >> 6));
                typedLatch += static_cast<char>(0x80 | (code & 0x3F));
            } else if (code < 0xD800 || code > 0xDFFF) {
                typedLatch += static_cast<char>(0xE0 | (code >> 12));
                typedLatch += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                typedLatch += static_cast<char>(0x80 | (code & 0x3F));
            }
        }

        void paste(HWND window) {
            if (!OpenClipboard(window)) return;
            if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
                if (const auto* text = static_cast<const wchar_t*>(GlobalLock(data))) {
                    for (; *text; ++text)
                        if (*text >= 32 && *text != 127) append(static_cast<unsigned>(*text));
                    GlobalUnlock(data);
                }
            }
            CloseClipboard();
        }

        Layout& layout() {
            return layouts.back();
        }

        Canvas& canvas() {
            return *layout().canvas;
        }

        bool typeNumber(unsigned id, const Vec& at, float width, float height, bool over, const char* current, double& result) {
            const ULONGLONG now = GetTickCount64();
            if (over && pressed && editId != id) {
                if (lastPressId == id && now - lastPressTime < 450) {
                    editId = id;
                    editText = current;
                    editFresh = true;
                    activeId = 0;
                }
                lastPressId = id;
                lastPressTime = now;
            }
            if (editId != id) return false;
            if (editFresh && !typed.empty()) {
                editText.clear();
                editFresh = false;
            }
            for (int index = 0; index < backspaces && !editText.empty(); ++index) {
                editText.pop_back();
                editFresh = false;
            }
            for (char c : typed)
                if (std::strchr("0123456789.-", c)) editText += c;
            bool accepted = false;
            if (entered || (pressed && !over)) {
                char* end = nullptr;
                const double value = std::strtod(editText.c_str(), &end);
                if (end != editText.c_str()) {
                    result = value;
                    accepted = true;
                }
                editId = 0;
            } else if (escaped) {
                editId = 0;
            }
            canvas().rectFilled(at, {at.x + width, at.y + height}, pack(theme.frameActive), 4.f * zoom);
            canvas().text({at.x + 4.f * zoom, at.y + 1.f * zoom}, pack(theme.text), (editText + "_").c_str());
            return true;
        }

        Vec place(float width, float height) {
            Layout& current = layout();
            const Vec at = current.cursor;
            const float rowHeight = std::max(height, current.lineY == at.y ? current.lineHeight : 0.f);
            current.lineY = at.y;
            current.lineHeight = rowHeight;
            current.previousEnd = {at.x + width, at.y};
            current.maxX = std::max(current.maxX, at.x + width);
            current.cursor = {current.left, at.y + rowHeight + 6.f * zoom};
            return at;
        }

        bool hover(Vec low, Vec size) {
            const Canvas& target = canvas();
            const bool clipped = mouse.y < target.clip[1] || mouse.y >= target.clip[3];
            lastHovered = !tooltipOpen && hoveredLayer == layout().layer && !clipped && inside(low, size);
            return lastHovered;
        }

        float frameHeight() {
            return lineSize + 2.f * zoom;
        }

        float takeWidth(float fallback) {
            float width = itemWidth ? itemWidth : fallback;
            itemWidth = 0.f;
            if (width < 0.f) width = available();
            return width;
        }

        bool press(unsigned id, Vec low, Vec size, bool& over, bool& held) {
            over = hover(low, size) && (!activeId || activeId == id);
            if (over && pressed) activeId = id;
            held = activeId == id;
            return held && released && over;
        }

        void drawText(Canvas& target, Vec at, uint32_t color, const char* text) {
            target.text(at, color, text, visibleEnd(text));
        }

        void closePopups(size_t depth) {
            if (popups.size() > depth) popups.resize(depth);
        }

    }

    uint32_t pack(const Rgba& value) {
        auto channel = [](float part) { return static_cast<int>(std::clamp(part, 0.f, 1.f) * 255.f + 0.5f); };
        return rgba(channel(value.r), channel(value.g), channel(value.b), channel(value.a));
    }

    void Canvas::clear() {
        vertices.clear();
        commands.clear();
        setClip(0.f, 0.f, 100000.f, 100000.f);
    }

    void Canvas::setClip(float left, float top, float right, float bottom) {
        clip[0] = left;
        clip[1] = top;
        clip[2] = right;
        clip[3] = bottom;
    }

    void Canvas::triangle(Vec a, Vec b, Vec c, uint32_t color) {
        if (commands.empty() || commands.back().texture != 0 || std::memcmp(commands.back().clip, clip, sizeof(clip)) != 0)
            commands.push_back({{clip[0], clip[1], clip[2], clip[3]}, vertices.size(), 0, 0});
        vertices.push_back({a.x, a.y, whiteU, whiteV, color});
        vertices.push_back({b.x, b.y, whiteU, whiteV, color});
        vertices.push_back({c.x, c.y, whiteU, whiteV, color});
        commands.back().count += 3;
    }

    void Canvas::quad(Vec a, Vec b, Vec c, Vec d, uint32_t color) {
        triangle(a, b, c, color);
        triangle(a, c, d, color);
    }

    void Canvas::image(Vec low, Vec high, Vec uvLow, Vec uvHigh, uint32_t color) {
        quad(low, {high.x, low.y}, high, {low.x, high.y}, color);
        Vertex* v = vertices.data() + vertices.size() - 6;
        const Vec uv[6] = {uvLow, {uvHigh.x, uvLow.y}, uvHigh, uvLow, uvHigh, {uvLow.x, uvHigh.y}};
        for (int index = 0; index < 6; ++index) {
            v[index].u = uv[index].x;
            v[index].v = uv[index].y;
        }
    }

    void Canvas::picture(Vec low, Vec high, unsigned texture) {
        commands.push_back({{clip[0], clip[1], clip[2], clip[3]}, vertices.size(), 0, texture});
        const Vertex corners[4] = {{low.x, low.y, 0.f, 0.f, 0xFFFFFFFFu},
                                   {high.x, low.y, 1.f, 0.f, 0xFFFFFFFFu},
                                   {high.x, high.y, 1.f, 1.f, 0xFFFFFFFFu},
                                   {low.x, high.y, 0.f, 1.f, 0xFFFFFFFFu}};
        for (const int index : {0, 1, 2, 0, 2, 3}) vertices.push_back(corners[index]);
        commands.back().count = 6;
    }

    void Canvas::styled(Vec position, uint32_t color, const char* value, float size, const char* face) {
        const Font& font = labelFont(face);
        if (!font.texture) return;
        const char* end = value + std::strlen(value);
        const float factor = size * lineSize / font.line;
        float x = std::floor(position.x);
        const float y = std::floor(position.y);
        const float pad = (std::floor(std::round(labelBase * zoom) / 16.f) + 1.f) * factor;
        while (value < end) {
            unsigned code = decode(value, end);
            if (code < firstGlyph || code >= firstGlyph + glyphCount) code = '?';
            const Glyph& item = font.glyphs[code - firstGlyph];
            if (commands.empty() || commands.back().texture != font.texture ||
                std::memcmp(commands.back().clip, clip, sizeof(clip)) != 0)
                commands.push_back({{clip[0], clip[1], clip[2], clip[3]}, vertices.size(), 0, font.texture});
            const float left = x - pad, right = left + item.width * factor, bottom = y + font.line * factor;
            const Vertex corners[6] = {{left, y, item.u0, item.v0, color},   {right, y, item.u1, item.v0, color},
                                       {right, bottom, item.u1, item.v1, color}, {left, y, item.u0, item.v0, color},
                                       {right, bottom, item.u1, item.v1, color}, {left, bottom, item.u0, item.v1, color}};
            vertices.insert(vertices.end(), corners, corners + 6);
            commands.back().count += 6;
            x += item.advance * factor;
        }
    }

    Vec styledSize(const char* value, float size, const char* face) {
        const Font& font = labelFont(face);
        const char* end = value + std::strlen(value);
        const float factor = size * lineSize / font.line;
        float width = 0.f;
        while (value < end) {
            unsigned code = decode(value, end);
            if (code < firstGlyph || code >= firstGlyph + glyphCount) code = '?';
            width += font.glyphs[code - firstGlyph].advance;
        }
        return {width * factor, font.line * factor};
    }

    void Canvas::rectFilled(Vec low, Vec high, uint32_t color, float rounding) {
        rounding = std::min({rounding, (high.x - low.x) * 0.5f, (high.y - low.y) * 0.5f});
        if (rounding < 0.5f) {
            quad(low, {high.x, low.y}, high, {low.x, high.y}, color);
            return;
        }
        const Vec centers[4] = {{low.x + rounding, low.y + rounding}, {high.x - rounding, low.y + rounding},
                                {high.x - rounding, high.y - rounding}, {low.x + rounding, high.y - rounding}};
        const Vec middle{(low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f};
        Vec points[20];
        for (int corner = 0; corner < 4; ++corner)
            for (int step = 0; step < 5; ++step) {
                const float angle = 3.14159265f * (1.f + corner * 0.5f + step / 8.f);
                points[corner * 5 + step] = {centers[corner].x + std::cos(angle) * rounding,
                                             centers[corner].y + std::sin(angle) * rounding};
            }
        for (int index = 0; index < 20; ++index) triangle(middle, points[index], points[(index + 1) % 20], color);
    }

    void Canvas::line(Vec from, Vec to, uint32_t color, float thickness) {
        const float dx = to.x - from.x, dy = to.y - from.y;
        const float length = std::sqrt(dx * dx + dy * dy);
        if (length <= 0.f) return;
        const Vec side{-dy / length * thickness * 0.5f, dx / length * thickness * 0.5f};
        quad({from.x + side.x, from.y + side.y}, {to.x + side.x, to.y + side.y}, {to.x - side.x, to.y - side.y},
             {from.x - side.x, from.y - side.y}, color);
    }

    void Canvas::rect(Vec low, Vec high, uint32_t color, float thickness) {
        rectFilled(low, {high.x, low.y + thickness}, color);
        rectFilled({low.x, high.y - thickness}, high, color);
        rectFilled({low.x, low.y + thickness}, {low.x + thickness, high.y - thickness}, color);
        rectFilled({high.x - thickness, low.y + thickness}, {high.x, high.y - thickness}, color);
    }

    void Canvas::circleFilled(Vec center, float radius, uint32_t color) {
        const int parts = std::clamp(static_cast<int>(radius), 12, 48);
        Vec previous{center.x + radius, center.y};
        for (int index = 1; index <= parts; ++index) {
            const float angle = index * 6.2831853f / parts;
            const Vec next{center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius};
            triangle(center, previous, next, color);
            previous = next;
        }
    }

    void Canvas::circle(Vec center, float radius, uint32_t color, float thickness) {
        const int parts = std::clamp(static_cast<int>(radius), 12, 48);
        Vec previous{center.x + radius, center.y};
        for (int index = 1; index <= parts; ++index) {
            const float angle = index * 6.2831853f / parts;
            const Vec next{center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius};
            line(previous, next, color, thickness);
            previous = next;
        }
    }

    void Canvas::text(Vec position, uint32_t color, const char* value, const char* end, float size) {
        if (!end) end = value + std::strlen(value);
        float x = std::floor(position.x);
        const float y = std::floor(position.y);
        while (value < end) {
            const Glyph& item = glyph(decode(value, end));
            image({x - size, y}, {x - size + item.width * size, y + lineSize * size}, {item.u0, item.v0}, {item.u1, item.v1}, color);
            x += item.advance * size;
        }
    }

    std::string chosenFace;

    void setFace(const char* face) {
        chosenFace = face;
    }

    void rebuild(HWND window, float scale, const Theme& colors) {
        if (atlas) glDeleteTextures(1, &atlas);
        init(window, scale, colors);
    }

    void init(HWND window, float scale, const Theme& colors) {
        zoom = scale;
        theme = colors;
        atlas = 0;
        fonts.clear();
        buildFont(chosenFace, std::min(200.f, std::round(16.5f * zoom)), atlas, lineSize, glyphs, true);
        RECT area{};
        GetClientRect(window, &area);
        display = {float(area.right), float(area.bottom)};
    }

    void message(HWND window, UINT type, WPARAM wparam, LPARAM lparam) {
        switch (type) {
            case WM_MOUSEMOVE:
                mouse = {float(GET_X_LPARAM(lparam)), float(GET_Y_LPARAM(lparam))};
                break;
            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK:
                mouse = {float(GET_X_LPARAM(lparam)), float(GET_Y_LPARAM(lparam))};
                mouseDown = pressLatch = true;
                SetCapture(window);
                break;
            case WM_LBUTTONUP:
                mouseDown = false;
                releaseLatch = true;
                ReleaseCapture();
                break;
            case WM_MOUSEWHEEL:
                wheelLatch += float(GET_WHEEL_DELTA_WPARAM(wparam)) / WHEEL_DELTA;
                break;
            case WM_CHAR:
                if (wparam == 22) paste(window);
                else if (wparam >= 32 && wparam != 127) append(static_cast<unsigned>(wparam));
                break;
            case WM_KEYDOWN:
                if (wparam == VK_BACK) ++backspaceLatch;
                else if (wparam == VK_ESCAPE) escapeLatch = true;
                else if (wparam == VK_RETURN) enterLatch = true;
                break;
            default:
                break;
        }
    }

    void newFrame(HWND window, bool cursor) {
        RECT area{};
        GetClientRect(window, &area);
        display = {float(area.right), float(area.bottom)};
        showCursor = cursor;
        pressed = pressLatch;
        released = releaseLatch;
        wheel = wheelLatch;
        typed = typedLatch;
        backspaces = backspaceLatch;
        if (!mouseDown && !released) activeId = 0;
        entered = enterLatch;
        escaped = escapeLatch;
        if (escapeLatch) {
            closePopups(popups.empty() ? 0 : popups.size() - 1);
            focusId = 0;
        }
        if (enterLatch) focusId = 0;
        if (pressed) focusId = 0;
        pressLatch = releaseLatch = escapeLatch = enterLatch = false;
        wheelLatch = 0.f;
        typedLatch.clear();
        backspaceLatch = 0;

        back.clear();
        front.clear();
        tip.clear();
        layouts.clear();
        ids.clear();
        drawOrder.clear();
        popupDepth = 0;
        tooltipOpen = false;
        lastHovered = false;
        itemWidth = 0.f;

        if (centerPending) {
            float low = 100000.f, high = -100000.f;
            for (const auto& [id, item] : windows) {
                if (!item.visible || item.fixed) continue;
                low = std::min(low, item.position.x);
                high = std::max(high, item.position.x + item.size.x);
            }
            if (high > low) {
                const float shift = std::floor((display.x - (high - low)) * 0.5f - low);
                for (auto& [id, item] : windows)
                    if (!item.fixed) item.position.x += shift;
                centerPending = false;
            }
        }
        if (resetPending) {
            windows.clear();
            popups.clear();
            resetPending = false;
        }

        hoveredLayer = 0;
        int best = -1;
        for (auto& [id, item] : windows) {
            const Vec size{item.size.x, item.collapsed ? lineSize + 8.f * zoom : item.size.y};
            if (cursor && item.visible && inside(item.position, size) && item.order > best) {
                best = item.order;
                hoveredLayer = id;
            }
            item.visible = false;
        }
        bool overPopup = false;
        for (const Popup& popup : popups)
            if (inside(popup.position, popup.size)) {
                hoveredLayer = popup.id;
                overPopup = true;
            }
        if (pressed && !popups.empty() && !overPopup) popups.clear();
        if (pressed && !overPopup && windows.count(hoveredLayer)) windows[hoveredLayer].order = ++orderCounter;
    }

    void setTheme(const Theme& colors) {
        theme = colors;
    }

    void resetWindows() {
        resetPending = true;
    }

    void centerWindows() {
        centerPending = true;
    }

    Vec screen() {
        return display;
    }

    Vec measure(const char* value, float size) {
        return {textWidth(value, value + std::strlen(value)) * size, lineSize * size};
    }

    Canvas& background() {
        return back;
    }

    Canvas& foreground() {
        return front;
    }

    bool matches(const char* filter, const char* value) {
        std::string needle(filter), haystack(value);
        for (char& c : needle) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : haystack) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return haystack.find(needle) != std::string::npos;
    }

    bool overWindow(Vec point) {
        for (const auto& [key, item] : windows) {
            const float height = item.collapsed ? lineSize + 8.f * zoom : item.size.y;
            if (item.visible && point.x >= item.position.x && point.x <= item.position.x + item.size.x &&
                point.y >= item.position.y && point.y <= item.position.y + height)
                return true;
        }
        return false;
    }

    bool covers(const char* id, Vec point) {
        const auto found = windows.find(hash(id, 0));
        if (found == windows.end()) return false;
        const Win& item = found->second;
        return point.x >= item.position.x && point.x <= item.position.x + item.size.x && point.y >= item.position.y &&
               point.y <= item.position.y + item.size.y;
    }

    bool window(const char* id, const char* title, Vec position, Vec size) {
        const unsigned key = hash(id, 0);
        const bool created = !windows.count(key);
        Win& item = windows[key];
        if (created) {
            item.position = position;
            item.size = size;
            item.order = ++orderCounter;
        }
        item.title = title;
        item.visible = true;
        item.key = key;
        item.canvas.clear();
        drawOrder.push_back(&item);

        const float bar = lineSize + 8.f * zoom;
        const float padding = 9.f * zoom;
        const bool over = hoveredLayer == key;
        const unsigned moveId = hash("##mover", key);
        const unsigned sizeId = hash("##tamano", key);
        const unsigned scrollId = hash("##barra", key);
        const float handle = 14.f * zoom;

        if (!item.fixed && over && pressed && inside(item.position, {bar, bar})) item.collapsed = !item.collapsed;
        else if (over && pressed && inside(item.position, {item.size.x, bar})) {
            activeId = moveId;
            grab = {mouse.x - item.position.x, mouse.y - item.position.y};
        } else if (!item.fixed && !item.collapsed && over && pressed &&
                   inside({item.position.x + item.size.x - handle, item.position.y + item.size.y - handle}, {handle, handle})) {
            activeId = sizeId;
            grab = {item.size.x - mouse.x, item.size.y - mouse.y};
        }
        if (activeId == moveId) item.position = {mouse.x - grab.x, mouse.y - grab.y};
        if (activeId == sizeId)
            item.size = {std::max(120.f * zoom, mouse.x + grab.x), std::max(60.f * zoom, mouse.y + grab.y)};

        const Vec low = item.position;
        const Vec high{low.x + item.size.x, low.y + (item.collapsed ? bar : item.size.y)};
        item.canvas.rectFilled(low, high, pack(theme.window), 6.f * zoom);
        const uint32_t ink = pack(theme.text);
        float titleX = low.x + padding;
        if (!item.fixed) {
            const Vec c{low.x + bar * 0.5f, low.y + bar * 0.5f};
            const float r = lineSize * 0.28f;
            if (item.collapsed) item.canvas.triangle({c.x - r * 0.7f, c.y - r}, {c.x + r, c.y}, {c.x - r * 0.7f, c.y + r}, ink);
            else item.canvas.triangle({c.x - r, c.y - r * 0.7f}, {c.x + r, c.y - r * 0.7f}, {c.x, c.y + r}, ink);
            titleX = low.x + bar;
        }
        item.canvas.setClip(low.x, low.y, high.x, high.y);
        drawText(item.canvas, {titleX, low.y + 4.f * zoom}, ink, title);

        const float viewTop = low.y + bar;
        const float viewHeight = high.y - viewTop;
        const float limit = std::max(0.f, item.contentHeight - viewHeight);
        const bool scrollable = !item.fixed && limit > 0.f;
        if (scrollable && over) item.scroll -= wheel * (lineSize + 6.f * zoom) * 3.f;
        if (scrollable && !item.collapsed) {
            const float track = viewHeight - handle;
            const float thumb = std::max(20.f * zoom, track * viewHeight / item.contentHeight);
            const Vec area{high.x - 8.f * zoom, viewTop};
            if (over && pressed && inside(area, {8.f * zoom, track})) activeId = scrollId;
            if (activeId == scrollId) item.scroll = (mouse.y - viewTop - thumb * 0.5f) / std::max(1.f, track - thumb) * limit;
        }
        item.scroll = std::clamp(item.scroll, 0.f, limit);
        if (scrollable && !item.collapsed) {
            const float track = viewHeight - handle;
            const float thumb = std::max(20.f * zoom, track * viewHeight / item.contentHeight);
            const float y = viewTop + (track - thumb) * item.scroll / limit;
            item.canvas.rectFilled({high.x - 7.f * zoom, y}, {high.x - 1.f * zoom, y + thumb}, pack(theme.frame), 4.f * zoom);
        }
        if (!item.fixed && !item.collapsed) {
            const float round = 6.f * zoom;
            const uint32_t grip = pack(theme.frame);
            const Vec start{high.x - handle, high.y};
            Vec previous{high.x - round, high.y};
            for (int step = 3; step >= 0; --step) {
                const float angle = 3.14159265f * step / 8.f;
                const Vec point{high.x - round + std::cos(angle) * round, high.y - round + std::sin(angle) * round};
                item.canvas.triangle(start, previous, point, grip);
                previous = point;
            }
            item.canvas.triangle(start, previous, {high.x, high.y - handle}, grip);
        }

        item.canvas.setClip(low.x, viewTop, high.x, high.y);
        Layout state;
        state.canvas = &item.canvas;
        state.layer = key;
        state.left = low.x + padding;
        state.width = item.size.x - 2.f * padding - (scrollable ? 8.f * zoom : 0.f);
        state.cursor = {state.left, viewTop + 6.f * zoom - item.scroll};
        state.maxX = state.left;
        layouts.push_back(state);
        ids.push_back(key);
        return !item.collapsed;
    }

    void dialog(const char* title) {
        const unsigned key = hash(title, 0);
        const bool created = !windows.count(key);
        Win& item = windows[key];
        item.fixed = true;
        if (created) item.size = {280.f * zoom, 90.f * zoom};
        item.position = {(display.x - item.size.x) * 0.5f, (display.y - item.size.y) * 0.5f};
        item.order = ++orderCounter;
        window(title, title, item.position, item.size);
    }

    void end() {
        if (layouts.empty()) return;
        const Layout state = layouts.back();
        auto found = windows.find(state.layer);
        if (found != windows.end() && !found->second.collapsed) {
            Win& item = found->second;
            const float top = item.position.y + lineSize + 8.f * zoom;
            item.contentHeight = state.cursor.y + item.scroll - top + 4.f * zoom;
            if (item.fixed)
                item.size = {std::max(state.maxX - item.position.x + 9.f * zoom, 260.f * zoom),
                             item.contentHeight + lineSize + 10.f * zoom};
        }
        layouts.pop_back();
        ids.pop_back();
    }

    void pushId(const char* id) {
        ids.push_back(idFor(id));
    }

    void popId() {
        ids.pop_back();
    }

    void sameLine() {
        Layout& current = layout();
        current.cursor = {current.previousEnd.x + 6.f * zoom, current.previousEnd.y};
    }

    void separator() {
        const Vec at = place(available(), 1.f * zoom);
        canvas().rectFilled(at, {layout().left + layout().width, at.y + std::max(1.f, zoom)}, pack(theme.frame));
    }

    void nextWidth(float width) {
        itemWidth = width;
    }

    float available() {
        return std::max(20.f, layout().left + layout().width - layout().cursor.x);
    }

    float spacing() {
        return 6.f * zoom;
    }

    void text(const char* value) {
        const char* end = value + std::strlen(value);
        if (tooltipOpen) {
            for (const std::string& line : wrap(value, wrapWidth)) {
                const float width = textWidth(line.c_str(), line.c_str() + line.size());
                canvas().text(place(width, lineSize), pack(theme.text), line.c_str());
            }
            return;
        }
        canvas().text(place(textWidth(value, end), lineSize), pack(theme.text), value, end);
    }

    void dot(uint32_t color) {
        const float side = frameHeight();
        const Vec at = place(side, side);
        canvas().circleFilled({at.x + side * 0.5f, at.y + side * 0.5f}, side * 0.35f, color);
    }

    void textDisabled(const char* value) {
        const float width = tooltipOpen ? wrapWidth : available();
        for (const std::string& line : wrap(value, width)) {
            const float used = textWidth(line.c_str(), line.c_str() + line.size());
            canvas().text(place(used, lineSize), pack(theme.textDisabled), line.c_str());
        }
    }

    bool checkbox(const char* label, bool* value, uint32_t ink) {
        const unsigned id = idFor(label);
        const float side = frameHeight();
        const float words = textWidth(label, visibleEnd(label));
        const float width = side + (words > 0.f ? 6.f * zoom + words : 0.f);
        const Vec at = place(width, side);
        bool over = false, held = false;
        const bool clicked = press(id, at, {width, side}, over, held);
        if (clicked) *value = !*value;
        const Rgba& fill = held ? theme.frameActive : over ? theme.frameHovered : theme.frame;
        canvas().rectFilled(at, {at.x + side, at.y + side}, pack(fill), 4.f * zoom);
        if (*value) {
            const float t = std::max(1.5f, side * 0.13f);
            const uint32_t tone = pack(theme.check);
            canvas().line({at.x + side * 0.22f, at.y + side * 0.52f}, {at.x + side * 0.43f, at.y + side * 0.73f}, tone, t);
            canvas().line({at.x + side * 0.40f, at.y + side * 0.73f}, {at.x + side * 0.80f, at.y + side * 0.28f}, tone, t);
        }
        drawText(canvas(), {at.x + side + 6.f * zoom, at.y + 1.f * zoom}, ink ? ink : pack(theme.text), label);
        return clicked;
    }

    void radio(const char* label, bool active) {
        const float side = frameHeight();
        const float width = side + 6.f * zoom + textWidth(label, visibleEnd(label));
        const Vec at = place(width, side);
        const bool over = hover(at, {width, side});
        const Vec center{at.x + side * 0.5f, at.y + side * 0.5f};
        canvas().circleFilled(center, side * 0.5f, pack(over ? theme.frameHovered : theme.frame));
        if (active) canvas().circleFilled(center, side * 0.28f, pack(theme.check));
        drawText(canvas(), {at.x + side + 6.f * zoom, at.y + 1.f * zoom}, pack(theme.text), label);
    }

    bool button(const char* label, float width, bool plain) {
        const unsigned id = idFor(label);
        const float words = textWidth(label, visibleEnd(label));
        if (width < 0.f) width = available();
        if (width == 0.f) width = words + 8.f * zoom;
        const float height = frameHeight();
        const Vec at = place(width, height);
        bool over = false, held = false;
        const bool clicked = press(id, at, {width, height}, over, held);
        const Rgba& fill = plain ? (held ? theme.frameActive : over ? theme.frameHovered : theme.frame)
                                 : (held ? theme.buttonActive : over ? theme.buttonHovered : theme.button);
        canvas().rectFilled(at, {at.x + width, at.y + height}, pack(fill), 4.f * zoom);
        drawText(canvas(), {at.x + std::max(4.f * zoom, (width - words) * 0.5f), at.y + 1.f * zoom},
                 pack(plain ? theme.text : theme.buttonText), label);
        return clicked;
    }

    bool arrow(const char* label) {
        const unsigned id = idFor(label);
        const float side = frameHeight();
        const Vec at = place(side, side);
        bool over = false, held = false;
        const bool clicked = press(id, at, {side, side}, over, held);
        const Rgba& fill = held ? theme.buttonActive : over ? theme.buttonHovered : theme.button;
        canvas().rectFilled(at, {at.x + side, at.y + side}, pack(fill), 4.f * zoom);
        const Vec c{at.x + side * 0.5f, at.y + side * 0.5f};
        const float r = side * 0.24f;
        canvas().triangle({c.x - r * 0.7f, c.y - r}, {c.x + r, c.y}, {c.x - r * 0.7f, c.y + r}, pack(theme.buttonText));
        return clicked;
    }

    bool drag(const char* label, float& value, float step, float low, float high, const char* format) {
        const unsigned id = idFor(label);
        const float width = takeWidth(150.f * zoom);
        const float height = frameHeight();
        const Vec at = place(width, height);
        bool over = false, held = false;
        press(id, at, {width, height}, over, held);
        {
            char current[64];
            std::snprintf(current, sizeof(current), "%g", value);
            double written = value;
            const float previous = value;
            if (typeNumber(id, at, width, height, over, current, written)) {
                value = static_cast<float>(written);
                return value != previous;
            }
        }
        if (held && pressed) {
            dragOrigin = mouse.x;
            dragValue = value;
        }
        const float before = value;
        if (held && mouseDown && std::fabs(mouse.x - dragOrigin) > 1.f)
            value = dragValue + (mouse.x - dragOrigin) * step;
        const Rgba& fill = held ? theme.frameActive : over ? theme.frameHovered : theme.frame;
        canvas().rectFilled(at, {at.x + width, at.y + height}, pack(fill), 4.f * zoom);
        char shown[96];
        std::snprintf(shown, sizeof(shown), format, value);
        const float words = textWidth(shown, shown + std::strlen(shown));
        canvas().text({at.x + (width - words) * 0.5f, at.y + 1.f * zoom}, pack(theme.text), shown);
        return value != before;
    }

    bool drag(const char* label, int& value, float step, int low, int high, const char* format) {
        const unsigned id = idFor(label);
        const float width = takeWidth(150.f * zoom);
        const float height = frameHeight();
        const Vec at = place(width, height);
        bool over = false, held = false;
        press(id, at, {width, height}, over, held);
        {
            char current[64];
            std::snprintf(current, sizeof(current), "%d", value);
            double written = value;
            const int previous = value;
            if (typeNumber(id, at, width, height, over, current, written)) {
                value = static_cast<int>(std::clamp(std::llround(written), -2000000000LL, 2000000000LL));
                return value != previous;
            }
        }
        if (held && pressed) {
            dragOrigin = mouse.x;
            dragValue = static_cast<float>(value);
        }
        const int before = value;
        if (held && mouseDown && std::fabs(mouse.x - dragOrigin) > 1.f)
            value = static_cast<int>(std::lround(dragValue + (mouse.x - dragOrigin) * step));
        const Rgba& fill = held ? theme.frameActive : over ? theme.frameHovered : theme.frame;
        canvas().rectFilled(at, {at.x + width, at.y + height}, pack(fill), 4.f * zoom);
        char shown[96];
        std::snprintf(shown, sizeof(shown), format, value);
        const float words = textWidth(shown, shown + std::strlen(shown));
        canvas().text({at.x + (width - words) * 0.5f, at.y + 1.f * zoom}, pack(theme.text), shown);
        return value != before;
    }

    bool combo(const char* label, int& value, const char* const* items, int count) {
        const unsigned id = idFor(label);
        const float width = takeWidth(150.f * zoom);
        const float height = frameHeight();
        const Vec at = place(width, height);
        bool over = false, held = false;
        if (press(id, at, {width, height}, over, held)) openPopup(label);
        canvas().rectFilled(at, {at.x + width, at.y + height}, pack(over ? theme.frameHovered : theme.frame), 4.f * zoom);
        if (value >= 0 && value < count) canvas().text({at.x + 4.f * zoom, at.y + 1.f * zoom}, pack(theme.text), items[value]);
        const Vec c{at.x + width - height * 0.5f, at.y + height * 0.5f};
        const float r = height * 0.22f;
        canvas().triangle({c.x - r, c.y - r * 0.7f}, {c.x + r, c.y - r * 0.7f}, {c.x, c.y + r}, pack(theme.text));
        const bool widgetHovered = lastHovered;
        bool changed = false;
        if (beginPopup(label)) {
            const int rows = std::max(5, static_cast<int>(display.y * 0.6f / (height + 4.f * zoom)));
            float& first = popups[popupDepth - 1].first;
            first -= wheel * 3.f;
            first = std::clamp(first, 0.f, static_cast<float>(std::max(0, count - rows)));
            const int start = static_cast<int>(first);
            if (count > rows) {
                char range[64];
                std::snprintf(range, sizeof(range), "%d - %d de %d (rueda)", start + 1, std::min(start + rows, count), count);
                textDisabled(range);
            }
            for (int index = start; index < std::min(start + rows, count); ++index) {
                if (button(items[index], std::max(width - 18.f * zoom, 60.f * zoom), true)) {
                    value = index;
                    changed = true;
                }
            }
            endPopup();
        }
        if (changed) closePopups(popupDepth);
        lastHovered = widgetHovered;
        return changed;
    }

    bool combo(const char* label, int& value, const char* zeroSeparated) {
        std::vector<const char*> items;
        for (const char* at = zeroSeparated; *at; at += std::strlen(at) + 1) items.push_back(at);
        return combo(label, value, items.data(), static_cast<int>(items.size()));
    }

    bool typing() {
        return focusId != 0;
    }

    bool input(const char* label, char* buffer, size_t size, const char* hint, bool decimal) {
        const unsigned id = idFor(label);
        const float width = takeWidth(150.f * zoom);
        const float height = frameHeight();
        const Vec at = place(width, height);
        const bool over = hover(at, {width, height});
        if (over && pressed) focusId = id;
        bool changed = false;
        if (focusId == id) {
            size_t length = std::strlen(buffer);
            for (int index = 0; index < backspaces && length; ++index) {
                do --length;
                while (length && (static_cast<unsigned char>(buffer[length]) & 0xC0) == 0x80);
                buffer[length] = '\0';
                changed = true;
            }
            for (char c : typed) {
                if (decimal && !std::strchr("0123456789.-", c)) continue;
                if (length + 1 >= size) break;
                buffer[length++] = c;
                buffer[length] = '\0';
                changed = true;
            }
        }
        canvas().rectFilled(at, {at.x + width, at.y + height}, pack(focusId == id ? theme.frameActive : theme.frame), 4.f * zoom);
        const Vec inner{at.x + 4.f * zoom, at.y + 1.f * zoom};
        if (buffer[0] || focusId == id) {
            canvas().text(inner, pack(theme.text), buffer);
            if (focusId == id && (GetTickCount64() / 500) % 2 == 0) {
                const float x = inner.x + textWidth(buffer, buffer + std::strlen(buffer)) + 1.f;
                canvas().rectFilled({x, inner.y}, {x + 1.f, inner.y + lineSize}, pack(theme.text));
            }
        } else if (hint) {
            canvas().text(inner, pack(theme.textDisabled), hint);
        }
        return changed;
    }

    namespace {

        void shade(Vec low, Vec high, uint32_t topLeft, uint32_t topRight, uint32_t bottomRight, uint32_t bottomLeft) {
            Canvas& target = canvas();
            const size_t first = target.vertices.size();
            target.quad(low, {high.x, low.y}, high, {low.x, high.y}, topLeft);
            const uint32_t order[6] = {topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft};
            for (int index = 0; index < 6; ++index) target.vertices[first + index].color = order[index];
        }

        Rgba fromHue(float hue, float saturation, float value) {
            const float sector = (hue - std::floor(hue)) * 6.f;
            const int whole = static_cast<int>(sector) % 6;
            const float part = sector - std::floor(sector);
            const float low = value * (1.f - saturation);
            const float down = value * (1.f - saturation * part);
            const float up = value * (1.f - saturation * (1.f - part));
            switch (whole) {
                case 0: return {value, up, low, 1.f};
                case 1: return {down, value, low, 1.f};
                case 2: return {low, value, up, 1.f};
                case 3: return {low, down, value, 1.f};
                case 4: return {up, low, value, 1.f};
                default: return {value, low, down, 1.f};
            }
        }

        void picker(float* rgb) {
            const float top = std::max({rgb[0], rgb[1], rgb[2]});
            const float bottom = std::min({rgb[0], rgb[1], rgb[2]});
            const float range = top - bottom;
            float saturation = top > 0.f ? range / top : 0.f;
            float value = std::clamp(top, 0.f, 1.f);
            const unsigned squareId = idFor("##cuadro");
            const unsigned barId = idFor("##tono");
            static unsigned owner = 0;
            static float hue = 0.f;
            if (range > 0.001f && activeId != squareId && activeId != barId) {
                if (top == rgb[0]) hue = (rgb[1] - rgb[2]) / range / 6.f;
                else if (top == rgb[1]) hue = (2.f + (rgb[2] - rgb[0]) / range) / 6.f;
                else hue = (4.f + (rgb[0] - rgb[1]) / range) / 6.f;
                if (hue < 0.f) hue += 1.f;
                owner = squareId;
            } else if (owner != squareId) {
                owner = squareId;
                hue = 0.f;
            }

            const float side = 170.f * zoom;
            const float bar = 18.f * zoom;
            const Vec at = place(side + 8.f * zoom + bar, side);
            const Vec squareEnd{at.x + side, at.y + side};
            const Vec barStart{squareEnd.x + 8.f * zoom, at.y};
            bool over = false, held = false;
            bool changed = false;
            press(squareId, at, {side, side}, over, held);
            if (held && mouseDown) {
                saturation = std::clamp((mouse.x - at.x) / side, 0.f, 1.f);
                value = std::clamp(1.f - (mouse.y - at.y) / side, 0.f, 1.f);
                changed = true;
            }
            press(barId, barStart, {bar, side}, over, held);
            if (held && mouseDown) {
                hue = std::clamp((mouse.y - at.y) / side, 0.f, 0.999f);
                changed = true;
            }
            if (changed) {
                const Rgba result = fromHue(hue, saturation, value);
                rgb[0] = result.r;
                rgb[1] = result.g;
                rgb[2] = result.b;
            }

            constexpr uint32_t white = rgba(255, 255, 255, 255);
            const uint32_t pure = pack(fromHue(hue, 1.f, 1.f));
            shade(at, squareEnd, white, pure, pure, white);
            shade(at, squareEnd, rgba(0, 0, 0, 0), rgba(0, 0, 0, 0), rgba(0, 0, 0, 255), rgba(0, 0, 0, 255));
            for (int index = 0; index < 6; ++index) {
                const uint32_t from = pack(fromHue(index / 6.f, 1.f, 1.f));
                const uint32_t to = pack(fromHue((index + 1) / 6.f, 1.f, 1.f));
                shade({barStart.x, at.y + side * index / 6.f}, {barStart.x + bar, at.y + side * (index + 1) / 6.f}, from, from,
                      to, to);
            }
            const Vec mark{at.x + saturation * side, at.y + (1.f - value) * side};
            canvas().circle(mark, 6.f * zoom, rgba(0, 0, 0, 255), 3.f * zoom);
            canvas().circle(mark, 6.f * zoom, white, 1.5f * zoom);
            const float line = at.y + hue * side;
            canvas().rect({barStart.x - 2.f * zoom, line - 3.f * zoom}, {barStart.x + bar + 2.f * zoom, line + 3.f * zoom}, white,
                          1.5f * zoom);
        }

    }

    void color(const char* label, float* rgb) {
        const unsigned id = idFor(label);
        const float side = frameHeight();
        const float width = side + 6.f * zoom + textWidth(label, visibleEnd(label));
        const Vec at = place(width, side);
        bool over = false, held = false;
        const bool clicked = press(id, at, {side, side}, over, held);
        canvas().rectFilled(at, {at.x + side, at.y + side}, pack({rgb[0], rgb[1], rgb[2], 1.f}), 3.f * zoom);
        drawText(canvas(), {at.x + side + 6.f * zoom, at.y + 1.f * zoom}, pack(theme.text), label);
        if (clicked) openPopup(label);
        if (beginPopup(label)) {
            picker(rgb);
            endPopup();
        }
    }

    void openPopup(const char* label) {
        closePopups(popupDepth);
        Popup popup;
        popup.id = hash("##emergente", idFor(label));
        popup.position = {mouse.x + 4.f * zoom, mouse.y + 4.f * zoom};
        popups.push_back(std::move(popup));
        activeId = 0;
        pressed = released = false;
    }

    bool beginPopup(const char* label) {
        const unsigned id = hash("##emergente", idFor(label));
        if (popupDepth >= popups.size() || popups[popupDepth].id != id) return false;
        Popup& popup = popups[popupDepth];
        popup.position.x = std::max(0.f, std::min(popup.position.x, display.x - popup.size.x));
        popup.position.y = std::max(0.f, std::min(popup.position.y, display.y - popup.size.y));
        popup.canvas.clear();
        popup.canvas.rectFilled(popup.position, {popup.position.x + popup.size.x, popup.position.y + popup.size.y},
                                pack(theme.popup), 6.f * zoom);
        Layout state;
        state.canvas = &popup.canvas;
        state.layer = id;
        state.left = popup.position.x + 9.f * zoom;
        state.width = std::max(popup.size.x - 18.f * zoom, 150.f * zoom);
        state.cursor = {state.left, popup.position.y + 8.f * zoom};
        state.maxX = state.left;
        layouts.push_back(state);
        ids.push_back(id);
        ++popupDepth;
        return true;
    }

    void endPopup() {
        const Layout state = layouts.back();
        layouts.pop_back();
        ids.pop_back();
        --popupDepth;
        if (popupDepth < popups.size()) {
            Popup& popup = popups[popupDepth];
            popup.size = {state.maxX - popup.position.x + 9.f * zoom, state.cursor.y - popup.position.y + 2.f * zoom};
        }
    }

    bool itemHovered() {
        return lastHovered && !activeId;
    }

    void beginTooltip(float width) {
        wrapWidth = width;
        tooltipOpen = true;
        tip.clear();
        const Vec at{std::max(0.f, std::min(mouse.x + 16.f * zoom, display.x - tooltipSize.x)),
                     std::max(0.f, std::min(mouse.y + 18.f * zoom, display.y - tooltipSize.y))};
        tooltipOrigin = at;
        tip.rectFilled(at, {at.x + tooltipSize.x, at.y + tooltipSize.y}, pack(theme.popup), 6.f * zoom);
        Layout state;
        state.canvas = &tip;
        state.left = at.x + 9.f * zoom;
        state.width = width;
        state.cursor = {state.left, at.y + 8.f * zoom};
        state.maxX = state.left;
        layouts.push_back(state);
    }

    void endTooltip() {
        const Layout state = layouts.back();
        layouts.pop_back();
        tooltipSize = {state.maxX - tooltipOrigin.x + 9.f * zoom, state.cursor.y - tooltipOrigin.y + 2.f * zoom};
        tooltipOpen = false;
        lastHovered = false;
    }

    namespace {

        using UseProgram = void(APIENTRY*)(GLuint);
        using BindBuffer = void(APIENTRY*)(GLenum, GLuint);
        using BindVertexArray = void(APIENTRY*)(GLuint);
        using ActiveTexture = void(APIENTRY*)(GLenum);
        using AttribState = void(APIENTRY*)(GLuint, GLenum, GLint*);
        using AttribToggle = void(APIENTRY*)(GLuint);

        float blurAmount = 0.f;

        void applyBlur() {
            if (blurAmount <= 0.f) return;
            const auto find = [](const char* name) { return wglGetProcAddress(name); };
            static const auto createShader = reinterpret_cast<GLuint(APIENTRY*)(GLenum)>(find("glCreateShader"));
            static const auto shaderSource =
                reinterpret_cast<void(APIENTRY*)(GLuint, GLsizei, const char* const*, const GLint*)>(find("glShaderSource"));
            static const auto compileShader = reinterpret_cast<void(APIENTRY*)(GLuint)>(find("glCompileShader"));
            static const auto createProgram = reinterpret_cast<GLuint(APIENTRY*)()>(find("glCreateProgram"));
            static const auto attachShader = reinterpret_cast<void(APIENTRY*)(GLuint, GLuint)>(find("glAttachShader"));
            static const auto linkProgram = reinterpret_cast<void(APIENTRY*)(GLuint)>(find("glLinkProgram"));
            static const auto programState = reinterpret_cast<void(APIENTRY*)(GLuint, GLenum, GLint*)>(find("glGetProgramiv"));
            static const auto use = reinterpret_cast<void(APIENTRY*)(GLuint)>(find("glUseProgram"));
            static const auto uniformAt = reinterpret_cast<GLint(APIENTRY*)(GLuint, const char*)>(find("glGetUniformLocation"));
            static const auto uniform2 = reinterpret_cast<void(APIENTRY*)(GLint, float, float)>(find("glUniform2f"));
            static const auto uniform1 = reinterpret_cast<void(APIENTRY*)(GLint, float)>(find("glUniform1f"));
            if (!createShader || !shaderSource || !compileShader || !createProgram || !attachShader || !linkProgram ||
                !programState || !use || !uniformAt || !uniform2 || !uniform1)
                return;
            static GLuint program = 0;
            static GLuint copy = 0;
            static HGLRC owner = nullptr;
            if (owner != wglGetCurrentContext()) {
                owner = wglGetCurrentContext();
                static const char* const vertex =
                    "#version 120\nvarying vec2 place;void main(){place=gl_MultiTexCoord0.xy;gl_Position=gl_Vertex;}";
                static const char* const fragment =
                    "#version 120\nvarying vec2 place;uniform sampler2D screen;uniform vec2 stepSize;uniform float reach;"
                    "void main(){vec3 sum=texture2D(screen,place).rgb;float total=1.0;"
                    "for(int i=1;i<64;i++){float at=float(i);if(at>=reach)break;float weight=1.0-at/reach;"
                    "sum+=(texture2D(screen,place+stepSize*at).rgb+texture2D(screen,place-stepSize*at).rgb)*weight;"
                    "total+=2.0*weight;}gl_FragColor=vec4(sum/total,1.0);}";
                const GLuint first = createShader(0x8B31);
                shaderSource(first, 1, &vertex, nullptr);
                compileShader(first);
                const GLuint second = createShader(0x8B30);
                shaderSource(second, 1, &fragment, nullptr);
                compileShader(second);
                program = createProgram();
                attachShader(program, first);
                attachShader(program, second);
                linkProgram(program);
                GLint linked = 0;
                programState(program, 0x8B82, &linked);
                if (!linked) program = 0;
                glGenTextures(1, &copy);
            }
            if (!program) return;
            const int width = static_cast<int>(display.x), height = static_cast<int>(display.y);
            GLint previous = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
            glDisable(GL_BLEND);
            glDisable(GL_SCISSOR_TEST);
            glBindTexture(GL_TEXTURE_2D, copy);
            use(program);
            uniform1(uniformAt(program, "reach"), blurAmount * static_cast<float>(height) / 40.f);
            for (int pass = 0; pass < 2; ++pass) {
                glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, width, height, 0);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
                uniform2(uniformAt(program, "stepSize"), pass ? 0.f : 1.f / width, pass ? 1.f / height : 0.f);
                glBegin(GL_QUADS);
                glTexCoord2f(0.f, 0.f);
                glVertex2f(-1.f, -1.f);
                glTexCoord2f(1.f, 0.f);
                glVertex2f(1.f, -1.f);
                glTexCoord2f(1.f, 1.f);
                glVertex2f(1.f, 1.f);
                glTexCoord2f(0.f, 1.f);
                glVertex2f(-1.f, 1.f);
                glEnd();
            }
            use(0);
            glBindTexture(GL_TEXTURE_2D, previous);
            glEnable(GL_BLEND);
            glEnable(GL_SCISSOR_TEST);
        }

        void draw(const Canvas& target) {
            if (target.vertices.empty()) return;
            const Vertex* data = target.vertices.data();
            glVertexPointer(2, GL_FLOAT, sizeof(Vertex), &data->x);
            glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &data->u);
            glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), &data->color);
            for (const Command& command : target.commands) {
                const float left = std::max(0.f, command.clip[0]);
                const float top = std::max(0.f, command.clip[1]);
                const float right = std::min(display.x, command.clip[2]);
                const float bottom = std::min(display.y, command.clip[3]);
                if (right <= left || bottom <= top) continue;
                const int x = static_cast<int>(std::floor(left));
                const int y = static_cast<int>(std::floor(display.y - bottom));
                glScissor(x, y, static_cast<int>(std::ceil(right)) - x, static_cast<int>(std::ceil(display.y - top)) - y);
                glBindTexture(GL_TEXTURE_2D, command.texture ? command.texture : atlas);
                glDrawArrays(GL_TRIANGLES, static_cast<GLint>(command.first), static_cast<GLsizei>(command.count));
            }
        }

    }

    namespace {
        GLuint pictureTexture = 0;
        HGLRC pictureOwner = nullptr;
        float pictureAspect = 1.f;
    }

    void forgetPicture() {
        if (pictureTexture && pictureOwner == wglGetCurrentContext()) glDeleteTextures(1, &pictureTexture);
        pictureTexture = 0;
        pictureOwner = nullptr;
    }

    unsigned loadPicture(const wchar_t* path, float& aspect) {
        GLuint& texture = pictureTexture;
        HGLRC& owner = pictureOwner;
        aspect = pictureAspect;
        if (owner == wglGetCurrentContext()) return texture;
        owner = wglGetCurrentContext();
        texture = 0;
        ULONG_PTR token = 0;
        const Gdiplus::GdiplusStartupInput input;
        if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) return 0;
        {
            Gdiplus::Bitmap bitmap(path);
            const Gdiplus::Rect whole(0, 0, static_cast<INT>(bitmap.GetWidth()), static_cast<INT>(bitmap.GetHeight()));
            Gdiplus::BitmapData data{};
            if (bitmap.GetLastStatus() == Gdiplus::Ok &&
                bitmap.LockBits(&whole, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) == Gdiplus::Ok) {
                GLint previous = 0;
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
                glGenTextures(1, &texture);
                glBindTexture(GL_TEXTURE_2D, texture);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                glPixelStorei(GL_UNPACK_ROW_LENGTH, data.Stride / 4);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, whole.Width, whole.Height, 0, 0x80E1, GL_UNSIGNED_BYTE, data.Scan0);
                glPopClientAttrib();
                glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous));
                bitmap.UnlockBits(&data);
                pictureAspect = static_cast<float>(whole.Width) / static_cast<float>(whole.Height);
                aspect = pictureAspect;
            }
        }
        Gdiplus::GdiplusShutdown(token);
        return texture;
    }

    void setBlur(float radius) {
        blurAmount = radius;
    }

    void render() {
        static const auto useProgram = reinterpret_cast<UseProgram>(wglGetProcAddress("glUseProgram"));
        static const auto bindBuffer = reinterpret_cast<BindBuffer>(wglGetProcAddress("glBindBuffer"));
        static const auto bindArray = reinterpret_cast<BindVertexArray>(wglGetProcAddress("glBindVertexArray"));
        static const auto activeTexture = reinterpret_cast<ActiveTexture>(wglGetProcAddress("glActiveTexture"));
        static const auto attribState = reinterpret_cast<AttribState>(wglGetProcAddress("glGetVertexAttribiv"));
        static const auto enableAttrib = reinterpret_cast<AttribToggle>(wglGetProcAddress("glEnableVertexAttribArray"));
        static const auto disableAttrib = reinterpret_cast<AttribToggle>(wglGetProcAddress("glDisableVertexAttribArray"));

        if (showCursor) {
            const float s = zoom;
            const Vec tipPoint = mouse;
            front.setClip(0.f, 0.f, display.x, display.y);
            front.triangle(tipPoint, {tipPoint.x, tipPoint.y + 18.f * s}, {tipPoint.x + 13.f * s, tipPoint.y + 12.f * s},
                           rgba(0, 0, 0, 255));
            front.triangle({tipPoint.x + 1.5f * s, tipPoint.y + 3.f * s}, {tipPoint.x + 1.5f * s, tipPoint.y + 15.f * s},
                           {tipPoint.x + 10.f * s, tipPoint.y + 11.f * s}, rgba(255, 255, 255, 255));
        }

        GLint program = 0, arrayBuffer = 0, elementBuffer = 0, vertexArray = 0, unit = 0x84C0, texture = 0;
        GLint enabled[16] = {};
        glGetIntegerv(0x8B8D, &program);
        glGetIntegerv(0x8894, &arrayBuffer);
        if (bindArray) glGetIntegerv(0x85B5, &vertexArray);
        if (activeTexture) glGetIntegerv(0x84E0, &unit);
        if (useProgram) useProgram(0);
        if (bindArray) bindArray(0);
        glGetIntegerv(0x8895, &elementBuffer);
        if (bindBuffer) {
            bindBuffer(0x8892, 0);
            bindBuffer(0x8893, 0);
        }
        if (attribState && disableAttrib)
            for (GLuint index = 0; index < 16; ++index) {
                attribState(index, 0x8622, &enabled[index]);
                if (enabled[index]) disableAttrib(index);
            }
        if (activeTexture) activeTexture(0x84C0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);

        glPushAttrib(GL_ALL_ATTRIB_BITS);
        glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
        glViewport(0, 0, static_cast<int>(display.x), static_cast<int>(display.y));
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0.0, display.x, display.y, 0.0, -1.0, 1.0);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_CULL_FACE);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_LIGHTING);
        glEnable(GL_SCISSOR_TEST);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glBindTexture(GL_TEXTURE_2D, atlas);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);

        applyBlur();
        draw(back);
        std::sort(drawOrder.begin(), drawOrder.end(), [](const Win* a, const Win* b) { return a->order < b->order; });
        for (Win* item : drawOrder) {
            draw(item->canvas);
        }
        for (const Popup& popup : popups) draw(popup.canvas);
        draw(tip);
        draw(front);

        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glPopClientAttrib();
        glPopAttrib();

        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
        if (activeTexture) activeTexture(static_cast<GLenum>(unit));
        if (bindArray) bindArray(static_cast<GLuint>(vertexArray));
        if (bindBuffer) {
            bindBuffer(0x8892, static_cast<GLuint>(arrayBuffer));
            bindBuffer(0x8893, static_cast<GLuint>(elementBuffer));
        }
        if (enableAttrib)
            for (GLuint index = 0; index < 16; ++index)
                if (enabled[index]) enableAttrib(index);
        if (useProgram) useProgram(static_cast<GLuint>(program));
    }

}
