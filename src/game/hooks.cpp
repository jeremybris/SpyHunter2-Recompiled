// Hooks for default.xbe. A strong definition replaces the recompiled function at that address; [[hook]] entries of
// config/game.toml call functions defined here from the middle of one.
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <SDL3/SDL.h>
#endif

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <string>

#include "app/app.h"
#include "xdk/hle.h"

// ---- Start-up ------------------------------------------------------------------------------------------------------
// XAPI's start code asks the console's DVD drive whether it holds an Xbox disc, a second time and in more detail than
// the runtime answers for (READ DVD STRUCTURE, asked for by bit 0 of the certificate's +0x1D8). There is no such drive
// here, and without a yes the start code gives up before it links D:, T:, U: and Z:. No arguments, 0 is success.
X86_FUNC(sub_000118FD) { kernel::Return(ctx, 0, 0); }

// ---- Intro movies --------------------------------------------------------------------------------------------------
// The start-up state object (ecx) plays midway.bik, angel.bik and intro.bik in turn: +0x24 is the next one, 3 ends it.
// 0x123020 starts the one that is due.
bool g_spy_skip_intro = true;  // settings.toml: skip_intro, all three. The story is also in Extras, Movie Player

X86_EXTERN_FUNC(__imp__sub_00123020);
X86_FUNC(sub_00123020) {
    constexpr uint32_t kNext = 0x24, kDone = 3;
    if (g_spy_skip_intro) kernel::W32(ctx.ecx + kNext, kDone);
    __imp__sub_00123020(ctx, base);
}

// ---- Widescreen ----------------------------------------------------------------------------------------------------
// The game knows no widescreen. Its view (0x14D300: angle, aspect or 0 for the viewport's own, near, far) keeps the
// vertical angle and widens with the aspect, culling included, so a wider aspect there shows more at the sides. Only
// missions are widened: menus, loading screens and movies are 4:3 pictures.
// What is drawn flat is placed on 640x480 and would be stretched with the picture. It is drawn narrower around the
// middle instead, except for what covers the whole width.
bool g_spy_widescreen = true;  // settings.toml: widescreen
static std::atomic<bool> g_mission{false};
static std::atomic<float> g_window_aspect{16.0f / 9.0f};

constexpr float kNarrow = 4.0f / 3.0f, kWidest = 64.0f / 27.0f;

// The window's own shape between 4:3 and 21:9, taken once a frame
void SpyWindowAspect() {
    int width = 0, height = 0;
#ifdef _WIN32
    RECT r{};
    if (GetClientRect(static_cast<HWND>(app::Window()), &r)) width = r.right, height = r.bottom;
#else
    SDL_GetWindowSizeInPixels(static_cast<SDL_Window*>(app::Window()), &width, &height);
#endif
    if (width < 16 || height < 16) return;
    g_window_aspect = std::clamp(float(width) / float(height), kNarrow, kWidest);
}

// any thread: the shape the frame is drawn for (game_info.cpp)
float SpyAspect() { return g_spy_widescreen && g_mission ? g_window_aspect.load() : kNarrow; }
static float Widen() { return SpyAspect() / kNarrow; }

static float RF(uint32_t a) { return std::bit_cast<float>(kernel::R32(a)); }
static void WF(uint32_t a, float v) { kernel::W32(a, std::bit_cast<uint32_t>(v)); }

// The mission's start, with everything loaded, and its end
X86_EXTERN_FUNC(__imp__sub_00017EE0);
X86_FUNC(sub_00017EE0) {
    __imp__sub_00017EE0(ctx, base);
    g_mission = true;
}
X86_EXTERN_FUNC(__imp__sub_00017990);
X86_FUNC(sub_00017990) {
    g_mission = false;
    __imp__sub_00017990(ctx, base);
}

// Two parts of the on-screen display have a view and a rectangle of their own: the radar's arrows (set from 0xDBECA)
// and a turning model (0xD0D15). The rectangle is moved and narrowed like the rest, when such a view is made current.
struct HudView {
    uint32_t view = 0;
    int x = 0, width = 0;
};
static HudView g_hud_views[8];
static HudView* FindHudView(uint32_t view) {
    for (HudView& h : g_hud_views)
        if (h.view == view) return &h;
    return nullptr;
}
// (x, y, width, height, near, far)
X86_EXTERN_FUNC(__imp__sub_0014D530);
X86_FUNC(sub_0014D530) {
    uint32_t from = kernel::R32(ctx.esp), view = ctx.ecx;
    if (HudView* old = FindHudView(view)) *old = {};
    if (from == 0xDBECF || from == 0xD0D1A)
        if (HudView* free = FindHudView(0)) *free = {view, int(kernel::R32(ctx.esp + 4)), int(kernel::R32(ctx.esp + 12))};
    __imp__sub_0014D530(ctx, base);
}

// The view keeps the aspect it was given (+0x180) and hands it back here when its rectangle changes
X86_EXTERN_FUNC(__imp__sub_0014D300);
X86_FUNC(sub_0014D300) {
    uint32_t view = ctx.ecx, arg = ctx.esp + 8;
    float given = RF(arg), k = Widen();
    bool hud = kernel::R32(ctx.esp) == 0xD0CF9 || FindHudView(view);
    if (k > 1.0f && !hud) WF(arg, (given == 0.0f ? RF(view + 0x12C) : given) * k);
    __imp__sub_0014D300(ctx, base);
    WF(view + 0x180, given);
}

// Cutscenes are cut to 16:9 with bars above and below. (aspect): a wide window needs less of them, or none
X86_EXTERN_FUNC(__imp__sub_00087530);
X86_FUNC(sub_00087530) {
    uint32_t arg = ctx.esp + 4;
    WF(arg, std::max(RF(arg) / Widen(), kNarrow));
    __imp__sub_00087530(ctx, base);
}

// The view flat drawing goes through (0x37634C), made once: x runs over the matrix's first column (+8)
X86_EXTERN_FUNC(__imp__sub_0014B130);
X86_FUNC(sub_0014B130) {
    static float column[4], applied = 1.0f;
    static uint32_t known = 0;
    uint32_t view = kernel::R32(ctx.esp + 4), flat = kernel::R32(0x37634C);
    if (view && view == flat) {
        if (known != flat) {
            for (int i = 0; i < 4; ++i) column[i] = RF(flat + 8 + i * 16);
            known = flat;
            applied = 1.0f;
        }
        if (float k = Widen(); k != applied) {
            for (int i = 0; i < 4; ++i) WF(flat + 8 + i * 16, column[i] / k);
            applied = k;
        }
    } else if (const HudView* h = view ? FindHudView(view) : nullptr) {
        float k = Widen();
        kernel::W32(view + 0x164, uint32_t(int(std::lround(320.0f + (h->x - 320.0f) / k))));
        kernel::W32(view + 0x16C, uint32_t(int(std::lround(h->width / k))));
    }
    __imp__sub_0014B130(ctx, base);
}

// The game's four sprite and text routines each end a quad with this call: four vertices of 32 bytes, screen x first,
// then two words. [[hook]] entries in config/game.toml.
void SpyHudQuad(X86Context& ctx, uint8_t*) {
    float k = Widen();
    if (k <= 1.0f) return;
    uint32_t v = kernel::R32(ctx.esp) - 8 - 4 * 32;
    float lo = RF(v), hi = lo;
    for (int i = 1; i < 4; ++i) lo = std::min(lo, RF(v + i * 32)), hi = std::max(hi, RF(v + i * 32));
    if (lo <= 1.0f && hi >= 639.0f) return;
    for (int i = 0; i < 4; ++i) WF(v + i * 32, 320.0f + (RF(v + i * 32) - 320.0f) / k);
}

// The end of a flat shape in the view above, vertices in [0x376720] + 4 up to a pointer kept per vertex format. What
// covers the whole width or one half of it, such as the darkening behind the pause menu, goes on to the sides.
X86_EXTERN_FUNC(__imp__sub_0014E4E0);
X86_FUNC(sub_0014E4E0) {
    float k = Widen();
    if (k > 1.0f && kernel::R32(0x376370) == kernel::R32(0x37634C)) {
        static constexpr struct {
            uint32_t format, end, size;
        } kFormats[] = {{0x142, 0x376710, 24}, {0x152, 0x37673C, 36}, {0x112, 0x37670C, 32},
                        {0x52, 0x376734, 28},  {0x12, 0x376740, 24}};
        constexpr uint32_t kWorld = 0x376540;
        float sx = RF(kWorld), sy = RF(kWorld + 16), at = RF(kWorld + 48);
        for (auto& f : kFormats) {
            if (f.format != kernel::R32(0x376730) || std::fabs(sx) < 1e-6f) continue;
            uint32_t first = kernel::R32(0x376720) + 4, end = kernel::R32(f.end);
            if (end <= first || end - first > 64 * f.size) break;
            auto x = [&](uint32_t v) { return RF(v) * sx + RF(v + 4) * sy + at; };
            float lo = x(first), hi = lo;
            for (uint32_t v = first; v < end; v += f.size) lo = std::min(lo, x(v)), hi = std::max(hi, x(v));
            // the darkening is two halves that meet in the middle
            bool left = lo <= 1.0f && hi >= 319.0f, right = lo <= 321.0f && hi >= 639.0f;
            if (!left && !right) break;
            for (uint32_t v = first; v < end; v += f.size) WF(v, RF(v) + (x(v) - 320.0f) * (k - 1.0f) / sx);
            break;
        }
    }
    __imp__sub_0014E4E0(ctx, base);
}

// (point, &x, &y, matrix): where a place in the world is on the screen, for the markers drawn over it. They are drawn
// narrower like the rest, so the place is moved out by as much.
X86_EXTERN_FUNC(__imp__sub_0014EFB0);
X86_FUNC(sub_0014EFB0) {
    uint32_t x = kernel::R32(ctx.esp + 8);
    __imp__sub_0014EFB0(ctx, base);
    if (float k = Widen(); k > 1.0f) WF(x, 320.0f + (RF(x) - 320.0f) * k);
}

// ---- Cheats --------------------------------------------------------------------------------------------------------
// The game has a code for each, which sets a bit of the level setup's flags: two are entered in the pause menu, the one
// that unlocks in the main menu. What takes damage, ammunition and gadget time asks for the bit, and so does what says
// whether a mission, a piece of equipment or an extra is unlocked; what a save has unlocked stays as it is. Nothing
// clears a bit again until the game is closed.
bool g_spy_invincible = false;     // settings.toml: cheat_invincibility
bool g_spy_infinite_ammo = false;  // settings.toml: cheat_infinite_ammo
bool g_spy_unlock_all = false;     // settings.toml: cheat_unlock_all

constexpr uint32_t kLevelFlags = 0x280554, kUnlockAll = 0x800, kInvincible = 0x80000, kInfiniteAmmo = 0x100000;

static void ApplyCheats() {
    uint32_t was = kernel::R32(kLevelFlags), flags = was & ~(kUnlockAll | kInvincible | kInfiniteAmmo);
    if (g_spy_unlock_all) flags |= kUnlockAll;
    if (g_spy_invincible) flags |= kInvincible;
    if (g_spy_infinite_ammo) flags |= kInfiniteAmmo;
    if (flags != was) {
        kernel::W32(kLevelFlags, flags);
        LOGR("cheats: invincibility %s, infinite ammo %s, unlock all %s", g_spy_invincible ? "on" : "off",
             g_spy_infinite_ammo ? "on" : "off", g_spy_unlock_all ? "on" : "off");
    }
}

// 0x17AF0 (this: the mission), each frame of one, paused or not
X86_EXTERN_FUNC(__imp__sub_00017AF0);
X86_FUNC(sub_00017AF0) {
    ApplyCheats();
    __imp__sub_00017AF0(ctx, base);
}

// Is it unlocked? 0x804A0 (a name, such as Equip_MissileA), 0x817C0 (this: the progress; a mission's number) and
// 0x818E0 (this: the progress; an extra's name)
X86_EXTERN_FUNC(__imp__sub_000804A0);
X86_FUNC(sub_000804A0) {
    ApplyCheats();
    __imp__sub_000804A0(ctx, base);
}
X86_EXTERN_FUNC(__imp__sub_000817C0);
X86_FUNC(sub_000817C0) {
    ApplyCheats();
    __imp__sub_000817C0(ctx, base);
}
X86_EXTERN_FUNC(__imp__sub_000818E0);
X86_FUNC(sub_000818E0) {
    ApplyCheats();
    __imp__sub_000818E0(ctx, base);
}

// What the codes call: they still work, and turn the setting on
X86_EXTERN_FUNC(__imp__sub_000C4E70);
X86_FUNC(sub_000C4E70) {
    __imp__sub_000C4E70(ctx, base);
    LOGR("cheats: invincibility's code entered");
    g_spy_invincible = true;
    app::Save();
}
X86_EXTERN_FUNC(__imp__sub_000C4EC0);
X86_FUNC(sub_000C4EC0) {
    __imp__sub_000C4EC0(ctx, base);
    LOGR("cheats: infinite ammo's code entered");
    g_spy_infinite_ammo = true;
    app::Save();
}
X86_EXTERN_FUNC(__imp__sub_001248F0);
X86_FUNC(sub_001248F0) {
    __imp__sub_001248F0(ctx, base);
    LOGR("cheats: unlock all's code entered");
    g_spy_unlock_all = true;
    app::Save();
}

// ---- Tests: any mission --------------------------------------------------------------------------------------------
// Every way into a mission ends in 0x122310(level, world), which copies both names into the level setup (+8 and +0x48
// of 0x280550). SPY_LEVEL=swamp_mission_2 starts that one in place of the one picked; its world is m2_world. Arctic is
// the only level without a number and has m1_world.
X86_EXTERN_FUNC(__imp__sub_00122310);
X86_FUNC(sub_00122310) {
    constexpr uint32_t kLevel = 0x280558, kWorld = 0x280598;
    __imp__sub_00122310(ctx, base);
    static const char* level = std::getenv("SPY_LEVEL");
    if (!level || !*level) return;
    std::string name = level;
    char last = name.back();
    std::string world = std::string("m") + (last >= '0' && last <= '9' ? last : '1') + "_world";
    auto put = [](uint32_t at, const std::string& s) {
        for (size_t i = 0; i <= s.size() && i < 0x40; ++i) kernel::g_base[at + i] = i < s.size() ? uint8_t(s[i]) : 0;
    };
    put(kLevel, name);
    put(kWorld, world);
}

// SPY_WIN=<seconds> ends each mission as won that long after it begins (tests). lgcMission: +0x48 is its state
// (1 playing, 2 over), +0x4C the next one. The objectives are marked done, and the game does the rest: it checks
// them (0x85C60) and records the progress from them (0x81AF0). An objective: +0 its state (1 failed, 2 done).
X86_EXTERN_FUNC(__imp__sub_00086750);
X86_FUNC(sub_00086750) {
    static const char* after = std::getenv("SPY_WIN");
    static float played = 0;
    if (after) {
        uint32_t mission = ctx.ecx;
        if (kernel::R32(mission + 0x48) != 1) {
            played = 0;
        } else if ((played += RF(0x281CE0)) >= std::atof(after) && kernel::R32(mission + 0x4C) != 2) {
            uint32_t goals = kernel::R32(0x336270);   // +0 the array, +4 (16 bits) how many
            for (uint32_t i = 0, n = kernel::R32(goals + 4) & 0xFFFF; i < n; i++)
                kernel::W32(kernel::R32(kernel::R32(goals) + 4 * i), 2);
            kernel::W32(mission + 0x4C, 2);
        }
    }
    __imp__sub_00086750(ctx, base);
}
