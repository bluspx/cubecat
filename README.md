# CubeCat (`oneko`-style Minecraft Cat Cursor Companion)

A smooth, `oneko`-inspired desktop cat companion using the 3D isometric Minecraft cat model.

Runs natively on **Linux** (Hyprland/Quickshell LayerShell + cross-platform Qt6 overlay for X11/desktops), **Windows**, and **macOS**.

## Features

- **Exact 3D Minecraft Cat Model**: Preserves the isometric Minecraft cat geometry, red collar, pixel shading, and 1px outline across all 11 official skins.
- **Smooth `oneko`-style Movement**:
  - High-refresh chase physics paired with ~125Hz cursor tracking on Hyprland and global `QCursor::pos()` tracking on Windows, macOS, and Linux X11.
  - Smooth acceleration, curved steering, soft arrival deceleration, and approach-vector resting (never flips sides or teleports).
  - 8-frame sinusoidal walk cycle synced to the cat's actual ground speed, plus direction-flip hysteresis.
  - 100% click-through transparent overlay across monitors.
- **Distinct Idle Animations**:
  - **Stand (`0s–2.4s`)**: 4-phase tail swish, subtle breathing, and natural blinking.
  - **Sit & Groom (`2.4s–12s`)**: Authentic Minecraft sitting pose with tail wagging, sitting blinks, and occasional paw-to-chin grooming.
  - **Sleep (`12s+`)**: Curled-down resting pose with closed eyes, slow breathing, and floating `z` indicator.
  - **Alert Wake-up**: Brief perked-ears / upright-tail `alert` reaction when the cursor moves away from a resting cat before chasing.
- **Manual Skin Selection (Never Auto-Changes)**:
  - Defaults to `jellie` and remembers your chosen skin in `~/.config/minecraft-cat/config.json` (or `%APPDATA%/minecraft-cat/config.json` on Windows).
  - System tray menu (`Cat Skin` / `Sleep / Pause` / `Quit`) in the cross-platform Qt6 build, plus CLI control via `bin/minecraft-cat-ctl`.

## Requirements

- **Hyprland + Quickshell** *(optional native Wayland LayerShell backend)*: `quickshell`, `python3`
- **Cross-platform Qt6 build (Linux / Windows / macOS)**: `cmake` (3.16+), C++17 compiler, and **Qt6** (`Core`, `Gui`, `Widgets`, `Network`)
- **Sprite re-rendering (optional)**: `python3` + `Pillow`

> **Note on Linux Wayland outside Hyprland:** X11 desktops (and Hyprland Wayland) allow global cursor tracking and click-through overlays. Pure GNOME Wayland restricts global pointer coordinates and arbitrary floating overlays by compositor design.

## Build & Run

### Cross-Platform Native Binary (Linux / Windows / macOS)
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Run it directly (or via `./bin/minecraft-cat --native` on Linux):
```bash
# Linux
./build/cubecat --skin calico

# Windows
.\build\Release\cubecat.exe --skin calico

# macOS
open ./build/cubecat.app
```

Headless self-test (verifies all 11 skins, 24 frames each, and physics):
```bash
QT_QPA_PLATFORM=offscreen ./build/cubecat --self-test
```

### Linux Launcher (`bin/minecraft-cat`)
Automatically uses **Quickshell LayerShell** when running on Hyprland (unless `--native` is passed), and falls back to `build/cubecat` on all other Linux distros/desktops:
```bash
./bin/minecraft-cat
./bin/minecraft-cat --skin calico
./bin/minecraft-cat --native
```

### Change Skin (While Running on Linux / macOS)
```bash
# List all 11 available skins
./bin/minecraft-cat-ctl skin

# Switch skin (saved automatically)
./bin/minecraft-cat-ctl skin tabby
```

Available skins: `all_black`, `black`, `british_shorthair`, `calico`, `jellie`, `persian`, `ragdoll`, `red`, `siamese`, `tabby`, `white`.

### Re-render Sprites (Optional)
```bash
python3 tools/render_all_skins.py
```
