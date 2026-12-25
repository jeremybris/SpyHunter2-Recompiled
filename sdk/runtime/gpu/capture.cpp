#include "gpu/capture.h"

#include <cstdarg>
#include <ctime>
#include <system_error>
#include <utility>

#include "app/app.h"
#include "core/diag.h"
#include "core/open_file.h"
#include "gpu/state.h"
#include "kernel/kernel.h"

namespace gpu {

std::filesystem::path CaptureFolder(const std::string& prefix) {
    std::time_t now = std::time(nullptr);
    std::tm t{};
#ifdef _WIN32
    localtime_s(&t, &now);
#else
    localtime_r(&now, &t);
#endif
    char stamp[48];
    std::snprintf(stamp, sizeof(stamp), "%02d%02d%02d", t.tm_hour, t.tm_min, t.tm_sec);
    std::filesystem::path root = diag::CaptureDir();
    if (root.empty()) root = "captures";
    std::error_code ec;
    return std::filesystem::weakly_canonical(app::DataDir() / root / (prefix + stamp), ec);
}

void CallLog::Open(const std::filesystem::path& dir) {
    Close();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    out_ = OpenFile(dir / "calls.txt", "w");
    calls_ = 0;
}

void CallLog::Close() {
    if (out_) std::fclose(std::exchange(out_, nullptr));
}

void CallLog::Add(const char* fmt, ...) {
    std::fprintf(out_, "%04u ", calls_++);
    va_list args;
    va_start(args, fmt);
    std::vfprintf(out_, fmt, args);
    va_end(args);
    constexpr int kStackWords = 64;
    if (kernel::Thread* t = kernel::Current(); t && t->ctx) {
        std::fprintf(out_, " | thread %X", t->id);
        for (const kernel::StackEntry& e : kernel::GuestStack(*t->ctx, kStackWords)) {
            std::fprintf(out_, " %08X", e.returns_to);
        }
    }
    std::fputc('\n', out_);
}

void CapSkip(std::FILE* out, uint32_t line, const State& s, uint32_t prim, uint32_t count, const char* why) {
    std::fprintf(out, "%04u skipped draw rt %08X prim %u count %u vs %08X ps %08X: %s\n", line, s.rt.data, prim, count,
                 s.vs_handle, s.ps ? s.ps->handle : 0, why);
}

void CapPassed(std::FILE* out, const std::vector<DrawSamples>& draws) {
    std::fprintf(out, "host samples each draw passed\n");
    for (const DrawSamples& d : draws) {
        std::fprintf(out, "%04u passed %llu\n", d.line, static_cast<unsigned long long>(d.passed));
    }
}

}  // namespace gpu
