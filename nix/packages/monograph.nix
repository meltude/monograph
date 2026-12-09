{ lib
, stdenv
, pkg-config
, wayland-scanner
, wayland-protocols
, wayland
, wlroots_0_20
, scenefx
, libglvnd
, mesa
, pixman
, libxkbcommon
, libinput
, lua5_4
, libxcb
, libxcb-wm
, src
}:

stdenv.mkDerivation rec {
  pname = "monograph";
  version = "0.1";

  inherit src;

  nativeBuildInputs = [
    pkg-config
    wayland-scanner
    wayland-protocols
  ];

  buildInputs = [
    wayland
    wlroots_0_20
    scenefx
    libglvnd
    mesa
    pixman
    libxkbcommon
    libinput
    lua5_4
    libxcb
    libxcb-wm
  ];

  enableParallelBuilding = true;

  postPatch = ''
    substituteInPlace Makefile \
      --replace '$(DESTDIR)/etc/monograph' '$(DESTDIR)$(PREFIX)/etc/monograph'
  '';

  makeFlags = [ "PREFIX=${placeholder "out"}" ];

  passthru.providedSessions = [ "monograph" ];

  postInstall = ''
    install -Dm555 ${../scripts/monograph-autostart.sh} \
      $out/bin/monograph-autostart

    mkdir -p $out/share/wayland-sessions
    cat > $out/share/wayland-sessions/monograph.desktop <<'EOF'
[Desktop Entry]
Name=Monograph
Comment=Dwindle tiling Wayland compositor
Exec=monograph
Type=Application
EOF
  '';

  meta = with lib; {
    description = "A lightweight Wayland compositor with dwindle tiling";
    license = with licenses; [ gpl3Only mit isc ];
    platforms = platforms.linux;
    mainProgram = "monograph";
  };
}
