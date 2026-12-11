# AGENTS.md

Monograph is a wlroots-based Wayland compositor written in C11, with a Lua
config parser and a small Wayland IPC client (`monoctl`).

## Build and test

The host shell has no C toolchain; use the Nix dev shell:

```sh
nix develop -c make
nix develop -c make check
```

- `make check` builds and runs `build/test-animation`, `build/test-parser`,
  and `build/test-monoctl`.
- Run one suite directly: `build/test-parser`, `build/test-monoctl`, or
  `build/test-animation` (`bugs` is the default and also runs the core
  animation regressions; `workspace` is the only other suite still wired up).
- The default `test-animation` suite covers opening/closing animations,
  workspace transfers, resizing, redraw, wallpaper/backdrop, tiled resize and
  move commands, modal modes, dynamic workspaces, IPC mode events, and human
  status formatting.
- `test-parser` covers Lua parsing, keycode bindings, modes, missing-input
  defaults, hot reload, and autostart behavior.
- `test-monoctl` covers request construction plus JSON and text mode output.
- `make check-headless` needs Python 3 plus a working scenefx renderer.
- `make performance` runs the wrapped-calloc performance harness.
- XWayland is compiled in via `XWAYLAND`/`XLIBS` in `Makefile` (the old
  `config.mk` was inlined). Comment both out to build without it.
- `Makefile` pins `scenefx-0.5` and `wlroots-0.20`; the compositor is GL-only
  through scenefx (no pixman renderer path).

## Code layout gotchas

- `src/main.c` is one translation unit. It `#include`s the implementation
  headers `include/mono/{client,ipc,ext,animation,actions,xwayland}.h` and the
  domain units
  `src/{dwindle,canvas,window,output,input,status,actions,xwayland}.c`.
  Those `.c` files are included, not compiled separately; the Makefile only
  compiles `main.c`, `util.c`, `parser.c`, `workspace.c`, and generated
  protocol C. The `main.o` rule lists every included `.c` as a dependency.
- Domain ownership: `window.c` clients/focus/tags/fullscreen, `output.c`
  monitors/layers/backdrop/output management/session lock, `input.c`
  keyboard/pointer/seat/cursor/drag, `dwindle.c` tile tree, `canvas.c`
  canvas transforms, `actions.c` action dispatch, `status.c` bar/IPC status,
  `xwayland.c` X11 integration.
- XWayland (`xwayland.c`): `_NET_WM_WINDOW_TYPE` atoms are interned once by
  `xwaylandready()` and matched with `mono_xwayland_atom_is()`; the atom table
  lives in `include/mono/xwayland.h`. Do not go back to
  `wlr_xwayland_surface_has_window_type()` string lookups. Managed vs
  override-redirect state is cached in `Client.x11_unmanaged` and
  `client_is_unmanaged()` reads that flag; `set_override_redirect` rebuilds the
  client through `unmapnotify()`/`mapnotify()`. `set_decorations` sets
  `Client.x11_csd`, and `client_update_borders()` removes server borders for
  CSD/fullscreen/unmanaged windows.
- Keyboards: `KeyboardGroup.keysyms` is an owned fixed array, not a pointer
  into the keymap. All groups (physical and virtual) live in
  `keyboard_groups`; reload clears repeat state before swapping keymaps and
  re-applies the keymap to every group. `keybinding()` matches the active
  mode, then keysyms from every configured layout at levels 0/1, then explicit
  XKB keycodes. Config keycodes are `evdev code + 8`; use
  `mono.bind("logo+keycode:38", fn)` or a legacy entry with `keycode = 38`.
- Modal bindings: `CfgKeybind.mode` defaults to `"default"`;
  `Config.key_mode` is the active mode and resets to `"default"` on reload.
  `"*"` makes a binding common to every mode. `monograph.mode("name")`
  switches modes, `monograph.mode_block(name, fn)` scopes `monograph.bind`
  calls, and `monograph.bind(combo, fn, mode)` sets it directly. Switching
  mode clears key repeat and calls `printstatus()`.
- Window operations: `window.c` contains `resizeclient()`,
  `resizeclientset()`, and `moveclient()`. Tiled resize climbs dwindle
  ancestors to find a split on the requested axis; floating resize uses
  nearest-edge/corner logic, and Shift preserves the aspect ratio.
  `CurTileResize` is separate from `CurResize`. `swapdir()` returns whether a
  move happened; `moveclient()` falls through to `tagmon()` at tree edges.
- Drag/drop: tile drag uses `CurTileDrag`, drops onto the same or another
  monitor, and either swaps or inserts at the preselected edge. Dropping on an
  empty monitor moves and tiles the client there. Clear `preselect_target` on
  unmap/destroy; never keep a raw target pointer across events.
- Workspaces: internal tags are still fixed `TAGCOUNT` (9) bitmasks. The
  ext-workspace view is dynamic: `ext_workspace_printstatus()` creates handles
  for selected/occupied tags and destroys empty, unselected ones. Do not
  assume every tag currently has an ext-workspace handle.
- Status: `status_format` is `"auto"`, `"human"`, or `"dwl"`. Human mode emits
  one compact line per monitor and skips unchanged lines using
  `Monitor.status_text`. `"auto"` chooses human for terminals and regular log
  files, and the legacy dwl line protocol for pipes. Text status includes the
  active mode.
- IPC: `dwl-ipc-unstable-v2` is now protocol v3 and includes a `mode` event.
  Keep `protocols/xml/` and `tools/monoctl/protocols/` in sync. `monoctl -j`
  emits JSON Lines with `mode`, tags, layout, client and output state;
  `monoctl -M` prints the text mode line. Default get/watch text output also
  includes mode. Server code must keep the `>= 3` resource-version guard.
- Lua actions added: `resize` (`grow`/`shrink`/`set`, axes, `px`/`ppt`),
  `move` (`left|right|up|down [amount] [px]`, `center`, `workspace <mask>`,
  `output <dir>`), `split` (`horizontal`/`vertical`/`toggle`), and `mode`.
  `split` reorients the focused tile's dwindle parent and pins the pair so the
  next window opened next to it uses that orientation; resize and edge-drop
  pinning do not affect insertion. There is no tabbed or stacked layout and
  `split none` is intentionally unsupported. The example
  config binds `logo+r` to an active resize mode with `h/j/k/l` and arrow keys.
- Tests include source directly: `tests/animation.c` includes `../src/main.c`,
  and `tests/parser.c` includes `../src/parser.c`. Keep symbols static or add
  stubs (for example `dispatch_action` in `tests/parser.c`). Static state and
  helpers from included units are visible to tests; keep fixtures balanced with
  `fixture_finish()` and clean ext-workspace state when using
  `ext_workspace_manager`.
- `tests/parser.c` hard-codes counts from `examples/config.lua` (currently 79
  keybinds, 3 buttons, `gaps == 0`, `xkb_layout == "us"`). Update the test when
  editing the example config. The example includes an active `resize` modal
  mode (`logo+r`, `h/j/k/l`, arrow keys, `Return`/`Escape`), active split
  bindings (`logo+ctrl+v/s/t`), and Sway-style `logo+Shift+arrow` movement.
- `protocols/generated/` and `tools/monoctl/include/*-protocol.*` are generated
  and gitignored. Edit the XML under `protocols/xml/` or
  `tools/monoctl/protocols/`, never the generated files.
- Infinite canvas mode was removed. `config/config.h` has only the dwindle
  layout, and `togglecanvas`/`canvaspan` are intentional no-ops. Do not
  reintroduce canvas code.
- User-facing documentation for modes, resize/move actions, status formats,
  JSON output, and Nix options lives in `docs/actions.md`,
  `docs/configuration.md`, `docs/monoctl.md`, and `docs/nix.md`; keep those in
  sync with behavior changes.

## Runtime facts

- Config lookup order: `-c PATH`, then `$XDG_CONFIG_HOME/monograph/config.lua`
  or `~/.config/monograph/config.lua`, then `/etc/monograph/config.lua`, then a
  packaged `bin/../etc/monograph/config.lua`. Startup prints
  `monograph config: loading '<path>'`.
- The Super/Windows modifier is named `logo`. `mod` and `super` are rejected
  and abort config loading.
- Binaries are `monograph` and `monoctl`, but internal identifiers and the Lua
  API still use `mono_*`; both `mono` and `monograph` Lua globals are
  registered for compatibility.
- Lua config errors on reload keep the previous config; on startup they abort.
- Active modal mode is available as text (`monoctl -g -M`), in default
  get/watch output, and in JSON (`monoctl -g -j | jq -r .mode`). JSON is one
  compact object per output per frame.
- Dynamic workspaces appear to ext-workspace clients only while selected or
  occupied. Internally there are still nine tag slots.
- Resize mode: `logo+r` enters it in the example; `h`/`Left` shrink width,
  `l`/`Right` grow width, `k`/`Up` shrink height, `j`/`Down` grow height,
  `Return`/`Escape` return to default. It uses Sway-style 10px steps; tiled
  windows adjust splits, floating windows resize in pixels.
- Toggling a tiled window to floating keeps its size and position. Dragging a
  tiled window keeps the tile size too, like Sway's floating-modifier drag.
- `status_format = "human"` is available for logs redirected to journald or
  other pipes where `"auto"` would otherwise keep the dwl line protocol.

## Nix and NixOS

- Flakes only see git-tracked files. After adding files, `git add` them before
  `nix build` / `nix flake check`, or you get
  `Path '...' in the repository ... is not tracked by Git`.
- Flake outputs: `packages.{monograph,monoctl,example-config}`, `overlays`,
  `nixosModules`, `homeManagerModules`, `hjemModules`, and
  `nixosConfigurations.monograph-vm{,-sdl}`.
- `monoctl` is a wrapper symlink into the `monograph` derivation; the real
  binary is built by the main Makefile.
- `share/wayland-sessions/monograph.desktop` is the single session entry. The
  Makefile installs it under `$(PREFIX)/share/wayland-sessions`, the package
  copies it to `$out/share/wayland-sessions`, and the NixOS module rewrites
  `Exec=` to the store path plus optional `-c /etc/monograph/config.lua`.
- Module layout: shared option definitions in `nix/lib/options.nix`, Lua
  generator in `nix/lib/config.nix`. NixOS, Home Manager, and hjem modules all
  reuse them; edit shared options/generator there, not in one module only.
- The NixOS module (`nix/modules/Nixos/monograph.nix`) writes
  `/etc/monograph/config.lua`. `programs.monograph.useSystemConfig` (default
  true) starts the session with `-c /etc/monograph/config.lua`, because a user
  config otherwise shadows it.
- The Home Manager module (`nix/modules/Home-manager/monograph.nix`) writes
  `~/.config/monograph/config.lua` via `xdg.configFile` and adds the package to
  `home.packages`.
- The hjem module (`nix/modules/Hjem/monograph.nix`) is a _user_ module: consumers add it with
  `hjem.extraModules` and enable `hjem.users.<name>.programs.monograph`. It
  writes through `xdg.config.files` and adds the package to the user's
  `packages`.
- All modules default `package` to `pkgs.monograph`, so consumers need the
  flake overlay (or an explicit package).
- Session packages must set `passthru.providedSessions = [ "monograph" ]`
  (`nix/packages/monograph.nix` does). Without it,
  `services.displayManager.sessionPackages` fails to evaluate.
- The module generates default `logo` bindings, so keybindings are not
  optional when testing the module.
- `nix/lib/options.nix` exposes `resizeMode.{enable,amount,unit}` and
  `statusFormat`. `nix/lib/config.nix` emits `status_format` and, when
  `defaultBindings && resizeMode.enable`, a Sway-style `logo+r` resize mode
  using the configured amount/unit.
- To validate generated Lua without building the VM, build/evaluate:
  `nix build --no-link '.#nixosConfigurations.monograph-vm.config.environment.etc."monograph/config.lua".source'`
  (or evaluate `.source.outPath`).
- Test VM: `nix build .#nixosConfigurations.monograph-vm.config.system.build.vm`
  then `./result/bin/run-monograph-test-vm`. Config in
  `tests/nix/test/configuration.nix`; it autologins as `tester` and starts Monograph on
  tty1. The VM needs host GL for `virtio-vga-gl`; scenefx is GL-only, so a
  non-GL VGA device cannot work. If QEMU shows
  "Display output is not active", use `nixosConfigurations.monograph-vm-sdl`
  or run the GTK build with `LIBGL_ALWAYS_SOFTWARE=1`.
