#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include "nucleo/registro.hpp"

namespace {

    LPTOP_LEVEL_EXCEPTION_FILTER previous = nullptr;

    LONG WINAPI crash(EXCEPTION_POINTERS* info) {
        const void* address = info->ExceptionRecord->ExceptionAddress;
        HMODULE module = nullptr;
        char name[MAX_PATH] = "desconocido";
        uintptr_t offset = 0;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               static_cast<LPCSTR>(address), &module)) {
            GetModuleFileNameA(module, name, sizeof(name));
            offset = reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(module);
        }
        mio::log("CIERRE: codigo 0x%08lX en %s + 0x%llX", info->ExceptionRecord->ExceptionCode, name,
                 static_cast<unsigned long long>(offset));
        return previous ? previous(info) : EXCEPTION_CONTINUE_SEARCH;
    }

}

namespace mio {

    void openLog() {
        MoveFileExA("mio.log", "mio_anterior.log", MOVEFILE_REPLACE_EXISTING);
    }

    void log(const char* format, ...) {
        FILE* file = std::fopen("mio.log", "a");
        if (!file) return;
        SYSTEMTIME now;
        GetLocalTime(&now);
        std::fprintf(file, "[%02d:%02d:%02d.%03d] ", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
        va_list arguments;
        va_start(arguments, format);
        std::vfprintf(file, format, arguments);
        va_end(arguments);
        std::fputc('\n', file);
        std::fclose(file);
    }

    void watchCrashes() {
        const auto current = SetUnhandledExceptionFilter(&crash);
        if (current != &crash) previous = current;
    }

}
