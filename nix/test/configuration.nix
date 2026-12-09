# Bootable Monograph test VM.
#
# Build and run from the repository root:
#   nix build .#nixosConfigurations.monograph-vm.config.system.build.vm
#   ./result/bin/run-monograph-test-vm
#
# The tester account is logged in automatically on tty1 and Monograph starts
# there. Super+T opens foot, Super+Shift+E exits.

{ pkgs, monographVmDisplay, ... }:

{
  system.stateVersion = "24.11";
  networking.hostName = "monograph-test";

  # Satisfy bootable-system evaluation for `nix flake check`. The VM run
  # script uses direct kernel boot and overrides these in the VM variant.
  fileSystems."/" = { device = "/dev/vda1"; fsType = "ext4"; };
  boot.loader.grub.devices = [ "/dev/vda" ];

  users.users.tester = {
    isNormalUser = true;
    password = "tester";
    extraGroups = [ "wheel" "video" "input" "audio" ];
  };

  services.getty.autologinUser = "tester";

  environment.loginShellInit = ''
    if [ "$(tty)" = "/dev/tty1" ] && [ -z "''${WAYLAND_DISPLAY:-}" ]; then
      monograph
      echo "Monograph exited. Starting a shell on tty1."
      exec bash
    fi
  '';

  programs.monograph = {
    enable = true;
    terminal = "foot";
  };

  environment.systemPackages = with pkgs; [
    foot
    mesa
  ];

  # Mesa/EGL in the guest, needed by the scenefx renderer.
  hardware.graphics.enable = true;

  # QEMU options live in the VM variant, which is what system.build.vm uses.
  virtualisation.vmVariant = {
    virtualisation = {
      memorySize = 4096;
      cores = 4;
      graphics = true;

      # virtio-vga-gl provides the DRM device and virgl GL for the compositor.
      qemu.options = [
        "-vga" "none"
        "-device" "virtio-vga-gl"
        "-display" monographVmDisplay
      ];
    };
  };
}
