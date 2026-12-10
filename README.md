# monograph

**Dwindle tiling, by default.**

A lightweight Wayland compositor with cursor-aware dwindle tiling & window management like in swaywm/i3wm

Monograph keeps workspaces simple: tiled windows follow the dwindle layout with abilities to split windows and resize them with resize mode while
floating windows and fullscreen views remain available for everyone

## Features

- Cursor-aware dwindle tiling and directional focus
- Splith/Splithw and resize mode from i3wm/swaywm
- Split orientation (`vertical`/`horizontal`/`toggle`) for focused tile pairs
- Move tiled windows across the tree or to adjacent outputs; float keeps size
- Drag-to-rearrange tiles with edge placement preview
- Dwindle tiling only (no infinite canvas mode)
- Animations through scenefx: window open/close and layout moves
- Floating, fullscreen, gaps, smart gaps, and double borders
- Lua 5.4 configuration with callback-driven key bindings
- Live config reload with previous config retained after Lua errors
- Window rules, monitor rules, input settings, and ordered autostart
- `monoctl` IPC client for scripts and status bars
- `ext-workspace-v1` integration
- Layer shell, session lock, idle inhibition, screencopy, and output management
- XWayland support

## Quick Start

Required libraries include wlroots 0.20, scenefx 0.5, Wayland, libinput, xkbcommon, Lua 5.4,
and XCB when XWayland is enabled. Full package details live in
[Getting Started](docs/getting-started.md).

### Nix

The flake provides the package, dev shell, overlay, NixOS/Home Manager/hjem
modules, and a test VM. See [Nix](docs/nix.md) for module options and VM setup.

```sh
nix develop
make
nix run .
```

### Other Systems

Install development dependencies, then run:

```sh
make
sudo make install
```

Build output:

```text
build/monograph
tools/monoctl/build/monoctl
```

Use `make release` and `sudo make install-release` for stripped binaries with
separate debug symbols. See [Performance](docs/performance.md) for details and
measurements.

Install starter configuration:

```sh
mkdir -p ~/.config/monograph
cp examples/config.lua ~/.config/monograph/config.lua
```

`make install` also installs a Wayland session entry at
`PREFIX/share/wayland-sessions/monograph.desktop`, so Monograph appears in your
display manager's session list.

Review program names in config, then start Monograph from a TTY or display manager:

```sh
monograph
```

Use local build without installing:

```sh
./build/monograph -c ./examples/config.lua
```

## Lua Configuration

Key bindings use callbacks:

```lua
monograph.bind("logo+return", function()
	monograph.action("spawn", "foot")
end)
```

Configuration supports normal Lua code, loops, helper functions, and modules.
Saving valid config applies it live: bindings, input, monitor rules, borders,
gaps, and newly added autostart commands, with no restart.

See [Configuration](docs/configuration.md) and the commented
[`examples/config.lua`](examples/config.lua).

## Documentation

- [Getting Started](docs/getting-started.md): dependencies, build, install,
  first launch
- [Configuration](docs/configuration.md): Lua options, callbacks, modules, hot
  reload
- [Actions](docs/actions.md): supported `monograph.action()` names and arguments
- [Nix](docs/nix.md): flake outputs, NixOS/Home Manager/hjem modules, test VM
- [monoctl IPC](docs/monoctl.md): query, watch, and change compositor state
- [Troubleshooting](docs/troubleshooting.md): config, build, runtime, XWayland,
  IPC, and memory issues

## Command Line

```text
monograph [-v] [-d] [-s startup-command] [-c config-file]
```

- `-c path`: use custom config
- `-d`: enable debug logging
- `-s command`: run shell command after Wayland starts
- `-v`: print version

## Project Layout

```text
config/             compiled layout defaults
docs/               user documentation
examples/           starter Lua configuration
include/mono/            compositor headers and protocol integration
protocols/          Wayland protocol XML and generated bindings
src/                compositor source
tools/monoctl/      IPC command-line client
build/              compositor build output
```

## Credits

Monograph began from dwl-derived work and draws from
[dwl](https://codeberg.org/dwl/dwl),
[MangoWM](https://github.com/mangowm/mango),
[swindle](https://gitea.hgdump.net/tsukasa/swindle), and
[sway](https://github.com/swaywm/sway). Preserve applicable upstream
attribution and license notices when redistributing.
