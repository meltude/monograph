# monograph

**Dwindle tiling, by default.**

A lightweight Wayland compositor with cursor-aware dwindle tiling & window management like in swaywm/i3wm

Monograph keeps workspaces simple: tiled windows follow the dwindle layout with abilities to split windows and resize them with resize mode while
floating windows and fullscreen views remain available for everyone

## Features

- Cursor-aware dwindle tiling and directional focus
- Dwindle and tabbed layouts, with clickable tab bars and nested tab groups
- Sway-style server-side titlebars rendered with Pango/Cairo
- Splith/splitv and resize mode from i3wm/swaywm
- Split orientation (`vertical`/`horizontal`/`toggle`) for focused tile pairs
- Move tiled windows across the tree or to adjacent outputs; float keeps size
- Drag-to-rearrange tiles with edge placement preview
- Dwindle and tabbed tiling only (no infinite canvas mode)
- Animations through scenefx: window open/close and layout moves
- Floating, fullscreen, gaps, smart gaps, and double borders
- Lua 5.4 configuration with callback-driven key bindings
- Live config reload with previous config retained after Lua errors
- Reload instruction budget, load-time action/binding validation, and typed config warnings
- Window rules, monitor rules, input settings, and ordered autostart
- `monoctl` IPC client for scripts and status bars, including JSON Lines and event filtering
- `ext-workspace-v1` integration
- Layer shell, session lock, idle inhibition, screencopy, and output management
- XWayland support
- ASan/UBSan regression target and headless/Nix VM test paths

## Quick Start

Required libraries include wlroots 0.20, scenefx 0.5, Wayland, libinput, xkbcommon, Lua 5.4,
Cairo/Pango for titlebars, and XCB when XWayland is enabled. Full package details live in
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
build/monoctl/monoctl
```

Use `make release` and `sudo make install-release` for stripped binaries with
separate debug symbols. See [Performance](docs/performance.md) for details and
measurements.

Install starter configuration:

```sh
mkdir -p ~/.config/monograph
cp config.lua ~/.config/monograph/config.lua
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
./build/monograph -c ./config.lua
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
[`config.lua`](config.lua).

## Documentation

- [Getting Started](docs/getting-started.md): dependencies, build, install,
  first launch
- [Configuration](docs/configuration.md): Lua options, callbacks, modules, hot
  reload
- [Actions](docs/actions.md): supported `monograph.action()` names and arguments
- [Nix](docs/nix.md): flake outputs, NixOS/Home Manager/hjem modules, test VM
- [monoctl IPC](docs/monoctl.md): query, watch, and change compositor state
- [Feature Matrix](docs/features.md): implemented, planned, and unsupported
  behavior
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
monograph/          compositor source
  config/           Lua VM, hot reload, bindings, compiled defaults
  desktop/          canvas, titlebars/text, XWayland, visuals
  input/            seat, keyboard, pointer, cursor, drag
  tree/             dwindle/tabbed layout, clients, outputs, workspaces
  commands/         monograph.action() dispatch
  main.c            translation unit and server setup
  server.c          lifecycle teardown and signals
  ipc-server.c      dwl-ipc server implementation
  status.c          bar and IPC status formatting
monoctl/            IPC command-line client
common/             code shared by the compositor and tools
include/mono/       compositor headers
include/common/     shared headers
protocols/xml/      Wayland protocol XML (generated files go in build/)
docs/               user documentation
tests/              unit, animation, IPC, and Nix VM tests
nix/                NixOS, Home Manager, hjem modules and VM
config.lua          starter Lua configuration
monograph.desktop   Wayland session entry
build/              build output, including generated protocol files
```

## Credits

Monograph began from dwl-derived work and draws from
[dwl](https://codeberg.org/dwl/dwl),
[MangoWM](https://github.com/mangowm/mango),
[swindle](https://gitea.hgdump.net/tsukasa/swindle), and
[sway](https://github.com/swaywm/sway). Preserve applicable upstream
attribution and license notices when redistributing.
