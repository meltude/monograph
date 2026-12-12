/* Included by monograph/main.c; do not compile separately. */

#ifdef XWAYLAND

#include "mono/xwayland.h"

/*
 * X11 integration, restructured after sway's xwayland.c:
 *
 * - _NET_WM_WINDOW_TYPE atoms are interned once and then compared as
 *   numbers instead of using wlr_xwayland_surface_has_window_type().
 * - Managed and override-redirect ("unmanaged") surfaces are kept as two
 *   distinct states of a Client, and set_override_redirect switches between
 *   them at runtime.
 * - The full set of request and set events sway listens to is wired up, so
 *   X11 clients can ask for close/move/resize/minimize and can change their
 *   class, window type or decorations after mapping.
 */

static void
xwayland_resolve_atoms(void)
{
	xcb_intern_atom_cookie_t cookies[MONO_XWAYLAND_ATOM_LAST];
	xcb_connection_t *conn;
	size_t i;

	conn = xcb_connect(xwayland->display_name, NULL);
	if (conn == NULL || xcb_connection_has_error(conn)) {
		wlr_log(WLR_ERROR, "xwayland: cannot open XCB connection to resolve atoms");
		return;
	}

	for (i = 0; i < MONO_XWAYLAND_ATOM_LAST; i++)
		cookies[i] = xcb_intern_atom(conn, 0,
				strlen(mono_xwayland_atom_names[i]), mono_xwayland_atom_names[i]);

	for (i = 0; i < MONO_XWAYLAND_ATOM_LAST; i++) {
		xcb_generic_error_t *error = NULL;
		xcb_intern_atom_reply_t *reply =
				xcb_intern_atom_reply(conn, cookies[i], &error);
		if (reply && !error)
			mono_xwayland_atoms[i] = reply->atom;
		else
			wlr_log(WLR_ERROR, "xwayland: could not resolve atom %s",
					mono_xwayland_atom_names[i]);
		free(reply);
		free(error);
	}

	xcb_disconnect(conn);
	mono_xwayland_atoms_ready = 1;
}


/* A window that becomes a dialog/utility/toolbar/splash after it was mapped
 * should float like one; a plain window keeps its current state. */
static void
x11_update_float_type(Client *c)
{
	if (client_is_unmanaged(c) || !c->mon || c->isfloating || c->isfullscreen)
		return;
	if (!client_is_float_type(c))
		return;
	setfloating(c, 1);
	focusclient(c, 1);
	printstatus();
}


void
activatex11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, activate);
	struct wlr_xwayland_surface *xsurface = c->surface.xwayland;

	/* Only "managed" windows can be activated */
	if (client_is_unmanaged(c))
		return;

	/* Sway restores a minimized client before activating it, otherwise the
	 * request has no visible effect. */
	if (xsurface->minimized)
		wlr_xwayland_surface_set_minimized(xsurface, 0);
	wlr_xwayland_surface_activate(xsurface, 1);
}


void
associatex11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, associate);

	LISTEN(&client_surface(c)->events.map, &c->map, mapnotify);
	LISTEN(&client_surface(c)->events.unmap, &c->unmap, unmapnotify);
	LISTEN(&client_surface(c)->events.commit, &c->commit, commitx11);
}


/* X11 clients change their surface size directly (video players, some
 * dialogs). For floating windows that size is authoritative; tiled windows
 * stay under dwindle's control. */
void
commitx11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, commit);
	struct wlr_surface *surface = client_surface(c);
	struct wlr_box geom;

	if (!surface || !surface->mapped)
		return;

	if (client_is_unmanaged(c)) {
		if (c->scene)
			wlr_scene_node_set_position(&c->scene->node,
					c->surface.xwayland->x, c->surface.xwayland->y);
		return;
	}

	if (!c->isfloating || c->isfullscreen || !c->mon || canvas_active(c))
		return;
	if (surface->current.width == c->geom.width - (int)(2 * c->bw)
			&& surface->current.height == c->geom.height - (int)(2 * c->bw))
		return;

	geom = c->geom;
	geom.width = surface->current.width + 2 * c->bw;
	geom.height = surface->current.height + 2 * c->bw;
	resize(c, geom, 0);
}


void
configurex11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, configure);
	struct wlr_xwayland_surface_configure_event *event = data;
	if (!client_surface(c) || !client_surface(c)->mapped) {
		wlr_xwayland_surface_configure(c->surface.xwayland,
				event->x, event->y, event->width, event->height);
		return;
	}
	if (client_is_unmanaged(c)) {
		wlr_scene_node_set_position(&c->scene->node, event->x, event->y);
		wlr_xwayland_surface_configure(c->surface.xwayland,
				event->x, event->y, event->width, event->height);
		return;
	}
	if ((c->isfloating && c != grabc) || !c->mon->lt[c->mon->sellt]->arrange) {
		if (canvas_active(c))
			canvas_restore(c);
		resize(c, (struct wlr_box){.x = event->x - c->bw,
				.y = event->y - c->bw - c->tb, .width = event->width + c->bw * 2,
				.height = event->height + c->bw * 2 + c->tb}, 0);
		if (canvas_active(c)) {
			c->world_x = c->geom.x;
			c->world_y = c->geom.y;
			c->world_width = c->geom.width;
			c->world_height = c->geom.height;
			canvas_layout(c->mon);
		}
	} else {
		arrange(c->mon);
	}
}


void
createnotifyx11(struct wl_listener *listener, void *data)
{
	struct wlr_xwayland_surface *xsurface = data;
	Client *c;

	/* Allocate a Client for this surface */
	c = xsurface->data = ecalloc(1, sizeof(*c));
	c->surface.xwayland = xsurface;
	c->type = X11;
	c->x11_unmanaged = xsurface->override_redirect;
	c->x11_csd = xsurface->decorations
			!= WLR_XWAYLAND_SURFACE_DECORATIONS_ALL;
	client_update_borders(c);

	/* Listen to the various events it can emit */
	LISTEN(&xsurface->events.associate, &c->associate, associatex11);
	LISTEN(&xsurface->events.destroy, &c->destroy, destroynotify);
	LISTEN(&xsurface->events.dissociate, &c->dissociate, dissociatex11);
	LISTEN(&xsurface->events.request_activate, &c->activate, activatex11);
	LISTEN(&xsurface->events.request_configure, &c->configure, configurex11);
	LISTEN(&xsurface->events.request_fullscreen, &c->fullscreen, fullscreennotify);
	LISTEN(&xsurface->events.request_close, &c->request_close, requestclosex11);
	LISTEN(&xsurface->events.request_minimize, &c->request_minimize, requestminimizex11);
	LISTEN(&xsurface->events.request_move, &c->request_move, requestmovex11);
	LISTEN(&xsurface->events.request_resize, &c->request_resize, requestresizex11);
	LISTEN(&xsurface->events.set_class, &c->set_class, setclassx11);
	LISTEN(&xsurface->events.set_decorations, &c->set_decorations,
			setdecorationsx11);
	LISTEN(&xsurface->events.set_geometry, &c->set_geometry, setgeometryx11);
	LISTEN(&xsurface->events.set_hints, &c->set_hints, sethints);
	LISTEN(&xsurface->events.set_override_redirect, &c->override_redirect,
			override_redirectx11);
	LISTEN(&xsurface->events.set_title, &c->set_title, updatetitle);
	LISTEN(&xsurface->events.set_window_type, &c->set_window_type,
			setwindowtypex11);
}


void
dissociatex11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, dissociate);
	wl_list_remove(&c->map.link);
	wl_list_remove(&c->unmap.link);
	wl_list_remove(&c->commit.link);
}


/* Rebuild the client as managed or unmanaged when the override-redirect
 * property changes, mirroring sway's view <-> unmanaged handoff. */
void
override_redirectx11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, override_redirect);
	struct wlr_surface *surface = client_surface(c);
	int unmanaged = c->surface.xwayland->override_redirect;
	int mapped = surface && surface->mapped;

	if (unmanaged == c->x11_unmanaged)
		return;

	if (mapped)
		unmapnotify(&c->unmap, NULL);
	c->x11_unmanaged = unmanaged;
	if (mapped)
		mapnotify(&c->map, NULL);
}


void
requestclosex11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, request_close);

	if (client_surface(c) && client_surface(c)->mapped)
		client_send_close(c);
}


void
requestminimizex11(struct wl_listener *listener, void *data)
{
	struct wlr_xwayland_minimize_event *event = data;
	Client *c = wl_container_of(listener, c, request_minimize);
	Client *focus;

	if (!client_surface(c) || !client_surface(c)->mapped)
		return;

	focus = c->mon ? focustop(c->mon) : NULL;
	wlr_xwayland_surface_set_minimized(c->surface.xwayland,
			event->minimize && c != focus);
}


void
requestmovex11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, request_move);

	if (!client_surface(c) || !client_surface(c)->mapped
			|| client_is_unmanaged(c) || !c->isfloating || c->isfullscreen)
		return;
	if (cursor_mode != CurNormal && cursor_mode != CurPressed)
		return;

	grabc = c;
	cursor_mode = CurMove;
	grabcx = (int)round(cursor->x) - c->geom.x;
	grabcy = (int)round(cursor->y) - c->geom.y;
	wlr_cursor_set_xcursor(cursor, cursor_mgr, "all-scroll");
}


void
requestresizex11(struct wl_listener *listener, void *data)
{
	struct wlr_xwayland_resize_event *event = data;
	Client *c = wl_container_of(listener, c, request_resize);

	if (!client_surface(c) || !client_surface(c)->mapped
			|| client_is_unmanaged(c) || !c->isfloating || c->isfullscreen)
		return;
	if (cursor_mode != CurNormal && cursor_mode != CurPressed)
		return;

	grabc = c;
	cursor_mode = CurResize;
	resize_preserve_ratio = 0;
	resize_edges = event->edges;
	resize_orig = c->geom;
	grabcx = (int)round(cursor->x);
	grabcy = (int)round(cursor->y);
	wlr_cursor_set_xcursor(cursor, cursor_mgr,
			resize_cursor_name(resize_edges));
}


void
setclassx11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, set_class);

	x11_update_float_type(c);
	titlebar_update_title(c);
	if (c->mon) {
		tabbar_refresh(c->mon);
		dwindle_refresh_tabbar_for(c);
	}
	printstatus();
}


/* _NET_WM_WINDOW_TYPE_* decorations changed: drop or restore the server-side
 * border so CSD clients don't end up with a doubled titlebar. */
void
setdecorationsx11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, set_decorations);
	int csd = c->surface.xwayland->decorations
			!= WLR_XWAYLAND_SURFACE_DECORATIONS_ALL;

	if (csd == c->x11_csd)
		return;
	c->x11_csd = csd;
	if (client_is_unmanaged(c) || !c->mon || c->isfullscreen)
		return;

	client_update_borders(c);
	arrange(c->mon);
	resize(c, c->geom, 0);
	printstatus();
}


void
setgeometryx11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, set_geometry);

	if (!client_is_unmanaged(c) || !c->scene || !client_surface(c)
			|| !client_surface(c)->mapped)
		return;
	wlr_scene_node_set_position(&c->scene->node,
			c->surface.xwayland->x, c->surface.xwayland->y);
}


void
sethints(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, set_hints);
	struct wlr_surface *surface = client_surface(c);
	if (c == focustop(selmon) || !c->surface.xwayland->hints)
		return;

	c->isurgent = xcb_icccm_wm_hints_get_urgency(c->surface.xwayland->hints);
	printstatus();

	if (client_is_unmanaged(c) || !surface || !surface->mapped)
		return;
	if (c->isurgent)
		client_set_border_color(c, cfg.appearance.inner_urgent_color,
				cfg.appearance.outer_urgent_color);
	else
		client_set_border_color(c, cfg.appearance.inner_border_color,
				cfg.appearance.outer_border_color);
}


void
setwindowtypex11(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, set_window_type);

	x11_update_float_type(c);
	printstatus();
}


void
xwaylandready(struct wl_listener *listener, void *data)
{
	struct wlr_xcursor *xcursor;
	struct wlr_xcursor_image *image;

	/* Resolve the window-type atoms while the X server is up. */
	xwayland_resolve_atoms();

	/* assign the one and only seat */
	wlr_xwayland_set_seat(xwayland, seat);

	/* Set the default XWayland cursor to match the rest of mono. */
	if ((xcursor = wlr_xcursor_manager_get_xcursor(cursor_mgr, "default", 1))) {
		image = xcursor->images[0];
		wlr_xwayland_set_cursor(xwayland,
				wlr_xcursor_image_get_buffer(image),
				image->hotspot_x, image->hotspot_y);
	}
}

#endif
