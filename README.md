# OpenChat Client

Cross-platform (**Linux Wayland/X11** and **macOS**) translucent chat overlay client written in **Qt 6 C++20**.

## Features

- **Configurable translucent overlay** (`100% × 40%` top-left default; configurable corner, margins, size, opacity, background color, and font size) anchored on the active monitor.
- **Focused on demand & auto-fade**:
  - Launches quietly into the system tray / menu bar with `--headless` (overlay stays hidden until toggled or a new message arrives); running without `--headless` opens the Settings dialog.
  - Appears without stealing keyboard focus on incoming messages, and gains keyboard focus only when opened or focused by your actions (global hotkey `Ctrl+Shift+Return` default on macOS, `openchat --toggle` / `--show`, tray `Toggle Overlay`, or clicking the input box while hovered); auto-fades after 7 s (configurable) of inactivity.
  - Moving the cursor into the overlay (`Enter`) pauses auto-fade until the cursor leaves (`Leave`); typing or scrolling refreshes the timer; `Escape` dismisses immediately.
  - Scrollable message history with a hidden scrollbar.
- **Settings GUI with live on-screen preview**:
  - Edit connection & overlay settings (`config.json`, stored with `0600` permissions) while previewing changes directly on the monitor.
  - Run `--headless --config <path>` with a system tray / menu bar menu (`Toggle Overlay`, `Edit Config...`, `Reconnect`, `Quit`).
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

### Ubuntu / Debian / Fedora (Wayland & X11)

`LayerShellQt` is optional (`CMake` uses it automatically when installed for Wayland `wlr-layer-shell` compositors and falls back to the desktop/X11 overlay otherwise).

```sh
# Debian / Ubuntu:
sudo apt install cmake ninja-build g++ qt6-base-dev qt6-websockets-dev qt6-wayland libqt6svg6 qt6-tools-dev
# Optional for Wayland layer-shell compositors (Sway, Hyprland, KDE): liblayershellqtinterface-dev

# Fedora:
sudo dnf install cmake ninja-build gcc-c++ qt6-qtbase-devel qt6-qtwebsockets-devel qt6-qtwayland qt6-qtsvg
# Optional for Wayland layer-shell compositors: layer-shell-qt-devel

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

## Linux Desktop / WM Configuration

Bind `openchat --toggle` in your compositor or desktop shortcut settings (e.g. Hyprland `~/.config/hypr/hyprland.conf`):

```ini
exec-once = openchat --headless --config ~/.config/openchat/config.json
bind = CTRL SHIFT, Return, exec, openchat --toggle
```

For troubleshooting, pass `--debug` to write timestamped logs to `~/.cache/openchat/logs/` (and `stderr`).
