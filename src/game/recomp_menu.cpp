// What the port adds to the game's own menus: "Recomp" in Options with its settings (left and right change a row, A
// steps it on), "Cheat Codes" there with the game's cheats, and "Quit Game" in the main menu (the X button) and in the
// pause menu (a row), which asks first.
//
// The front end builds its pages in 0x126B10 into a list; one goes to another by number. A page (0x123E30 makes it)
// has rows (0x38 bytes: texts and which of them is shown, what A calls, the page A opens) and for each row the title
// and description shown below. The Recomp pages are made the same way, with the Options page's methods and the
// Controller page's for left and right. Where those need to do something else for a Recomp page they are replaced
// here, and tell it by its method table.
//
// Every text in a page is a name the game looks up in its language file (0x7D330). Recomp's names begin with "Recomp_"
// and get their text here, a row's with its value. Label and value are those of the F10 panel, which is also what
// steps them, so both always agree.
//
// The pause menu is code of its own, see the end of this file.
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/panel.h"
#include "xdk/hle.h"

namespace {

using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

constexpr uint32_t kFrontEnd = 0x36EA40, kFrontEndMenu = 0xB0, kFrontEndCamera = 0xB8;
constexpr uint32_t kAlloc = 0xB1EE0, kGrowList = 0x35D30, kMakePage = 0x123E30, kMakeTexts = 0x1224A0;
constexpr uint32_t kSetDetails = 0x1237C0, kMoveCamera = 0x128DD0;
constexpr uint32_t kMenuLines = 0x1A8, kMenuFirst = 0x1EC, kRowsShown = 5;  // what shows the rows: lines, first row
constexpr uint32_t kMenuPage = 0x1D4;                                       // and the page they are of
constexpr uint32_t kButtonX = 10;                                           // the game's number for it
constexpr uint32_t kLineSetText = 0x50;
constexpr uint32_t kPageList = 0x60;  // of what 0x126B10 fills in: pages, how many, room for how many
constexpr uint32_t kPageSize = 0x28, kPageRows = 0x14, kPageReady = 0x24;
constexpr uint32_t kRowCall = 0x08, kRowShowing = 0x1C, kRowTexts = 0x20, kRowText = 0x24, kRowOpens = 0x28;
constexpr uint32_t kTextSize = 0x40;  // a name in a row, a title or a description

constexpr uint32_t kOptionsId = 7, kOptionsRows = 2, kOptionsMethods = 0x26D9F8, kMethods = 28;
constexpr uint32_t kRecompId = 0x40;  // the first Recomp page; the game's own go up to 0x1A
constexpr uint32_t kMainMenuId = 5, kNoPage = 0xFFFFFFFF;
constexpr uint32_t kCameraToOptions = 8;  // the move the game's pages under Options go back with
constexpr uint32_t kReturnFalse = 0x131840, kReturnTrue = 0x131800;

constexpr int kToOptions = -1, kToMainMenu = -2, kQuits = -3;  // for a page's number in kPages
constexpr int kQuitPage = 5, kCheatPage = 6;
struct Row {
    const char* text;
    const char* setting;  // the panel's label, null for a row that opens a page
    int page;             // the page it opens, or kQuits
    const char* about;
};
struct Page {
    int back;
    std::vector<Row> rows;
    const char* title = nullptr;  // null for the selected row's text
};
// Five rows at most: the game shows five, and nothing says that there are more
#ifdef _WIN32
constexpr const char* kAboutHdr = "Used when Windows has HDR turned on.";
#else
constexpr const char* kAboutHdr = "Used when the desktop has HDR turned on.";
#endif
const Page kPages[] = {
    {kToOptions,
     {{"Widescreen", "WIDESCREEN", 0, "Missions fill the window and show more at the sides."},
      {"Resolution", "RESOLUTION", 0, "Size of the picture, or of the window."},
      {"Display Mode", "DISPLAY MODE", 0, "Fullscreen, borderless or in a window."},
      {"More Graphics", nullptr, 1, "Image quality, HDR, renderer and monitor."},
      {"General", nullptr, 4, "Intro videos and sound output."}}},
    {0,
     {{"Render Resolution", "RENDER RESOLUTION", 0, "How finely the game is drawn, compared to the resolution."},
      {"Anti-Aliasing", "MSAA", 0, "Smooths jagged edges."},
      {"Anisotropic Filtering", "ANISOTROPIC FILTERING", 0, "Keeps roads sharp in the distance."},
      {"Vertical Sync", "VERTICAL SYNC", 0, "Shows whole pictures only, without tearing."},
      {"Advanced", nullptr, 2, "HDR, renderer, monitor and more."}}},
    {1,
     {{"HDR", nullptr, 3, "Output and brightness for HDR displays."},
      {"Renderer", "RENDERER", 0, "What the game is drawn with."},
      {"Monitor", "MONITOR", 0, "The display the game is shown on."},
      {"Color Blind Mode", "COLOUR BLIND MODE", 0, "Shifts colors that are hard to tell apart."},
      {"Texture Replacement", "TEXTURE REPLACEMENT", 0, "Uses your own textures, if there are any."}}},
    {2,
     {{"HDR Output", "HDR OUTPUT", 0, kAboutHdr},
      {"Brightness", "HDR BRIGHTNESS", 0, "The display's own levels, or the two below."},
      {"Paper White", "PAPER WHITE", 0, "Brightness of ordinary white."},
      {"Peak Brightness", "PEAK BRIGHTNESS", 0, "Brightness of the strongest lights."}}},
    {0,
     {{"Skip Intro Video", "SKIP INTRO VIDEO", 0, "Goes straight to the title screen at the next start."},
      {"Audio Mode", "AUDIO MODE", 0, "Speakers the sound is mixed for."},
      {"Pause On Focus Loss", "PAUSE ON FOCUS LOSS", 0, "Pauses when another window is in front."}}},
    {kToMainMenu,
     {{"No", nullptr, kToMainMenu, "Back to the main menu."}, {"Yes", nullptr, kQuits, "Close the game."}},
     "Quit Game?"},
    {kToOptions,
     {{"Invincibility", "INVINCIBILITY", 0, "Your vehicle takes no damage."},
      {"Infinite Ammo", "INFINITE AMMO", 0, "Weapons never run out."},
      {"Unlock All", "UNLOCK ALL", 0, "Opens every mission, weapon and extra."}}},
};
constexpr const char* kAboutRecomp = "Widescreen, resolution and other settings of the PC version.";
constexpr const char* kAboutCheats = "Turns the game's cheats on and off, without entering their codes.";

uint32_t g_methods = 0;  // the Recomp pages' method table

uint32_t PageId(int index) {
    if (index == kQuits) return kNoPage;
    if (index == kToMainMenu) return kMainMenuId;
    return index == kToOptions ? kOptionsId : kRecompId + uint32_t(index);
}

// as the window's close button does
void Quit() {
    LOGR("recomp: quit game");
#ifdef _WIN32
    PostMessageW(static_cast<HWND>(app::Window()), WM_CLOSE, 0, 0);
#else
    app::RequestClose();
#endif
}

// a Recomp page's number in kPages, -1 for any other page
int PageIndex(uint32_t page) {
    if (!g_methods || R32(page) != g_methods) return -1;
    return int(R32(page + 4) - kRecompId);
}

// the panel's capitals as the game writes its menus: "BORDERLESS" as "Borderless", "DIRECTX 12" as "DirectX 12".
// "100% (1600x1200)" without what is in brackets, for which the row has no room
std::string Cased(const std::string& value) {
    std::string s = value.substr(0, value.find("% (") == std::string::npos ? value.size() : value.find('%') + 1);
    if (s.ends_with(" NITS")) return s.substr(0, s.size() - 4) + "nits";
    if (s.starts_with("DIRECTX")) return "DirectX" + s.substr(7);
    std::string out = s;
    for (size_t i = 1; i < out.size(); i++)
        if (std::isalpha(uint8_t(out[i - 1]))) out[i] = char(std::tolower(uint8_t(out[i])));
    return out;
}

// reading the panel's rows asks the system for its monitors: read again twice a second, or when one was stepped.
// All of this is on the game's thread
struct Values {
    std::vector<app::panel::MenuRow> rows;
    std::chrono::steady_clock::time_point read;
} g_values;

// true if any value is another than before
bool ReadValues(bool now) {
    auto time = std::chrono::steady_clock::now();
    if (!now && !g_values.rows.empty() && time - g_values.read < std::chrono::milliseconds(500)) return false;
    std::vector<app::panel::MenuRow> rows = app::panel::SettingsRows();
    bool same = std::equal(rows.begin(), rows.end(), g_values.rows.begin(), g_values.rows.end(),
                           [](const auto& a, const auto& b) { return a.label == b.label && a.value == b.value; });
    g_values = {std::move(rows), time};
    return !same;
}

std::string Value(const std::string& setting) {
    ReadValues(false);
    for (const app::panel::MenuRow& row : g_values.rows)
        if (row.label == setting) return Cased(row.value);
    return "";
}

// Names: "Recomp_Menu" and "Recomp_About" are the row in Options, "Recomp_Cheats" and "Recomp_CheatsAbout" the one
// after it, "Recomp_R12" row 2 of page 1, T its title and D its description
std::string TextOf(const std::string& name) {
    if (name == "Recomp_Quit") return "Quit Game";
    if (name == "Recomp_QuitX") return "X  Quit Game";
    if (name == "Recomp_QuitAsk") return "Quit the game? Progress in this mission will be lost.";
    if (name == "Recomp_Menu") return "Recomp";
    if (name == "Recomp_About") return kAboutRecomp;
    if (name == "Recomp_Cheats") return "Cheat Codes";
    if (name == "Recomp_CheatsAbout") return kAboutCheats;
    if (name.size() != 10) return name;
    size_t page = size_t(name[8] - '0'), at = size_t(name[9] - '0');
    if (page >= std::size(kPages) || at >= kPages[page].rows.size()) return name;
    const Row& row = kPages[page].rows[at];
    if (name[7] == 'D') return row.about;
    if (name[7] == 'T' && kPages[page].title) return kPages[page].title;
    if (name[7] == 'T' || !row.setting) return row.text;
    return std::string(row.text) + ": " + Value(row.setting);
}

std::string Name(char kind, int page, size_t row) {
    char name[16];
    std::snprintf(name, sizeof(name), "Recomp_%c%d%d", kind, page, int(row));
    return name;
}

// a name the game can read, copied by what it is passed to
uint32_t GuestName(int slot, const std::string& name) {
    static const uint32_t block = mem::AllocSystem(2 * kTextSize);
    uint32_t at = block + uint32_t(slot) * kTextSize;
    std::memcpy(kernel::HostPtr(at), name.c_str(), name.size() + 1);
    return at;
}

uint32_t CallMethod(X86Context& ctx, uint32_t self, uint32_t fn, std::initializer_list<uint32_t> args) {
    ctx.ecx = self;
    return CallGuest(ctx, fn, args);
}

// A choice has its text three times and shows the middle one, which puts an arrow on either side of it
void FillRow(X86Context& ctx, uint32_t page, size_t at, const std::string& name, uint32_t opens, bool choice) {
    uint32_t row = R32(R32(page + kPageRows) + uint32_t(at) * 4), texts = choice ? 3 : 1;
    CallMethod(ctx, row, kMakeTexts, {texts, 1});
    for (uint32_t i = 0; i < texts; i++)
        std::memcpy(kernel::HostPtr(R32(R32(row + kRowTexts) + i * 4)), name.c_str(), name.size() + 1);
    W32(row + kRowOpens, opens);
    if (!choice) return;
    W32(row + kRowShowing, 2);
    W32(row + kRowText, 1);
    W32(row + kRowCall, kReturnFalse);  // A: stay on this page
}

// makes a text (or a picture) show what has this name
void ShowText(X86Context& ctx, uint32_t text, const std::string& name) {
    constexpr uint32_t kSetText = 0x48, kShown = 0x0C;
    CallMethod(ctx, text, R32(R32(text) + kSetText), {GuestName(0, name), 1});
    W32(text + kShown, R32(text + kShown) | 1);
}

void MakeMethods() {
    if (g_methods) return;
    uint32_t methods = mem::AllocSystem(kMethods * 4);
    std::memcpy(kernel::HostPtr(methods), kernel::HostPtr(kOptionsMethods), kMethods * 4);
    W32(methods + 0x20, 0x1252D0);     // opened: takes input at once
    W32(methods + 0x2C, 0x124E00);     // back
    W32(methods + 0x38, 0x124CE0);     // left
    W32(methods + 0x3C, 0x124D10);     // right
    W32(methods + 0x60, kReturnTrue);  // a row that opened nothing can be chosen again
    g_methods = methods;
}

void AddPage(X86Context& ctx, uint32_t menus, int index) {
    const Page& def = kPages[index];
    uint32_t rows = uint32_t(def.rows.size());
    uint32_t page = CallGuest(ctx, kAlloc, {kPageSize});
    CallMethod(ctx, page, kMakePage, {rows, rows, PageId(def.back), PageId(index), 1});
    W32(page, g_methods);
    W32(page + kPageReady, 1);
    for (size_t i = 0; i < def.rows.size(); i++) {
        const Row& row = def.rows[i];
        FillRow(ctx, page, i, Name('R', index, i), row.setting ? kNoPage : PageId(row.page), row.setting);
        CallGuest(ctx, kSetDetails, {page, uint32_t(i), GuestName(0, Name('T', index, i)), 1, GuestName(1, Name('D', index, i))});
    }
    uint32_t list = menus + kPageList, counts = R32(list + 4), count = counts & 0xFFFF;
    if (count == counts >> 16) CallMethod(ctx, list, kGrowList, {count + 8});
    W32(R32(list) + count * 4, page);
    W32(list + 4, R32(list + 4) + 1);
}

void AddToOptions(X86Context& ctx, uint32_t menus) {
    uint32_t list = menus + kPageList, count = R32(list + 4) & 0xFFFF;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t page = R32(R32(list) + i * 4);
        if (R32(page + 4) != kOptionsId) continue;
        auto add = [&](uint32_t row, const char* name, const char* about, int opens) {
            FillRow(ctx, page, row, name, PageId(opens), false);
            CallGuest(ctx, kSetDetails, {page, row, GuestName(0, name), 1, GuestName(1, about)});
        };
        add(kOptionsRows, "Recomp_Menu", "Recomp_About", 0);
        add(kOptionsRows + 1, "Recomp_Cheats", "Recomp_CheatsAbout", kCheatPage);
    }
}

// The rows on screen again, for their values. The game's own (0x129990) wants a page of at least five
void RedrawRows(X86Context& ctx, int page) {
    uint32_t menu = R32(R32(kFrontEnd) + kFrontEndMenu), first = R32(menu + kMenuFirst);
    for (uint32_t i = 0; i < kRowsShown && first + i < kPages[page].rows.size(); i++) {
        uint32_t line = R32(R32(menu + kMenuLines) + i * 4);
        CallMethod(ctx, line, R32(R32(line) + kLineSetText), {GuestName(0, Name('R', page, first + i))});
    }
}

void StepRow(X86Context& ctx, int page, uint32_t at, int step) {
    if (at >= kPages[page].rows.size()) return;
    const char* setting = kPages[page].rows[at].setting;
    if (!setting) return;
    app::panel::StepSettingsRow(setting, step);
    ReadValues(true);
    LOGR("recomp: %s is now %s", setting, Value(setting).c_str());
    RedrawRows(ctx, page);  // another row's value can depend on it
}

}  // namespace

// 0x123E30 (this: a page; rows, details, page to go back to, its number, texts in a description): room for Recomp
// and Cheat Codes in Options
X86_EXTERN_FUNC(__imp__sub_00123E30);
X86_FUNC(sub_00123E30) {
    if (R32(ctx.esp + 16) == kOptionsId && R32(ctx.esp + 4) == kOptionsRows) {
        W32(ctx.esp + 4, kOptionsRows + 2);
        W32(ctx.esp + 8, kOptionsRows + 2);
    }
    __imp__sub_00123E30(ctx, base);
}

// 0x126B10 (this: the front end's menus) makes every page
X86_EXTERN_FUNC(__imp__sub_00126B10);
X86_FUNC(sub_00126B10) {
    uint32_t menus = ctx.ecx;
    __imp__sub_00126B10(ctx, base);
    X86Context after = ctx;
    MakeMethods();
    AddToOptions(ctx, menus);
    for (int i = 0; i < int(std::size(kPages)); i++) AddPage(ctx, menus, i);
    ctx = after;
}

// 0x7D330 (this: the language file; name): its text, whose characters are at +8
X86_EXTERN_FUNC(__imp__sub_0007D330);
X86_FUNC(sub_0007D330) {
    constexpr char kPrefix[] = "Recomp_";
    constexpr uint32_t kEntry = 0x18, kLongest = 128;
    uint32_t name = R32(ctx.esp + 4);
    if (!name || std::memcmp(kernel::HostPtr(name), kPrefix, sizeof(kPrefix) - 1)) {
        __imp__sub_0007D330(ctx, base);
        return;
    }
    static std::map<std::string, uint32_t> entries;  // kept: what shows a text holds on to its characters
    std::string key = kernel::ReadCString(name, kTextSize), text = TextOf(key);
    uint32_t& entry = entries[key];
    if (!entry) {
        entry = mem::AllocSystem(kEntry + kLongest * 2);
        W32(entry + 0x00, 0);
        W32(entry + 0x04, 0);
        W32(entry + 0x08, entry + kEntry);
        W32(entry + 0x0C, 0x3F800000);
        W32(entry + 0x10, 0x3F800000);
        W32(entry + 0x14, 0x00010000);
    }
    size_t size = std::min<size_t>(text.size(), kLongest - 1);
    uint8_t* to = static_cast<uint8_t*>(kernel::HostPtr(entry + kEntry));
    for (size_t i = 0; i <= size; i++) {
        to[i * 2] = i < size ? uint8_t(text[i]) : 0;
        to[i * 2 + 1] = 0;
    }
    kernel::Return(ctx, entry, 1);
}

// 0x1252B0 (this: a page; the selected row), each frame: the values, which the F10 panel changes too
X86_EXTERN_FUNC(__imp__sub_001252B0);
X86_FUNC(sub_001252B0) {
    int page = PageIndex(ctx.ecx);
    if (page >= 0 && ReadValues(false)) {
        X86Context before = ctx;
        RedrawRows(ctx, page);
        ctx = before;
    }
    __imp__sub_001252B0(ctx, base);
}

// 0x124E40 (this: a page; the row): A. The game's moves the camera to a page under Options
X86_EXTERN_FUNC(__imp__sub_00124E40);
X86_FUNC(sub_00124E40) {
    int page = PageIndex(ctx.ecx);
    if (page < 0) {
        __imp__sub_00124E40(ctx, base);
        return;
    }
    X86Context before = ctx;
    uint32_t at = R32(ctx.esp + 4);
    if (at < kPages[page].rows.size() && kPages[page].rows[at].page == kQuits) Quit();
    else StepRow(ctx, page, at, 1);
    ctx = before;
    kernel::Return(ctx, 0, 1);
}

// 0x124E00 (this: a page): B. Between Recomp's pages the camera stays where it is
X86_EXTERN_FUNC(__imp__sub_00124E00);
X86_FUNC(sub_00124E00) {
    uint32_t self = ctx.ecx;
    int page = PageIndex(self);
    if (page < 0) {
        __imp__sub_00124E00(ctx, base);
        return;
    }
    if (kPages[page].back == kToOptions) {
        X86Context before = ctx;
        W32(self + kPageReady, R32(self + kPageReady) & ~0xFFu);  // 0x1252B0 sets it when the camera is there
        CallMethod(ctx, R32(R32(kFrontEnd) + kFrontEndCamera), kMoveCamera, {kCameraToOptions});
        ctx = before;
    }
    kernel::Return(ctx, 0, 0);
}

// 0x124CE0 and 0x124D10 (this: a page; the row): left and right
X86_EXTERN_FUNC(__imp__sub_00124CE0);
X86_FUNC(sub_00124CE0) {
    int page = PageIndex(ctx.ecx);
    if (page < 0) {
        __imp__sub_00124CE0(ctx, base);
        return;
    }
    X86Context before = ctx;
    StepRow(ctx, page, R32(ctx.esp + 4), -1);
    ctx = before;
    kernel::Return(ctx, 0, 1);
}

X86_EXTERN_FUNC(__imp__sub_00124D10);
X86_FUNC(sub_00124D10) {
    int page = PageIndex(ctx.ecx);
    if (page < 0) {
        __imp__sub_00124D10(ctx, base);
        return;
    }
    X86Context before = ctx;
    StepRow(ctx, page, R32(ctx.esp + 4), 1);
    ctx = before;
    kernel::Return(ctx, 0, 1);
}

// The main menu's box shows five rows and has five, so Quit Game is a button there: X, named in the bar below between
// Accept and Back.

// 0x12CA00 (this: the bar; which buttons it names) is called when a page opens
X86_EXTERN_FUNC(__imp__sub_0012CA00);
X86_FUNC(sub_0012CA00) {
    constexpr uint32_t kMiddleText = 0x3C;
    uint32_t bar = ctx.ecx;
    __imp__sub_0012CA00(ctx, base);
    uint32_t menu = R32(R32(kFrontEnd) + kFrontEndMenu), page = menu ? R32(menu + kMenuPage) : 0;
    if (!page || R32(page + 4) != kMainMenuId) return;
    X86Context after = ctx;
    ShowText(ctx, R32(bar + kMiddleText), "Recomp_QuitX");
    ctx = after;
}

// 0x122660 (this: the main menu; the selected row), each frame
X86_EXTERN_FUNC(__imp__sub_00122660);
X86_FUNC(sub_00122660) {
    constexpr uint32_t kTakesInput = 0x373E71, kCameraStill = 0x11FEB0, kPressed = 0x1CED0, kGoToPage = 0x120600;
    constexpr uint32_t kFrontEndPad = 0x3C, kFrontEndLeaving = 0x34, kPageTakesInput = 0x58, kPageLeft = 0x28;
    uint32_t page = ctx.ecx;
    __imp__sub_00122660(ctx, base);
    X86Context after = ctx;
    uint32_t front = R32(kFrontEnd);
    // what the menu itself asks for before it looks at a button (0x12A240)
    if (CallMethod(ctx, R32(front + kFrontEndPad), kPressed, {kButtonX}) & 0xFF && R32(kTakesInput) & 0xFF &&
        !(R32(front + kFrontEndLeaving) & 0xFF) && CallMethod(ctx, front, kCameraStill, {}) & 0xFF &&
        CallMethod(ctx, page, R32(R32(page) + kPageTakesInput), {}) & 0xFF) {
        CallMethod(ctx, page, R32(R32(page) + kPageLeft), {});
        CallMethod(ctx, front, kGoToPage, {PageId(kQuitPage)});
    }
    ctx = after;
}

// The pause menu (0xD1B70 makes it) has pages too, by place in a list: how many rows, an array of them, the selected
// one. Every page shows the same four row texts, Audio all of them. Resume, Restart and Exit are the rows of three
// pages: the missions', Spy Hunt's and one for a mode that nothing was seen to start. Quit Game becomes their fourth,
// and asks with the page that Exit asks with.
namespace {

constexpr uint32_t kPauseSelected = 0x0C, kPauseRows = 0x10, kPauseMenu = 0x18;
constexpr uint32_t kPauseMenuFocus = 0x17C, kPauseMenuFourth = 0x1AC;
constexpr uint32_t kPauseOpen = 0xD1780, kExitPage = 6, kExitQuestion = 0x20;
constexpr uint32_t kQuitRow = 3;
bool g_quitting = false;  // Exit's question is asked for Quit Game; on the game's thread

// the constructor of a page with three rows (this: the page; rows, title, the pause menu)
void MakePausePage(X86Context& ctx, uint8_t* base, void (*make)(X86Context&, uint8_t*)) {
    uint32_t page = ctx.ecx, menu = R32(ctx.esp + 12);
    W32(ctx.esp + 4, kQuitRow + 1);
    make(ctx, base);
    W32(R32(page + kPauseRows) + kQuitRow * 4, R32(menu + kPauseMenuFourth));
}

// shows the page (this)
void ShowPausePage(X86Context& ctx, uint8_t* base, void (*show)(X86Context&, uint8_t*)) {
    constexpr uint32_t kFlags = 0x24, kSkipped = 2, kShown = 0x0C;
    uint32_t page = ctx.ecx;
    show(ctx, base);
    X86Context after = ctx;
    uint32_t row = R32(R32(page + kPauseRows) + kQuitRow * 4);
    CallMethod(ctx, row, R32(R32(row) + kLineSetText), {GuestName(0, "Recomp_Quit")});
    W32(row + kFlags, R32(row + kFlags) & ~kSkipped);
    W32(row + kShown, R32(row + kShown) | 1);
    ctx = after;
}

}  // namespace

X86_EXTERN_FUNC(__imp__sub_000CEB60);
X86_FUNC(sub_000CEB60) { MakePausePage(ctx, base, __imp__sub_000CEB60); }
X86_EXTERN_FUNC(__imp__sub_000D9200);
X86_FUNC(sub_000D9200) { MakePausePage(ctx, base, __imp__sub_000D9200); }
X86_EXTERN_FUNC(__imp__sub_000D9300);
X86_FUNC(sub_000D9300) { MakePausePage(ctx, base, __imp__sub_000D9300); }

X86_EXTERN_FUNC(__imp__sub_000CF270);
X86_FUNC(sub_000CF270) { ShowPausePage(ctx, base, __imp__sub_000CF270); }
X86_EXTERN_FUNC(__imp__sub_000D8E20);
X86_FUNC(sub_000D8E20) { ShowPausePage(ctx, base, __imp__sub_000D8E20); }
X86_EXTERN_FUNC(__imp__sub_000D8F50);
X86_FUNC(sub_000D8F50) { ShowPausePage(ctx, base, __imp__sub_000D8F50); }

// 0xD88E0 (this: one of the three pages): A
X86_EXTERN_FUNC(__imp__sub_000D88E0);
X86_FUNC(sub_000D88E0) {
    uint32_t page = ctx.ecx, menu = R32(page + kPauseMenu);
    if (R32(menu + kPauseMenuFocus) != kQuitRow) {
        __imp__sub_000D88E0(ctx, base);
        return;
    }
    X86Context before = ctx;
    W32(page + kPauseSelected, kQuitRow);
    g_quitting = true;
    CallMethod(ctx, menu, kPauseOpen, {kExitPage});
    ctx = before;
    kernel::Return(ctx, 0, 0);
}

// Exit's question (this: its page; rows No and Yes): 0xCF690 shows it, 0xCEE00 is A, 0xCEDE0 hides it
X86_EXTERN_FUNC(__imp__sub_000CF690);
X86_FUNC(sub_000CF690) {
    X86Context before = ctx;
    uint32_t page = ctx.ecx;
    if (g_quitting) W32(page + kPauseSelected, 0);
    ShowText(ctx, R32(page + kExitQuestion), g_quitting ? "Recomp_QuitAsk" : "Exit_Confirm_Xbox");
    ctx = before;
    __imp__sub_000CF690(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_000CEE00);
X86_FUNC(sub_000CEE00) {
    if (!g_quitting || R32(R32(ctx.ecx + kPauseMenu) + kPauseMenuFocus) != 1) {
        __imp__sub_000CEE00(ctx, base);
        return;
    }
    Quit();
    kernel::Return(ctx, 0, 0);
}

X86_EXTERN_FUNC(__imp__sub_000CEDE0);
X86_FUNC(sub_000CEDE0) {
    g_quitting = false;
    __imp__sub_000CEDE0(ctx, base);
}
