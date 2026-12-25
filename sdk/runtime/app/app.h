#pragma once
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include "app/game_info.h"

// the host side: window, settings
namespace app {

enum class DisplayMode : uint32_t { Fullscreen, Borderless, Windowed };
inline constexpr uint32_t kFpsCapRefresh = 1;  // fps_cap: the monitor's refresh rate

// what draws the frame
enum class Renderer : uint32_t { D3D11, D3D12, Vulkan };
inline const char* RendererName(Renderer r) {
    if (r == Renderer::D3D11) return "Direct3D 11";
    return r == Renderer::Vulkan ? "Vulkan" : "Direct3D 12";
}
Renderer DefaultRenderer();  // Vulkan on Wine and Proton, Direct3D 12 where it runs, else Direct3D 11

struct Settings {
    std::string monitor;  // a Monitor::device, empty for the primary
    DisplayMode display_mode = DisplayMode::Borderless;
    uint32_t width = 0, height = 0;  // 0 is the desktop mode
    uint32_t render_percent = 100;   // of the output height
    uint32_t fps_cap = 60;           // 0 unlimited, kFpsCapRefresh the monitor's refresh rate
    uint32_t colour_blind = 0;       // 0 off, 1 protanopia, 2 deuteranopia, 3 tritanopia
    bool vsync = true;
    bool hdr_output = true;          // HDR10 on a display with Windows HDR on
    uint32_t hdr_paper = 0;          // HDR output's white in nits, 0 Windows' SDR content brightness
    uint32_t hdr_peak = 0;           // its brightest highlights in nits, 0 what the display reports
    uint32_t msaa = 0;               // samples a pixel, 0 off
    uint32_t aniso = 0;              // 0 off
    Renderer renderer = DefaultRenderer();  // one that fails to start, or loses the GPU, gives way to the others
    bool custom_textures = true;     // images in textures\replacement\ beside the exe replace the game's
    bool dump_textures = false;      // each texture once into textures\dumps\ beside the exe
    uint32_t texture_dump_format = 0;  // 0 PNG, 1 DDS
    bool async_shaders = true;         // draws wait for new shaders off the render thread, settings file only
    bool pause_on_focus_loss = true;   // the game and its sound stop while the window is in the background
    uint32_t audio_output = 0;         // audio::kOutputAuto, Stereo, Surround or Mono
    std::string join_ip;                   // co-op: a host past the LAN the system link search also asks
};

Settings& Get();
void Load();
void Save();
void LogSettings();  // every setting, as the settings file has them
void LogSystem();    // the machine and the settings, at a run's start
void ApplyDisplay();  // any thread
struct Mode {
    uint32_t width, height;
};
Mode Desktop();
Mode Output();
Mode CachedOutput();  // Output, cheap enough to ask every frame
struct Monitor {
    std::string device;  // \\.\DISPLAY1
    int number;          // Windows' own number for it
    Mode desktop;
    bool primary;
};
std::vector<Monitor> Monitors();               // the connected ones in number order, never empty
void* FindMonitor(const std::string& device);  // HMONITOR, the primary for empty or an unplugged one
float RenderScale(uint32_t guest_height);
// the output is 3:2 or wider: the console reports a widescreen TV and the frame is shown 16:9, else 4:3 as on a 4:3 TV
bool Widescreen();
// any thread: the shape the frame is shown at, GameInfo::frame_aspect, else the console's 16:9 or 4:3
float FrameAspect();

std::filesystem::path ExeDir();
// local change (SpyHunter port): launcher support. Without --game, --data, --prepare and RECOMPLAUNCHER_DATA everything
// is where and as it was.
// The command line: the value of "--name <value>" or "--name=<value>" (empty without), and whether "--name" is there.
std::wstring Arg(const wchar_t* name);
bool Flag(const wchar_t* name);
std::filesystem::path ArgPath(const std::wstring& given);  // absolute, in a form the runtime's char paths can hold
// Where the game writes its settings, saves, logs and built code: the folder of --data <folder>, or of
// RECOMPLAUNCHER_DATA when a launcher keeps the game's data, else the executable's folder. CacheDir is for what can
// be made again (shaders, the translated code): DataDir()/cache when the data was moved, else the executable's folder.
std::filesystem::path DataDir();
bool DataMoved();
std::filesystem::path CacheDir();
// a line for whoever started the game with its output piped (a launcher's setup step), in UTF-8
void Print(const std::wstring& line);
// the game in assets (game_files.cpp): its folder and this executable's xbe, from the extracted files or a disc
// image (.iso), which it mounts as D:; false after telling the player what is missing
struct GameFiles {
    std::filesystem::path dir;
    std::vector<uint8_t> xbe;
};
bool FindGame(GameFiles& game);
std::string Sha1(const std::vector<uint8_t>& data);  // lower case hex
// the recompiled code, <exe>.dll, built from the game in assets when missing or out of date (game_code.cpp) and
// loaded; false after telling the player why the game cannot start, or when they chose not to start it yet
bool PrepareGameCode(const GameFiles& game);
// the same with no window, for --prepare: prints "progress <0 to 1> <text>" lines and, last, why it failed
bool PrepareGameCodeQuiet(const GameFiles& game);
int Instance();  // --instance N on the command line, 0 without: a second copy on this PC for system link tests
void* Window();  // HWND; on Linux the SDL_Window*
#ifndef _WIN32
// Linux: Dear ImGui's platform side over SDL3 (app/ui_sdl_linux.cpp), where Windows has imgui_impl_win32.
// The window thread gives it each SDL_Event (true: ImGui wants it kept from the game), the renderer starts its frame
// with UiPlatformNewFrame in place of ImGui_ImplWin32_NewFrame. All under UiLock.
void UiPlatformInit();                     // after ImGui::CreateContext and the window
bool UiPlatformEvent(const void* sdl_event);
void UiPlatformNewFrame();
// GameInfo::message on Linux gets key presses in Windows' terms, so a game's hooks read the same on both: msg
// kMsgKeyDown or kMsgKeyUp (WM_KEYDOWN, WM_KEYUP) with wp the Windows virtual-key code (VK_F1 0x70, letters and
// digits their upper case ASCII, VK_ESCAPE 0x1B ...) and bit 30 of lp a held key's repeat, F10 as the system key it is
// there, and kMsgClose (WM_CLOSE) when the window is asked to close.
inline constexpr uint32_t kMsgClose = 0x0010, kMsgKeyDown = 0x0100, kMsgKeyUp = 0x0101, kMsgSysKeyDown = 0x0104,
                          kMsgSysKeyUp = 0x0105;
bool KeyHeld(int windows_vk);              // the key is down and the game window has the keyboard (GetAsyncKeyState)
bool WindowInBackground();                 // any thread: shown before, and now without the focus or minimized
std::vector<Mode> DisplayModes(const std::string& device);  // any thread: a Monitor's modes, as SDL lists them
void RequestClose();                       // any thread: as the window's close button
// a message box with OK (yes_no false) or Yes and No; true for OK or Yes. Any thread, with or without a window.
bool MessageBox(const std::string& title, const std::string& text, bool error = false, bool yes_no = false);
// GameInfo's wide texts and the command line as UTF-8 and back (main.cpp); wchar_t is UTF-32 here
std::string Utf8(const std::wstring& text);
std::wstring Wide(const std::string& utf8);
#endif
void RefreshCursor();  // any thread: hides or shows the mouse cursor now, not at its next move
// boot splash: GameInfo::splash .bmp or .png beside the exe, up before the game window
bool OpenSplash();        // window thread, at launch; false without one, and the game window opens at once
void SplashFirstFrame();  // the game's first Swap: waits out the splash's minimum, then opens the game window
void CloseSplash();       // window thread
void OpenGameWindow(bool apply = true);  // any thread but the window thread's; returns once the window is up
// relaunched: the previous instance keeps its window up until this one has shown its first frames (handover.cpp)
bool StartHandover();   // window thread, at launch; true: the game window starts hidden
bool HandingOver();
void FinishHandover();  // any thread but the window thread's: opens the game window, lets the old instance go

// held around ImGui: the window thread's messages and the renderer's frame
std::recursive_mutex& UiLock();

// sleeps out the rest of the frame for the fps cap
// local change (MX Unleashed port): blanks, the vertical blanks at 60 Hz the title asks each swap to last; two or more
// hold whatever the cap is
void Pace(uint32_t blanks = 1);
void WaitForFocus();  // the title's thread, before a present: pause_on_focus_loss

}  // namespace app
