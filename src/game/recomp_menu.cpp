// The port's settings in the game's own menus: "Recomp" in Options. Left and right change a row, A steps it on.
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
constexpr uint32_t kLineSetText = 0x50;
constexpr uint32_t kPageList = 0x60;  // of what 0x126B10 fills in: pages, how many, room for how many
constexpr uint32_t kPageSize = 0x28, kPageRows = 0x14, kPageReady = 0x24;
constexpr uint32_t kRowCall = 0x08, kRowShowing = 0x1C, kRowTexts = 0x20, kRowText = 0x24, kRowOpens = 0x28;
constexpr uint32_t kTextSize = 0x40;  // a name in a row, a title or a description

constexpr uint32_t kOptionsId = 7, kOptionsRows = 2, kOptionsMethods = 0x26D9F8, kMethods = 28;
constexpr uint32_t kRecompId = 0x40;  // the first Recomp page; the game's own go up to 0x1A
constexpr uint32_t kNoPage = 0xFFFFFFFF;
constexpr uint32_t kCameraToOptions = 8;  // the move the game's pages under Options go back with
constexpr uint32_t kReturnFalse = 0x131840, kReturnTrue = 0x131800;

struct Row {
    const char* text;
    const char* setting;  // the panel's label, null for a row that opens a page
    int page;             // the page it opens
    const char* about;
};
struct Page {
    int back;  // -1 for Options
    std::vector<Row> rows;
};
// Five rows at most: the game shows five, and nothing says that there are more
const Page kPages[] = {
    {-1,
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
     {{"HDR Output", "HDR OUTPUT", 0, "Used when Windows has HDR turned on."},
      {"Brightness", "HDR BRIGHTNESS", 0, "The display's own levels, or the two below."},
      {"Paper White", "PAPER WHITE", 0, "Brightness of ordinary white."},
      {"Peak Brightness", "PEAK BRIGHTNESS", 0, "Brightness of the strongest lights."}}},
    {0,
     {{"Skip Intro Video", "SKIP INTRO VIDEO", 0, "Goes straight to the title screen at the next start."},
      {"Audio Mode", "AUDIO MODE", 0, "Speakers the sound is mixed for."},
      {"Pause On Focus Loss", "PAUSE ON FOCUS LOSS", 0, "Pauses when another window is in front."}}},
};
constexpr const char* kAboutRecomp = "Widescreen, resolution and other settings of the PC version.";

uint32_t g_methods = 0;  // the Recomp pages' method table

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

// reading the panel's rows asks Windows for its monitors: read again twice a second, or when one was stepped.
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

// Names: "Recomp_Menu" and "Recomp_About" are the row in Options, "Recomp_R12" row 2 of page 1, T its title and
// D its description
std::string TextOf(const std::string& name) {
    if (name == "Recomp_Menu") return "Recomp";
    if (name == "Recomp_About") return kAboutRecomp;
    if (name.size() != 10) return name;
    size_t page = size_t(name[8] - '0'), at = size_t(name[9] - '0');
    if (page >= std::size(kPages) || at >= kPages[page].rows.size()) return name;
    const Row& row = kPages[page].rows[at];
    if (name[7] == 'D') return row.about;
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
    uint32_t back = def.back < 0 ? kOptionsId : kRecompId + uint32_t(def.back);
    CallMethod(ctx, page, kMakePage, {rows, rows, back, kRecompId + uint32_t(index), 1});
    W32(page, g_methods);
    W32(page + kPageReady, 1);
    for (size_t i = 0; i < def.rows.size(); i++) {
        const Row& row = def.rows[i];
        FillRow(ctx, page, i, Name('R', index, i), row.setting ? kNoPage : kRecompId + uint32_t(row.page), row.setting);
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
        FillRow(ctx, page, kOptionsRows, "Recomp_Menu", kRecompId, false);
        CallGuest(ctx, kSetDetails, {page, kOptionsRows, GuestName(0, "Recomp_Menu"), 1, GuestName(1, "Recomp_About")});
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

// 0x123E30 (this: a page; rows, details, page to go back to, its number, texts in a description): room for Recomp in
// Options
X86_EXTERN_FUNC(__imp__sub_00123E30);
X86_FUNC(sub_00123E30) {
    if (R32(ctx.esp + 16) == kOptionsId && R32(ctx.esp + 4) == kOptionsRows) {
        W32(ctx.esp + 4, kOptionsRows + 1);
        W32(ctx.esp + 8, kOptionsRows + 1);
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
    StepRow(ctx, page, R32(ctx.esp + 4), 1);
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
    if (kPages[page].back < 0) {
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
