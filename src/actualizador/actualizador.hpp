#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")

namespace mio::update {

    using Bytes = std::string;

    inline constexpr const wchar_t* releasePath = L"/repos/4nime1234r/Mio/releases/latest";

    struct Release {
        std::string version;
        Bytes mod;
        Bytes loader;
    };

    inline std::wstring widen(const std::string& text) {
        const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
        std::wstring out(size > 0 ? size : 0, L'\0');
        if (size > 0) MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size);
        return out;
    }

    inline Bytes readFile(const std::wstring& path) {
        FILE* handle = nullptr;
        if (_wfopen_s(&handle, path.c_str(), L"rb") != 0 || !handle) return {};
        Bytes data;
        std::vector<char> block(65536);
        for (size_t got = 0; (got = std::fread(block.data(), 1, block.size(), handle)) > 0;) data.append(block.data(), got);
        std::fclose(handle);
        return data;
    }

    inline bool writeFile(const std::wstring& path, const Bytes& data) {
        FILE* handle = nullptr;
        if (_wfopen_s(&handle, path.c_str(), L"wb") != 0 || !handle) return false;
        const bool done = std::fwrite(data.data(), 1, data.size(), handle) == data.size();
        return std::fclose(handle) == 0 && done;
    }

    inline bool exists(const std::wstring& path) {
        return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    }

    inline bool request(const std::wstring& url, const std::wstring& headers, Bytes& body, int hops = 0) {
        URL_COMPONENTS parts{};
        parts.dwStructSize = sizeof(parts);
        wchar_t host[256] = {};
        std::vector<wchar_t> path(4096);
        std::vector<wchar_t> extra(4096);
        parts.lpszHostName = host;
        parts.dwHostNameLength = 256;
        parts.lpszUrlPath = path.data();
        parts.dwUrlPathLength = static_cast<DWORD>(path.size());
        parts.lpszExtraInfo = extra.data();
        parts.dwExtraInfoLength = static_cast<DWORD>(extra.size());
        if (hops > 4 || !WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) return false;
        const HINTERNET session = WinHttpOpen(L"Mio-instalador", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
        if (!session) return false;
        WinHttpSetTimeouts(session, 10000, 10000, 20000, 30000);
        const HINTERNET connection = WinHttpConnect(session, host, parts.nPort, 0);
        const std::wstring target = std::wstring(path.data()) + extra.data();
        const HINTERNET call = connection ? WinHttpOpenRequest(connection, L"GET", target.c_str(), nullptr, nullptr, nullptr,
                                                               WINHTTP_FLAG_SECURE)
                                          : nullptr;
        bool ok = false;
        std::wstring next;
        if (call) {
            DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
            WinHttpSetOption(call, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof(never));
            if (WinHttpSendRequest(call, headers.c_str(), static_cast<DWORD>(-1), nullptr, 0, 0, 0) &&
                WinHttpReceiveResponse(call, nullptr)) {
                DWORD status = 0;
                DWORD size = sizeof(status);
                WinHttpQueryHeaders(call, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr);
                if (status == 200) {
                    body.clear();
                    std::vector<char> block(65536);
                    DWORD got = 0;
                    while ((ok = WinHttpReadData(call, block.data(), static_cast<DWORD>(block.size()), &got) != 0) && got)
                        body.append(block.data(), got);
                } else if (status == 301 || status == 302 || status == 307) {
                    std::vector<wchar_t> location(4096);
                    DWORD room = static_cast<DWORD>(location.size() * sizeof(wchar_t));
                    if (WinHttpQueryHeaders(call, WINHTTP_QUERY_LOCATION, nullptr, location.data(), &room, nullptr))
                        next = location.data();
                }
            }
            WinHttpCloseHandle(call);
        }
        if (connection) WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        if (!next.empty()) return request(next, L"Accept: application/octet-stream", body, hops + 1);
        return ok;
    }

    inline std::string textAfter(const std::string& json, const std::string& key, size_t from, size_t* end = nullptr) {
        size_t at = json.find("\"" + key + "\"", from);
        if (at == std::string::npos) return "";
        at = json.find('"', json.find(':', at) + 1);
        const size_t close = at == std::string::npos ? at : json.find('"', at + 1);
        if (close == std::string::npos) return "";
        if (end) *end = close;
        return json.substr(at + 1, close - at - 1);
    }

    inline bool newer(const std::string& left, const std::string& right) {
        int a[3] = {}, b[3] = {};
        sscanf_s(left.c_str(), "%d.%d.%d", &a[0], &a[1], &a[2]);
        sscanf_s(right.c_str(), "%d.%d.%d", &b[0], &b[1], &b[2]);
        return std::lexicographical_compare(b, b + 3, a, a + 3);
    }

    inline std::string assetUrl(const std::string& json, const std::string& name) {
        for (size_t at = 0; (at = json.find("/releases/assets/", at)) != std::string::npos; ++at) {
            const size_t start = json.rfind('"', at) + 1;
            const std::string url = json.substr(start, json.find('"', at) - start);
            if (textAfter(json, "name", at) == name) return url;
        }
        return "";
    }

    inline bool online(Release& release, bool& checked) {
        Bytes json;
        checked = request(std::wstring(L"https://api.github.com") + releasePath, L"Accept: application/vnd.github+json", json);
        if (!checked) return false;
        std::string tag = textAfter(json, "tag_name", 0);
        if (!tag.empty() && tag[0] == 'v') tag.erase(0, 1);
        if (!newer(tag, release.version)) return false;
        const std::string mod = assetUrl(json, "Mio.dll");
        const std::string loader = assetUrl(json, "XInput1_4.dll");
        const std::wstring download = L"Accept: application/octet-stream";
        Release found;
        found.version = tag;
        if (mod.empty() || loader.empty() || !request(widen(mod), download, found.mod) ||
            !request(widen(loader), download, found.loader) || found.mod.compare(0, 2, "MZ") != 0 ||
            found.loader.compare(0, 2, "MZ") != 0)
            return false;
        release = std::move(found);
        return true;
    }

}
