#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <GL/gl.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "secciones/grabador.hpp"
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

#pragma comment(lib, "opengl32.lib")

namespace {

    constexpr GLenum packBuffer = 0x88EB;
    constexpr GLenum packBinding = 0x88ED;
    constexpr GLenum streamRead = 0x88E1;
    constexpr GLenum readOnly = 0x88B8;
    constexpr uintptr_t engineRva = 0x90BF60;
    constexpr uintptr_t systemOffset = 560;
    constexpr size_t queueLimit = 8;

    using GenBuffers = void(APIENTRY*)(GLsizei, GLuint*);
    using DeleteBuffers = void(APIENTRY*)(GLsizei, const GLuint*);
    using BindBuffer = void(APIENTRY*)(GLenum, GLuint);
    using BufferData = void(APIENTRY*)(GLenum, ptrdiff_t, const void*, GLenum);
    using MapBuffer = void*(APIENTRY*)(GLenum, GLenum);
    using UnmapBuffer = GLboolean(APIENTRY*)(GLenum);

    struct Buffers {
        GenBuffers generate = nullptr;
        DeleteBuffers remove = nullptr;
        BindBuffer bind = nullptr;
        BufferData data = nullptr;
        MapBuffer map = nullptr;
        UnmapBuffer unmap = nullptr;
    } gl;

    struct DspState;
    using ReadCallback = int (*)(DspState*, float*, float*, unsigned, int, int*);

    struct DspDescription {
        unsigned sdk;
        char name[32];
        unsigned version;
        int inputs;
        int outputs;
        void* create;
        void* release;
        void* reset;
        ReadCallback read;
        void* process;
        void* position;
        int parameters;
        void* descriptions;
        void* rest[13];
    };

    struct Session {
        std::mutex lock;
        std::condition_variable wake;
        std::condition_variable space;
        std::deque<std::vector<uint8_t>> frames;
        std::vector<float> samples;
        bool stopping = false;
        std::atomic<bool> failed = false;
        std::thread writer;

        HANDLE video = nullptr;
        HANDLE process = nullptr;
        HANDLE soundFile = nullptr;
        std::wstring program;
        std::wstring videoPath;
        std::wstring soundPath;
        std::wstring outputPath;

        int width = 0;
        int height = 0;
        int fps = 60;
        int rate = 48000;
        std::atomic<int> channels = 2;
        long long written = 0;
        std::atomic<long long> heard = 0;
        std::atomic<double> videoTime = 0.0;
        std::chrono::steady_clock::time_point started;

        GLuint buffers[2] = {0, 0};
        bool pending[2] = {false, false};
        int current = 0;

        void* mixer = nullptr;
        void* dsp = nullptr;
    };

    std::shared_ptr<Session> session;
    long long stopAt = 0;
    std::atomic<Session*> listening = nullptr;
    std::atomic<int> closing = 0;
    std::mutex statusLock;
    std::string status;

    void report(const std::string& text) {
        {
            const std::lock_guard<std::mutex> guard(statusLock);
            status = text;
        }
        mio::log("grabador: %s", text.c_str());
    }

    template <class Function>
    Function sound(const char* name) {
        const HMODULE module = GetModuleHandleW(L"fmod.dll");
        return module ? reinterpret_cast<Function>(GetProcAddress(module, name)) : nullptr;
    }

    void* soundSystem() {
        auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        void* engine = *reinterpret_cast<void**>(base + engineRva);
        return engine ? *reinterpret_cast<void**>(static_cast<char*>(engine) + systemOffset) : nullptr;
    }

    void pauseMixer(void* mixer, bool paused) {
        static const auto pause = sound<int (*)(void*, bool)>(
            "?setPaused@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@_N@Z");
        if (mixer && pause) pause(mixer, paused);
    }

    double heardTime(const Session& state) {
        return static_cast<double>(state.heard.load()) / (static_cast<double>(state.rate) * state.channels.load());
    }

    int capture(DspState*, float* input, float* output, unsigned length, int inputs, int* outputs) {
        std::memcpy(output, input, sizeof(float) * length * inputs);
        *outputs = inputs;
        if (Session* active = listening.load()) {
            {
                const std::lock_guard<std::mutex> guard(active->lock);
                active->channels = inputs;
                active->samples.insert(active->samples.end(), input, input + static_cast<size_t>(length) * inputs);
            }
            active->heard += static_cast<long long>(length) * inputs;
            if (heardTime(*active) >= active->videoTime.load()) pauseMixer(active->mixer, true);
        }
        return 0;
    }

    bool attachSound(Session& state) {
        static const auto format = sound<int (*)(void*, int*, int*, int*)>(
            "?getSoftwareFormat@System@FMOD@@QEAA?AW4FMOD_RESULT@@PEAHPEAW4FMOD_SPEAKERMODE@@0@Z");
        static const auto master = sound<int (*)(void*, void**)>(
            "?getMasterChannelGroup@System@FMOD@@QEAA?AW4FMOD_RESULT@@PEAPEAVChannelGroup@2@@Z");
        static const auto create = sound<int (*)(void*, const DspDescription*, void**)>(
            "?createDSP@System@FMOD@@QEAA?AW4FMOD_RESULT@@PEBUFMOD_DSP_DESCRIPTION@@PEAPEAVDSP@2@@Z");
        static const auto add = sound<int (*)(void*, int, void*)>(
            "?addDSP@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@HPEAVDSP@2@@Z");
        void* system = soundSystem();
        if (!system || !format || !master || !create || !add) return false;
        int mode = 0, raw = 0;
        format(system, &state.rate, &mode, &raw);
        DspDescription description{};
        description.sdk = 110;
        strcpy_s(description.name, "Mio grabador");
        description.version = 1;
        description.inputs = 1;
        description.outputs = 1;
        description.read = &capture;
        if (master(system, &state.mixer) != 0 || create(system, &description, &state.dsp) != 0) return false;
        listening = &state;
        return add(state.mixer, -1, state.dsp) == 0;
    }

    void detachSound(Session& state) {
        static const auto remove = sound<int (*)(void*, void*)>(
            "?removeDSP@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@PEAVDSP@2@@Z");
        static const auto release = sound<int (*)(void*)>("?release@DSP@FMOD@@QEAA?AW4FMOD_RESULT@@XZ");
        if (state.dsp && remove && release) {
            remove(state.mixer, state.dsp);
            release(state.dsp);
        }
        state.dsp = nullptr;
        listening = nullptr;
        pauseMixer(state.mixer, false);
    }

    std::wstring programPath() {
        if (GetFileAttributesW(L"Mio\\ffmpeg.exe") != INVALID_FILE_ATTRIBUTES) return L"Mio\\ffmpeg.exe";
        wchar_t found[MAX_PATH] = {};
        return SearchPathW(nullptr, L"ffmpeg", L".exe", MAX_PATH, found, nullptr) ? found : L"";
    }

    HANDLE launch(const std::wstring& program, const std::wstring& arguments, HANDLE* input) {
        SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE readEnd = nullptr, writeEnd = nullptr;
        if (input) {
            if (!CreatePipe(&readEnd, &writeEnd, &inherit, 1 << 22)) return nullptr;
            SetHandleInformation(writeEnd, HANDLE_FLAG_INHERIT, 0);
        }
        const HANDLE log = CreateFileW(L"Mio\\videos\\ffmpeg.log", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                       &inherit, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = readEnd;
        startup.hStdOutput = log;
        startup.hStdError = log;
        std::wstring command = L"\"" + program + L"\" " + arguments;
        PROCESS_INFORMATION info{};
        const BOOL made = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                                         &startup, &info);
        if (readEnd) CloseHandle(readEnd);
        if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
        if (!made) {
            if (writeEnd) CloseHandle(writeEnd);
            return nullptr;
        }
        CloseHandle(info.hThread);
        if (input) *input = writeEnd;
        return info.hProcess;
    }

    bool writeAll(HANDLE target, const void* data, size_t size) {
        const uint8_t* at = static_cast<const uint8_t*>(data);
        while (size) {
            DWORD done = 0;
            const DWORD part = static_cast<DWORD>(std::min<size_t>(size, 1u << 20));
            if (!WriteFile(target, at, part, &done, nullptr) || !done) return false;
            at += done;
            size -= done;
        }
        return true;
    }

    void writeLoop(Session* state) {
        std::vector<float> samples;
        for (;;) {
            std::vector<uint8_t> frame;
            bool have = false, done = false;
            {
                std::unique_lock<std::mutex> guard(state->lock);
                state->wake.wait_for(guard, std::chrono::milliseconds(100),
                                     [state] { return state->stopping || !state->frames.empty(); });
                if (!state->frames.empty()) {
                    frame = std::move(state->frames.front());
                    state->frames.pop_front();
                    have = true;
                }
                samples.clear();
                samples.swap(state->samples);
                done = state->stopping && state->frames.empty() && !have;
            }
            state->space.notify_all();
            if (!samples.empty()) writeAll(state->soundFile, samples.data(), samples.size() * sizeof(float));
            if (have && !state->failed && !writeAll(state->video, frame.data(), frame.size())) state->failed = true;
            if (done) return;
        }
    }

    void finish(std::shared_ptr<Session> state) {
        if (state->writer.joinable()) state->writer.join();
        CloseHandle(state->video);
        CloseHandle(state->soundFile);
        WaitForSingleObject(state->process, INFINITE);
        CloseHandle(state->process);
        wchar_t arguments[2048];
        swprintf_s(arguments,
                   L"-hide_banner -loglevel error -y -i \"%s\" -f f32le -ar %d -ac %d -i \"%s\" -map 0:v -map 1:a "
                   L"-c:v copy -c:a aac -b:a 192k -shortest \"%s\"",
                   state->videoPath.c_str(), state->rate, state->channels.load(), state->soundPath.c_str(),
                   state->outputPath.c_str());
        const HANDLE mux = launch(state->program, arguments, nullptr);
        DWORD code = 1;
        if (mux) {
            WaitForSingleObject(mux, INFINITE);
            GetExitCodeProcess(mux, &code);
            CloseHandle(mux);
        }
        if (code == 0) {
            DeleteFileW(state->videoPath.c_str());
            DeleteFileW(state->soundPath.c_str());
            report("Video guardado en Mio\\videos");
        } else report("Error al unir el audio y el video; mira Mio\\videos\\ffmpeg.log");
        --closing;
    }

    void release(Session& state) {
        if (!state.buffers[0] || !gl.remove) return;
        gl.remove(2, state.buffers);
        state.buffers[0] = state.buffers[1] = 0;
    }

    void push(Session& state, const void* pixels) {
        const uint8_t* bytes = static_cast<const uint8_t*>(pixels);
        std::vector<uint8_t> frame(bytes, bytes + static_cast<size_t>(state.width) * state.height * 4);
        std::unique_lock<std::mutex> guard(state.lock);
        state.space.wait(guard, [&state] { return state.frames.size() < queueLimit || state.failed; });
        state.frames.push_back(std::move(frame));
        guard.unlock();
        state.wake.notify_all();
    }

    void collect(Session& state, int index) {
        if (!state.pending[index]) return;
        gl.bind(packBuffer, state.buffers[index]);
        if (const void* pixels = gl.map(packBuffer, readOnly)) {
            push(state, pixels);
            gl.unmap(packBuffer);
        }
        state.pending[index] = false;
    }

    void flush(Session& state) {
        if (!wglGetCurrentContext() || !state.buffers[0]) return;
        GLint previous = 0;
        glGetIntegerv(packBinding, &previous);
        collect(state, 1 - state.current);
        gl.bind(packBuffer, previous);
    }

    void stop(bool wait) {
        if (!session) return;
        std::shared_ptr<Session> state = std::move(session);
        session = nullptr;
        detachSound(*state);
        flush(*state);
        release(*state);
        {
            const std::lock_guard<std::mutex> guard(state->lock);
            state->stopping = true;
        }
        state->wake.notify_all();
        ++closing;
        if (wait) finish(state);
        else std::thread(finish, state).detach();
    }

    bool loadBuffers() {
        const auto find = [](const char* name) { return wglGetProcAddress(name); };
        gl.generate = reinterpret_cast<GenBuffers>(find("glGenBuffers"));
        gl.remove = reinterpret_cast<DeleteBuffers>(find("glDeleteBuffers"));
        gl.bind = reinterpret_cast<BindBuffer>(find("glBindBuffer"));
        gl.data = reinterpret_cast<BufferData>(find("glBufferData"));
        gl.map = reinterpret_cast<MapBuffer>(find("glMapBuffer"));
        gl.unmap = reinterpret_cast<UnmapBuffer>(find("glUnmapBuffer"));
        return gl.generate && gl.remove && gl.bind && gl.data && gl.map && gl.unmap;
    }

    bool start(int width, int height) {
        const std::wstring program = programPath();
        if (program.empty()) {
            report("No encuentro ffmpeg; copia ffmpeg.exe en la carpeta Mio");
            return false;
        }
        if (width < 2 || height < 2 || !loadBuffers()) {
            report("No se puede capturar la imagen");
            return false;
        }
        CreateDirectoryW(L"Mio", nullptr);
        CreateDirectoryW(L"Mio\\videos", nullptr);
        auto state = std::make_shared<Session>();
        state->program = program;
        state->width = width;
        state->height = height;
        state->fps = std::max(1, mio::recordFps);
        SYSTEMTIME now{};
        GetLocalTime(&now);
        wchar_t stem[96];
        swprintf_s(stem, L"Mio\\videos\\%04d-%02d-%02d_%02d-%02d-%02d", now.wYear, now.wMonth, now.wDay, now.wHour,
                   now.wMinute, now.wSecond);
        state->outputPath = std::wstring(stem) + L".mp4";
        state->videoPath = std::wstring(stem) + L"_video.mp4";
        state->soundPath = std::wstring(stem) + L"_audio.raw";

        static const wchar_t* const codecs[] = {L"h264_nvenc", L"libx264", L"hevc_nvenc", L"av1_nvenc", L"h264_amf"};
        std::wstring filter = L"vflip";
        if (mio::recordWidth > 0 && mio::recordHeight > 0)
            filter += L",scale=" + std::to_wstring(mio::recordWidth & ~1) + L":" + std::to_wstring(mio::recordHeight & ~1);
        const std::string extra = mio::recorderFilters();
        if (!extra.empty()) filter += L"," + std::wstring(extra.begin(), extra.end());
        wchar_t arguments[2048];
        swprintf_s(arguments,
                   L"-hide_banner -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -r %d -i pipe:0 -an -vf \"%s\" "
                   L"-c:v %s -b:v %dM -pix_fmt yuv420p \"%s\"",
                   width, height, state->fps, filter.c_str(), codecs[std::clamp(mio::recordCodec, 0, 4)],
                   std::max(1, mio::recordBitrate), state->videoPath.c_str());
        state->soundFile = CreateFileW(state->soundPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                       FILE_ATTRIBUTE_NORMAL, nullptr);
        if (state->soundFile == INVALID_HANDLE_VALUE) {
            report("No puedo escribir en Mio\\videos");
            return false;
        }
        state->process = launch(program, arguments, &state->video);
        if (!state->process) {
            CloseHandle(state->soundFile);
            report("No se pudo abrir ffmpeg");
            return false;
        }
        gl.generate(2, state->buffers);
        GLint previous = 0;
        glGetIntegerv(packBinding, &previous);
        for (GLuint buffer : state->buffers) {
            gl.bind(packBuffer, buffer);
            gl.data(packBuffer, static_cast<ptrdiff_t>(width) * height * 4, nullptr, streamRead);
        }
        gl.bind(packBuffer, previous);
        state->started = std::chrono::steady_clock::now();
        stopAt = 0;
        session = state;
        const bool audio = attachSound(*state);
        state->writer = std::thread(writeLoop, state.get());
        report(audio ? "Grabando" : "Grabando sin audio: FMOD no dej\xC3\xB3 capturarlo");
        return true;
    }

    void grab(Session& state) {
        GLint previous = 0, buffer = 0;
        glGetIntegerv(packBinding, &previous);
        glGetIntegerv(GL_READ_BUFFER, &buffer);
        const int target = state.current;
        const int older = 1 - target;
        gl.bind(packBuffer, state.buffers[target]);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, state.width, state.height, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        state.pending[target] = true;
        collect(state, older);
        gl.bind(packBuffer, previous);
        glReadBuffer(buffer);
        ++state.written;
        state.videoTime = static_cast<double>(state.written) / state.fps;
        if (heardTime(state) < state.videoTime.load()) pauseMixer(state.mixer, false);
        state.current = older;
    }

}

namespace mio {

    void recorderFrame(HWND window) {
        if (stopAt && session && session->written >= stopAt) {
            stopAt = 0;
            recording = false;
        }
        if (!recording && !session) return;
        RECT area{};
        GetClientRect(window, &area);
        const int width = (area.right - area.left) & ~1;
        const int height = (area.bottom - area.top) & ~1;
        if (!recording) {
            stop(false);
            return;
        }
        if (!session) {
            if (!start(width, height)) recording = false;
            return;
        }
        if (session->failed || width != session->width || height != session->height) {
            report(session->failed ? "ffmpeg se cerr\xC3\xB3; mira Mio\\videos\\ffmpeg.log" : "Cambi\xC3\xB3 la ventana: grabaci\xC3\xB3n cortada");
            recording = false;
            stop(false);
            return;
        }
        grab(*session);
    }

    double recorderStep() {
        if (!session || !recording) return 0.0;
        const auto due = session->started + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                                std::chrono::duration<double>(session->videoTime.load()));
        std::this_thread::sleep_until(due);
        return 1.0 / session->fps;
    }

    void recorderShutdown() {
        recording = false;
        stop(true);
        while (closing > 0) Sleep(20);
    }

    bool recorderActive() {
        return session != nullptr;
    }

    std::string recorderStatus() {
        const std::lock_guard<std::mutex> guard(statusLock);
        return status;
    }

    void recorderLevelComplete() {
        if (session) stopAt = session->written + static_cast<long long>(std::max(0.f, recordEnd) * session->fps) + 1;
    }

    std::string recorderFilters() {
        FILE* handle = nullptr;
        if (fopen_s(&handle, "Mio\\grabador_filtros.txt", "rb") != 0 || !handle) return "";
        char line[512] = {};
        if (!std::fgets(line, sizeof(line), handle)) line[0] = 0;
        std::fclose(handle);
        line[std::strcspn(line, "\r\n\"")] = 0;
        return line;
    }

    void setRecorderFilters(const std::string& value) {
        CreateDirectoryW(L"Mio", nullptr);
        FILE* handle = nullptr;
        if (fopen_s(&handle, "Mio\\grabador_filtros.txt", "wb") != 0 || !handle) return;
        std::fputs(value.c_str(), handle);
        std::fclose(handle);
    }

    void openVideoFolder() {
        CreateDirectoryW(L"Mio", nullptr);
        CreateDirectoryW(L"Mio\\videos", nullptr);
        ShellExecuteW(nullptr, L"open", L"Mio\\videos", nullptr, nullptr, SW_SHOWNORMAL);
    }

}
