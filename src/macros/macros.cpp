#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "macros/macros.hpp"
#include "interfaz/teclas.hpp"
#include "interfaz/ui.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

#pragma comment(lib, "shell32.lib")

namespace {

    using Button = void (*)(void* layer, uint8_t down, int button, uint8_t player1);

    struct Input {
        uint64_t frame;
        uint8_t button;
        bool second;
        bool down;
    };

    enum Mode { off, record, play };

    constexpr const char* folder = "Mio\\datos\\Macros";
    constexpr uintptr_t progressOffset = 0x3E8;
    constexpr uintptr_t substepsOffset = 0x38F1;
    constexpr uintptr_t platformerOffset = 0x317E;
    constexpr uintptr_t levelOffset = 0x878;
    constexpr uintptr_t nameOffset = 0x158;
    constexpr uintptr_t handleButtonRva = 0x33C5B0;

    std::vector<Input> inputs;
    std::vector<std::string> files;
    int mode = off;
    size_t nextInput = 0;
    uint64_t current = 0;
    bool needsSync = true;
    bool feeding = false;
    bool platformer = false;
    double replayRate = 240.0;
    bool unsaved = false;
    std::string pending;
    ULONGLONG pendingUntil = 0;
    void* substepLayer = nullptr;
    uint8_t substepValue = 0;
    int selected = -1;
    char name[128] = "";
    std::string levelName;
    std::string message;
    int levelId = 0;
    bool listed = false;
    constexpr const char* selectionFile = "Mio\\datos\\Macros\\seleccionado.txt";


    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    std::wstring wide(const std::string& text) {
        const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
        std::wstring result(size > 0 ? size - 1 : 0, L'\0');
        if (size > 1) MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, result.data(), size);
        return result;
    }

    std::wstring pathFor(const std::string& file) {
        std::string clean = file;
        for (char& c : clean)
            if (std::strchr("\\/:*?\"<>|", c)) c = '_';
        return wide(std::string(folder) + "\\" + clean);
    }

    std::string stem(const std::string& file) {
        const size_t dot = file.rfind('.');
        return dot == std::string::npos ? file : file.substr(0, dot);
    }

    bool endsWith(const std::string& file, const char* extension) {
        const size_t length = std::strlen(extension);
        return file.size() > length && _stricmp(file.c_str() + file.size() - length, extension) == 0;
    }

    void refresh() {
        files.clear();
        selected = -1;
        WIN32_FIND_DATAW data;
        HANDLE search = FindFirstFileW(wide(std::string(folder) + "\\*.*").c_str(), &data);
        if (search == INVALID_HANDLE_VALUE) return;
        do {
            char text[MAX_PATH * 3] = "";
            WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, text, sizeof(text), nullptr, nullptr);
            const std::string file = text;
            if (endsWith(file, ".gdr2") || endsWith(file, ".gdr") || endsWith(file, ".re4")) files.push_back(file);
        } while (FindNextFileW(search, &data));
        FindClose(search);
        std::sort(files.begin(), files.end());
    }

    std::string account() {
        uint8_t* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        const auto shared = reinterpret_cast<void* (*)()>(base + 0x305170);
        void* manager = shared();
        return manager ? *reinterpret_cast<const std::string*>(static_cast<char*>(manager) + 0x148) : std::string();
    }

    void rememberSelection() {
        FILE* handle = _wfopen(wide(selectionFile).c_str(), L"wb");
        if (!handle) return;
        if (selected >= 0 && selected < static_cast<int>(files.size())) std::fputs(files[static_cast<size_t>(selected)].c_str(), handle);
        std::fclose(handle);
    }

    void select(const std::string& file) {
        for (size_t index = 0; index < files.size(); ++index)
            if (_stricmp(files[index].c_str(), file.c_str()) == 0) {
                selected = static_cast<int>(index);
                std::snprintf(name, sizeof(name), "%s", stem(files[index]).c_str());
                rememberSelection();
            }
    }

    void ensureListed() {
        if (listed) return;
        listed = true;
        refresh();
        FILE* handle = _wfopen(wide(selectionFile).c_str(), L"rb");
        if (!handle) return;
        char text[512] = "";
        const size_t got = std::fread(text, 1, sizeof(text) - 1, handle);
        std::fclose(handle);
        text[got] = 0;
        select(text);
    }

    struct Reader {
        const unsigned char* at;
        const unsigned char* end;
        bool good = true;

        bool raw(void* target, size_t size) {
            if (static_cast<size_t>(end - at) < size) {
                good = false;
                return false;
            }
            std::memcpy(target, at, size);
            at += size;
            return true;
        }

        uint64_t number() {
            uint64_t value = 0;
            for (int shift = 0; shift < 70 && at < end; shift += 7) {
                const unsigned char byte = *at++;
                value |= static_cast<uint64_t>(byte & 0x7F) << shift;
                if (!(byte & 0x80)) return value;
            }
            good = false;
            return 0;
        }

        std::string text() {
            const uint64_t size = number();
            if (size > static_cast<uint64_t>(end - at)) {
                good = false;
                return {};
            }
            std::string result(reinterpret_cast<const char*>(at), static_cast<size_t>(size));
            at += size;
            return result;
        }

        void skip(uint64_t size) {
            if (size > static_cast<uint64_t>(end - at)) good = false;
            else at += size;
        }

        template <class T>
        T big() {
            unsigned char bytes[sizeof(T)]{};
            T value{};
            if (raw(bytes, sizeof(T))) {
                std::reverse(bytes, bytes + sizeof(T));
                std::memcpy(&value, bytes, sizeof(T));
            }
            return value;
        }
    };

    struct Writer {
        std::string data;

        void number(uint64_t value) {
            do {
                unsigned char byte = value & 0x7F;
                value >>= 7;
                if (value) byte |= 0x80;
                data += static_cast<char>(byte);
            } while (value);
        }

        void text(const std::string& value) {
            number(value.size());
            data += value;
        }

        template <class T>
        void big(T value) {
            unsigned char bytes[sizeof(T)];
            std::memcpy(bytes, &value, sizeof(T));
            std::reverse(bytes, bytes + sizeof(T));
            data.append(reinterpret_cast<const char*>(bytes), sizeof(T));
        }
    };

    struct Node {
        double number = 0.0;
        std::string text;
        std::vector<Node> list;
        std::vector<std::pair<std::string, Node>> map;

        const Node* find(const char* key) const {
            for (const auto& [name, value] : map)
                if (name == key) return &value;
            return nullptr;
        }

        double get(const char* key, double fallback) const {
            const Node* found = find(key);
            return found ? found->number : fallback;
        }
    };

    bool packed(Reader& reader, Node& node, int depth) {
        if (depth > 16 || reader.at >= reader.end) {
            reader.good = false;
            return false;
        }
        const unsigned char head = *reader.at++;
        uint64_t count = 0;
        bool isMap = false, isList = false, isText = false;
        if (head <= 0x7F) node.number = head;
        else if (head >= 0xE0) node.number = static_cast<int8_t>(head);
        else if ((head & 0xF0) == 0x80) isMap = true, count = head & 0x0F;
        else if ((head & 0xF0) == 0x90) isList = true, count = head & 0x0F;
        else if ((head & 0xE0) == 0xA0) isText = true, count = head & 0x1F;
        else switch (head) {
            case 0xC0: break;
            case 0xC2: node.number = 0; break;
            case 0xC3: node.number = 1; break;
            case 0xC4: case 0xD9: isText = true; count = reader.big<uint8_t>(); break;
            case 0xC5: case 0xDA: isText = true; count = reader.big<uint16_t>(); break;
            case 0xC6: case 0xDB: isText = true; count = reader.big<uint32_t>(); break;
            case 0xCA: node.number = reader.big<float>(); break;
            case 0xCB: node.number = reader.big<double>(); break;
            case 0xCC: node.number = reader.big<uint8_t>(); break;
            case 0xCD: node.number = reader.big<uint16_t>(); break;
            case 0xCE: node.number = reader.big<uint32_t>(); break;
            case 0xCF: node.number = static_cast<double>(reader.big<uint64_t>()); break;
            case 0xD0: node.number = reader.big<int8_t>(); break;
            case 0xD1: node.number = reader.big<int16_t>(); break;
            case 0xD2: node.number = reader.big<int32_t>(); break;
            case 0xD3: node.number = static_cast<double>(reader.big<int64_t>()); break;
            case 0xDC: isList = true; count = reader.big<uint16_t>(); break;
            case 0xDD: isList = true; count = reader.big<uint32_t>(); break;
            case 0xDE: isMap = true; count = reader.big<uint16_t>(); break;
            case 0xDF: isMap = true; count = reader.big<uint32_t>(); break;
            default: {
            reader.good = false;
            return false;
        }
        }
        if (isText) {
            if (count > static_cast<uint64_t>(reader.end - reader.at)) {
            reader.good = false;
            return false;
        }
            node.text.assign(reinterpret_cast<const char*>(reader.at), static_cast<size_t>(count));
            reader.at += count;
        }
        for (uint64_t index = 0; reader.good && isList && index < count; ++index) {
            node.list.emplace_back();
            packed(reader, node.list.back(), depth + 1);
        }
        for (uint64_t index = 0; reader.good && isMap && index < count; ++index) {
            Node key;
            packed(reader, key, depth + 1);
            node.map.emplace_back(key.text, Node{});
            packed(reader, node.map.back().second, depth + 1);
        }
        return reader.good;
    }

    bool json(const char*& at, Node& node, int depth) {
        auto skip = [&] {
            while (*at == ' ' || *at == '\n' || *at == '\r' || *at == '\t' || *at == ',' || *at == ':') ++at;
        };
        skip();
        if (depth > 16 || !*at) return false;
        if (*at == '{' || *at == '[') {
            const bool object = *at++ == '{';
            for (;;) {
                skip();
                if (*at == (object ? '}' : ']')) {
                    ++at;
                    return true;
                }
                if (object) {
                    Node key;
                    if (!json(at, key, depth + 1)) return false;
                    node.map.emplace_back(key.text, Node{});
                    if (!json(at, node.map.back().second, depth + 1)) return false;
                } else {
                    node.list.emplace_back();
                    if (!json(at, node.list.back(), depth + 1)) return false;
                }
            }
        }
        if (*at == '"') {
            for (++at; *at && *at != '"'; ++at) {
                if (*at == '\\' && at[1]) ++at;
                node.text += *at;
            }
            if (!*at) return false;
            ++at;
            return true;
        }
        if (std::strncmp(at, "true", 4) == 0) return node.number = 1, at += 4, true;
        if (std::strncmp(at, "false", 5) == 0) return at += 5, true;
        if (std::strncmp(at, "null", 4) == 0) return at += 4, true;
        char* stop = nullptr;
        node.number = std::strtod(at, &stop);
        if (stop == at) return false;
        at = stop;
        return true;
    }

    bool readGdr(const std::string& data, std::vector<Input>& result, double& rate) {
        Node root;
        if (!data.empty() && data[0] == '{') {
            const char* at = data.c_str();
            if (!json(at, root, 0)) return false;
        } else {
            Reader reader{reinterpret_cast<const unsigned char*>(data.data()),
                          reinterpret_cast<const unsigned char*>(data.data()) + data.size()};
            if (!packed(reader, root, 0)) return false;
        }
        const Node* list = root.find("inputs");
        if (!list) return false;
        rate = root.get("framerate", 240.0);
        for (const Node& item : list->list)
            result.push_back({static_cast<uint64_t>(item.get("frame", 0)), static_cast<uint8_t>(item.get("btn", 1)),
                              item.get("2p", 0) != 0, item.get("down", 0) != 0});
        std::stable_sort(result.begin(), result.end(), [](const Input& a, const Input& b) { return a.frame < b.frame; });
        return true;
    }

    bool readGdr2(const std::string& data, std::vector<Input>& result, bool& platform, double& rate) {
        Reader reader{reinterpret_cast<const unsigned char*>(data.data()),
                      reinterpret_cast<const unsigned char*>(data.data()) + data.size()};
        char magic[3]{};
        if (!reader.raw(magic, 3) || std::memcmp(magic, "GDR", 3) != 0) return false;
        reader.number();
        const std::string tag = reader.text();
        reader.text();
        reader.text();
        reader.big<float>();
        reader.number();
        rate = reader.big<double>();
        reader.number();
        reader.number();
        reader.number();
        platform = reader.number() != 0;
        reader.text();
        reader.number();
        reader.number();
        reader.text();
        reader.skip(reader.number());
        for (uint64_t index = 0, deaths = reader.number(); reader.good && index < deaths; ++index) reader.number();
        reader.number();
        uint64_t firstPlayer = reader.number();
        uint64_t previous = 0;
        bool second = firstPlayer == 0;
        while (reader.good && reader.at < reader.end) {
            const uint64_t packed = reader.number();
            Input input{};
            input.frame = previous + (platform ? packed >> 3 : packed >> 1);
            input.button = platform ? static_cast<uint8_t>((packed >> 1) & 3) : 1;
            input.down = (packed & 1) != 0;
            input.second = second;
            if (!tag.empty()) reader.skip(reader.number());
            result.push_back(input);
            previous = input.frame;
            if (!second && --firstPlayer == 0) {
                second = true;
                previous = 0;
            }
        }
        std::stable_sort(result.begin(), result.end(), [](const Input& a, const Input& b) { return a.frame < b.frame; });
        return reader.good;
    }

    std::string writeGdr2(const std::string& level) {
        Writer writer;
        writer.data = "GDR";
        writer.number(2);
        writer.text("");
        writer.text(account());
        writer.text("");
        writer.big<float>(inputs.empty() ? 0.f : static_cast<float>(inputs.back().frame / replayRate));
        writer.number(22091);
        writer.big<double>(replayRate);
        writer.number(0);
        writer.number(0);
        writer.number(0);
        writer.number(platformer ? 1 : 0);
        writer.text("Mio");
        writer.number(1);
        writer.number(static_cast<uint64_t>(std::max(levelId, 0)));
        writer.text(level);
        writer.number(0);
        writer.number(0);
        writer.number(inputs.size());
        writer.number(static_cast<uint64_t>(std::count_if(inputs.begin(), inputs.end(), [](const Input& i) { return !i.second; })));
        for (const bool second : {false, true}) {
            uint64_t previous = 0;
            for (const Input& input : inputs) {
                if (input.second != second) continue;
                const uint64_t delta = input.frame - previous;
                if (platformer)
                    writer.number((delta << 3) | (static_cast<uint64_t>(input.button & 3) << 1) | (input.down ? 1 : 0));
                else
                    writer.number((delta << 1) | (input.down ? 1 : 0));
                previous = input.frame;
            }
        }
        return writer.data;
    }

    bool readOld(const std::string& data, std::vector<Input>& result) {
        Reader reader{reinterpret_cast<const unsigned char*>(data.data()),
                      reinterpret_cast<const unsigned char*>(data.data()) + data.size()};
        char magic[3]{};
        float rate = 0.f;
        uint64_t count = 0;
        if (!reader.raw(magic, 3) || std::memcmp(magic, "RE4", 3) != 0) return false;
        if (!reader.raw(&rate, 4) || !reader.raw(&count, 8)) return false;
        if (count > data.size() / 25) return false;
        reader.skip(count * 25);
        if (!reader.raw(&count, 8)) return false;
        for (uint64_t index = 0; reader.good && index < count; ++index) {
            uint64_t frame = 0;
            uint8_t down = 0, second = 0;
            int button = 1;
            reader.raw(&frame, 8);
            reader.raw(&down, 1);
            reader.raw(&button, 4);
            reader.raw(&second, 1);
            if (reader.good) result.push_back({frame + 1, static_cast<uint8_t>(button), second != 0, down != 0});
        }
        return reader.good;
    }

    bool load(const std::string& file) {
        FILE* handle = _wfopen(pathFor(file).c_str(), L"rb");
        if (!handle) {
            message = "No se pudo abrir el macro";
            return false;
        }
        std::string data;
        std::vector<char> block(65536);
        for (size_t got = std::fread(block.data(), 1, block.size(), handle); got; got = std::fread(block.data(), 1, block.size(), handle))
            data.append(block.data(), got);
        std::fclose(handle);
        std::vector<Input> result;
        bool platform = false;
        double rate = 240.0;
        const bool good = endsWith(file, ".re4")    ? readOld(data, result)
                          : endsWith(file, ".gdr2") ? readGdr2(data, result, platform, rate)
                                                    : readGdr(data, result, rate);
        if (!good) {
            message = "Formato de macro no v\xC3\xA1lido";
            return false;
        }
        inputs = std::move(result);
        platformer = platform;
        replayRate = rate >= 30.0 && rate <= 100000.0 ? rate : 240.0;
        unsaved = false;
        std::snprintf(name, sizeof(name), "%s", stem(file).c_str());
        needsSync = true;
        message = "Macro cargado: " + stem(file) + " (" + std::to_string(inputs.size()) + " pulsaciones)";
        mio::log("macro cargado: %s (%d pulsaciones)", file.c_str(), static_cast<int>(inputs.size()));
        return true;
    }

    void save(const std::string& title, bool allowEmpty = false) {
        if (title.empty()) {
            message = "El macro necesita un nombre";
            return;
        }
        if (inputs.empty() && !allowEmpty) {
            message = "El macro no tiene acciones";
            return;
        }
        CreateDirectoryW(L"Mio", nullptr);
        CreateDirectoryW(L"Mio\\datos", nullptr);
        CreateDirectoryW(wide(folder).c_str(), nullptr);
        FILE* handle = _wfopen(pathFor(title + ".gdr2").c_str(), L"wb");
        if (!handle) {
            message = "No se pudo guardar el macro";
            return;
        }
        const std::string data = writeGdr2(title);
        std::fwrite(data.data(), 1, data.size(), handle);
        std::fclose(handle);
        unsaved = false;
        message = "Macro guardado: " + title + " (" + std::to_string(inputs.size()) + " pulsaciones)";
        mio::log("macro guardado: %s.gdr2 (%d pulsaciones)", title.c_str(), static_cast<int>(inputs.size()));
        refresh();
        select(title + ".gdr2");
    }

    bool confirmed(const std::string& action) {
        const ULONGLONG now = GetTickCount64();
        if (pending == action && now < pendingUntil) {
            pending.clear();
            return true;
        }
        pending = action;
        pendingUntil = now + 6000;
        return false;
    }

    double gameRate() {
        return mio::tpsBypass && mio::tpsValue >= 1.f ? mio::tpsValue : 240.0;
    }

    void restoreSubsteps() {
        substepLayer = nullptr;
    }

    void setMode(int next) {
        mode = next;
        mio::macroRunning = next == play && !inputs.empty();
        mio::macroActive = next != off;
        needsSync = true;
        if (next == record) replayRate = gameRate();
        message = next == record ? "Grabando: reinicia el nivel para empezar desde el principio" : "";
        mio::log("repeticiones: modo %d", next);
    }

    void newMacro() {
        const std::string title = name[0] ? std::string(name) : levelName;
        const bool exists = GetFileAttributesW(pathFor(title + ".gdr2").c_str()) != INVALID_FILE_ATTRIBUTES;
        if (exists && !confirmed("nuevo " + title)) message = "Ya existe: presiona Nuevo otra vez para sobrescribir";
        else save(title, true);
    }

    void saveMacro() {
        const std::string title = name[0] ? std::string(name) : levelName;
        const bool exists = GetFileAttributesW(pathFor(title + ".gdr2").c_str()) != INVALID_FILE_ATTRIBUTES;
        if (exists && !confirmed("guardar " + title)) message = "Ya existe: presiona Guardar otra vez para sobrescribir";
        else save(title);
    }

    bool chosen() {
        return selected >= 0 && selected < static_cast<int>(files.size());
    }

    void loadMacro() {
        if (!chosen()) message = "Elige un macro de la lista";
        else if (!inputs.empty() && !confirmed("cargar")) message = "Se reemplaza el macro actual: presiona Cargar otra vez";
        else load(files[static_cast<size_t>(selected)]);
    }

    void deleteMacro() {
        if (chosen() && !confirmed("borrar " + files[static_cast<size_t>(selected)])) {
            message = "Presiona Borrar otra vez para confirmar";
        } else if (chosen() && DeleteFileW(pathFor(files[static_cast<size_t>(selected)]).c_str())) {
            mio::log("macro borrado: %s", files[static_cast<size_t>(selected)].c_str());
            message = "Macro borrado";
            refresh();
            rememberSelection();
        } else {
            message = "Elige un macro de la lista";
        }
    }

    void openFolder() {
        CreateDirectoryW(L"Mio\\datos", nullptr);
        CreateDirectoryW(wide(folder).c_str(), nullptr);
        ShellExecuteW(nullptr, L"open", wide(folder).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        refresh();
    }

    void runAction(int action) {
        switch (action) {
            case 0: case 1: case 2: setMode(action); break;
            case 3: mio::macroIgnoreInputs = !mio::macroIgnoreInputs; break;
            case 4: newMacro(); break;
            case 5: saveMacro(); break;
            case 6: loadMacro(); break;
            case 7: deleteMacro(); break;
            case 8: openFolder(); break;
        }
    }

    void press(int action) {
        if (!mio::bindClick("macro:" + std::to_string(action))) runAction(action);
    }

}

namespace mio {

    bool macroFeeding() {
        return feeding;
    }

    void macroBefore(void* layer) {
        if (mode == off) {
            if (substepLayer == layer) field<uint8_t>(layer, substepsOffset) = substepValue;
            restoreSubsteps();
            return;
        }
        if (substepLayer != layer) {
            substepLayer = layer;
            substepValue = field<uint8_t>(layer, substepsOffset);
        }
        field<uint8_t>(layer, substepsOffset) = 0;
        platformer = field<uint8_t>(layer, platformerOffset) != 0;
        current = static_cast<uint64_t>(std::max(0, field<int>(layer, progressOffset) / 2));
        macroRunning = mode == play && !inputs.empty();
        if (!needsSync) return;
        needsSync = false;
        if (mode == record) {
            const uint64_t from = current;
            inputs.erase(std::remove_if(inputs.begin(), inputs.end(), [from](const Input& i) { return i.frame >= from; }),
                         inputs.end());
        }
        nextInput = 0;
        while (nextInput < inputs.size() && inputs[nextInput].frame < current) ++nextInput;
    }

    void macroAfter(void* layer) {
        if (mode != play) return;
        const auto handle = reinterpret_cast<Button>(reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)) + handleButtonRva);
        while (nextInput < inputs.size() && inputs[nextInput].frame <= current) {
            const Input input = inputs[nextInput++];
            feeding = true;
            handle(layer, input.down ? 1 : 0, input.button, input.second ? 0 : 1);
            feeding = false;
        }
    }

    bool macroButton(void* layer, uint8_t down, int button, uint8_t player1) {
        if (feeding || mode == off) return true;
        if (mode == record) {
            const uint64_t frame = static_cast<uint64_t>(std::max(0, field<int>(layer, progressOffset) / 2));
            inputs.push_back({frame, static_cast<uint8_t>(button), !player1, down != 0});
            replayRate = gameRate();
            unsaved = true;
            return true;
        }
        return !(macroIgnoreInputs && !inputs.empty());
    }

    void macroPause(void* layer) {
        if (mode != record) return;
        const uint64_t frame = static_cast<uint64_t>(std::max(0, field<int>(layer, progressOffset) / 2)) + 1;
        for (uint8_t button = 1; button <= 3; ++button) inputs.push_back({frame, button, false, false});
    }

    bool macroRecording() {
        return mode == record;
    }

    double macroRate() {
        return mode == play && !inputs.empty() ? replayRate : gameRate();
    }

    void macroReset() {
        needsSync = true;
    }

    void macroStart() {
        needsSync = true;
        substepLayer = nullptr;
    }

    void macroLevel(void* level) {
        if (!level) return;
        levelName = *reinterpret_cast<const std::string*>(static_cast<char*>(level) + nameOffset);
        levelId = *reinterpret_cast<const int*>(static_cast<char*>(level) + 0x150);
    }

    void macroPanel(float scale) {
        ensureListed();
        const char* labels[] = {"Apagado", "Grabar", "Reproducir"};
        for (int index = 0; index < 3; ++index) {
            if (index) ui::sameLine();
            if (ui::button(labels[index], index == 2 ? 0.f : 68.f * scale, mode != index)) press(index);
        }

        std::vector<const char*> items;
        items.reserve(files.size());
        for (const std::string& file : files) items.push_back(file.c_str());
        ui::nextWidth(-1.f);
        if (items.empty()) {
            ui::textDisabled("No hay macros guardados");
        } else if (ui::combo("##macros", selected, items.data(), static_cast<int>(items.size()))) {
            std::snprintf(name, sizeof(name), "%s", stem(files[static_cast<size_t>(selected)]).c_str());
            rememberSelection();
        }

        ui::nextWidth(-1.f);
        ui::input("##macro", name, sizeof(name), "Nombre del macro");
        if (ui::button("Nuevo", 74.f * scale)) press(4);
        ui::sameLine();
        if (ui::button("Guardar", 74.f * scale)) press(5);
        ui::sameLine();
        if (ui::button("Cargar", 74.f * scale)) press(6);
        if (ui::button("Borrar", 74.f * scale)) press(7);
        ui::sameLine();
        if (ui::button("Abrir carpeta", 154.f * scale)) press(8);

        bool ignore = macroIgnoreInputs;
        if (ui::checkbox("Ignorar mis pulsaciones", &ignore) && !bindClick("macro:3")) macroIgnoreInputs = ignore;
        ui::text("Correcci\xC3\xB3n de pr\xC3\xA1" "ctica al grabar");
        ui::nextWidth(-1.f);
        ui::combo("##correccion", macroFix, "Punto de control\0Memoria\0");

        char line[96];
        std::snprintf(line, sizeof(line), "Pulsaciones: %d", static_cast<int>(inputs.size()));
        ui::text(line);
        std::snprintf(line, sizeof(line), "Cuadro: %llu", static_cast<unsigned long long>(current));
        ui::text(line);
        if (!message.empty()) ui::textDisabled(message.c_str());
    }

    void macroAction(int action) {
        ensureListed();
        runAction(action);
    }

    const char* macroActionName(int action) {
        static const char* names[9] = {"Apagado", "Grabar", "Reproducir", "Ignorar pulsaciones", "Nuevo",
                                       "Guardar", "Cargar", "Borrar", "Abrir carpeta"};
        return action >= 0 && action < 9 ? names[action] : "";
    }

}
