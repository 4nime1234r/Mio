#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>
#include "interfaz/etiquetas.hpp"
#include "interfaz/ui.hpp"
#include "secciones/vista.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"
#include "instalador/version.hpp"

namespace mio {
    void noclipStats(int& deaths, double& accuracy);
    int gameStat(const char* key);
}

namespace {

    using Position = const float* (*)(void* object);
    using Percent = float (*)(void* layer);

    enum Trigger { onDeath, onComplete, onRecord, onStart, onClick, onCondition, triggerCount };

    struct Event {
        bool enabled = true;
        int trigger = onDeath;
        std::string condition;
        float delay = 0.f;
        float duration = 1.f;
        int easing = 1;
        float color[3] = {1.f, 0.25f, 0.25f};
        float size = 1.f;
        float opacity = 100.f;
        bool visible = true;
        std::string font;
        ULONGLONG started = 0;
        bool held = false;
    };

    struct Label {
        int anchor = 0;
        bool visible = true;
        float size = 1.f;
        float opacity = 100.f;
        std::string text;
        std::string condition;
        std::string font;
        float color[3] = {1.f, 1.f, 1.f};
        float moveX = 0.f;
        float moveY = 0.f;
        std::vector<Event> events;
    };

    struct Preset {
        const char* name;
        const char* text;
    };

    struct Shown {
        std::string text;
        std::string font;
        ui::Vec size;
        float factor;
        float color[3];
        float opacity;
        int anchor;
        float moveX;
        float moveY;
        bool circle = false;
    };

    constexpr const char* path = "Mio\\etiquetas.txt";
    constexpr char fieldMark = '\t';
    constexpr char eventMark = '\x1e';
    constexpr char partMark = '\x1f';
    constexpr Preset presets[] = {
        {"FPS", "{fps} FPS"},
        {"Intento", "Intento {intento}"},
        {"Porcentaje", "{porcentaje}%"},
        {"Mejor", "Mejor: {mejor}%"},
        {"Tiempo", "Tiempo: {tiempo}"},
        {"CPS", "{cps} CPS / {clics} clics"},
        {"Hora", "{hora}"},
        {"Saltos", "Saltos: {saltos}"},
        {"Trampas", "{trampas}"},
        {"Personalizada", "Texto"},
    };
    constexpr const char* anchors[] = {"Arriba izquierda", "Arriba derecha", "Abajo izquierda", "Abajo derecha", "Arriba centro",
                                       "Abajo centro",     "Centro izquierda", "Centro derecha", "Centro"};
    constexpr int anchorColumn[] = {0, 2, 0, 2, 1, 1, 0, 2, 1};
    constexpr int anchorRow[] = {0, 0, 2, 2, 0, 2, 1, 1, 1};
    constexpr const char* triggers[] = {"Al morir", "Al completar", "Nuevo r\xC3\xA9" "cord", "Al empezar", "Al presionar", "Si se cumple"};
    constexpr const char* easings[] = {"Sin transici\xC3\xB3n", "Lineal", "Suave"};
    constexpr const char* fontNames[] = {"Rubik",     "Segoe UI",        "Arial",         "Consolas",        "Courier New",
                                         "Georgia",   "Impact",          "Comic Sans MS", "Times New Roman", "Trebuchet MS",
                                         "Verdana",   "Bahnschrift"};
    constexpr uintptr_t player1Offset = 0xDB8;
    constexpr uintptr_t levelOffset = 0x878;
    constexpr uintptr_t attemptsOffset = 868;
    constexpr uintptr_t jumpsOffset = 0x3BD0;
    constexpr uintptr_t completedOffset = 0x3BD5;
    constexpr uintptr_t percentAOffset = 0x3A4;
    constexpr uintptr_t percentBOffset = 0x3A0;
    constexpr size_t fieldSize = 65536;

    std::vector<Label> labels;
    bool disabled = false;
    int padding = 4;
    int separation = 1;
    int selected = 0;
    int editing = -1;
    bool dirty = false;

    struct Extra {
        int level = 0;
        int stars = 0;
        int practiceBest = 0;
        std::string name;
        std::string author;
        bool practice = false;
        bool platformer = false;
        bool dual = false;
        bool dead = false;
        bool upsideDown = false;
        const char* mode = "cube";
        float x2 = 0.f;
        float y2 = 0.f;
        float warp = 1.f;
        int maxCps = 0;
        int length = 0;
        int coins = 0;
    } extra;

    float percent = 0.f;
    float best = 0.f;
    int record = 0;
    float x = 0.f;
    float y = 0.f;
    int attempt = 1;
    int totalAttempts = 0;
    int jumps = 0;
    int clicks = 0;
    bool completed = false;
    bool wasCompleted = false;
    bool wasDead = false;
    ULONGLONG started = 0;
    std::deque<ULONGLONG> recent;
    ULONGLONG fpsMark = 0;
    int fpsFrames = 0;
    int fps = 0;

    std::string join(const std::vector<std::string>& parts, char mark) {
        std::string result;
        for (size_t index = 0; index < parts.size(); ++index) {
            if (index) result += mark;
            result += parts[index];
        }
        return result;
    }

    std::vector<std::string> split(const std::string& line, char mark) {
        std::vector<std::string> parts;
        size_t start = 0;
        for (size_t end = line.find(mark); end != std::string::npos; end = line.find(mark, start)) {
            parts.push_back(line.substr(start, end - start));
            start = end + 1;
        }
        parts.push_back(line.substr(start));
        return parts;
    }

    std::string number(float value) {
        char text[48];
        std::snprintf(text, sizeof(text), "%g", value);
        return text;
    }

    float decimal(const std::string& text) {
        return static_cast<float>(std::atof(text.c_str()));
    }

    std::string writeEvent(const Event& event) {
        return join({event.enabled ? "1" : "0", std::to_string(event.trigger), event.condition, number(event.delay),
                     number(event.duration), std::to_string(event.easing), number(event.color[0]), number(event.color[1]),
                     number(event.color[2]), number(event.size), number(event.opacity), event.visible ? "1" : "0", event.font},
                    partMark);
    }

    bool readEvent(const std::string& text, Event& event) {
        const auto parts = split(text, partMark);
        if (parts.size() < 13) return false;
        event.enabled = parts[0] == "1";
        event.trigger = std::clamp(std::atoi(parts[1].c_str()), 0, triggerCount - 1);
        event.condition = parts[2];
        event.delay = decimal(parts[3]);
        event.duration = decimal(parts[4]);
        event.easing = std::clamp(std::atoi(parts[5].c_str()), 0, 2);
        for (int index = 0; index < 3; ++index) event.color[index] = decimal(parts[6 + index]);
        event.size = decimal(parts[9]);
        event.opacity = decimal(parts[10]);
        event.visible = parts[11] == "1";
        event.font = parts[12];
        return true;
    }

    std::string writeLabel(const Label& label) {
        std::vector<std::string> events;
        for (const Event& event : label.events) events.push_back(writeEvent(event));
        return join({"v3", std::to_string(label.anchor), label.visible ? "1" : "0", number(label.size), number(label.opacity),
                     number(label.color[0]), number(label.color[1]), number(label.color[2]), number(label.moveX),
                     number(label.moveY), label.font, label.condition, label.text, join(events, eventMark)},
                    fieldMark);
    }

    bool readLabel(const std::string& line, Label& label) {
        const auto parts = split(line, fieldMark);
        if (parts.size() >= 14 && parts[0] == "v3") {
            label.anchor = std::clamp(std::atoi(parts[1].c_str()), 0, 8);
            label.visible = parts[2] == "1";
            label.size = decimal(parts[3]);
            label.opacity = decimal(parts[4]);
            for (int index = 0; index < 3; ++index) label.color[index] = decimal(parts[5 + index]);
            label.moveX = decimal(parts[8]);
            label.moveY = decimal(parts[9]);
            label.font = parts[10];
            label.condition = parts[11];
            label.text = parts[12];
            if (!parts[13].empty())
                for (const std::string& piece : split(parts[13], eventMark)) {
                    Event event;
                    if (readEvent(piece, event)) label.events.push_back(event);
                }
            return true;
        }
        const bool second = parts.size() >= 11 && parts[0] == "v2";
        const size_t first = second ? 1 : 0;
        if (!second && parts.size() < 5) return false;
        label.anchor = std::clamp(std::atoi(parts[first].c_str()), 0, 8);
        label.visible = parts[first + 1] == "1";
        label.size = decimal(parts[first + 2]);
        label.opacity = decimal(parts[first + 3]);
        if (!second) {
            label.text = parts[4];
            return true;
        }
        for (int index = 0; index < 3; ++index) label.color[index] = decimal(parts[5 + index]);
        if (parts[8] == "1") {
            Event event;
            event.easing = 0;
            label.events.push_back(event);
        }
        label.condition = parts[9];
        label.text = parts[10];
        return true;
    }

    void save() {
        CreateDirectoryW(L"Mio", nullptr);
        FILE* file = std::fopen(path, "w");
        if (!file) return;
        std::fprintf(file, "%d %d %d\n", disabled ? 1 : 0, padding, separation);
        for (const Label& label : labels) std::fprintf(file, "%s\n", writeLabel(label).c_str());
        std::fclose(file);
        dirty = false;
    }

    bool readLine(FILE* file, std::string& line) {
        line.clear();
        for (int c = std::fgetc(file); c != EOF; c = std::fgetc(file)) {
            if (c == '\n') return true;
            if (c != '\r') line += static_cast<char>(c);
        }
        return !line.empty();
    }

    std::string extended(const std::string& name) {
        const auto flag = [](bool on) { return std::string(on ? "1" : "0"); };
        const auto whole = [](long long number) { return std::to_string(number); };
        const auto decimals = [](double number) {
            char text[32];
            std::snprintf(text, sizeof(text), "%.2f", number);
            return std::string(text);
        };
        SYSTEMTIME now;
        GetLocalTime(&now);
        static const char* const months[] = {"Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio", "Julio",
                                             "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre"};
        int deaths = 0;
        double accuracy = 100.0;
        mio::noclipStats(deaths, accuracy);
        if (name == "attempt") return whole(attempt);
        if (name == "totalAttempts" || name == "levelAttempts") return whole(totalAttempts);
        if (name == "totalJumps") return whole(jumps);
        if (name == "progress" || name == "realProgress") return decimals(percent);
        if (name == "bestPercent" || name == "best") return whole(record);
        if (name == "practicePercent") return whole(extra.practiceBest);
        if (name == "bestRun" || name == "runFrom") return decimals(best);
        if (name == "playerX") return decimals(x);
        if (name == "playerY") return decimals(y);
        if (name == "player2X") return decimals(extra.x2);
        if (name == "player2Y") return decimals(extra.y2);
        if (name == "clicks" || name == "clicks1") return whole(clicks);
        if (name == "maxCps") return whole(extra.maxCps);
        if (name == "levelTime" || name == "time") return decimals(started ? (GetTickCount64() - started) / 1000.0 : 0.0);
        if (name == "levelID") return whole(extra.level);
        if (name == "levelName") return extra.name.empty() ? " " : extra.name;
        if (name == "author") return extra.author.empty() ? " " : extra.author;
        if (name == "levelStars") return whole(extra.stars);
        struct Stat {
            const char* name;
            const char* key;
        };
        static const Stat stats[] = {{"jumps", "1"},          {"attempts", "2"},      {"completedLevels", "3"},
                                     {"completedOnlineLevels", "4"}, {"demons", "5"},  {"stars", "6"},
                                     {"completedMapPacks", "7"},     {"coins", "8"},   {"destroyed", "9"},
                                     {"likedLevels", "10"},   {"ratedLevels", "11"},  {"userCoins", "12"},
                                     {"diamonds", "13"},      {"orbs", "14"},         {"dailies", "15"},
                                     {"goldCoins", "16"},     {"diamondShards", "17"}, {"moons", "28"},
                                     {"gauntlets", "40"}};
        for (const Stat& stat : stats)
            if (name == stat.name) return whole(mio::gameStat(stat.key));
        if (name == "playersDestroyed") return whole(mio::gameStat("9"));
        if (name == "username") {
            static const auto manager =
                reinterpret_cast<const char* (*)()>(reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)) + 0x2762C0);
            const char* game = manager();
            return game ? *reinterpret_cast<const std::string*>(game + 656) : std::string(" ");
        }
        if (name == "objects") return whole(static_cast<long long>(mio::levelObjectCount()));
        if (name == "levelLength") {
            static const char* const lengths[] = {"Diminuto", "Corto", "Medio", "Largo", "XL", "Plataforma"};
            return lengths[extra.length >= 0 && extra.length < 6 ? extra.length : 0];
        }
        if (name == "levelCoins") return whole(extra.coins);
        if (name == "gameVersion") return mio::gameVersion;
        if (name == "modVersion") return std::string("Mio ") + mio::version;
        if (name == "isPracticeMode") return flag(extra.practice);
        if (name == "isPlatformer") return flag(extra.platformer);
        if (name == "isDualMode") return flag(extra.dual);
        if (name == "isDead") return flag(extra.dead);
        if (name == "gravity") return extra.upsideDown ? "invertida" : "normal";
        if (name == "gamemode") return extra.mode;
        if (name == "timeWarp") return decimals(extra.warp);
        if (name == "isCheating") return flag(mio::attemptCheated || mio::cheating());
        if (name == "noclip") return flag(mio::noclip);
        if (name == "noclipDeaths") return whole(deaths);
        if (name == "noclipAccuracy") return decimals(accuracy);
        if (name == "speedhack") return flag(mio::speedhack);
        if (name == "speedhackSpeed") return decimals(mio::speedValue);
        if (name == "tps") return decimals(mio::tpsBypass ? mio::tpsValue : 240.f);
        if (name == "framestepper") return flag(mio::frameStepper);
        if (name == "hour") return whole(now.wHour);
        if (name == "minute") return whole(now.wMinute);
        if (name == "second") return whole(now.wSecond);
        if (name == "day") return whole(now.wDay);
        if (name == "month") return whole(now.wMonth);
        if (name == "year") return whole(now.wYear);
        if (name == "monthName") return months[(now.wMonth + 11) % 12];
        if (name == "clock") {
            char text[16];
            std::snprintf(text, sizeof(text), "%02d:%02d:%02d", now.wHour, now.wMinute, now.wSecond);
            return text;
        }
        if (name == "clock12") {
            char text[16];
            std::snprintf(text, sizeof(text), "%d:%02d:%02d %s", (now.wHour + 11) % 12 + 1, now.wMinute, now.wSecond,
                          now.wHour < 12 ? "AM" : "PM");
            return text;
        }
        return "";
    }

    std::string value(const std::string& name) {
        char text[48] = "";
        if (name == "fps") std::snprintf(text, sizeof(text), "%d", fps);
        else if (name == "intento") std::snprintf(text, sizeof(text), "%d", attempt);
        else if (name == "intentos_total") std::snprintf(text, sizeof(text), "%d", totalAttempts);
        else if (name == "porcentaje") std::snprintf(text, sizeof(text), "%.2f", percent);
        else if (name == "mejor") std::snprintf(text, sizeof(text), "%d", record);
        else if (name == "mejor_sesion") std::snprintf(text, sizeof(text), "%.2f", best);
        else if (name == "x") std::snprintf(text, sizeof(text), "%.0f", x);
        else if (name == "y") std::snprintf(text, sizeof(text), "%.0f", y);
        else if (name == "saltos") std::snprintf(text, sizeof(text), "%d", jumps);
        else if (name == "clics") std::snprintf(text, sizeof(text), "%d", clicks);
        else if (name == "cps") std::snprintf(text, sizeof(text), "%d", static_cast<int>(recent.size()));
        else if (name == "tiempo") {
            const ULONGLONG total = started ? (GetTickCount64() - started) / 1000 : 0;
            std::snprintf(text, sizeof(text), "%llu:%02llu", total / 60, total % 60);
        } else if (name == "hora") {
            SYSTEMTIME now;
            GetLocalTime(&now);
            std::snprintf(text, sizeof(text), "%02d:%02d:%02d", now.wHour, now.wMinute, now.wSecond);
        } else if (const std::string found = extended(name); !found.empty()) {
            return found;
        } else if (name == "trampas") {
            return mio::attemptCheated || mio::cheating() ? "Con trampas" : "Limpio";
        } else {
            return "{" + name + "}";
        }
        return text;
    }

    struct Value {
        std::string text;
        double number = 0.0;
        bool numeric = false;

        bool truth() const {
            return numeric ? number != 0.0 : !text.empty();
        }

        std::string show() const {
            if (!numeric) return text;
            char buffer[64];
            if (number == std::floor(number) && std::fabs(number) < 1e15) std::snprintf(buffer, sizeof(buffer), "%.0f", number);
            else std::snprintf(buffer, sizeof(buffer), "%.2f", number);
            return buffer;
        }
    };

    Value numberValue(double number) {
        return {"", number, true};
    }

    class Parser {
    public:
        explicit Parser(const std::string& source) : at(source.c_str()) {}

        Value ternary() {
            Value condition = either();
            if (!take("?")) return condition;
            Value yes = ternary();
            take(":");
            Value no = ternary();
            return condition.truth() ? yes : no;
        }

        bool finished() {
            skip();
            return !*at;
        }

    private:
        const char* at;
        int depth = 0;

        void skip() {
            while (*at == ' ') ++at;
        }

        bool take(const char* token) {
            skip();
            const size_t length = std::strlen(token);
            if (std::strncmp(at, token, length) != 0) return false;
            at += length;
            return true;
        }

        Value either() {
            Value left = both();
            while (take("||")) {
                const Value right = both();
                left = numberValue(left.truth() || right.truth() ? 1.0 : 0.0);
            }
            return left;
        }

        Value both() {
            Value left = comparison();
            while (take("&&")) {
                const Value right = comparison();
                left = numberValue(left.truth() && right.truth() ? 1.0 : 0.0);
            }
            return left;
        }

        Value apply(const std::string& name) {
            std::vector<Value> values;
            if (!take(")")) {
                do values.push_back(ternary());
                while (take(","));
                take(")");
            }
            const auto number = [&](size_t at) { return at < values.size() ? values[at].number : 0.0; };
            std::string text = values.empty() ? "" : values[0].show();
            if (name == "round") return numberValue(std::round(number(0)));
            if (name == "floor") return numberValue(std::floor(number(0)));
            if (name == "ceil") return numberValue(std::ceil(number(0)));
            if (name == "abs") return numberValue(std::fabs(number(0)));
            if (name == "sqrt") return numberValue(std::sqrt(number(0)));
            if (name == "min") return numberValue(number(0) < number(1) ? number(0) : number(1));
            if (name == "max") return numberValue(number(0) > number(1) ? number(0) : number(1));
            if (name == "random") return numberValue(number(0) + (number(1) - number(0)) * (std::rand() / double(RAND_MAX)));
            if (name == "len") return numberValue(static_cast<double>(text.size()));
            if (name == "precision") {
                char buffer[64];
                std::snprintf(buffer, sizeof(buffer), "%.*f", static_cast<int>(number(1)), number(0));
                return {buffer, 0.0, false};
            }
            if (name == "upper" || name == "lower") {
                for (char& letter : text)
                    letter = static_cast<char>(name == "upper" ? std::toupper(static_cast<unsigned char>(letter))
                                                              : std::tolower(static_cast<unsigned char>(letter)));
                return {text, 0.0, false};
            }
            if (name == "substr") {
                const size_t from = static_cast<size_t>(number(1) > 0 ? number(1) : 0);
                const size_t count = values.size() > 2 ? static_cast<size_t>(number(2) > 0 ? number(2) : 0) : std::string::npos;
                return {from < text.size() ? text.substr(from, count) : "", 0.0, false};
            }
            return {};
        }

        Value comparison() {
            Value left = sum();
            const char* operators[] = {">=", "<=", "==", "!=", ">", "<"};
            for (int index = 0; index < 6; ++index) {
                if (!take(operators[index])) continue;
                const Value right = sum();
                const bool numbers = left.numeric && right.numeric;
                const double a = numbers ? left.number : static_cast<double>(left.show().compare(right.show()));
                const double b = numbers ? right.number : 0.0;
                const bool results[] = {a >= b, a <= b, a == b, a != b, a > b, a < b};
                return numberValue(results[index] ? 1.0 : 0.0);
            }
            return left;
        }

        Value sum() {
            Value left = product();
            for (;;) {
                if (take("+")) {
                    const Value right = product();
                    if (left.numeric && right.numeric) left = numberValue(left.number + right.number);
                    else left = {left.show() + right.show(), 0.0, false};
                } else if (take("-")) {
                    left = numberValue(left.number - product().number);
                } else {
                    return left;
                }
            }
        }

        Value product() {
            Value left = single();
            for (;;) {
                if (take("*")) left = numberValue(left.number * single().number);
                else if (take("%")) {
                    const double divisor = single().number;
                    left = numberValue(divisor != 0.0 ? std::fmod(left.number, divisor) : 0.0);
                } else if (take("/")) {
                    const double divisor = single().number;
                    left = numberValue(divisor != 0.0 ? left.number / divisor : 0.0);
                } else return left;
            }
        }

        Value single() {
            skip();
            if (++depth > 200) return {};
            Value result;
            if (take("(")) {
                result = ternary();
                take(")");
            } else if (take("-")) {
                result = numberValue(-single().number);
            } else if (take("!")) {
                result = numberValue(single().truth() ? 0.0 : 1.0);
            } else if (*at == '"' || *at == '\'') {
                const char quote = *at++;
                while (*at && *at != quote) result.text += *at++;
                if (*at) ++at;
            } else if ((*at >= '0' && *at <= '9') || *at == '.') {
                char* end = nullptr;
                result = numberValue(std::strtod(at, &end));
                at = end;
            } else {
                std::string name;
                while ((*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') || (*at >= '0' && *at <= '9') || *at == '_') name += *at++;
                if (name.empty()) {
                    if (*at) ++at;
                } else if (take("(")) {
                    result = apply(name);
                } else {
                    const std::string found = value(name);
                    char* end = nullptr;
                    const double parsed = std::strtod(found.c_str(), &end);
                    if (end != found.c_str() && !*end) result = numberValue(parsed);
                    else result.text = found;
                }
            }
            --depth;
            return result;
        }
    };

    std::string expand(const std::string& source) {
        std::string result;
        for (const char* at = source.c_str(); *at;) {
            const char* close = *at == '{' ? std::strchr(at + 1, '}') : nullptr;
            if (!close) {
                result += *at++;
                continue;
            }
            const std::string inside(at + 1, close);
            Parser parser(inside);
            const Value parsed = parser.ternary();
            result += parser.finished() ? parsed.show() : "{" + inside + "}";
            at = close + 1;
        }
        return result;
    }

    bool holds(const std::string& condition) {
        Parser parser(condition);
        return parser.ternary().truth();
    }

    void fire(int trigger) {
        const ULONGLONG now = GetTickCount64();
        for (Label& label : labels)
            for (Event& event : label.events)
                if (event.enabled && event.trigger == trigger) event.started = now;
    }

    void watchConditions() {
        const ULONGLONG now = GetTickCount64();
        for (Label& label : labels)
            for (Event& event : label.events) {
                if (event.trigger != onCondition || event.condition.empty()) continue;
                const bool met = holds(event.condition);
                if (met && !event.held && event.enabled) event.started = now;
                event.held = met;
            }
    }

    float strength(const Event& event, ULONGLONG now) {
        if (!event.enabled || !event.started) return 0.f;
        const float elapsed = static_cast<float>(now - event.started) / 1000.f - event.delay;
        if (elapsed < 0.f || event.duration <= 0.f || elapsed >= event.duration) return 0.f;
        const float left = 1.f - elapsed / event.duration;
        if (event.easing == 0) return 1.f;
        if (event.easing == 1) return left;
        return left * left * (3.f - 2.f * left);
    }

    bool textBox(const char* id, std::string& target, const char* hint) {
        std::vector<char> buffer(fieldSize, '\0');
        std::snprintf(buffer.data(), buffer.size(), "%s", target.c_str());
        if (!ui::input(id, buffer.data(), buffer.size(), hint)) return false;
        target = buffer.data();
        return true;
    }

    bool colorBox(const char* name, float* color) {
        const float before[3] = {color[0], color[1], color[2]};
        ui::color(name, color);
        return std::memcmp(before, color, sizeof(before)) != 0;
    }

    void fontBox(std::string& font, float scale) {
        const int count = static_cast<int>(std::size(fontNames));
        int chosen = font.empty() ? 0 : -1;
        for (int index = 0; index < count; ++index)
            if (font == fontNames[index]) chosen = index;
        ui::nextWidth(220.f * scale);
        if (ui::combo("##fuentes", chosen, fontNames, count)) {
            font = chosen == 0 ? "" : fontNames[chosen];
            dirty = true;
        }
        ui::nextWidth(220.f * scale);
        dirty |= textBox("##fuente", font, "Otra fuente instalada");
    }

    void slider(const char* id, float& target, float step, float low, float high, const char* format, float scale) {
        ui::nextWidth(220.f * scale);
        dirty |= ui::drag(id, target, step, low, high, format);
    }

    std::string readClipboard() {
        std::string result;
        if (!OpenClipboard(nullptr)) return result;
        if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
            if (const auto* wide = static_cast<const wchar_t*>(GlobalLock(data))) {
                const int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
                if (size > 1) {
                    result.resize(static_cast<size_t>(size));
                    WideCharToMultiByte(CP_UTF8, 0, wide, -1, result.data(), size, nullptr, nullptr);
                    result.resize(static_cast<size_t>(size) - 1);
                }
                GlobalUnlock(data);
            }
        }
        CloseClipboard();
        return result;
    }

    void writeClipboard(const std::string& text) {
        const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
        HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, static_cast<size_t>(size) * sizeof(wchar_t));
        if (!data) return;
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, static_cast<wchar_t*>(GlobalLock(data)), size);
        GlobalUnlock(data);
        if (!OpenClipboard(nullptr)) {
            GlobalFree(data);
            return;
        }
        EmptyClipboard();
        if (!SetClipboardData(CF_UNICODETEXT, data)) GlobalFree(data);
        CloseClipboard();
    }

    void eventEditor(Event& event, float scale) {
        dirty |= ui::checkbox("Activo", &event.enabled);
        ui::nextWidth(220.f * scale);
        dirty |= ui::combo("##cuando", event.trigger, triggers, triggerCount);
        if (event.trigger == onCondition) {
            ui::nextWidth(300.f * scale);
            dirty |= textBox("##si", event.condition, "Condici\xC3\xB3n (ej: porcentaje>90)");
        }
        slider("##espera", event.delay, 0.02f, 0.f, 1000000000.f, "Espera %.2f s", scale);
        slider("##duracion", event.duration, 0.02f, 0.f, 1000000000.f, "Dura %.2f s", scale);
        ui::nextWidth(220.f * scale);
        dirty |= ui::combo("##transicion", event.easing, easings, 3);
        dirty |= colorBox("Color del evento", event.color);
        slider("##crece", event.size, 0.01f, 0.f, 1000000000.f, "Tama\xC3\xB1o x%.2f", scale);
        slider("##ve", event.opacity, 1.f, 0.f, 100.f, "Opacidad %.0f%%", scale);
        dirty |= ui::checkbox("Se ve durante el evento", &event.visible);
        fontBox(event.font, scale);
    }

    void labelFields(Label& label, float scale) {
        ui::nextWidth(300.f * scale);
        dirty |= textBox("##texto", label.text, "Texto de la etiqueta");
        ui::nextWidth(300.f * scale);
        dirty |= textBox("##condicion", label.condition, "Mostrar solo si (ej: porcentaje>50)");
        ui::textDisabled("{fps} {intento} {intentos_total} {porcentaje} {mejor} {mejor_sesion}");
        ui::textDisabled("{tiempo} {cps} {clics} {saltos} {hora} {trampas} {x} {y}");
        ui::textDisabled("{porcentaje>=50?'Mitad':'Sigue'}");
        ui::nextWidth(220.f * scale);
        dirty |= ui::combo("##posicion", label.anchor, anchors, 9);
        slider("##moverx", label.moveX, 1.f, -1000000000.f, 1000000000.f, "Mover X %.0f", scale);
        slider("##movery", label.moveY, 1.f, -1000000000.f, 1000000000.f, "Mover Y %.0f", scale);
        slider("##escala", label.size, 0.01f, 0.01f, 1000000000.f, "Tama\xC3\xB1o %.2fx", scale);
        slider("##opacidad", label.opacity, 1.f, 0.f, 100.f, "Opacidad %.0f%%", scale);
        dirty |= colorBox("Color", label.color);
        fontBox(label.font, scale);
    }

    void labelEvents(Label& label, float scale) {
        ui::separator();
        ui::text("Eventos");
        if (ui::button("Agregar evento")) {
            label.events.push_back(Event{});
            dirty = true;
        }
        for (size_t index = 0; index < label.events.size(); ++index) {
            char name[24];
            std::snprintf(name, sizeof(name), "evento%d", static_cast<int>(index));
            ui::pushId(name);
            ui::separator();
            eventEditor(label.events[index], scale);
            const bool drop = ui::button("Quitar evento");
            ui::popId();
            if (drop) {
                label.events.erase(label.events.begin() + static_cast<long long>(index));
                dirty = true;
                break;
            }
        }
    }

}

namespace mio {

    void loadLabels() {
        FILE* file = std::fopen(path, "r");
        if (!file) return;
        std::string line;
        if (readLine(file, line)) {
            int off = 0;
            if (std::sscanf(line.c_str(), "%d %d %d", &off, &padding, &separation) >= 1) disabled = off != 0;
        }
        while (readLine(file, line)) {
            Label label;
            if (readLabel(line, label)) labels.push_back(label);
        }
        std::fclose(file);
    }

    void labelsPanel(float scale) {
        dirty |= ui::checkbox("Desactivar todo", &disabled);
        ui::nextWidth(-1.f);
        dirty |= ui::drag("##margen", padding, 0.1f, 0, 1000000000, "Margen: %d");
        ui::nextWidth(-1.f);
        dirty |= ui::drag("##separacion", separation, 0.1f, 0, 1000000000, "Separaci\xC3\xB3n: %d");
        ui::nextWidth(-1.f);
        ui::combo("##esquina", selected, anchors, 9);

        if (ui::button("Agregar etiqueta")) ui::openPopup("plantillas");
        if (ui::beginPopup("plantillas")) {
            for (const Preset& preset : presets) {
                if (ui::button(preset.name, 160.f * scale, true)) {
                    Label label;
                    label.anchor = selected;
                    label.text = preset.text;
                    labels.push_back(label);
                    editing = static_cast<int>(labels.size()) - 1;
                    dirty = true;
                    log("etiqueta agregada: %s", preset.text);
                }
            }
            ui::endPopup();
        }

        if (labels.empty()) ui::textDisabled("No hay etiquetas");
        for (size_t index = 0; index < labels.size(); ++index) {
            const Label& label = labels[index];
            char id[24];
            std::snprintf(id, sizeof(id), "etiqueta%d", static_cast<int>(index));
            ui::pushId(id);
            dirty |= ui::checkbox("##visible", &labels[index].visible);
            ui::sameLine();
            if (ui::arrow("editar")) editing = static_cast<int>(index);
            ui::sameLine();
            std::string content = label.text;
            bool circle = false;
            for (size_t found = content.find("{trampas}"); found != std::string::npos; found = content.find("{trampas}")) {
                content.erase(found, 9);
                circle = true;
            }
            content = expand(content);
            if (circle) {
                ui::dot(attemptCheated || cheating() ? ui::rgba(235, 61, 61, 255) : ui::rgba(69, 214, 99, 255));
                if (!content.empty()) ui::sameLine();
            }
            if (!circle || !content.empty()) ui::text(content.c_str());
            ui::textDisabled(anchors[label.anchor]);
            ui::popId();
        }

        if (ui::button("Exportar")) {
            std::string all;
            for (const Label& label : labels) all += writeLabel(label) + "\n";
            writeClipboard(all);
            log("etiquetas copiadas al portapapeles: %d", static_cast<int>(labels.size()));
        }
        ui::sameLine();
        if (ui::button("Importar")) {
            int added = 0;
            for (std::string line : split(readClipboard(), '\n')) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                Label label;
                if (line.rfind("v3", 0) == 0 && readLabel(line, label)) {
                    labels.push_back(label);
                    ++added;
                }
            }
            dirty |= added > 0;
            log("etiquetas importadas: %d", added);
        }
        if (dirty) save();
    }

    void labelsEditor(float scale) {
        if (editing < 0 || editing >= static_cast<int>(labels.size())) {
            editing = -1;
            return;
        }
        if (ui::window("Editar etiqueta", "Editar etiqueta", {860.f * scale, 432.f * scale}, {330.f * scale, 560.f * scale})) {
            char id[24];
            std::snprintf(id, sizeof(id), "editor%d", editing);
            ui::pushId(id);
            bool close = ui::button("Cerrar");
            ui::sameLine();
            const bool duplicate = ui::button("Duplicar");
            ui::sameLine();
            const bool up = ui::button("Subir");
            ui::sameLine();
            const bool down = ui::button("Bajar");
            ui::sameLine();
            const bool remove = ui::button("Borrar");

            const size_t at = static_cast<size_t>(editing);
            labelFields(labels[at], scale);
            labelEvents(labels[at], scale);
            ui::popId();

            if (duplicate) {
                const Label copy = labels[at];
                labels.insert(labels.begin() + static_cast<long long>(at) + 1, copy);
                ++editing;
                dirty = true;
            } else if (up && at > 0) {
                std::swap(labels[at], labels[at - 1]);
                --editing;
                dirty = true;
            } else if (down && at + 1 < labels.size()) {
                std::swap(labels[at], labels[at + 1]);
                ++editing;
                dirty = true;
            } else if (remove) {
                log("etiqueta borrada: %s", labels[at].text.c_str());
                labels.erase(labels.begin() + static_cast<long long>(at));
                close = true;
                dirty = true;
            }
            if (close) editing = -1;
        }
        ui::end();
        if (dirty) save();
    }

    bool labelsVisible(bool menuOpen) {
        (void)menuOpen;
        const ULONGLONG now = GetTickCount64();
        ++fpsFrames;
        if (now - fpsMark >= 500) {
            fps = static_cast<int>(fpsFrames * 1000 / (now - fpsMark));
            fpsFrames = 0;
            fpsMark = now;
        }
        while (!recent.empty() && now - recent.front() > 1000) recent.pop_front();
        const bool dead = playerDead;
        if (dead && !wasDead) {
            fire(onDeath);
            if (percent > static_cast<float>(record)) fire(onRecord);
        }
        wasDead = dead;
        if (completed && !wasCompleted) fire(onComplete);
        wasCompleted = completed;
        watchConditions();
        if (disabled) return false;
        return std::any_of(labels.begin(), labels.end(), [](const Label& label) { return label.visible; });
    }

    void drawLabels(float scale) {
        const ui::Vec screen = ui::screen();
        const float margin = static_cast<float>(padding) * scale + 2.f;
        const float gap = static_cast<float>(separation) * scale;
        const ULONGLONG now = GetTickCount64();

        std::vector<Shown> list;
        float total[9] = {};
        for (const Label& label : labels) {
            if (!label.visible) continue;
            bool visible = label.condition.empty() || holds(label.condition);
            float factor = label.size;
            float opacity = label.opacity;
            float color[3] = {label.color[0], label.color[1], label.color[2]};
            std::string font = label.font;
            if (label.text.find("{trampas}") != std::string::npos) {
                const bool cheated = attemptCheated || cheating();
                color[0] = cheated ? 0.92f : 0.27f;
                color[1] = cheated ? 0.24f : 0.84f;
                color[2] = cheated ? 0.24f : 0.39f;
            }
            for (const Event& event : label.events) {
                const float amount = strength(event, now);
                if (amount <= 0.f) continue;
                visible = event.visible;
                factor *= 1.f + (event.size - 1.f) * amount;
                opacity += (event.opacity - opacity) * amount;
                for (int index = 0; index < 3; ++index) color[index] += (event.color[index] - color[index]) * amount;
                if (!event.font.empty()) font = event.font;
            }
            if (!visible || factor <= 0.f) continue;
            std::string source = label.text;
            bool circle = false;
            for (size_t found = source.find("{trampas}"); found != std::string::npos; found = source.find("{trampas}")) {
                source.erase(found, 9);
                circle = true;
            }
            Shown item{expand(source), font, {}, factor, {color[0], color[1], color[2]}, opacity, label.anchor,
                       label.moveX, label.moveY, circle};
            item.size = ui::styledSize(item.text.c_str(), factor, font.c_str());
            if (circle) item.size.x += item.size.y * (item.text.empty() ? 0.7f : 1.0f);
            total[label.anchor] += item.size.y + gap;
            list.push_back(std::move(item));
        }

        float offset[9] = {};
        for (const Shown& item : list) {
            const int anchor = item.anchor;
            const int column = anchorColumn[anchor];
            const int row = anchorRow[anchor];
            const float left = column == 0 ? margin : column == 2 ? screen.x - margin - item.size.x : (screen.x - item.size.x) * 0.5f;
            float top = 0.f;
            if (row == 0) top = margin + offset[anchor];
            else if (row == 2) top = screen.y - margin - offset[anchor] - item.size.y;
            else top = (screen.y - total[anchor] + gap) * 0.5f + offset[anchor];
            offset[anchor] += item.size.y + gap;
            const ui::Vec at{left + item.moveX * scale, top + item.moveY * scale};
            const float alpha = std::clamp(item.opacity / 100.f, 0.f, 1.f);
            ui::Vec start = at;
            if (item.circle) {
                const float radius = item.size.y * 0.35f;
                const ui::Vec center{at.x + radius, at.y + item.size.y * 0.5f};
                ui::foreground().circleFilled({center.x + 1.f, center.y + 1.f}, radius, ui::pack({0.f, 0.f, 0.f, alpha * 0.75f}));
                ui::foreground().circleFilled(center, radius, ui::pack({item.color[0], item.color[1], item.color[2], alpha}));
                start.x += item.size.y;
            }
            ui::foreground().styled({start.x + 1.f, start.y + 1.f}, ui::pack({0.f, 0.f, 0.f, alpha * 0.75f}), item.text.c_str(),
                                    item.factor, item.font.c_str());
            ui::foreground().styled(start, ui::pack({item.color[0], item.color[1], item.color[2], alpha}), item.text.c_str(),
                                    item.factor, item.font.c_str());
        }
    }

    void labelStep(void* layer) {
        char* data = static_cast<char*>(layer);
        percent = reinterpret_cast<Percent>(reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)) + 0x512300)(layer);
        if (percent > best && !playerDead) best = percent;
        void* player = *reinterpret_cast<void**>(data + player1Offset);
        if (player) {
            const float* position = reinterpret_cast<Position>((*static_cast<void***>(player))[0xC8 / sizeof(void*)])(player);
            x = position[0];
            y = position[1];
        }
        jumps = *reinterpret_cast<int*>(data + jumpsOffset);
        extra.practice = data[13024] != 0;
        extra.platformer = data[0x317E] != 0;
        extra.dual = data[1058] != 0;
        extra.warp = *reinterpret_cast<float*>(data + 816);
        if (static_cast<int>(recent.size()) > extra.maxCps) extra.maxCps = static_cast<int>(recent.size());
        if (const char* first = static_cast<const char*>(player)) {
            extra.dead = first[2504] != 0;
            extra.upsideDown = first[2503] != 0;
            extra.mode = first[2497] ? "ship" : first[2499] ? "ball" : first[2498] ? "ufo" : first[2500] ? "wave"
                         : first[2501] ? "robot" : first[2502] ? "spider" : first[2508] ? "swing" : "cube";
        }
        if (void* second = *reinterpret_cast<void**>(data + 3520)) {
            const float* position = reinterpret_cast<Position>((*static_cast<void***>(second))[0xC8 / sizeof(void*)])(second);
            extra.x2 = position[0];
            extra.y2 = position[1];
        }
        completed = data[completedOffset] != 0;
        void* level = *reinterpret_cast<void**>(data + levelOffset);
        if (level) {
            const char* info = static_cast<char*>(level);
            const int* seed = reinterpret_cast<const int*>(info + attemptsOffset);
            totalAttempts = seed[0] - seed[1];
            record = *reinterpret_cast<const int*>(info + percentAOffset) - *reinterpret_cast<const int*>(info + percentBOffset);
            extra.level = *reinterpret_cast<const int*>(info + 328);
            extra.length = *reinterpret_cast<const int*>(info + 972);
            extra.coins = *reinterpret_cast<const int*>(info + 1036);
            extra.name = *reinterpret_cast<const std::string*>(info + 344);
            extra.author = *reinterpret_cast<const std::string*>(info + 440);
            const int* rating = reinterpret_cast<const int*>(info + 1020);
            extra.stars = rating[0] - rating[1];
            const int* practiced = reinterpret_cast<const int*>(info + 960);
            extra.practiceBest = practiced[0] - practiced[1];
        }
    }

    void labelReset() {
        ++attempt;
        started = GetTickCount64();
        recent.clear();
        clicks = 0;
        completed = false;
        fire(onStart);
    }

    void labelStart() {
        attempt = 0;
        best = 0.f;
        started = GetTickCount64();
        recent.clear();
        clicks = 0;
        completed = false;
    }

    void labelClick() {
        ++clicks;
        recent.push_back(GetTickCount64());
        fire(onClick);
    }

}
