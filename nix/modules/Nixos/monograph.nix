{ config, lib, pkgs, ... }:

let
  cfg = config.programs.monograph;
  sharedOptions = import ../../lib/options.nix { inherit lib pkgs; };
  mkConfig = import ../../lib/config.nix { inherit lib pkgs; };

  configFile = pkgs.writeText "monograph-config.lua" (mkConfig cfg);

  sessionPackage = pkgs.runCommand "monograph-session" {
    passthru.providedSessions = [ "monograph" ];
  } ''
    install -Dm644 ${../../../share/wayland-sessions/monograph.desktop} \
      $out/share/wayland-sessions/monograph.desktop
    substituteInPlace $out/share/wayland-sessions/monograph.desktop \
      --replace-fail 'Exec=monograph' \
        'Exec=${cfg.package}/bin/monograph${lib.optionalString cfg.useSystemConfig " -c /etc/monograph/config.lua"}'
  '';

in {
  options.programs.monograph = sharedOptions // {
    enable = lib.mkEnableOption "Monograph dwindle tiling Wayland compositor";

    useSystemConfig = lib.mkOption {
      type = lib.types.bool;
      default = true;
      description = ''
        Start the session with the generated /etc/monograph/config.lua.
        When disabled, Monograph follows its normal lookup order and a user
        config in ~/.config/monograph/config.lua takes precedence.
      '';
    };
  };

  config = lib.mkIf cfg.enable {
    environment.systemPackages = [ cfg.package ];
    services.displayManager.sessionPackages = [ sessionPackage ];

    environment.etc."monograph/config.lua" = lib.mkIf cfg.useSystemConfig {
      source = configFile;
    };
  };
}
