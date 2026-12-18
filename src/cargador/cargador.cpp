#include "../actualizador/actualizador.hpp"
#include "../instalador/version.hpp"

#define REENVIAR(nombre, ordinal) \
    __pragma(comment(linker, "/export:" #nombre "=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\XInput1_4.dll." #nombre ",@" #ordinal))

REENVIAR(XInputGetState, 2)
REENVIAR(XInputSetState, 3)
REENVIAR(XInputGetCapabilities, 4)
REENVIAR(XInputEnable, 5)
REENVIAR(XInputGetBatteryInformation, 7)
REENVIAR(XInputGetKeystroke, 8)
REENVIAR(XInputGetAudioDeviceIds, 10)

namespace {

    using namespace mio::update;

    DWORD WINAPI check(LPVOID) {
        DeleteFileW(L"XInput1_4.dll.viejo");
        const Bytes stored = readFile(L"Mio\\version.txt");
        Release release{stored.empty() || newer(mio::version, stored) ? mio::version : stored, "", ""};
        bool checked = false;
        const bool found = online(release, checked);
        CreateDirectoryW(L"Mio", nullptr);
        if (!found) {
            writeFile(L"Mio\\actualizador.log", checked ? "al dia " + release.version : "sin acceso a las releases");
            return 0;
        }
        if (!writeFile(L"Mio.dll.parcial", release.mod) ||
            !MoveFileExW(L"Mio.dll.parcial", L"Mio.dll.nuevo", MOVEFILE_REPLACE_EXISTING))
            return 0;
        if (readFile(L"XInput1_4.dll") != release.loader && writeFile(L"XInput1_4.dll.parcial", release.loader) &&
            MoveFileExW(L"XInput1_4.dll", L"XInput1_4.dll.viejo", MOVEFILE_REPLACE_EXISTING) &&
            !MoveFileExW(L"XInput1_4.dll.parcial", L"XInput1_4.dll", 0))
            MoveFileExW(L"XInput1_4.dll.viejo", L"XInput1_4.dll", 0);
        writeFile(L"Mio\\version.txt", release.version);
        writeFile(L"Mio\\actualizador.log", "descargada " + release.version + "; se aplica al abrir el juego otra vez");
        return 0;
    }

}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        MoveFileExW(L"Mio.dll.nuevo", L"Mio.dll", MOVEFILE_REPLACE_EXISTING);
        LoadLibraryW(L"Mio.dll");
        if (const HANDLE thread = CreateThread(nullptr, 0, check, nullptr, 0, nullptr)) CloseHandle(thread);
    }
    return TRUE;
}
