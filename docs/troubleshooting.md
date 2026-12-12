# Troubleshooting

## monograph Cannot Find Configuration

Typical error:

```text
failed to load config from '~/.config/monograph/config.lua'
```

Install starter config:

```sh
mkdir -p ~/.config/monograph
cp config.lua ~/.config/monograph/config.lua
```

If `XDG_CONFIG_HOME` is set, place file there instead:

```text
$XDG_CONFIG_HOME/monograph/config.lua
```

Alternatively, install the system fallback:

```text
/etc/monograph/config.lua
```

The user config takes precedence; monograph uses the system fallback only when no
readable user config exists.

Test another file explicitly:

```sh
monograph -c /absolute/path/config.lua
```

## Lua Error on Startup or Reload

monograph reports context and Lua error on standard error:

```text
monograph config [load]: ...
```

Common causes:

- missing comma inside table
- unmatched `end`, `}`, or `)`
- unknown module in `require()`
- incorrect module search path
- calling variable before defining it

On hot-reload failure, monograph keeps previous working config. Fix file and save it
again.

For modules, confirm `package.path` contains `~/.config/monograph/?.lua`. Module
`bindings.keys` maps to `~/.config/monograph/bindings/keys.lua`.

## Unknown Key or Modifier

Errors resemble:

```text
monograph config: unknown key '...', skipping bind
monograph config: unknown modifier '...', ignoring
```

Use XKB keysym names such as `Return`, `space`, `XF86AudioMute`, `bracketleft`.
Names are case-insensitive.

Supported modifier names:

```text
shift ctrl alt logo mod2 mod3 mod5
```

`logo` is the Super/Windows key. There is no `mod` alias: `monograph.bind("mod+t", ...)`
is rejected, while `monograph.bind("logo+t", ...)` binds Super+T.

## Binding Does Nothing

Check these points:

- callback uses supported action from [Actions](actions.md)
- the modifier is spelled `logo` (Super), not `mod` or `super`
- action arguments are strings
- modifier combination matches active keyboard state
- program used by `spawn` exists in `PATH`
- binding was not replaced by another identical binding earlier in config
- the compositor loaded the file you edited: startup prints
  `monograph config: loading '<path>'`

If a NixOS module manages the configuration, it uses
`/etc/monograph/config.lua`. A stale `~/.config/monograph/config.lua` otherwise
takes precedence and hides module changes; the module's default session passes
`-c /etc/monograph/config.lua` so the generated file wins.

Run monograph with debug logging:

```sh
monograph -d
```

## Input or Monitor Change Did Not Reload

Every setting applies on reload, with two deliberate exceptions:

- A monitor rule is only re-applied when the rule matching that monitor changed,
  so a layout picked at runtime is not reset by unrelated edits.
- Autostart runs only newly added commands. Removing a command does not stop a
  program that is already running.

If nothing applied, check the log for `reload failed`: a Lua error keeps the
previous config.

## XDG_RUNTIME_DIR Must Be Set

Wayland needs per-user runtime directory. Normal login through PAM/systemd sets
it automatically.

Do not run monograph through `sudo`. Start it as logged-in user from TTY or display
manager session.

Inspect value:

```sh
printf '%s\n' "$XDG_RUNTIME_DIR"
```

Expected form often resembles `/run/user/1000`.

## Build Fails at pkg-config

Errors mentioning missing `pkg-config`, package `.pc` files, or
`wayland-scanner` indicate missing development dependencies.

Nix users:

```sh
nix develop
make
```

Other distributions need packages listed in
[Getting Started](getting-started.md). Confirm wlroots package exposes
`wlroots-0.20` to `pkg-config`.

## Generated Protocol Error

`make clean` removes generated Wayland protocol sources. Next `make` regenerates
them using `wayland-scanner`.

If scanner cannot find XML files, install `wayland-protocols` development
package and verify `pkg-config --variable=pkgdatadir wayland-protocols` works.

## XWayland Applications Do Not Start

XWayland support is enabled by default in `config.mk`:

```make
XWAYLAND = -DXWAYLAND
XLIBS = xcb xcb-icccm
```

Build needs XCB headers and wlroots built with XWayland support. monograph continues
without XWayland if server initialization fails; check standard error.

To build without XWayland, comment those two assignments and uncomment empty
ones in `config.mk`.

## monoctl Says bad display

Run `monoctl` inside monograph session so `WAYLAND_DISPLAY` points to monograph socket.

Check:

```sh
printf '%s\n' "$WAYLAND_DISPLAY"
monoctl -P
```

If command runs under systemd service, import Wayland environment after
compositor starts.

## Memory Appears Very High

Process monitors may show virtual memory (`VIRT` or `VSZ`) rather than physical
RAM. GPU drivers reserve large virtual mappings, especially NVIDIA.

Useful metrics:

- RSS: currently resident physical pages
- PSS: shared pages divided among processes
- private dirty: memory owned and modified by process
- VIRT/VSZ: address space reservation, not actual RAM use

Inspect mappings:

```sh
pmap -x "$(pgrep -x monograph)"
```

Use total RSS/PSS, not virtual total, when evaluating compositor memory use.

## Titlebars or Tabs Are Missing

- Titlebars are off by default. Set `appearance.titlebar = true` in the running
  config; save the file and hot reload applies it.
- Client-side-decorated X11 windows and CSD Wayland clients keep their own
  decorations; Monograph does not add a second titlebar.
- The tabbed layout always shows tabs. Switch with `monograph.action("setlayout", "1")`
  or `monoctl -s -l '[T]'`.
- Title text needs a valid Pango font description. If `appearance.font` names a
  missing family, Pango falls back; check the compositor log for font errors.
- Fullscreen and tabbed layouts intentionally hide per-window titlebars.

## Report a Bug

Include:

- monograph version or commit
- wlroots version
- GPU and driver
- relevant config section
- exact reproduction steps
- shortest decisive error line
- whether issue also occurs with `config.lua`
