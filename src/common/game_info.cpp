#include "app/app.h"
#include "app/panel.h"

void SpyPadInput(int port, input::Pad& pad);  // pad_input.cpp

// src/game/hooks.cpp
extern bool g_spy_skip_intro;
extern bool g_spy_widescreen;
extern bool g_spy_invincible;
extern bool g_spy_infinite_ammo;
extern bool g_spy_unlock_all;
float SpyAspect();
void SpyWindowAspect();

// on F10
static void Toggle(const char* label, bool& flag) {
    if (!app::panel::OptionRow(label, flag ? "ON" : "OFF")) return;
    flag = !flag;
    app::Save();
}
static void SpyInit() {
    app::panel::AddRows({"PAUSE ON FOCUS LOSS", [] {
        Toggle("WIDESCREEN", g_spy_widescreen);
        Toggle("SKIP INTRO VIDEO", g_spy_skip_intro);
    }, [] {
        g_spy_widescreen = true;
        g_spy_skip_intro = true;
    }});
    app::panel::AddRows({"AUDIO MODE", [] {
        app::panel::Section("CHEATS");
        Toggle("INVINCIBILITY", g_spy_invincible);
        Toggle("INFINITE AMMO", g_spy_infinite_ammo);
        Toggle("UNLOCK ALL", g_spy_unlock_all);
    }, [] {
        g_spy_invincible = false;
        g_spy_infinite_ammo = false;
        g_spy_unlock_all = false;
    }});
}

// each frame: the window's shape for the next one, then the settings panel
static void SpyUi(double fps) {
    SpyWindowAspect();
    app::panel::Draw(fps);
}

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"SpyHunter 2",               // window and splash
    .short_title = L"SpyHunter 2",       // message boxes
    .name = L"SpyHunter2",                      // window classes, crash dumps, handover event
    .log = "spyhunter2",                        // log file prefix
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xbe with its folders beside it.",
    .images = {{"default.xbe", "SpyHunter2"}},  // each recompiled xbe and its exe, for title launches
    .options = {{"widescreen", &g_spy_widescreen, nullptr}, {"skip_intro", &g_spy_skip_intro, nullptr},
                {"cheat_invincibility", &g_spy_invincible, nullptr},
                {"cheat_infinite_ammo", &g_spy_infinite_ammo, nullptr},
                {"cheat_unlock_all", &g_spy_unlock_all, nullptr}},  // game settings kept in the settings file
    .load = nullptr,                      // reads more from the settings file's toml::table
    .save = nullptr,                      // writes more into it
    .init = SpyInit,                      // after the settings load, before the window and boot
    .loaded = nullptr,                    // image in memory, before its entry point runs
    .window = nullptr,                    // the game window is up
    .message = app::panel::Message,       // window messages first; true takes one
    .ui = SpyUi,                          // ImGui drawing each frame, the settings panel on F10
    .pad = SpyPadInput,                    // keyboard as port 0, scripted pad (pad_input.cpp)
    .frame_aspect = SpyAspect,            // hooks.cpp: wide in missions, 4:3 elsewhere, bars fill the rest
    .rumble = nullptr,                    // changes a rumble before it is set
};
