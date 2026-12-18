#include <windows.h>
#include <cmath>
#include <cstdint>
#include "secciones/creador.hpp"
#include "nucleo/enganche.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/restaurar.hpp"
#include "nucleo/registro.hpp"

namespace {

    using InfoInit = bool (*)(void* layer, void* level, uintptr_t challenge);
    using EditInit = bool (*)(void* layer, void* level);
    using Share = void (*)(void* layer, void* sender);
    using Constrain = void (*)(void* ui, float width, float height);
    using Zoom = void (*)(void* ui, void* sender);
    using SetZoom = void (*)(void* ui, float scale);
    using Scale = float (*)(void* node);
    using EditorInit = bool (*)(void* ui, void* editor);
    using SetVisible = void (*)(void* node, bool visible);

    EditInit originalEditInit;
    Share originalShare;
    Constrain originalConstrain;
    Zoom originalZoomIn;
    Zoom originalZoomOut;
    EditorInit originalEditorInit;
    using Wheel = uintptr_t (*)(void* delegate, float vertical, float horizontal);
    Wheel originalWheel;
    constexpr uintptr_t wheelBaseOffset = 0x160;

    constexpr uintptr_t editLevelOffset = 0x1D8;
    constexpr uintptr_t verifiedOffset = 0x350;
    constexpr uintptr_t originalIdOffset = 0x424;
    constexpr uintptr_t editorOffset = 0x5E8;
    constexpr uintptr_t objectLayerOffset = 0x10C8;
    constexpr uintptr_t setZoomRva = 0x1B4C00;
    constexpr float zoomStep = 0.1f;

    uint8_t* game() {
        return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    }

    template <class T>
    T& field(void* object, uintptr_t offset) {
        return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
    }

    void setSeed(void* object, uintptr_t offset, int value) {
        field<int>(object, offset) = field<int>(object, offset + 4) + value;
    }

    bool editInit(void* layer, void* level) {
        if (level && mio::verifyHack) {
            mio::remember(level, verifiedOffset, 8, &mio::verifyHack);
            setSeed(level, verifiedOffset, 1);
        }
        return originalEditInit(layer, level);
    }

    void share(void* layer, void* sender) {
        void* level = field<void*>(layer, editLevelOffset);
        if (level && mio::noCopyMark) {
            mio::remember(level, originalIdOffset, 8, &mio::noCopyMark);
            setSeed(level, originalIdOffset, 0);
        }
        originalShare(layer, sender);
    }

    void constrain(void* ui, float width, float height) {
        if (!mio::freeScroll) originalConstrain(ui, width, height);
    }

    void zoomBy(void* ui, float direction) {
        void* layer = field<void*>(field<void*>(ui, editorOffset), objectLayerOffset);
        const float current = reinterpret_cast<Scale>((*static_cast<void***>(layer))[0xA8 / sizeof(void*)])(layer);
        float next = std::round(current / zoomStep + direction) * zoomStep;
        if (next <= 0.f) next = 0.01f;
        reinterpret_cast<SetZoom>(game() + setZoomRva)(ui, next);
    }

    void zoomIn(void* ui, void* sender) {
        if (mio::zoomBypass) zoomBy(ui, 1.f);
        else originalZoomIn(ui, sender);
    }

    void zoomOut(void* ui, void* sender) {
        if (mio::zoomBypass) zoomBy(ui, -1.f);
        else originalZoomOut(ui, sender);
    }

    uintptr_t wheel(void* delegate, float vertical, float horizontal) {
        if (!mio::zoomBypass || !(GetAsyncKeyState(VK_CONTROL) & 0x8000))
            return originalWheel(delegate, vertical, horizontal);
        zoomBy(static_cast<char*>(delegate) - wheelBaseOffset, vertical > 0.f || horizontal > 0.f ? -1.f : 1.f);
        return 1;
    }

    void* editorInterface = nullptr;
    bool interfaceHidden = false;

    void setInterfaceVisible(bool visible) {
        static const auto setVisible = reinterpret_cast<SetVisible>(
            mio::cocosSymbol("?setVisible@CCNode@cocos2d@@UEAAX_N@Z"));
        if (editorInterface && setVisible) setVisible(editorInterface, visible);
    }

    bool editorInit(void* ui, void* editor) {
        const bool result = originalEditorInit(ui, editor);
        if (!result) return result;
        static const auto retain = reinterpret_cast<void (*)(void*)>(mio::cocosSymbol("?retain@CCObject@cocos2d@@QEAAXXZ"));
        static const auto release = reinterpret_cast<void (*)(void*)>(mio::cocosSymbol("?release@CCObject@cocos2d@@QEAAXXZ"));
        if (retain && release) {
            if (editorInterface) release(editorInterface);
            editorInterface = ui;
            retain(ui);
        }
        interfaceHidden = false;
        return result;
    }

}

namespace mio {

    void creatorFrame() {
        if (hideEditorUi == interfaceHidden || !editorInterface) return;
        interfaceHidden = hideEditorUi;
        setInterfaceVisible(!interfaceHidden);
        log("interfaz del editor %s", interfaceHidden ? "oculta" : "visible de nuevo");
    }

    void installCreator(Report report) {
        const uint8_t edit[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        report("verificar sin jugar", hook(0x1784A0, edit, &editInit, originalEditInit));

        const uint8_t stack10[] = {0x48, 0x89, 0x5C, 0x24, 0x10};
        report("sin marca de copia", hook(0x17B9B0, stack10, &share, originalShare));
        report("desplazamiento libre", hook(0x1BF010, stack10, &constrain, originalConstrain));

        const uint8_t zoomStart[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30};
        report("zoom sin limite al acercar", hook(0x1B4B00, zoomStart, &zoomIn, originalZoomIn));
        report("zoom sin limite al alejar", hook(0x1B4B80, zoomStart, &zoomOut, originalZoomOut));

        const uint8_t wheelStart[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40};
        report("zoom sin limite con la rueda", hook(0x1C50B0, wheelStart, &wheel, originalWheel));

        const uint8_t editor[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10};
        report("ocultar editor", hook(0x1A9630, editor, &editorInit, originalEditorInit));
    }

}
