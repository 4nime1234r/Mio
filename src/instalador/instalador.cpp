#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>
#include "version.hpp"
#include "../actualizador/actualizador.hpp"
#include "../comun/steam.hpp"

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")

namespace {

    using namespace mio::update;

    constexpr const wchar_t* title = L"Instalador de Mio";


    int say(const std::wstring& text, UINT flags = MB_OK | MB_ICONINFORMATION) {
        return MessageBoxW(nullptr, text.c_str(), title, flags | MB_SETFOREGROUND);
    }

    Bytes resource(const wchar_t* name) {
        const HRSRC found = FindResourceW(nullptr, name, MAKEINTRESOURCEW(10));
        if (!found) return {};
        const HGLOBAL loaded = LoadResource(nullptr, found);
        const void* data = loaded ? LockResource(loaded) : nullptr;
        return data ? Bytes(static_cast<const char*>(data), SizeofResource(nullptr, found)) : Bytes{};
    }

    std::wstring steamFolder() {
        wchar_t value[MAX_PATH] = {};
        DWORD size = sizeof(value);
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, value, &size) !=
            ERROR_SUCCESS)
            return L"";
        return value;
    }

    std::wstring findGame() {
        const std::wstring steam = steamFolder();
        std::vector<std::wstring> libraries{steam};
        const Bytes list = readFile(steam + L"\\steamapps\\libraryfolders.vdf");
        for (size_t at = 0; (at = list.find("\"path\"", at)) != std::string::npos; ++at) {
            const size_t start = list.find('"', at + 6);
            const size_t close = start == std::string::npos ? start : list.find('"', start + 1);
            if (close == std::string::npos) break;
            std::string path = list.substr(start + 1, close - start - 1);
            for (size_t twice = 0; (twice = path.find("\\\\", twice)) != std::string::npos; ++twice) path.erase(twice, 1);
            libraries.push_back(widen(path));
        }
        for (const std::wstring& library : libraries) {
            const std::wstring folder = library + L"\\steamapps\\common\\Geometry Dash";
            if (exists(folder + L"\\GeometryDash.exe") && mio::steamCopy(folder)) return folder;
        }
        return L"";
    }

    bool running() {
        const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) return false;
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        bool found = false;
        for (BOOL more = Process32FirstW(snapshot, &entry); more && !found; more = Process32NextW(snapshot, &entry))
            found = _wcsicmp(entry.szExeFile, L"GeometryDash.exe") == 0;
        CloseHandle(snapshot);
        return found;
    }

    bool ourLoader(const Bytes& data) {
        const std::wstring name = L"Mio.dll";
        return data.find(Bytes(reinterpret_cast<const char*>(name.data()), name.size() * sizeof(wchar_t))) != std::string::npos;
    }

    int install() {
        const std::wstring folder = findGame();
        if (folder.empty()) {
            say(L"No encontr\u00e9 Geometry Dash de Steam. Mio solo funciona con la copia original de Steam: inst\u00e1lalo desde "
                L"Steam, \u00e1brelo una vez y vuelve a abrir este instalador.",
                MB_OK | MB_ICONERROR);
            return 1;
        }
        while (running())
            if (say(L"Cierra Geometry Dash para continuar.", MB_RETRYCANCEL | MB_ICONWARNING) != IDRETRY) return 1;

        const std::wstring loaderPath = folder + L"\\XInput1_4.dll";
        const Bytes current = readFile(loaderPath);
        if (!current.empty() && !ourLoader(current) &&
            say(L"Ya hay un XInput1_4.dll de otro mod (por ejemplo Geode). Si sigues, se reemplaza y ese mod dejar\u00e1 de "
                L"cargar.\n\n\u00bfReemplazarlo?",
                MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
            return 1;

        Release release{mio::version, resource(L"MIO"), resource(L"CARGADOR")};
        bool checked = false;
        online(release, checked);

        const std::wstring versionPath = folder + L"\\Mio\\version.txt";
        const std::string installed = readFile(versionPath);
        if (!installed.empty() && newer(installed, release.version)) {
            say(L"Ya tienes una versi\u00f3n m\u00e1s nueva: " + widen(installed) + L".");
            return 0;
        }

        CreateDirectoryW((folder + L"\\Mio").c_str(), nullptr);
        if (!writeFile(folder + L"\\Mio.dll", release.mod) || !writeFile(loaderPath, release.loader)) {
            say(L"No pude copiar los archivos en:\n" + folder + L"\n\nAbre el instalador como administrador.",
                MB_OK | MB_ICONERROR);
            return 1;
        }
        writeFile(versionPath, release.version);
        CreateDirectoryW((folder + L"\\Mio\\fuentes").c_str(), nullptr);
        const std::wstring fontPath = folder + L"\\Mio\\fuentes\\Rubik.ttf";
        if (!exists(fontPath)) writeFile(fontPath, resource(L"FUENTE"));
        const std::wstring iconPath = folder + L"\\Mio\\icono_canciones.png";
        if (!exists(iconPath)) writeFile(iconPath, resource(L"ICONO"));
        DeleteFileW((folder + L"\\Mio.dll.nuevo").c_str());
        say(L"Mio " + widen(release.version) + L" qued\u00f3 instalado. Abre Geometry Dash y pulsa Tab." +
            (checked ? L"" : L"\n\nNo pude comprobar si hay una versi\u00f3n m\u00e1s nueva."));
        return 0;
    }

}

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int) {
    return install();
}
