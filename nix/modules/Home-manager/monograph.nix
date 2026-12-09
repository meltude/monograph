# Home Manager module.
#
# Import through the flake:
#   imports = [ monograph.homeManagerModules.default ];
#   programs.monograph.enable = true;
#
# The default `package` is `pkgs.monograph`; add the flake overlay or set
# `programs.monograph.package` explicitly.

{ config, lib, pkgs, ... }:

let
  cfg = config.programs.monograph;
  sharedOptions = import ../../lib/options.nix { inherit lib pkgs; };
  mkConfig = import ../../lib/config.nix { inherit lib pkgs; };
in {
  options.programs.monograph = sharedOptions // {
    enable = lib.mkEnableOption "Monograph dwindle tiling Wayland compositor configuration";
  };

  config = lib.mkIf cfg.enable {
    home.packages = [ cfg.package ];

    # Home Manager already gives this precedence over /etc/monograph.
    xdg.configFile."monograph/config.lua".text = mkConfig cfg;
  };
}
