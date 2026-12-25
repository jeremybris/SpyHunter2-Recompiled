// Shaders and pipelines built off the render thread.
#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3dcommon.h>
#include <wrl/client.h>
#else
#include "gpu/win_types.h"
#endif

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

namespace gpu {

// longest a frame missing draws keeps the last whole frame on screen
constexpr auto kHoldMax = std::chrono::milliseconds(200);

// local change (SpyHunter port): how long a frame's draws, together, wait for shaders and pipelines new to them before
// the frame is given up on. Most are made in less, and giving up costs a whole frame, 33 ms at 30 a second.
constexpr std::chrono::steady_clock::duration kBuildWait = std::chrono::milliseconds(30);

// shadercache/<exe>_<kind>.bin, where one kind of built code is kept for the next start; makes the folder
std::filesystem::path ShaderCacheFile(const char* kind);

// runs job on a build thread
void PostBuild(std::function<void()> job);
// drops the jobs not started and waits for the running ones, before the renderer they reach goes
void DropBuilds();

// Shaders by source hash, any thread. Register keeps the source, Code compiles it the first time it is asked for.
// local change (SpyHunter port): the code is kept in shadercache, <exe>_<kind>.bin, for the next start
class ShaderBuilds {
public:
    // null with the errors when it fails
    using Compiler = Microsoft::WRL::ComPtr<ID3DBlob> (*)(const std::string& src, const std::string& entry,
                                                          const std::string& profile, std::string& errors);
#ifdef _WIN32
    explicit ShaderBuilds(Compiler compiler = CompileDxbc, const char* kind = "dxbc");
#else
    ShaderBuilds(Compiler compiler, const char* kind);
#endif
    uint64_t Register(std::string src, const char* entry, const char* profile);
    ID3DBlob* Code(uint64_t hash);  // null when it does not compile, the errors logged once
    bool Ready(uint64_t hash);      // Code returns at once
    // waits for both, being built, and takes the time off left; false when it runs out
    bool Wait(uint64_t a, uint64_t b, std::chrono::steady_clock::duration& left);

private:
    static Microsoft::WRL::ComPtr<ID3DBlob> CompileDxbc(const std::string& src, const std::string& entry,
                                                        const std::string& profile, std::string& errors);
    enum class State { Source, Compiling, Done };
    struct Shader {
        std::string text;
        std::string entry;
        std::string profile;
        Microsoft::WRL::ComPtr<ID3DBlob> code;
        State state = State::Source;
    };
    void Load();
    void Store(uint64_t hash, ID3DBlob* code);
    Compiler compiler_;
    std::filesystem::path file_;
    std::mutex file_lock_;
    std::unordered_map<uint64_t, Shader> shaders_;
    std::mutex lock_;
    std::condition_variable done_;
};

}  // namespace gpu
