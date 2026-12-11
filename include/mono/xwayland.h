#ifndef MONO_XWAYLAND_H
#define MONO_XWAYLAND_H

#ifdef XWAYLAND

#include <stddef.h>
#include <xcb/xcb.h>
#include <wlr/xwayland.h>

/*
 * X11 window-type atoms. They are interned once when XWayland becomes ready
 * (see xwaylandready()) and then matched by number, like sway does. The
 * table lives here so the atom map is separate from the event handlers.
 */
enum mono_xwayland_atom {
	MONO_XWAYLAND_ATOM_NORMAL,
	MONO_XWAYLAND_ATOM_DIALOG,
	MONO_XWAYLAND_ATOM_UTILITY,
	MONO_XWAYLAND_ATOM_TOOLBAR,
	MONO_XWAYLAND_ATOM_SPLASH,
	MONO_XWAYLAND_ATOM_MENU,
	MONO_XWAYLAND_ATOM_DROPDOWN_MENU,
	MONO_XWAYLAND_ATOM_POPUP_MENU,
	MONO_XWAYLAND_ATOM_TOOLTIP,
	MONO_XWAYLAND_ATOM_NOTIFICATION,
	MONO_XWAYLAND_ATOM_LAST,
};

static const char *const mono_xwayland_atom_names[MONO_XWAYLAND_ATOM_LAST] = {
	[MONO_XWAYLAND_ATOM_NORMAL] = "_NET_WM_WINDOW_TYPE_NORMAL",
	[MONO_XWAYLAND_ATOM_DIALOG] = "_NET_WM_WINDOW_TYPE_DIALOG",
	[MONO_XWAYLAND_ATOM_UTILITY] = "_NET_WM_WINDOW_TYPE_UTILITY",
	[MONO_XWAYLAND_ATOM_TOOLBAR] = "_NET_WM_WINDOW_TYPE_TOOLBAR",
	[MONO_XWAYLAND_ATOM_SPLASH] = "_NET_WM_WINDOW_TYPE_SPLASH",
	[MONO_XWAYLAND_ATOM_MENU] = "_NET_WM_WINDOW_TYPE_MENU",
	[MONO_XWAYLAND_ATOM_DROPDOWN_MENU] = "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU",
	[MONO_XWAYLAND_ATOM_POPUP_MENU] = "_NET_WM_WINDOW_TYPE_POPUP_MENU",
	[MONO_XWAYLAND_ATOM_TOOLTIP] = "_NET_WM_WINDOW_TYPE_TOOLTIP",
	[MONO_XWAYLAND_ATOM_NOTIFICATION] = "_NET_WM_WINDOW_TYPE_NOTIFICATION",
};

static xcb_atom_t mono_xwayland_atoms[MONO_XWAYLAND_ATOM_LAST];
static int mono_xwayland_atoms_ready;

static inline int
mono_xwayland_atom_is(struct wlr_xwayland_surface *surface,
		enum mono_xwayland_atom atom)
{
	xcb_atom_t wanted;
	size_t i;

	if (!mono_xwayland_atoms_ready || !surface)
		return 0;
	wanted = mono_xwayland_atoms[atom];
	if (!wanted)
		return 0;
	for (i = 0; i < surface->window_type_len; i++)
		if (surface->window_type[i] == wanted)
			return 1;
	return 0;
}

#endif /* XWAYLAND */
#endif /* MONO_XWAYLAND_H */
