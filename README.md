# OBSIDIAN CS:S

**Internal visual & gameplay framework for Counter-Strike: Source (x86 / Steam & Non-Steam).**

Obsidian is a modular C++ internal built around a DirectX 9 + ImGui overlay, with a clean separation between SDK wrappers, hooking, gameplay features, rendering and UI.

---

## Highlights

- **DirectX 9 / ImGui overlay** with multiple complete menu layouts and themes
- **Legitbot suite**: aimbot, RCS, triggerbot, backtrack, knifebot
- **Ragebot suite**: target selection, autowall, autostop, recoil/spread compensation, anti-aim
- **Visuals**: ESP, chams, skeleton, flags, out-of-FOV indicators, footstep/sound ESP, bullet tracers, kill effects and more
- **Model & skin system**: custom player models, weapon skins, hand chams, 3D accessories
- **Movement & network tools**: bunnyhop, auto-strafer, slowwalk, fake duck, fake ping
- **Clean SDK layer** with reverse-engineered interface wrappers and netvar offsets
- **Standalone UI preview build** for macOS/Linux development

---

## Feature Overview

### Combat

| Module | Details |
| --- | --- |
| Legit Aimbot | Humanized smoothing, configurable hitboxes, FOV, RCS, kill/shot delay |
| Backtrack | Historical hitbox records with configurable ticks and visual styles |
| Triggerbot | Hitbox filtering, delay, key bind support |
| Knifebot | Range-based slash/stab logic with visibility checks and armor/health handling |
| Ragebot | Multi-point hitbox scanning, autowall, autostop, minimum damage, silent angles |
| Anti-Aim | Pitch/yaw modes, spinbot, jitter, sideways, visual thirdperson rotation |
| Accuracy | No recoil and no spread compensation with deterministic spread analysis |

### Visuals

- Bounding boxes, skeletons, names, weapons and snaplines
- Health/armor bars and tactical player flags
- Chams with visible/ignore-Z, flat/wireframe and material styles
- Hand/arm chams and custom weapon skins
- Out-of-FOV arrows with distances
- Footstep and gunshot sound ESP
- Bullet tracers, impact rings, kill effects and screen hit pulse
- Dynamic local player trail
- Thirdperson with camera collision and optional `sv_cheats` bypass
- Spectator-safe ESP
- Custom 3D accessories: rice hat, halo, devil horns, crown, cat ears, wings and magic circle

### Models & Skins

- Automatically installs model packs from `scripts/models/` into `cstrike/models/`
- Keeps model definitions in `models/model_assets.h`
- Local-player-only model override option
- Weapon skin materials for AK-47, Deagle, knife and grenades
- Runtime-created chams/skin materials via the engine MaterialSystem

### Movement & Utility

- Bunnyhop, auto-strafer and edge-jump helpers
- Slowwalk with configurable speed
- Fake duck and packet choke controls
- Fake ping / latency spike via NetChannel sequence manipulation
- Flash/smoke removal
- Config save/load support in `C:/obsidian/configs/`
- Diagnostic logging and crash minidump support

### Menu & UI

- Default toggle key: `INSERT`
- Panic key: `NUMPAD 5`
- Default layout: **Neverlose v4** (Dark / Blue / Violet / Light), with Gamesense (Skeet) still switchable from the toolbar
- Per-layout themes, color pickers, config manager and visual preview panels

---

## Project Structure

```text
obsidian_css/
├── .github/workflows/        # Automated Windows x86 build
├── obsidian/
│   ├── app/                  # DLL entry, injector, preview launchers
│   ├── core/                 # Types, memory, config, math, logging, utilities
│   ├── sdk/                  # CSS interfaces, netvars, game classes, trace/network helpers
│   ├── hooks/                # Engine hooks, D3D9 renderer, events, surface drawing
│   ├── features/             # Legit/rage combat, ESP, chams, movement, misc features
│   ├── models/               # Model manager, custom meshes, materials, assets
│   ├── ui/                   # ImGui menu, fonts, loaders, widgets
│   ├── legacy/               # Unused legacy modules kept for reference
│   └── imgui/                # Dear ImGui + backends
├── scripts/
│   ├── configs/              # Config profiles
│   ├── fonts/                # UI fonts
│   └── models/               # Custom 3D model packs
├── obsidian.sln              # Visual Studio solution
└── README.md
```

---

## Requirements

### Windows (Full Build)

- Visual Studio 2019/2022 with **Desktop development with C++** and **x86 / Win32** toolset
- Windows SDK 10
- DirectX SDK (June 2010) for D3D9/D3DX9 headers and libraries
- Counter-Strike: Source (32-bit `hl2.exe`)

### macOS / Linux (UI Preview Only)

- Clang++ with C++17 support
- SDL2
- OpenGL development libraries

---

## Building

### Windows (Visual Studio)

1. Open `obsidian.sln`.
2. Select **Release | Win32 (x86)**.
3. Build the solution. Outputs are written to `output/`:
   - `obsidian.dll` — internal framework
   - `obsidian_injector.exe` — Neverlose v4 GUI loader/injector (Win32 + DirectX 9 + ImGui)

### macOS / Linux Preview

```bash
clang++ -std=c++17 -O2 \
    obsidian/app/preview_mac.cpp obsidian/ui/menu.cpp \
    obsidian/imgui/imgui.cpp obsidian/imgui/imgui_draw.cpp \
    obsidian/imgui/imgui_tables.cpp obsidian/imgui/imgui_widgets.cpp \
    obsidian/imgui/backends/imgui_impl_sdl2.cpp \
    obsidian/imgui/backends/imgui_impl_opengl3.cpp \
    -iquote obsidian -Iobsidian/imgui -Iobsidian/imgui/backends \
    $(sdl2-config --cflags --libs) -framework OpenGL \
    -o obsidian_preview_test
./obsidian_preview_test
```

---

## Usage

1. Run `obsidian_injector.exe` (as Administrator) — its loader UI can wait for the game before you launch it.
2. Launch Counter-Strike: Source (`hl2.exe`).
3. Click **Launch** in the injector UI to inject `obsidian.dll` (enable **Auto-close** to close the loader automatically on success).
4. Press `INSERT` (or the bound menu key, `M` also works after rebinding) in-game to open or close the Neverlose v4 menu.
5. Use `NUMPAD 5` to trigger panic mode (disables active features and closes the menu).

---

## Configuration & Diagnostics

| Path | Purpose |
| --- | --- |
| `C:/obsidian/configs/` | Saved configuration profiles |
| `obsidian_debug.txt` | Initialization trace and exception diagnostics |
| `C:/obsidian_log.txt` | Hook installation log |
| `crash_dump.dmp` | Crash minidump generated on fatal exception |

---

## Notes

- Intended for x86 Counter-Strike: Source builds only.
- The Windows build targets DirectX 9; features rely on engine interfaces and offsets validated against the supported CSS binary.
- Use the standalone preview target when working on menu/UI code without launching the game.
- Keep custom model packs and fonts under `scripts/` so the loader can install them automatically.
- `obsidian/models/player_anim_data.h` is generated from CS:S VPK files by `scripts/extract_css_preview.py` and is required to compile `menu.cpp` / `preview_mac.cpp`.

---

## License / Usage

This repository is provided for educational and research purposes. You are responsible for complying with the terms of service of any server or platform you use.
