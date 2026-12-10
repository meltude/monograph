# Nix

The flake provides the compositor package, an overlay, a development shell, and
modules for NixOS, Home Manager, and hjem. All modules share the options in
`nix/lib/options.nix` and the Lua generator in `nix/lib/config.nix`.

## Outputs

| Output | Description |
| --- | --- |
| `packages.default`, `packages.monograph` | compositor and `monoctl` |
| `packages.monoctl` | `monoctl` wrapper |
| `packages.example-config` | module-generated Lua with defaults |
| `overlays.default` | adds `pkgs.monograph` and `pkgs.monoctl` |
| `nixosModules.default` | NixOS module |
| `homeManagerModules.default` | Home Manager module |
| `hjemModules.default` | hjem user module |
| `nixosConfigurations.monograph-vm` | GTK test VM |
| `nixosConfigurations.monograph-vm-sdl` | SDL test VM fallback |

## Development and running

```sh
nix develop
make

nix run .
```

Run the module-generated configuration without installing it:

```sh
cfg=$(nix build .#example-config --no-link --print-out-paths)
nix run . -- -c "$cfg"
```

Use the overlay elsewhere:

```nix
nixpkgs.overlays = [ monograph.overlays.default ];
```

Without the overlay, set `programs.monograph.package` explicitly. All modules
default it to `pkgs.monograph`.

## NixOS module

```nix
{
  imports = [ monograph.nixosModules.default ];

  programs.monograph = {
    enable = true;
    gaps = 0;
    terminal = "foot";
    launcher = [ "wofi" "--show" "drun" ];
    autostart = [ "waybar" ];

    extraConfig = ''
      monograph.bind("logo+c", monograph.move_center())
    '';
  };
}
```

The module:

- writes `/etc/monograph/config.lua`
- installs `monograph`, `monoctl`, and `monograph-autostart`
- registers Monograph as a Wayland session via `share/wayland-sessions/monograph.desktop`
- starts the session with `-c /etc/monograph/config.lua` unless
  `useSystemConfig = false`

`useSystemConfig = true` (the default) makes the generated configuration take
precedence over `~/.config/monograph/config.lua`. Disable it to let the user
file win.

## Home Manager module

```nix
{
  imports = [ monograph.homeManagerModules.default ];

  programs.monograph = {
    enable = true;
    gaps = 0;
    terminal = "foot";
  };
}
```

This writes `~/.config/monograph/config.lua` through `xdg.configFile` and adds
the package to `home.packages`. It does not start a session; use the NixOS
session or start Monograph yourself.

## hjem module

The hjem module is a **user** module and must be added to every user through
`hjem.extraModules`:

```nix
{
  imports = [ hjem.nixosModules.default ];

  hjem.extraModules = [ monograph.hjemModules.default ];

  hjem.users.alice = {
    enable = true;
    user = "alice";
    directory = "/home/alice";

    programs.monograph = {
      enable = true;
      gaps = 0;
    };
  };
}
```

It writes `~/.config/monograph/config.lua` through
`hjem.users.<name>.xdg.config.files` and adds the package to the user's
`packages`.

## Options

All three modules expose the same options:

- `enable`, `package`, `extraConfig`
- `terminal`, `launcher`, `defaultBindings`, `resizeMode.*`, `autostart`
- `sloppyFocus`, `bypassSurfaceVisibility`, `logLevel`, `statusFormat`
- `gaps`, `smartGaps`, `innerBorderPx`, `outerBorderPx`
- `colors.*`, `animations.*`, `input.*`
- `monitors` (list of monitor rules)
- `rules` (list of window rules)

`defaultBindings = true` generates the standard bindings, including `logo+T`
for the terminal and `logo+Space` for the launcher. `logo+Shift+arrow` moves
the focused window (tiled or floating); `logo+Ctrl+V/S/T` splits the focused
tile's pair vertical/horizontal/toggle. `logo` means the Super/Windows key.

`resizeMode = { enable = true; amount = 10; unit = "px"; }` adds a Sway-style
modal resize mode: `logo+r`, then `h/j/k/l` or arrow keys, with `Return` or
`Escape` returning to normal mode.

NixOS adds `useSystemConfig`. Home Manager and hjem do not.

Example window rule:

```nix
programs.monograph.rules = [
  { appId = "org.gimp.GIMP"; floating = true; }
];
```

Example monitor rule:

```nix
programs.monograph.monitors = [
  { name = "eDP-1"; scale = 2; }
  { name = null; }
];
```

## Configuration precedence

Monograph loads the first readable file:

1. `-c PATH`
2. `~/.config/monograph/config.lua`
3. `/etc/monograph/config.lua`
4. packaged `bin/../etc/monograph/config.lua`

Startup prints `monograph config: loading '<path>'`. The NixOS module avoids a
stale user file shadowing `/etc` by passing `-c` in the session entry. Home
Manager and hjem intentionally write the user config, which wins.

## Test VM

```sh
nix build .#nixosConfigurations.monograph-vm.config.system.build.vm
./result/bin/run-monograph-test-vm
```

The VM autologins as `tester` and starts Monograph on tty1. Config lives in
`tests/nix/test/configuration.nix`.

`virtio-vga-gl` needs host OpenGL. If QEMU shows
`Display output is not active`, use the SDL configuration:

```sh
nix build .#nixosConfigurations.monograph-vm-sdl.config.system.build.vm
./result/bin/run-monograph-test-vm
```

Or force software GL:

```sh
LIBGL_ALWAYS_SOFTWARE=1 ./result/bin/run-monograph-test-vm
```

scenefx is GL-only, so a non-GL `virtio-vga` device cannot run Monograph.
