# Getting Started

This guide covers building monograph, installing a configuration, and starting the
compositor for the first time.

## Requirements

monograph currently targets Linux and wlroots 0.20. Required packages:

- a C11 compiler and `make`
- `pkg-config`
- `wayland` and `wayland-protocols`
- `wlroots-0.20` with its libinput backend
- `scenefx-0.5`, the scene renderer used for animations (needs EGL and GLESv2)
- `libinput`
- `pixman`
- `xkbcommon`
- `lua5.4`
- `cairo`, `pango`, and `pangocairo` for titlebar and tab text
- `libdrm` development headers
- `xcb` and `xcb-icccm` when XWayland support is enabled

Distribution package names vary. Development headers may be separate packages
ending in `-dev` or `-devel`.

## Build

From the repository root:

```sh
make
```

Build output stays in two directories:

- `build/monograph`: compositor
- `build/monoctl/monoctl`: IPC command-line client

For stripped release binaries with separate debug symbols, run `make release`.
Install them with `sudo make install-release`. See [Performance](performance.md)
for measurements, checks, and build details.

Remove generated files and build output with:

```sh
make clean
```

### Nix

The repository provides a development shell containing build dependencies:

```sh
nix develop
make
```

Build directly through the flake with:

```sh
nix build
```

## Install

The default prefix is `/usr/local`:

```sh
sudo make install
```

Override it when needed:

```sh
sudo make PREFIX=/usr make install
```

Installation adds `monograph` and `monoctl` to `PREFIX/bin`, a Wayland session
entry at `PREFIX/share/wayland-sessions/monograph.desktop`, and a fallback
example configuration under `/etc/monograph/config.lua`.

## Create User Configuration

monograph requires a readable Lua configuration. Install the provided starter:

```sh
mkdir -p ~/.config/monograph
cp config.lua ~/.config/monograph/config.lua
```

When `XDG_CONFIG_HOME` is set, monograph reads
`$XDG_CONFIG_HOME/monograph/config.lua`. Otherwise it reads
`~/.config/monograph/config.lua`. If neither user config exists, monograph falls back to
`/etc/monograph/config.lua`.

Choose a terminal and launcher that exist on your system before starting. The
starter uses `foot`, `wofi`, `waybar`, and systemd environment import commands.
Missing autostart programs print errors but do not prevent monograph from running.

## Start monograph

From a TTY or display manager session:

```sh
monograph
```

When running the uninstalled build:

```sh
./build/monograph
```

`XDG_RUNTIME_DIR` must exist. A normal login session usually provides it.

Available command-line options:

```text
monograph [-v] [-d] [-s startup-command] [-c config-file]
```

- `-c path`: load another configuration file
- `-d`: enable wlroots debug logging
- `-s command`: run a shell command after Wayland starts
- `-v`: print version and exit

Example using a temporary configuration:

```sh
./build/monograph -c ./config.lua
```

## First Controls

Default bindings come from your Lua file, not compiled code. Starter bindings
include:

- `logo+Return`: open terminal
- `logo+Space`: open launcher
- `logo+Q`: close focused window
- `logo+1` through `logo+9`: view tag
- `logo+H/J/K/L`: focus by direction
- `logo+Shift+H/J/K/L`: swap by direction
- `logo+Shift+Left/Down/Up/Right`: move focused window
- `logo+C`: center a floating window
- `logo+V`: toggle floating
- `logo+F`: toggle fullscreen
- `logo+R`: enter resize modal mode
- `logo+Ctrl+V/S/T`: split vertical/horizontal/toggle
- `logo+Shift+E`: exit monograph

Read [Configuration](configuration.md) to customize these controls.

## Next Guides

- [Configuration](configuration.md)
- [Actions](actions.md)
- [Nix](nix.md)
- [monoctl IPC](monoctl.md)
- [Troubleshooting](troubleshooting.md)
