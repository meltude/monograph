#!/bin/sh

set -u

export XDG_CURRENT_DESKTOP="${XDG_CURRENT_DESKTOP:-Monograph}"
export XDG_SESSION_TYPE="${XDG_SESSION_TYPE:-wayland}"

if command -v dbus-update-activation-environment >/dev/null 2>&1; then
	dbus-update-activation-environment --systemd \
		WAYLAND_DISPLAY XDG_SESSION_TYPE XDG_CURRENT_DESKTOP >/dev/null 2>&1 || true
fi

if command -v systemctl >/dev/null 2>&1; then
	systemctl --user import-environment \
		WAYLAND_DISPLAY XDG_SESSION_TYPE XDG_CURRENT_DESKTOP >/dev/null 2>&1 || true
fi

for command in "$@"; do
	/bin/sh -c "$command" &
done

wait
