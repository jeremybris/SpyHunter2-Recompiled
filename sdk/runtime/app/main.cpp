// the host: window, message loop, crash dumps; the game is described by app::kGame
// Linux: the entry and what the process knows of itself are here too, the window is app/window_linux.cpp's
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include <timeapi.h>
#else
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cwchar>
#include <thread>
#ifndef _WIN32
#include <atomic>
#include <cstring>
#include <fstream>
#include <iterator>
#endif

#include <imgui.h>
#ifdef _WIN32
#include <backends/imgui_impl_win32.h>
#endif

#include "app/app.h"
#include "app/panel.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "gpu/capture.h"
#include "image_symbols.h"
#include "kernel/kernel.h"
#include "xdk/sound_capture.h"

#ifdef _WIN32
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
#endif

namespace app {

#ifndef _WIN32
// window_linux.cpp, all the main thread's but the last
bool CreateGameWindow(bool show);  // false after telling the player why there is none
void RunEvents();                  // until the window is closed
void SetWindowTitle(const std::string& title);
uint32_t DisplayRefresh();         // the window's display's refresh rate, 0 when unreadable; any thread
#endif

namespace {

#ifdef _WIN32
HWND g_hwnd = nullptr;
constexpr UINT kApplyDisplay = WM_APP + 1, kOpenWindow = WM_APP + 2;
bool g_mode_changed = false;
std::string g_monitor;  // the monitor setting the window was last placed by
bool g_apply_posted = false;  // a display apply is waiting in the queue or running

// crash dump in CrashDumps beside the exe
LONG WINAPI WriteCrashDump(EXCEPTION_POINTERS* e) {
    // the dump holds no guest memory: the guest registers and return addresses go to the log
    if (kernel::Thread* t = kernel::Current(); e && t && t->ctx) {
        auto* r = e->ExceptionRecord;
        LOGE("exception %08lX at %p on guest thread %X", r->ExceptionCode, r->ExceptionAddress, t->id);
        if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2) {
            uint64_t va = r->ExceptionInformation[1], g = uint64_t(reinterpret_cast<uintptr_t>(kernel::g_base));
            LOGE("  %s %llX, guest %08llX", r->ExceptionInformation[0] ? "write" : "read", (unsigned long long)va,
                 (unsigned long long)(va - g));
        }
        kernel::LogGuestStack(*t->ctx, 256);
    }
    auto dir = DataDir() / "CrashDumps";
    CreateDirectoryW(dir.c_str(), nullptr);
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t name[64];
    swprintf(name, 64, L"%ls.%04u.%02u.%02u_%02u.%02u.%02u.dmp", kGame.name, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
             t.wSecond);
    HANDLE f = CreateFileW((dir / name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return EXCEPTION_CONTINUE_SEARCH;
    MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), e, FALSE};
    MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f,
                      MINIDUMP_TYPE(MiniDumpWithDataSegs | MiniDumpWithHandleData | MiniDumpWithThreadInfo |
                                    MiniDumpWithUnloadedModules | MiniDumpWithIndirectlyReferencedMemory),
                      e ? &info : nullptr, nullptr, nullptr);
    CloseHandle(f);
    logx::Flush();
    return EXCEPTION_CONTINUE_SEARCH;
}
#else
// Linux has no dump of ours: the fault goes to the log, with the guest's registers and return addresses and the
// host's return addresses, and then takes its own course (a core file where the system keeps them)
void CrashSignal(int sig, siginfo_t* info, void* context) {
    static std::atomic<bool> once{false};
    if (!once.exchange(true)) {
        auto* uc = static_cast<ucontext_t*>(context);
        void* at = uc ? reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RIP]) : nullptr;
        bool fault = sig == SIGSEGV || sig == SIGBUS || sig == SIGILL || sig == SIGFPE;  // the others have no address
        void* address = fault && info ? info->si_addr : nullptr;
        LOGE("signal %d (%s) at %p, address %p", sig, strsignal(sig), at, address);
        if (kernel::Thread* t = kernel::Current(); t && t->ctx) {
            LOGE("  on guest thread %X", t->id);
            if (sig == SIGSEGV || sig == SIGBUS) {
                uint64_t va = uint64_t(reinterpret_cast<uintptr_t>(address)),
                         g = uint64_t(reinterpret_cast<uintptr_t>(kernel::g_base));
                LOGE("  access to %llX, guest %08llX", (unsigned long long)va, (unsigned long long)(va - g));
            }
            kernel::LogGuestStack(*t->ctx, 256);
        }
        logx::Flush();
        void* frames[64];
        int n = backtrace(frames, 64);
        if (int fd = open(logx::Path().c_str(), O_WRONLY | O_APPEND | O_CLOEXEC); fd >= 0) {
            backtrace_symbols_fd(frames, n, fd);
            close(fd);
        }
        backtrace_symbols_fd(frames, n, STDERR_FILENO);
    }
    // back to the system's handling, which the signal gets once this returns
    signal(sig, SIG_DFL);
    raise(sig);
}

void CatchCrashes() {
    // a stack of its own for the main thread's, so a stack overflow there is still reported
    static uint8_t stack[64 * 1024];
    stack_t alt{};
    alt.ss_sp = stack;
    alt.ss_size = sizeof(stack);
    sigaltstack(&alt, nullptr);
    struct sigaction sa {};
    sa.sa_sigaction = CrashSignal;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (int sig : {SIGSEGV, SIGILL, SIGFPE, SIGABRT, SIGBUS}) sigaction(sig, &sa, nullptr);
}
#endif

void DumpThreads() {
    // still set from the last F3: the title presents nothing, so no frame will take its state
    if (gpu::g_capture.exchange(true)) kernel::WriteState(gpu::CaptureFolder("hang_"));
    for (auto& t : kernel::Threads()) {
        if (!t->ctx) continue;
        LOGR("thread %X", t->id);
        kernel::LogGuestStack(*t->ctx, 32);
    }
}

#ifdef _WIN32
MONITORINFOEXW WindowMonitorInfo() {
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
    return mi;
}

RECT MonitorRect(const std::string& device) {
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(static_cast<HMONITOR>(FindMonitor(device)), &mi);
    return mi.rcMonitor;
}

// only when the setting changed, so a window dragged to another monitor stays there
void FollowMonitorSetting() {
    std::string monitor;
    {
        std::lock_guard lock(UiLock());
        monitor = Get().monitor;
    }
    if (monitor == g_monitor) return;
    g_monitor = monitor;
    RECT r = MonitorRect(monitor);
    SetWindowPos(g_hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

// window thread only
void ApplyNow() {
    const Settings& s = Get();
    if (g_mode_changed) {
        ChangeDisplaySettingsExW(WindowMonitorInfo().szDevice, nullptr, nullptr, 0, nullptr);
        g_mode_changed = false;
    }
    FollowMonitorSetting();
    MONITORINFOEXW mi = WindowMonitorInfo();
    Mode out = Output();
    LONG_PTR visible = IsWindowVisible(g_hwnd) ? WS_VISIBLE : 0;  // a window held back for a splash or handover stays so
    DEVMODEW desktop{};
    desktop.dmSize = sizeof(desktop);
    EnumDisplaySettingsW(mi.szDevice, ENUM_REGISTRY_SETTINGS, &desktop);
    // the desktop's own size is no mode change: switching to it anyway blanks the screen for nothing
    if (s.display_mode == DisplayMode::Fullscreen && s.width && s.height &&
        (s.width != desktop.dmPelsWidth || s.height != desktop.dmPelsHeight)) {
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        dm.dmPelsWidth = s.width;
        dm.dmPelsHeight = s.height;
        dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
        g_mode_changed = ChangeDisplaySettingsExW(mi.szDevice, &dm, nullptr, CDS_FULLSCREEN, nullptr) == DISP_CHANGE_SUCCESSFUL;
        mi = WindowMonitorInfo();
    }
    if (s.display_mode == DisplayMode::Windowed) {
        RECT r{0, 0, LONG(out.width), LONG(out.height)};
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        int w = r.right - r.left, h = r.bottom - r.top;
        const RECT& a = mi.rcWork;
        SetWindowLongPtrW(g_hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | visible);
        SetWindowPos(g_hwnd, HWND_NOTOPMOST, a.left + (a.right - a.left - w) / 2, a.top + (a.bottom - a.top - h) / 2, w, h,
                     SWP_FRAMECHANGED);
    } else {
        const RECT& m = mi.rcMonitor;
        SetWindowLongPtrW(g_hwnd, GWL_STYLE, WS_POPUP | visible);
        SetWindowPos(g_hwnd, HWND_NOTOPMOST, m.left, m.top, m.right - m.left, m.bottom - m.top, SWP_FRAMECHANGED);
    }
    RefreshCursor();
}

// local change (SpyHunter port): no mouse cursor over the game in either fullscreen mode. It stays for the settings panel,
// which the mouse works, and while another program is in front
bool CursorHidden() {
    return Get().display_mode != DisplayMode::Windowed && !panel::IsOpen() && GetForegroundWindow() == g_hwnd;
}

// window thread only
void ShowRightCursor() { SetCursor(CursorHidden() ? nullptr : LoadCursorW(nullptr, MAKEINTRESOURCEW(32512))); }  // IDC_ARROW

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    {
        std::lock_guard lock(UiLock());
        if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 1;
    }
    if (intptr_t result = 0; kGame.message && kGame.message(hwnd, msg, wp, lp, &result)) return result;
    switch (msg) {
        case WM_SETCURSOR:
            if (LOWORD(lp) != HTCLIENT) break;  // a windowed game's frame
            ShowRightCursor();
            return TRUE;
        case WM_KEYDOWN:
            if (HIWORD(lp) & KF_REPEAT) return 0;
            if (wp == VK_F3) DumpThreads();
            if (wp == VK_F4 && dsound::g_toggle_capture) dsound::g_toggle_capture();
            return 0;
        case WM_ACTIVATE:
            RefreshCursor();
            if (LOWORD(wp) == WA_INACTIVE) {
                // a changed display mode steps aside for the desktop, minimized, and comes back on return; not while
                // handing over to the next instance, which runs in the same mode
                if (g_mode_changed && !kernel::g_relaunching) {
                    ChangeDisplaySettingsExW(WindowMonitorInfo().szDevice, nullptr, nullptr, 0, nullptr);
                    g_mode_changed = false;
                    ShowWindow(hwnd, SW_MINIMIZE);
                }
            } else if (Get().display_mode == DisplayMode::Fullscreen && Get().width && Get().height && !g_mode_changed &&
                       IsWindowVisible(hwnd) && !g_apply_posted) {
                // once: restoring the window activates it again from inside the apply, and a second apply switched
                // the mode back and forth, after which presents were not taken for a while (the game stood still
                // until the next alt-tab)
                g_apply_posted = true;
                PostMessageW(hwnd, kApplyDisplay, 0, 0);
            }
            break;
        case kApplyDisplay:
            if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
            ApplyNow();
            g_apply_posted = false;
            return 0;
        case kOpenWindow:
            CloseSplash();
            if (wp) ApplyNow();
            ShowWindow(hwnd, SW_SHOW);
            SetForegroundWindow(hwnd);
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
#endif

}  // namespace

#ifdef _WIN32
std::filesystem::path ExeDir() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    return std::filesystem::path(p).parent_path();
}

std::wstring Arg(const wchar_t* name) {
    size_t n = std::wcslen(name);
    for (int i = 1; i < __argc; i++) {
        const wchar_t* a = __wargv[i];
        if (std::wcsncmp(a, name, n) != 0) continue;
        if (a[n] == L'=') return a + n + 1;
        if (!a[n] && i + 1 < __argc) return __wargv[i + 1];
    }
    return {};
}
#else
// window_linux.cpp's event loop: a key press neither ImGui nor the game took, by its Windows virtual-key code
void HostKeyDown(int vk) {
    if (vk == 0x72) DumpThreads();  // F3
}

std::filesystem::path ExeDir() {
    static const std::filesystem::path dir = [] {
        std::error_code ec;
        return std::filesystem::read_symlink("/proc/self/exe", ec).parent_path();
    }();
    return dir;
}

std::string Utf8(const std::wstring& text) {
    std::string out;
    for (wchar_t wc : text) {
        uint32_t c = uint32_t(wc);
        if (c < 0x80) {
            out += char(c);
        } else if (c < 0x800) {
            out += char(0xC0 | (c >> 6));
            out += char(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += char(0xE0 | (c >> 12));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        } else {
            out += char(0xF0 | ((c >> 18) & 7));
            out += char(0x80 | ((c >> 12) & 0x3F));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        }
    }
    return out;
}

// bytes that are no UTF-8 come through as U+FFFD
std::wstring Wide(const std::string& utf8) {
    std::wstring out;
    for (size_t i = 0; i < utf8.size();) {
        uint8_t b = uint8_t(utf8[i++]);
        int more = b < 0x80 ? 0 : (b & 0xE0) == 0xC0 ? 1 : (b & 0xF0) == 0xE0 ? 2 : (b & 0xF8) == 0xF0 ? 3 : -1;
        uint32_t c = more == 0 ? b : more == 1 ? b & 0x1F : more == 2 ? b & 0x0F : b & 0x07;
        for (int k = 0; k < more; k++) {
            if (i >= utf8.size() || (uint8_t(utf8[i]) & 0xC0) != 0x80) {
                more = -1;
                break;
            }
            c = (c << 6) | (uint8_t(utf8[i++]) & 0x3F);
        }
        out += more < 0 ? wchar_t(0xFFFD) : wchar_t(c);
    }
    return out;
}
#endif

#ifdef _WIN32
bool Flag(const wchar_t* name) {
    for (int i = 1; i < __argc; i++)
        if (!std::wcscmp(__wargv[i], name)) return true;
    return false;
}
#else
namespace {

// the command line as the system keeps it, so it is there for whoever asks first
const std::vector<std::wstring>& Arguments() {
    static const std::vector<std::wstring> all = [] {
        std::ifstream f("/proc/self/cmdline", std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(f), {}};
        std::vector<std::wstring> v;
        for (size_t at = 0; at < text.size();) {
            size_t end = std::min(text.find('\0', at), text.size());
            v.push_back(Wide(text.substr(at, end - at)));
            at = end + 1;
        }
        return v;
    }();
    return all;
}

}  // namespace

std::wstring Arg(const wchar_t* name) {
    const std::vector<std::wstring>& v = Arguments();
    std::wstring with_value = std::wstring(name) + L"=";
    for (size_t i = 1; i < v.size(); i++) {
        if (v[i].rfind(with_value, 0) == 0) return v[i].substr(with_value.size());
        if (v[i] == name && i + 1 < v.size()) return v[i + 1];
    }
    return {};
}

bool Flag(const wchar_t* name) {
    const std::vector<std::wstring>& v = Arguments();
    return v.size() > 1 && std::find(v.begin() + 1, v.end(), name) != v.end();
}
#endif

// letters outside the system's code page: the short (8.3) name stands in for the folder's own
std::filesystem::path ArgPath(const std::wstring& given) {
    if (given.empty()) return {};
    std::error_code ec;
#ifdef _WIN32
    std::wstring path = std::filesystem::absolute(given, ec).wstring();
    BOOL lost = FALSE;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, path.c_str(), -1, nullptr, 0, nullptr, &lost);
    if (lost) {
        std::wstring name(32768, L'\0');
        name.resize(GetShortPathNameW(path.c_str(), name.data(), DWORD(name.size())));
        if (!name.empty()) path = name;
    }
    return path;
#else
    return std::filesystem::absolute(Utf8(given), ec);
#endif
}

namespace {

// empty when the game writes beside the executable
const std::filesystem::path& MovedData() {
    static const std::filesystem::path dir = [] {
#ifdef _WIN32
        std::filesystem::path p = Arg(L"--data");
        if (p.empty())
            if (const wchar_t* env = _wgetenv(L"RECOMPLAUNCHER_DATA"); env && *env) p = env;
#else
        std::filesystem::path p = Utf8(Arg(L"--data"));
        if (p.empty())
            if (const char* env = std::getenv("RECOMPLAUNCHER_DATA"); env && *env) p = env;
#endif
        if (p.empty()) return p;
        std::error_code ec;
        std::filesystem::create_directories(p, ec);
#ifdef _WIN32
        return ArgPath(p);
#else
        return std::filesystem::absolute(p, ec);
#endif
    }();
    return dir;
}

}  // namespace

bool DataMoved() { return !MovedData().empty(); }
std::filesystem::path DataDir() { return DataMoved() ? MovedData() : ExeDir(); }
std::filesystem::path CacheDir() { return DataMoved() ? MovedData() / "cache" : ExeDir(); }

#ifdef _WIN32
void Print(const std::wstring& line) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE) return;
    int n = WideCharToMultiByte(CP_UTF8, 0, line.data(), int(line.size()), nullptr, 0, nullptr, nullptr);
    std::string text(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, line.data(), int(line.size()), text.data(), n, nullptr, nullptr);
    text += "\n";
    DWORD written;
    WriteFile(out, text.data(), DWORD(text.size()), &written, nullptr);
}

int Instance() {
    static const int n = [] {
        const wchar_t* p = std::wcsstr(GetCommandLineW(), L"--instance");
        return p ? std::max(0, std::min(8, _wtoi(p + 10))) : 0;
    }();
    return n;
}

void* Window() { return g_hwnd; }

void RefreshCursor() {
    PostMessageW(g_hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(g_hwnd), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
}
#else
void Print(const std::wstring& line) {
    std::string text = Utf8(line) + "\n";
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fflush(stdout);
}

int Instance() {
    static const int n = std::max(0, std::min(8, int(std::wcstol(Arg(L"--instance").c_str(), nullptr, 10))));
    return n;
}

void RefreshCursor() {}  // ui_sdl_linux.cpp looks at each frame whether the cursor shows
#endif

std::recursive_mutex& UiLock() {
    static std::recursive_mutex m;
    return m;
}

#ifdef _WIN32
void ApplyDisplay() { PostMessageW(g_hwnd, kApplyDisplay, 0, 0); }
void OpenGameWindow(bool apply) { SendMessageW(g_hwnd, kOpenWindow, apply, 0); }
#endif

namespace {

#ifdef _WIN32
// the game window's monitor's refresh rate, read again each second (a mode change, a move to another monitor); 0
// when unreadable
uint32_t RefreshRate() {
    static uint32_t rate = 0;
    static ULONGLONG next = 0;
    if (ULONGLONG now = GetTickCount64(); now >= next) {
        next = now + 1000;
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof(mi);
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        rate = GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi) &&
                       EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1
                   ? mode.dmDisplayFrequency
                   : 0;
    }
    return rate;
}
#else
// the main thread reads it at each change of display (window_linux.cpp)
uint32_t RefreshRate() { return DisplayRefresh(); }
#endif

}  // namespace

void Pace(uint32_t blanks) {
    using clock = std::chrono::steady_clock;
    static clock::time_point next = clock::now();
    uint32_t cap = Get().fps_cap;
    if (cap == kFpsCapRefresh) cap = RefreshRate();
    auto now = clock::now();
    // local change (MX Unleashed port): a title that asks for 30 or 20 frames a second steps its world by that
    if (blanks > 1 && (!cap || cap > 60 / blanks)) cap = 60 / blanks;
    if (!cap) {
        next = now;
        return;
    }
    auto period = std::chrono::nanoseconds(1000000000ull / cap);
    next += period;
    if (next < now - period) next = now;
#ifdef _WIN32
    while (clock::now() + std::chrono::milliseconds(2) < next) Sleep(1);
#else
    while (clock::now() + std::chrono::milliseconds(2) < next) std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif
    while (clock::now() < next) std::this_thread::yield();
}

}  // namespace app

#ifdef _WIN32
namespace {

// on the setting's monitor; relaunched, where the previous instance's window was (kernel::Relaunch)
RECT StartRect() {
    RECT r = app::MonitorRect(app::Get().monitor);
    RECT from{};
    const wchar_t* p = std::wcsstr(GetCommandLineW(), L" --window ");
    if (p && swscanf(p + 10, L"%ld,%ld,%ld,%ld", &from.left, &from.top, &from.right, &from.bottom) == 4) r = from;
    return r;
}

// a sound capture dropped on the executable, empty for a normal start
std::filesystem::path DroppedCapture() {
    std::filesystem::path file;
    if (__argc == 2) file = __wargv[1];
    return file.extension() == dsound::kCaptureExtension ? file : std::filesystem::path();
}

int MixDropped(const std::filesystem::path& capture, const app::GameFiles& game) {
    std::filesystem::path mix;
    if (dsound::g_remix) mix = dsound::g_remix(capture, game.xbe);
    std::wstring text = L"The sound capture could not be mixed.";
    if (!mix.empty()) text = L"Saved " + mix.wstring();
    MessageBoxW(nullptr, text.c_str(), app::kGame.short_title, MB_OK);
    return mix.empty();
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    SetUnhandledExceptionFilter(app::WriteCrashDump);
    std::signal(SIGABRT, [](int) { app::WriteCrashDump(nullptr); });
    timeBeginPeriod(1);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    bool prepare = app::Flag(L"--prepare");
    // the log goes to its file alone: a launcher reads what the setup step prints, as UTF-8
    if (prepare) std::freopen("NUL", "w", stderr);
    // one log a session: a relaunch into another image carries on its predecessor's
    bool relaunched = std::wcsstr(GetCommandLineW(), L"--relaunched") != nullptr;
    std::string log = app::kGame.log;
    if (app::Instance() > 1) log += "-" + std::to_string(app::Instance());
    std::filesystem::path capture = DroppedCapture();
    logx::Init((app::DataDir() / "logs").string(), log, relaunched || !capture.empty());
    app::Load();
    if (app::kGame.init) app::kGame.init();
    if (relaunched && !logx::kVerbose) LOGR("Relaunched: %s", IMAGE_XBE);
    else if (capture.empty()) app::LogSystem();

    app::GameFiles game;
    // 2 tells a launcher that named the copy it was the wrong one
    if (!app::FindGame(game)) return prepare || app::Arg(L"--game").empty() ? 1 : 2;
    if (!capture.empty()) return MixDropped(capture, game);
    if (prepare) return app::PrepareGameCodeQuiet(game) ? 0 : 1;
    if (!app::PrepareGameCode(game)) return 1;

    bool splash = app::OpenSplash(), handover = app::StartHandover();

    WNDCLASSEXW wc{sizeof(wc)};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = app::WndProc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = app::kGame.name;
    RegisterClassExW(&wc);
    app::g_monitor = app::Get().monitor;
    RECT start = StartRect();
    app::g_hwnd = CreateWindowExW(0, wc.lpszClassName, app::kGame.title, WS_POPUP, start.left, start.top,
                                  start.right - start.left, start.bottom - start.top, nullptr, nullptr, inst, nullptr);
    // behind a splash the window stays hidden until the game's first frame; handed over, it is set up hidden
    if (handover) {
        app::ApplyNow();
    } else if (!splash) {
        app::ApplyNow();
        ShowWindow(app::g_hwnd, SW_SHOW);
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    ImGui_ImplWin32_Init(app::g_hwnd);

    input::Init();
    if (app::kGame.window) app::kGame.window(app::g_hwnd);
    std::wstring hdd = app::Instance() > 1 ? L"hdd" + std::to_wstring(app::Instance()) : L"hdd";
    if (app::Instance())
        SetWindowTextW(app::g_hwnd, (std::wstring(app::kGame.title) + L" [" + std::to_wstring(app::Instance()) + L"]").c_str());
    if (!kernel::Boot(std::move(game.xbe), IMAGE_XBE, game.dir.string(), (app::DataDir() / hdd).string())) {
        MessageBoxW(app::g_hwnd, L"The game failed to start, see the log in the logs folder.", app::kGame.short_title,
                    MB_ICONERROR);
        return 1;
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (dsound::g_capture) dsound::g_toggle_capture();
    if (app::g_mode_changed) ChangeDisplaySettingsW(nullptr, 0);
    logx::Flush();
    kernel::Shutdown(0);
}
#else
int main(int, char**) {
    app::CatchCrashes();
    // one log a session: a relaunch into another image carries on its predecessor's
    bool relaunched = app::Flag(L"--relaunched");
    bool prepare = app::Flag(L"--prepare");
    // the log goes to its file alone: a launcher reads what the setup step prints
    if (prepare && !std::freopen("/dev/null", "w", stderr)) return 1;
    std::string log = app::kGame.log;
    if (app::Instance() > 1) log += "-" + std::to_string(app::Instance());
    logx::Init((app::DataDir() / "logs").string(), log, relaunched);
    app::Load();
    if (app::kGame.init) app::kGame.init();
    if (relaunched && !logx::kVerbose) LOGR("Relaunched: %s", IMAGE_XBE);
    else app::LogSystem();

    app::GameFiles game;
    // 2 tells a launcher that named the copy it was the wrong one
    if (!app::FindGame(game)) return prepare || app::Arg(L"--game").empty() ? 1 : 2;
    if (prepare) return app::PrepareGameCodeQuiet(game) ? 0 : 1;
    if (!app::PrepareGameCode(game)) return 1;

    bool splash = app::OpenSplash(), handover = app::StartHandover();
    // behind a splash the window stays hidden until the game's first frame; handed over, it is set up hidden
    if (!app::CreateGameWindow(!splash && !handover)) return 1;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    app::UiPlatformInit();

    input::Init();
    if (app::kGame.window) app::kGame.window(app::Window());
    std::string hdd = app::Instance() > 1 ? "hdd" + std::to_string(app::Instance()) : "hdd";
    if (app::Instance())
        app::SetWindowTitle(app::Utf8(app::kGame.title) + " [" + std::to_string(app::Instance()) + "]");
    if (!kernel::Boot(std::move(game.xbe), IMAGE_XBE, game.dir.string(), (app::DataDir() / hdd).string())) {
        app::MessageBox(app::Utf8(app::kGame.short_title), "The game failed to start, see the log in the logs folder.", true);
        return 1;
    }

    app::RunEvents();  // gives the desktop its mode back at its end
    logx::Flush();
    kernel::Shutdown(0);
}
#endif
