# Monograph test VM

Bootable NixOS VM with Monograph enabled, using the NixOS module in this flake.

## Build and run

From the repository root:

```sh
nix build .#nixosConfigurations.monograph-vm.config.system.build.vm
./result/bin/run-monograph-test-vm
```

Or with nixos-rebuild:

```sh
nixos-rebuild build-vm --flake .#monograph-vm
./result/bin/run-monograph-test-vm
```

The VM boots, logs in as `tester` on tty1, and starts Monograph. The generated
configuration is `/etc/monograph/config.lua`.

Test:

- `Super+T` opens `foot`
- `Super+1` .. `Super+9` switch tags
- `Super+H/J/K/L` moves focus
- `Super+Shift+E` exits Monograph (falls back to a shell on tty1)

## Requirements

- `/dev/kvm` for usable speed; without it QEMU falls back to slow emulation.
- Host OpenGL for `virtio-vga-gl` (`gtk,gl=on`).

## QEMU says "Display output is not active"

That is QEMU failing to create a host GL context, not a Monograph error. Use the
SDL display variant:

```sh
nix build .#nixosConfigurations.monograph-vm-sdl.config.system.build.vm
./result/bin/run-monograph-test-vm
```

Or run the GTK build with software GL:

```sh
LIBGL_ALWAYS_SOFTWARE=1 ./result/bin/run-monograph-test-vm
```

Both are slow but usable for testing keybindings. Do not switch to a non-GL
`virtio-vga` device: scenefx requires EGL/GLES, so Monograph cannot start
without a GL-capable guest GPU.

## Customizing

Edit `configuration.nix`. Options available through the module include
`terminal`, `launcher`, `gaps`, colours, input/XKB, monitors, rules,
`autostart`, and `extraConfig` Lua.
