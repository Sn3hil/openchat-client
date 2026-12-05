# OpenChat Client

Cross-platform (**Linux Hyprland/Wayland** and **macOS**) top-left translucent chat overlay client written in **Qt 6 C++20**.

## Features

- **Top-left translucent overlay** (`100% × 40%` default, configurable) anchored on the currently focused monitor.
- **Click-through when hidden; interactive/scrollable when visible**:
  - Appears on incoming messages and auto-fades after 7 s (configurable).
  - Hovering pauses the fade timer; `Escape` dismisses immediately with a hover latch until the cursor leaves.
  - Global hotkey (`Ctrl+Shift+Return` default on macOS, or `openchat --toggle` bound in Hyprland) opens compose mode.
- **Syncplay-style Settings GUI & headless daemon**:
  - Edit connection & overlay settings (`config.json`, stored with `0600` permissions).
  - Run `--headless --config <path>` with a system tray / menu bar status icon.
- **Strict plain-text rendering**: remote usernames and message bodies are never parsed as HTML/rich text.

## Build & Test

### NixOS / Nix

```sh
nix develop
cmake -B build -G Ninja -DBUILD_TESTING=ON
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure

# Or build and install directly:
nix build .#openchat-client
nix profile add .#openchat-client
```

### Arch Linux

```sh
sudo pacman -S cmake ninja qt6-base qt6-websockets qt6-wayland qt6-svg layer-shell-qt extra-cmake-modules
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

### macOS

```sh
brew install cmake ninja qt@6
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt@6)" -DBUILD_TESTING=ON
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

## Hyprland Configuration

Add to `~/.config/hypr/hyprland.conf`:

```ini
exec-once = openchat --headless --config ~/.config/openchat/config.json
bind = CTRL SHIFT, Return, exec, openchat --toggle
```

For troubleshooting, pass `--debug` to write timestamped logs to `~/.cache/openchat/logs/` (and `stderr`).
