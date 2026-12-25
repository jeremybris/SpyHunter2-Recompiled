#include "gpu/shader_builds.h"

#ifdef _WIN32
#include <d3dcompiler.h>
#endif

#include <algorithm>
#include <cstring>
#include <deque>
#include <thread>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "core/open_file.h"
#include "gpu/shaders.h"

using Microsoft::WRL::ComPtr;

namespace gpu {

namespace {

struct Pool {
    std::mutex lock;
    std::condition_variable wake;
    std::condition_variable idle;  // running fell to 0
    std::deque<std::function<void()>> jobs;
    bool started = false;
    int running = 0;
};

// never freed: build threads may still run when the process exits
Pool& Builds() {
    static Pool* p = new Pool;
    return *p;
}

void Run() {
    Pool& p = Builds();
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock lock(p.lock);
            p.wake.wait(lock, [&] { return !p.jobs.empty(); });
            job = std::move(p.jobs.front());
            p.jobs.pop_front();
            p.running++;
        }
        job();
        std::lock_guard lock(p.lock);
        if (--p.running == 0) p.idle.notify_all();
    }
}

void StartThreads() {
    // the title's thread, the render thread and audio keep theirs
    int cores = int(std::thread::hardware_concurrency());
    int n = std::clamp(cores - 3, 1, 4);
    for (int i = 0; i < n; i++) std::thread(Run).detach();
    LOGR("Shader build threads: %d", n);
}

}  // namespace

void PostBuild(std::function<void()> job) {
    Pool& p = Builds();
    {
        std::lock_guard lock(p.lock);
        p.jobs.push_back(std::move(job));
        if (!p.started) StartThreads();
        p.started = true;
    }
    p.wake.notify_one();
}

void DropBuilds() {
    Pool& p = Builds();
    std::unique_lock lock(p.lock);
    p.jobs.clear();
    p.idle.wait(lock, [&] { return p.running == 0; });
}

namespace {

// one compiled shader in the file, its code behind it. Raise the version when the compile flags change: the hash is
// of the source alone.
struct Record {
    uint32_t version;
    uint32_t size;
    uint64_t hash;
    uint64_t check;  // of the code: a record cut short by a crash is dropped
};
constexpr uint32_t kRecordVersion = 0x53480001;
constexpr uint32_t kMaxCode = 4 << 20;
constexpr uintmax_t kMaxFile = 128 << 20;  // sources of older versions add up: start over

std::filesystem::path ExeName() {
#ifdef _WIN32
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return std::filesystem::path(exe).stem();
#else
    std::error_code ec;
    return std::filesystem::read_symlink("/proc/self/exe", ec).stem();
#endif
}

// null when there is no memory for it
ComPtr<ID3DBlob> MakeBlob(size_t bytes) {
    ComPtr<ID3DBlob> blob;
#ifdef _WIN32
    if (FAILED(D3DCreateBlob(bytes, &blob))) return nullptr;
#else
    blob.Attach(new ID3DBlob(bytes));
#endif
    return blob;
}

}  // namespace

std::filesystem::path ShaderCacheFile(const char* kind) {
    std::filesystem::path name = ExeName();
    name += std::string("_") + kind + ".bin";
    std::filesystem::path dir = app::CacheDir() / "shadercache";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir / name;
}

ShaderBuilds::ShaderBuilds(Compiler compiler, const char* kind) : compiler_(compiler) {
    file_ = ShaderCacheFile(kind);
    std::error_code ec;
    if (std::filesystem::file_size(file_, ec) > kMaxFile && !ec) std::filesystem::remove(file_, ec);
    Load();
}

void ShaderBuilds::Load() {
    FILE* f = OpenFile(file_, "rb");
    if (!f) return;
    uintmax_t good = 0;
    Record r;
    while (std::fread(&r, sizeof(r), 1, f) == 1) {
        ComPtr<ID3DBlob> code;
        if (r.version != kRecordVersion || !r.size || r.size > kMaxCode || !(code = MakeBlob(r.size)) ||
            std::fread(code->GetBufferPointer(), 1, r.size, f) != r.size ||
            Hash(code->GetBufferPointer(), r.size) != r.check)
            break;
        good += sizeof(r) + r.size;
        Shader& s = shaders_[r.hash];
        s.code = std::move(code);
        s.state = State::Done;
    }
    std::fclose(f);
    std::error_code ec;
    if (std::filesystem::file_size(file_, ec) != good && !ec) std::filesystem::resize_file(file_, good, ec);
    LOGR("Shader cache: %zu shaders", shaders_.size());
}

void ShaderBuilds::Store(uint64_t hash, ID3DBlob* code) {
    Record r{kRecordVersion, uint32_t(code->GetBufferSize()), hash, Hash(code->GetBufferPointer(), code->GetBufferSize())};
    std::vector<uint8_t> bytes(sizeof(r) + r.size);
    std::memcpy(bytes.data(), &r, sizeof(r));
    std::memcpy(bytes.data() + sizeof(r), code->GetBufferPointer(), r.size);
    std::lock_guard lock(file_lock_);
    FILE* f = OpenFile(file_, "ab");
    if (!f) return;
    std::setvbuf(f, nullptr, _IONBF, 0);  // in one write
    std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
}

bool ShaderBuilds::Wait(uint64_t a, uint64_t b, std::chrono::steady_clock::duration& left) {
    auto start = std::chrono::steady_clock::now();
    std::unique_lock lock(lock_);
    bool done = done_.wait_for(lock, left, [&] { return shaders_[a].state == State::Done && shaders_[b].state == State::Done; });
    left = std::max(left - (std::chrono::steady_clock::now() - start), std::chrono::steady_clock::duration::zero());
    return done;
}

#ifdef _WIN32
ComPtr<ID3DBlob> ShaderBuilds::CompileDxbc(const std::string& src, const std::string& entry,
                                           const std::string& profile, std::string& errors) {
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> err;
    HRESULT hr = D3DCompile(src.data(), src.size(), nullptr, nullptr, nullptr, entry.c_str(), profile.c_str(),
                            D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &code, &err);
    if (SUCCEEDED(hr)) return code;
    if (err) errors = static_cast<const char*>(err->GetBufferPointer());
    return nullptr;
}
#endif

uint64_t ShaderBuilds::Register(std::string src, const char* entry, const char* profile) {
    // one source can hold several entry points
    uint64_t profile_seed = Hash(profile, std::strlen(profile));
    uint64_t entry_seed = Hash(entry, std::strlen(entry), profile_seed);
    uint64_t hash = Hash(src.data(), src.size(), entry_seed);
    std::lock_guard lock(lock_);
    auto [it, fresh] = shaders_.try_emplace(hash);
    if (fresh) {
        it->second.text = std::move(src);
        it->second.entry = entry;
        it->second.profile = profile;
    }
    return hash;
}

bool ShaderBuilds::Ready(uint64_t hash) {
    std::lock_guard lock(lock_);
    return shaders_[hash].state == State::Done;
}

ID3DBlob* ShaderBuilds::Code(uint64_t hash) {
    std::unique_lock lock(lock_);
    Shader& s = shaders_[hash];
    done_.wait(lock, [&] { return s.state != State::Compiling; });
    if (s.state == State::Done) return s.code.Get();
    s.state = State::Compiling;
    lock.unlock();
    std::string errors;
    ComPtr<ID3DBlob> code = compiler_(s.text, s.entry, s.profile, errors);
    if (!code) {
        LOGE("%s compile failed: %s", s.profile.c_str(), errors.c_str());
        LOGE("%s", s.text.c_str());
    } else {
        Store(hash, code.Get());
    }
    lock.lock();
    s.code = std::move(code);
    s.text = {};
    s.state = State::Done;
    done_.notify_all();
    return s.code.Get();
}

}  // namespace gpu
