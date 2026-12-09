# monograph

**Dwindle tiling, by default.**

A lightweight Wayland compositor with cursor-aware dwindle tiling.

Monograph keeps workspaces simple: tiled windows follow the dwindle layout, while
floating windows and fullscreen views remain available.

## Features

- Cursor-aware dwindle tiling and directional focus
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

Development shell:

```sh
nix develop
make
```

Run the package directly:

```sh
nix run .
```

#### NixOS module

This flake provides a NixOS module; it does not provide Home Manager configuration.

```nix
{
  imports = [ monograph.inputs.self.nixosModules.default ];

  programs.monograph = {
    enable = true;
    gaps = 0;
    innerBorderPx = 2;
    outerBorderPx = 2;
    autostart = [ "waybar" ];

    extraConfig = ''
      monograph.bind("logo+c", monograph.move_center())
    '';
  };
}
```

The module generates `/etc/monograph/config.lua`. It also installs `monograph`,
`monoctl`, and `monograph-autostart`, and registers Monograph as a Wayland
session. Available NixOS options include appearance, animations, input/XKB,
monitor rules, window rules, and arbitrary `extraConfig` Lua.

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

## Roadmap

- [x] Configurable keyboard layout/keymap
- [x] System config fallback at `/etc/monograph/config.lua`

## Credits

Monograph began from dwl-derived work and draws from
[dwl](https://codeberg.org/dwl/dwl), [dwm](https://dwm.suckless.org/),
[MangoWM](https://github.com/mangowm/mango),
[vxwm](https://codeberg.org/wh1tepearl/vxwm),
[swindle](https://gitea.hgdump.net/tsukasa/swindle), and
[hevel](https://github.com/AlbertoBSD/hevel). Preserve applicable upstream
attribution and license notices when redistributing.

## License

MIT. See [`LICENSE`](LICENSE).
