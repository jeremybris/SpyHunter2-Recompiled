# SpyHunter 2 (Xbox), native PC port

An unofficial Windows and Linux build of the original Xbox game (USA, title 4D57001B), made by static recompilation with
[Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp). The game's own x86 code is translated to C++ and built as
64-bit code; the Xbox kernel, Direct3D 8 and DirectSound are implemented natively. No game data is included: you need
your own copy.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

## State

Works: the start-up movies, menus, all 22 levels (each was loaded and driven for a few seconds), sound, saving and
loading, autosave and the next mission after a win, the ending movie, Multiplayer Campaign, split-screen Spy Hunt, and
the Extras. Missions run at 60 frames a second and the menus at 30, as the game asks for.

Not tested: a mission played from start to end by hand (the tests end missions with a switch, see below), the weapons
van, boss fights, weapons other than the machine guns, shields, off-road mode and the escape vehicle in play, a real
second controller, and a PC with an NVIDIA or AMD graphics card.

The Linux build is new. It was run on one PC under WSL, with Vulkan drawn by the processor (llvmpipe) and a sound device
that plays nothing, under X11 and briefly under Wayland: menus, the first mission, split-screen Spy Hunt, saving, the
Recomp pages, the F10 panel and quitting. Not tested on Linux: a real graphics card and its speed, audible sound,
controllers, HDR, and the other levels.

## Play

1. Put your own copy of the USA Xbox game in the `assets` folder beside the exe: its disc image (.iso), or its extracted files.
2. Run `SpyHunter2.exe`. In a release zip, the first start builds the game's code for your PC, which happens
   once (25 seconds on a 16-thread PC).

The settings are in the game's own menu, under Options, Recomp: widescreen, resolution, display mode, image quality,
HDR, renderer, monitor, sound output and more. Left and right change a row, and the change applies at once. F10 opens
the same settings as a panel anywhere, in missions too, where the game's pause menu has no Options. They are kept in
`settings.toml` and saves in `hdd`, both beside the exe. The game starts in borderless fullscreen.

- **Widescreen** (on): missions fill the window's shape, up to 21:9, and show more at the sides. The on-screen display
  keeps its shape. Menus, loading screens and movies stay 4:3.
- **Skip intro video** (on): goes straight to the title screen, past the two logos and the story video. The story
  video is also in the game's Extras, under Movie Player.

The game's three cheats are in Options too, under Cheat Codes, all off until you turn them on, and kept like the other
settings. F10 has them as well, to switch them during a mission.

- **Invincibility**: your vehicle takes no damage.
- **Infinite Ammo**: weapons never run out.
- **Unlock All**: opens every mission, weapon and extra. Your save keeps its own progress, which counts again when you
  turn this off.

The game's own codes still work, the first two in the pause menu and the third in the main menu, and turn the same
settings on.

To quit, press X (Q on the keyboard) in the main menu, or pick Quit Game in the pause menu. Both ask first.

An Xbox, PlayStation or Switch controller works as on the console. The keyboard is always controller 1 too:

| Keys | Xbox control | In the car |
|---|---|---|
| W A S D | Left stick | Steer |
| Space | A | Accelerate |
| R | Y | Brake, reverse |
| E | B | Handbrake |
| C | Right trigger | Front weapons |
| Z | Left trigger | Turret weapon |
| Q | X | Rear weapon |
| 2 / 1 | Black / White | Shields / off-road mode |
| Arrows | D-pad | Escape vehicle |
| I J K L | Right stick | Accelerate, brake |
| Enter / Backspace | START / BACK | Pause / camera view |

`recomplauncher.json`, at the top of each release, lets [RecompLauncher](https://recomplauncher.com) set the game up:
pick your disc image or game folder, and the launcher builds the game's code from it, starts the game and shows its
settings on the game's page. The options it uses work by hand too:

- `--game <path>`: the disc image (.iso) or the folder of its files, instead of the `assets` folder
- `--data <folder>`: where settings, saves, logs, caches and the built code go, instead of beside the exe
- `--prepare`: builds the game's code with no window, printing its progress, and exits

`release.bat v0.1.0` packs a Windows release zip and `tools/package-linux.sh v0.1.0` a Linux one. They hold no game data
and no recompiled game code.

### Linux

1. Extract the archive into a folder you can write to: `tar -xf SpyHunter2-*-Linux-x64.tar.xz`
2. Put your disc image (.iso) in the `assets` folder.
3. Run `./SpyHunter2`. The first start builds the game's code, which happens once and takes a minute or two.

Needs a 64-bit x86 Linux with glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36, SteamOS 3 and later), a graphics
driver with Vulkan 1.3, and X11 or Wayland. The renderer is always Vulkan. If the archive has no `compiler/llvm` folder,
the first start also needs Clang and LLD from your system (`sudo apt install clang lld`, `sudo dnf install clang lld` or
`sudo pacman -S clang lld`). Settings and saves are the same files as on Windows, so `hdd` can be copied across.

## Build

Needs Visual Studio 2022 with C++, Clang and CMake, or LLVM. Extract the disc image, then build:

    python tools\xiso.py extract "<your image>.iso" assets
    tools\build.bat

The game is then `out\build\release\SpyHunter2.exe`, which reads it from `assets`. `tools\build.bat -j 8` limits the
jobs. The first build takes several minutes, a change to `config\game.toml` about one.

On Linux, with clang, lld, cmake 3.25 or newer, ninja, git, python3 and the packages SDL lists for its X11, Wayland and
sound support ([Ubuntu, Fedora, Arch](https://github.com/libsdl-org/SDL/blob/main/docs/README-linux.md)):

    python3 tools/xiso.py extract "<your image>.iso" assets
    tools/build.sh

The game is then `out/build/linux-release/SpyHunter2`. A release should be built on the oldest system it is to run on;
`tools/package-linux.sh v0.1.0 --llvm /usr/lib/llvm-15` puts that LLVM's clang and lld in the archive.

## What this game needed

- `config/game.toml`: library functions the SDK's scan does not find in this image, completed by hand, and the
  `[[hook]]` entries for the widescreen display. Do not generate it again.
- `src/game/hooks.cpp`:
  - the disc check at start-up, which wants a DVD drive;
  - widescreen: the camera's shape, the cutscene bars, the flat drawing (on-screen display, crosshair, target markers,
    the radar's arrows and the turning model), and the darkening behind the pause menu, which is drawn as two halves;
  - the cheats: the settings are put into the flags that the game's own codes set;
  - the test switches below.
- `src/game/recomp_menu.cpp`: the Recomp and Cheat Codes pages in Options and Quit Game in the main menu and the pause
  menu, made with the game's own menu code.
- `sdk/runtime/gpu`, all three renderers: a rendered picture is smoothed when a pass shrinks it, now decided by area and
  not by either side. The menus' 512x512 picture on the 640x480 screen was taken for one, which broke up the thin
  letters of the credits.
- `sdk/runtime/xdk/d3d8.cpp`: a request for command space gets the size it asks for (from the Jade Empire port).
- `sdk` is the upstream commit named in `sdk/UPSTREAM_COMMIT` plus local changes, marked "local change" with the port
  each came from.

## Test tools

- `tools/test.sh <name> <seconds,..> [script]` (Git Bash): builds, runs scripted input and saves frames to
  `analysis/<name>.png`. `NOBUILD=1`, `SLOT=n` (runs beside others, with its own saves), `WINDOW=1` (the window as
  shown), `SIZE=1280x720`, `RENDERER=d3d11|vulkan`, `SETTINGS=a=1,b=2`. Scripts are in `tools/scripts`.
- `tools/levels.sh <seconds,..> <level> [level ...]`: loads levels by name, three at a time.
- `tools/soundpeak.ps1`: how loud the running game is, as Windows measures it.
- Environment variables: `SPY_LEVEL=<name>` starts that level in place of the chosen one, `SPY_WIN=<seconds>` wins each
  mission after that long, `SPY_PAD2=<seconds>` adds a second scripted controller.
- Levels: `russia_mission_1` to `5`, `swamp_mission_1` `2` `3` `5` `6` `7`, `asia_mission_1` to `6`,
  `swissalps_mission_1` `2` `4` `7`, `arctic`. `asia_mission_6`, `swamp_mission_6` `7` and `swissalps_mission_7` are
  Spy Hunt arenas; started as a mission, `swamp_mission_6` runs out of time at once.

## Credits

[Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) by TGP482, in `sdk` under its MIT licence (`sdk/LICENSE`); the
libraries it uses are listed in `sdk/THIRD_PARTY.txt`.

This project is not affiliated with or endorsed by the game's developers or publishers. SpyHunter is a trademark of its
owner.
