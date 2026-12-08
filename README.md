# Minecraft Cat (`oneko`-style Cursor Companion)

A smooth, `oneko`-inspired desktop cat companion for **Hyprland / Wayland** built with **Quickshell**, using the 3D isometric Minecraft cat model from `clicky-linux`.

## Features

- **Exact 3D Minecraft Cat Model**: Preserves the isometric Minecraft cat geometry, red collar, pixel shading, and 1px outline across all 11 official skins.
- **Smooth `oneko`-style Movement**:
  - Refresh-rate-synced `FrameAnimation` physics paired with ~125Hz Hyprland cursor tracking.
  - Smooth acceleration, curved steering, soft arrival deceleration, and approach-vector resting (never flips sides or teleports).
  - 8-frame sinusoidal walk cycle synced to the cat's actual ground speed, plus direction-flip hysteresis.
  - 100% click-through Wayland LayerShell overlay across monitors.
- **Distinct Idle Animations**:
  - **Stand (`0s–2.4s`)**: 4-phase tail swish, subtle breathing, and natural blinking.
  - **Sit & Groom (`2.4s–12s`)**: Authentic Minecraft sitting pose with tail wagging, sitting blinks, and occasional paw-to-chin grooming.
  - **Sleep (`12s+`)**: Curled-down resting pose with closed eyes, slow breathing, and floating `z` indicator.
  - **Alert Wake-up**: Brief perked-ears / upright-tail `alert` reaction when the cursor moves away from a resting cat before chasing.
- **Manual Skin Selection (Never Auto-Changes)**:
  - Defaults to `jellie` and remembers your chosen skin in `~/.config/minecraft-cat/config.json`.

## Requirements

- **Hyprland** (Wayland compositor)
- **Quickshell** (`quickshell`)
- **Python 3** (standard library only for runtime; **Pillow** is only required if re-rendering sprites via `tools/render_all_skins.py`)

## Usage

### Launch
```bash
./bin/minecraft-cat
```

Or launch with a specific skin:
```bash
./bin/minecraft-cat --skin calico
```

### Change Skin (While Running)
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
