# AGENTS.md

Monograph is a wlroots-based Wayland compositor written in C11, with a Lua
config parser and a small Wayland IPC client (`monoctl`). There is no CI.

## Build and test

The host shell has no C toolchain; use the Nix dev shell:

```sh
nix develop -c make
nix develop -c make check
```

- `make check` builds and runs `build/test-animation`, `build/test-parser`,
  and `build/test-monoctl`.
- Run one suite directly: `build/test-parser`, `build/test-monoctl`, or
  `build/test-animation` (`bugs` is the default; `workspace` is the only other
  suite still wired up).
- `make check-headless` needs Python 3 plus a working scenefx renderer.
- `make performance` runs the wrapped-calloc performance harness.
- XWayland is compiled in via `XWAYLAND`/`XLIBS` in `config.mk`. Comment both
  out to build without it.
- `config.mk` pins `scenefx-0.5` and `wlroots-0.20`; the compositor is GL-only
  through scenefx (no pixman renderer path).

## Code layout gotchas

- `src/main.c` is one translation unit. It `#include`s the implementation
  headers `include/mono/{client,ipc,ext,animation}.h` and the domain units
  `src/{dwindle,canvas,window,output,input,status,actions,xwayland}.c`.
  Those `.c` files are included, not compiled separately; the Makefile only
  compiles `main.c`, `util.c`, `parser.c`, `workspace.c`, and generated
  protocol C. The `main.o` rule lists every included `.c` as a dependency.
- Domain ownership: `window.c` clients/focus/tags/fullscreen, `output.c`
  monitors/layers/backdrop/output management/session lock, `input.c`
  keyboard/pointer/seat/cursor/drag, `dwindle.c` tile tree, `canvas.c`
  canvas transforms, `actions.c` action dispatch, `status.c` bar/IPC status,
  `xwayland.c` X11 integration.
- Tests include source directly: `tests/animation.c` includes `../src/main.c`,
  and `tests/parser.c` includes `../src/parser.c`. Keep symbols static or add
  stubs (for example `dispatch_action` in `tests/parser.c`).
- `tests/parser.c` hard-codes counts from `examples/config.lua` (currently 61
  keybinds, 3 buttons, `gaps == 0`, `xkb_layout == "us"`). Update the test when
  editing the example config.
- `protocols/generated/` and `tools/monoctl/include/*-protocol.*` are generated
  and gitignored. Edit the XML under `protocols/xml/` or
  `tools/monoctl/protocols/`, never the generated files.
- Infinite canvas mode was removed. `config/config.h` has only the dwindle
  layout, and `togglecanvas`/`canvaspan` are intentional no-ops. Do not
  reintroduce canvas code.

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

## Nix and NixOS

- Flakes only see git-tracked files. After adding files, `git add` them before
  `nix build` / `nix flake check`, or you get
  `Path '...' in the repository ... is not tracked by Git`.
- Flake outputs: `packages.{monograph,monoctl,example-config}`, `overlays`,
  `nixosModules`, `homeManagerModules`, `hjemModules`, and
  `nixosConfigurations.monograph-vm{,-sdl}`.
- `monoctl` is a wrapper symlink into the `monograph` derivation; the real
  binary is built by the main Makefile.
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
- The hjem module (`nix/modules/Hjem/monograph.nix`) is a *user* module: consumers add it with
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
- Test VM: `nix build .#nixosConfigurations.monograph-vm.config.system.build.vm`
  then `./result/bin/run-monograph-test-vm`. Config in
  `tests/nix/test/configuration.nix`; it autologins as `tester` and starts Monograph on
  tty1. The VM needs host GL for `virtio-vga-gl`; scenefx is GL-only, so a
  non-GL VGA device cannot work. If QEMU shows
  "Display output is not active", use `nixosConfigurations.monograph-vm-sdl`
  or run the GTK build with `LIBGL_ALWAYS_SOFTWARE=1`.
