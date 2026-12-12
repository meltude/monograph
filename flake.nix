{
  description = "Monograph: dwindle tiling Wayland compositor";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs =
    {
      self,
      nixpkgs,
      flake-utils,
    }:
    let
      monographOverlay = final: prev: {
        monograph = final.callPackage ./nix/packages/monograph.nix {
          src = self;
        };
        monoctl = final.runCommand "monoctl" { } ''
          mkdir -p $out/bin
          ln -s ${final.monograph}/bin/monoctl $out/bin/monoctl
        '';
      };

      monographModule = { ... }: {
        nixpkgs.overlays = [ monographOverlay ];
        imports = [ ./nix/modules/Nixos/monograph.nix ];
      };
    in
    flake-utils.lib.eachDefaultSystem (
      system:
      let
        pkgs = import nixpkgs {
          inherit system;
          overlays = [ monographOverlay ];
        };
      in
      {
        packages = {
          default = pkgs.monograph;
          monograph = pkgs.monograph;
          monoctl = pkgs.monoctl;

          example-config =
            (nixpkgs.lib.nixosSystem {
              inherit system;
              modules = [
                monographModule
                {
                  system.stateVersion = "27.05";
                  programs.monograph.enable = true;
                }
              ];
            }).config.environment.etc."monograph/config.lua".source;
        };

        devShells.default = pkgs.mkShell {
          nativeBuildInputs = with pkgs; [
            pkg-config
            wayland-scanner
            wayland-protocols
            gdb
          ];
          buildInputs = with pkgs; [
            wayland
            wlroots_0_20
            scenefx
            libglvnd
            mesa
            pixman
            libxkbcommon
            libinput
            lua5_4
            cairo
            pango
            libdrm
            libxcb
            libxcb-wm
          ];
        };

        apps.default = flake-utils.lib.mkApp {
          drv = pkgs.monograph;
        };
      }
    )
    // {
      overlays.default = monographOverlay;
      overlays.monograph = monographOverlay;
      nixosModules.default = monographModule;
      nixosModules.monograph = monographModule;
      homeManagerModules.default = ./nix/modules/Home-manager/monograph.nix;
      homeManagerModules.monograph = ./nix/modules/Home-manager/monograph.nix;
      hjemModules.default = ./nix/modules/Hjem/monograph.nix;
      hjemModules.monograph = ./nix/modules/Hjem/monograph.nix;

      nixosConfigurations.monograph-vm = nixpkgs.lib.nixosSystem {
        system = "x86_64-linux";
        specialArgs = {
          monographVmDisplay = "gtk,gl=on";
        };
        modules = [
          monographModule
          ./tests/nix/test/configuration.nix
        ];
      };

      nixosConfigurations.monograph-vm-sdl = nixpkgs.lib.nixosSystem {
        system = "x86_64-linux";
        specialArgs = {
          monographVmDisplay = "sdl,gl=on";
        };
        modules = [
          monographModule
          ./tests/nix/test/configuration.nix
        ];
      };
    };
}
