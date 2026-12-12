/* Included by monograph/main.c; do not compile separately. */

/* Client/window lifecycle, focus, tags, fullscreen and tiling entrypoint. */

static void clear_preselect(void);

/* function implementations */
void
applybounds(Client *c, struct wlr_box *bbox)
{
	/* set minimum possible */
	c->geom.width = MAX(1 + 2 * (int)c->bw, c->geom.width);
	c->geom.height = MAX(1 + 2 * (int)c->bw + c->tb, c->geom.height);

	if (c->geom.x >= bbox->x + bbox->width)
		c->geom.x = bbox->x + bbox->width - c->geom.width;
	if (c->geom.y >= bbox->y + bbox->height)
		c->geom.y = bbox->y + bbox->height - c->geom.height;
	if (c->geom.x + c->geom.width <= bbox->x)
		c->geom.x = bbox->x;
	if (c->geom.y + c->geom.height <= bbox->y)
		c->geom.y = bbox->y;
}


void
applyrules(Client *c)
{
	/* rule matching */
	const char *appid, *title;
	uint32_t newtags = 0;
	int i, ri;
	Monitor *mon = selmon, *m;

	appid = client_get_appid(c);
	title = client_get_title(c);

	for (ri = 0; ri < cfg.nrules; ri++) {
		const CfgRule *r = &cfg.rules[ri];
		if ((!r->title[0] || strstr(title, r->title))
				&& (!r->app_id[0] || strstr(appid, r->app_id))) {
			c->isfloating = r->floating;
			newtags |= r->tags;
			i = 0;
			wl_list_for_each(m, &mons, link) {
				if (r->monitor == i++)
					mon = m;
			}
		}
	}

	c->isfloating |= client_is_float_type(c);
	setmon(c, mon, newtags);
}


void
commitnotify(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, commit);
	c->render_valid = 0;

	if (c->surface.xdg->initial_commit) {
		/*
		 * Get the monitor this client will be rendered on
		 * Note that if the user set a rule in which the client is placed on
		 * a different monitor based on its title, this will likely select
		 * a wrong monitor.
		 */
		applyrules(c);
		if (c->mon) {
			client_set_scale(client_surface(c), c->mon->wlr_output->scale);
		}
		setmon(c, NULL, 0); /* Make sure to reapply rules in mapnotify() */

		wlr_xdg_toplevel_set_wm_capabilities(c->surface.xdg->toplevel,
				WLR_XDG_TOPLEVEL_WM_CAPABILITIES_FULLSCREEN);
		if (c->decoration)
			requestdecorationmode(&c->set_decoration_mode, c->decoration);
		wlr_xdg_toplevel_set_size(c->surface.xdg->toplevel, 0, 0);
		return;
	}

	if (!canvas_active(c)) {
		resize(c, c->geom, (c->isfloating && !c->isfullscreen));
	}

	/* mark a pending resize as completed */
	if (c->resize && c->resize <= c->surface.xdg->current.configure_serial)
		c->resize = 0;
	/* Scene helpers run later in this commit and reset buffer geometry.
	 * Reapply the visual transform after all of them have finished. */
	if (client_surface(c)->mapped && !wl_list_empty(&c->canvas_nodes)
			&& !c->canvas_refresh)
		c->canvas_refresh = wl_event_loop_add_idle(event_loop, canvas_refresh_idle, c);
}


void
commitpopup(struct wl_listener *listener, void *data)
{
	struct wlr_surface *surface = data;
	struct wlr_xdg_popup *popup = wlr_xdg_popup_try_from_wlr_surface(surface);
	LayerSurface *l = NULL;
	Client *c = NULL;
	struct wlr_box box;
	int type = -1;

	if (!popup->base->initial_commit)
		return;

	type = toplevel_from_wlr_surface(popup->base->surface, &c, &l);
	if (!popup->parent || type < 0)
		return;
	popup->base->surface->data = wlr_scene_xdg_surface_create(
			popup->parent->data, popup->base);
	if ((l && !l->mon) || (c && !c->mon)) {
		wlr_xdg_popup_destroy(popup);
		return;
	}
	box = type == LayerShell ? l->mon->m : c->mon->w;
	box.x -= (type == LayerShell ? l->scene->node.x : c->geom.x);
	box.y -= (type == LayerShell ? l->scene->node.y : c->geom.y);
	wlr_xdg_popup_unconstrain_from_box(popup, &box);
	if (c && canvas_active(c)) {
		canvas_restore(c);
		canvas_layout(c->mon);
	}
	wl_list_remove(&listener->link);
	free(listener);
}


void
createdecoration(struct wl_listener *listener, void *data)
{
	struct wlr_xdg_toplevel_decoration_v1 *deco = data;
	Client *c = deco->toplevel->base->data;
	c->decoration = deco;

	LISTEN(&deco->events.request_mode, &c->set_decoration_mode, requestdecorationmode);
	LISTEN(&deco->events.destroy, &c->destroy_decoration, destroydecoration);

	requestdecorationmode(&c->set_decoration_mode, deco);
}


void
createnotify(struct wl_listener *listener, void *data)
{
	/* This event is raised when a client creates a new toplevel (application window). */
	struct wlr_xdg_toplevel *toplevel = data;
	Client *c = NULL;

	/* Allocate a Client for this surface */
	c = toplevel->base->data = ecalloc(1, sizeof(*c));
	c->surface.xdg = toplevel->base;
	client_update_borders(c);

	LISTEN(&toplevel->base->surface->events.commit, &c->commit, commitnotify);
	LISTEN(&toplevel->base->surface->events.map, &c->map, mapnotify);
	LISTEN(&toplevel->base->surface->events.unmap, &c->unmap, unmapnotify);
	LISTEN(&toplevel->events.destroy, &c->destroy, destroynotify);
	LISTEN(&toplevel->events.request_fullscreen, &c->fullscreen, fullscreennotify);
	LISTEN(&toplevel->events.request_maximize, &c->maximize, maximizenotify);
	LISTEN(&toplevel->events.set_title, &c->set_title, updatetitle);
}


void
destroydecoration(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, destroy_decoration);

	wl_list_remove(&c->destroy_decoration.link);
	wl_list_remove(&c->set_decoration_mode.link);
	c->decoration = NULL;
}


void
destroynotify(struct wl_listener *listener, void *data)
{
	/* Called when the xdg_toplevel is destroyed. */
	Client *c = wl_container_of(listener, c, destroy);
	wl_list_remove(&c->destroy.link);
	wl_list_remove(&c->set_title.link);
	wl_list_remove(&c->fullscreen.link);
#ifdef XWAYLAND
	if (c->type != XDGShell) {
		wl_list_remove(&c->activate.link);
		wl_list_remove(&c->associate.link);
		wl_list_remove(&c->configure.link);
		wl_list_remove(&c->dissociate.link);
		wl_list_remove(&c->override_redirect.link);
		wl_list_remove(&c->request_close.link);
		wl_list_remove(&c->request_minimize.link);
		wl_list_remove(&c->request_move.link);
		wl_list_remove(&c->request_resize.link);
		wl_list_remove(&c->set_class.link);
		wl_list_remove(&c->set_decorations.link);
		wl_list_remove(&c->set_geometry.link);
		wl_list_remove(&c->set_hints.link);
		wl_list_remove(&c->set_window_type.link);
	} else
#endif
	{
		wl_list_remove(&c->commit.link);
		wl_list_remove(&c->map.link);
		wl_list_remove(&c->unmap.link);
		wl_list_remove(&c->maximize.link);
	}
	if (c == preselect_target)
		clear_preselect();
	if (c == grabc) {
		if (cursor_mode == CurTileDrag)
			clear_preselect();
		cursor_mode = CurNormal;
		grabc = NULL;
		tile_resize_edges = 0;
	}
	/* The decoration can outlive its toplevel, e.g. when clients are torn
	 * down at shutdown; its listeners must not point into freed memory */
	if (c->decoration)
		destroydecoration(&c->destroy_decoration, NULL);
	free(c);
}


void
focusclient(Client *c, int lift)
{
	struct wlr_surface *old = seat->keyboard_state.focused_surface;
	int unused_lx, unused_ly, old_client_type;
	Client *old_c = NULL;
	LayerSurface *old_l = NULL;

	if (locked)
		return;

	/* Raise client in stacking order if requested */
	if (c && lift)
		wlr_scene_node_raise_to_top(&c->scene->node);

	if (c && client_surface(c) == old)
		return;

	if ((old_client_type = toplevel_from_wlr_surface(old, &old_c, &old_l)) == XDGShell) {
		struct wlr_xdg_popup *popup, *tmp;
		wl_list_for_each_safe(popup, tmp, &old_c->surface.xdg->popups, link)
			wlr_xdg_popup_destroy(popup);
	}

	/* Put the new client atop the focus stack and select its monitor */
	if (c && !client_is_unmanaged(c)) {
		wl_list_remove(&c->flink);
		wl_list_insert(&fstack, &c->flink);
		selmon = c->mon;
		c->isurgent = 0;

		/* Track focused client for dwindle insertion anchor */
		if (c->mon && !c->isfloating && !c->isfullscreen)
			c->mon->dwindle_focus[current_tag_idx(c->mon)] = c;

		/* Don't change border color if there is an exclusive focus or we are
		 * handling a drag operation */
		if (!exclusive_focus && !seat->drag)
			client_set_border_color(c, cfg.appearance.inner_focus_color, cfg.appearance.outer_focus_color);
	}

	/* Deactivate old client if focus is changing */
	if (old && (!c || client_surface(c) != old)) {
		/* If an overlay is focused, don't focus or activate the client,
		 * but only update its position in fstack to render its border with the focus colors
		 * and focus it after the overlay is closed. */
		if (old_client_type == LayerShell && wlr_scene_node_coords(
					&old_l->scene->node, &unused_lx, &unused_ly)
				&& old_l->layer_surface->current.layer >= ZWLR_LAYER_SHELL_V1_LAYER_TOP) {
			return;
		} else if (old_c && old_c == exclusive_focus && client_wants_focus(old_c)) {
			return;
		/* Don't deactivate old client if the new one wants focus, as this causes issues with winecfg
		 * and probably other clients */
		} else if (old_c && !client_is_unmanaged(old_c) && (!c || !client_wants_focus(c))) {
			client_set_border_color(old_c,
					old_c->isurgent ? cfg.appearance.inner_urgent_color
							: cfg.appearance.inner_border_color,
					old_c->isurgent ? cfg.appearance.outer_urgent_color
							: cfg.appearance.outer_border_color);

			client_activate_surface(old, 0);
		}
	}
	printstatus();

	if (!c) {
		/* With no client, all we have left is to clear focus */
		wlr_seat_keyboard_notify_clear_focus(seat);
		return;
	}

	if (c->mon) {
		if (monitor_tabbed(c->mon))
			tabbed_focus_changed(c->mon);
		else
			dwindle_focus_changed(c->mon, c);
	}

	/* Change cursor surface */
	motionnotify(0, NULL, 0, 0, 0, 0);

	/* Have a client, so focus its top-level wlr_surface */
	client_notify_enter(client_surface(c), wlr_seat_get_keyboard(seat));

	/* Activate the new client */
	client_activate_surface(client_surface(c), 1);
}


void
focusmon(const Arg *arg)
{
	int i = 0, nmons = wl_list_length(&mons);
	/* selmon is NULL while every output is disabled */
	if (!selmon)
		return;
	if (nmons) {
		do /* don't switch to disabled mons */
			selmon = dirtomon(arg->i);
		while (!selmon->wlr_output->enabled && i++ < nmons);
	}
	focusclient(focustop(selmon), 1);
}


/* Return the centre point of a client's geometry. */
static void
client_center(Client *c, int *cx, int *cy)
{
	*cx = c->geom.x + c->geom.width  / 2;
	*cy = c->geom.y + c->geom.height / 2;
}


/* focusdir is basically spatial focus in a cardinal direction.
 * arg->i: WLR_DIRECTION_LEFT, RIGHT, UP, DOWN.
 * It finds the nearest tiled visible client whose centre lies in the
 * requested half-plane relative to the focused client's centre */
void
focusdir(const Arg *arg)
{
	Client *c, *best = NULL;
	Client *sel = focustop(selmon);
	int sx, sy, cx, cy;
	double bestdist = 1e18, dist;

	if (!sel || (sel->isfullscreen && !client_has_children(sel)))
		return;

	if (monitor_tabbed(selmon)) {
		int dir = (arg->i == WLR_DIRECTION_LEFT || arg->i == WLR_DIRECTION_UP)
				? -1 : 1;
		tabbed_focus_step(selmon, dir);
		return;
	}

	/* Left/right in a nested tab group walks the tabs directly. */
	DwindleNode *tabbed = dwindle_tabbed_ancestor(sel);
	if (tabbed && (arg->i == WLR_DIRECTION_LEFT
			|| arg->i == WLR_DIRECTION_RIGHT)) {
		DwindleNode *leaf = dwindle_find_leaf(tabbed, sel);
		if (leaf && leaf->parent == tabbed) {
			int idx = -1;
			for (int i = 0; i < tabbed->ntabs; i++)
				if (tabbed->tabs[i] == leaf) {
					idx = i;
					break;
				}
			int next = idx + (arg->i == WLR_DIRECTION_LEFT ? -1 : 1);
			if (idx >= 0 && next >= 0 && next < tabbed->ntabs) {
				DwindleNode *target =
					dwindle_first_leaf(tabbed->tabs[next]);
				if (target && target->client) {
					focusclient(target->client, 1);
					return;
				}
			}
		}
	}

	client_center(sel, &sx, &sy);

	wl_list_for_each(c, &clients, link) {
		if (c == sel || !VISIBLEON(c, selmon) || c->isfloating)
			continue;

		client_center(c, &cx, &cy);

		/* the candidate must be in the requested direction. */
		switch (arg->i) {
		case WLR_DIRECTION_LEFT:  if (cx >= sx) continue; break;
		case WLR_DIRECTION_RIGHT: if (cx <= sx) continue; break;
		case WLR_DIRECTION_UP:    if (cy >= sy) continue; break;
		case WLR_DIRECTION_DOWN:  if (cy <= sy) continue; break;
		default: return;
		}

		dist = (double)(cx - sx) * (cx - sx) + (double)(cy - sy) * (cy - sy);
		if (dist < bestdist) {
			bestdist = dist;
			best = c;
		}
	}

	if (best)
		focusclient(best, 1);
}


/* We probably should change the name of this: it sounds like it
 * will focus the topmost client of this mon, when actually will
 * only return that client */
Client *
focustop(Monitor *m)
{
	Client *c;
	wl_list_for_each(c, &fstack, flink) {
		if (VISIBLEON(c, m))
			return c;
	}
	return NULL;
}


void
fullscreennotify(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, fullscreen);
	setfullscreen(c, client_wants_fullscreen(c));
}


void
killclient(const Arg *arg)
{
	Client *sel = focustop(selmon);
	if (sel)
		client_send_close(sel);
}


void
mapnotify(struct wl_listener *listener, void *data)
{
	/* Called when the surface is mapped, or ready to display on-screen. */
	Client *p = NULL;
	Client *w, *c = wl_container_of(listener, c, map);
	Monitor *m;
	int i;

#ifdef XWAYLAND
	if (client_is_x11(c))
		c->x11_unmanaged = c->surface.xwayland->override_redirect;
#endif
	client_update_borders(c);

	/* Create scene tree for this client and its border */
	c->scene = client_surface(c)->data = wlr_scene_tree_create(layers[LyrTile]);
	wl_list_init(&c->canvas_nodes);
	c->visual_scale = 1.0;
	c->opacity = 1.0;
	c->slide_opacity_from = 1.0;
	LISTEN(&client_surface(c)->events.new_subsurface, &c->new_subsurface,
			canvas_new_subsurface);
	/* Enabled later by a call to arrange() */
	wlr_scene_node_set_enabled(&c->scene->node, client_is_unmanaged(c));
	c->scene_surface = c->type == XDGShell
			? wlr_scene_xdg_surface_create(c->scene, c->surface.xdg)
			: wlr_scene_subsurface_tree_create(c->scene, client_surface(c));
	c->scene->node.data = c->scene_surface->node.data = c;

	client_get_geometry(c, &c->geom);

	/* Handle unmanaged clients first so we can return prior create borders */
	if (client_is_unmanaged(c)) {
		/* Unmanaged clients are always floating and borderless. */
		wlr_scene_node_reparent(&c->scene->node, layers[LyrFloat]);
		wlr_scene_node_set_position(&c->scene->node, c->geom.x, c->geom.y);
		client_set_size(c, c->geom.width, c->geom.height);
		if (client_wants_focus(c)) {
			focusclient(c, 1);
			exclusive_focus = c;
		}
		goto unset_fullscreen;
	}

	for (i = 0; i < 4; i++) {
		c->inner_border[i] = wlr_scene_rect_create(c->scene, 0, 0,
				c->isurgent ? cfg.appearance.inner_urgent_color : cfg.appearance.inner_border_color);
		c->inner_border[i]->node.data = c;

		c->outer_border[i] = wlr_scene_rect_create(c->scene, 0, 0,
				c->isurgent ? cfg.appearance.outer_urgent_color : cfg.appearance.outer_border_color);
		c->outer_border[i]->node.data = c;
	}
	titlebar_create(c);
	client_set_border_color(c,
			c->isurgent ? cfg.appearance.inner_urgent_color : cfg.appearance.inner_border_color,
			c->isurgent ? cfg.appearance.outer_urgent_color : cfg.appearance.outer_border_color);

	/* Initialize client geometry with room for border and titlebar */
	client_set_tiled(c, WLR_EDGE_TOP | WLR_EDGE_BOTTOM | WLR_EDGE_LEFT | WLR_EDGE_RIGHT);
	c->geom.width += 2 * c->bw;
	c->geom.height += 2 * c->bw + c->tb;

	/* Insert this client into client lists. */
	wl_list_insert(&clients, &c->link);
	wl_list_insert(&fstack, &c->flink);

	/* Set initial monitor, tags, floating status, and focus:
	 * we always consider floating, clients that have parent and thus
	 * we set the same tags and monitor as its parent.
	 * If there is no parent, apply rules */
	if ((p = client_get_parent(c))) {
		c->isfloating = 1;
		setmon(c, p->mon, p->tags);
	} else {
		applyrules(c);
	}

	if (c->mon && c->mon == selmon && (c->mon->canvas_tags & c->mon->tagset[c->mon->seltags])) {
		c->world_x = c->mon->m.x + c->mon->canvas_x
				+ (cursor->x - c->mon->m.x) / c->mon->zoom - c->geom.width / 2.0;
		c->world_y = c->mon->m.y + c->mon->canvas_y
				+ (cursor->y - c->mon->m.y) / c->mon->zoom - c->geom.height / 2.0;
		c->world_width = c->geom.width;
		c->world_height = c->geom.height;
		c->world_set = 1;
		canvas_layout(c->mon);
	}

	/* Moves from here on animate; the initial placement does not */
	c->placed = 1;
	anim_open(c);
	printstatus();

unset_fullscreen:
	m = c->mon ? c->mon : xytomon(c->geom.x, c->geom.y);
	wl_list_for_each(w, &clients, link) {
		if (w != c && w != p && w->isfullscreen && m == w->mon && (w->tags & c->tags))
			setfullscreen(w, 0);
	}
}


void
maximizenotify(struct wl_listener *listener, void *data)
{
	/* This event is raised when a client would like to maximize itself,
	 * typically because the user clicked on the maximize button on
	 * client-side decorations. mono doesn't support maximization, but
	 * to conform to xdg-shell protocol we still must send a configure.
	 * Since xdg-shell protocol v5 we should ignore request of unsupported
	 * capabilities, just schedule a empty configure when the client uses <5
	 * protocol version
	 * wlr_xdg_surface_schedule_configure() is used to send an empty reply. */
	Client *c = wl_container_of(listener, c, maximize);
	if (c->surface.xdg->initialized
			&& wl_resource_get_version(c->surface.xdg->toplevel->resource)
					<  XDG_TOPLEVEL_STATE_TILED_BOTTOM_SINCE_VERSION)
		wlr_xdg_surface_schedule_configure(c->surface.xdg);
}


void
requestdecorationmode(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, set_decoration_mode);
	if (c->surface.xdg->initialized)
		wlr_xdg_toplevel_decoration_v1_set_mode(c->decoration,
				WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
}


void
resize(Client *c, struct wlr_box geo, int interact)
{
	struct wlr_box *bbox, from, target = c->geom;
	double from_scale = client_frame_scale(c, anim_now());

	if (!c->mon || !client_surface(c)->mapped)
		return;

	bbox = interact ? &sgeom : &c->mon->w;
	from = client_displayed_geom(c, anim_now());

	client_set_bounds(c, geo.width, geo.height);
	c->geom = geo;
	/* Tiled geometry is authoritative. applybounds() enforces the minimum
	 * frame size, which would make a 1px tile expand over its neighbour
	 * when a dwindle tree gets very deep. Floating windows still clamp. */
	if (c->isfloating || client_is_unmanaged(c))
		applybounds(c, bbox);

	/* Pointer moves and resizes follow the pointer directly so the dragged
	 * edge tracks it without a 300 ms lag. Layout changes, fullscreen
	 * transitions and canvas placement ease from the displayed box.
	 * commitnotify() resizes to the same target on every client commit,
	 * which must leave a running animation alone. */
	if (wlr_box_equal(&target, &c->geom))
		;
	else if (!c->placed || interact || cursor_mode == CurTileResize
			|| canvas_active(c))
		c->geom_start = 0;
	else if (!wlr_box_equal(&from, &c->geom) && (c->geom_start = anim_start(c->mon))) {
		c->geom_from = from;
		c->geom_scale_from = from_scale;
	}

	/* this is a no-op if size hasn't changed */
	c->resize = client_set_size(c,
			MAX(1, c->geom.width - 2 * (int)c->bw),
			MAX(1, c->geom.height - 2 * (int)c->bw - c->tb));
	client_render(c);
}


/* Nearest dwindle ancestor whose split runs along the requested axis and
 * whose focused child has a sibling on the requested side. */
static DwindleNode *
dwindle_resize_parent(DwindleNode *leaf, uint32_t axis, int *child_index)
{
	int vertical = (axis & RESIZE_AXIS_VERTICAL) != 0;
	int allow_first = axis != WLR_EDGE_TOP && axis != WLR_EDGE_LEFT;
	int allow_last = axis != WLR_EDGE_RIGHT && axis != WLR_EDGE_BOTTOM;
	DwindleNode *child = leaf;

	for (DwindleNode *parent = child->parent; parent;
			child = parent, parent = parent->parent) {
		int index = parent->children[0] == child ? 0 : 1;

		if (parent->split_top != vertical)
			continue;
		if (!allow_first && index == 0)
			continue;
		if (!allow_last && index == 1)
			continue;

		*child_index = index;
		return parent;
	}
	return NULL;
}


static int
resize_tiled_client(Client *c, uint32_t axis, int amount, int unit)
{
	Monitor *m = c->mon;
	DwindleNode *root = m->dwindle_root[current_tag_idx(m)];
	DwindleNode *leaf = root ? dwindle_find_leaf(root, c) : NULL;
	DwindleNode *parent;
	int index = 0, vertical, dim, gap;
	float delta;

	if (!leaf || !(parent = dwindle_resize_parent(leaf, axis, &index)))
		return 0;

	vertical = parent->split_top;
	dim = vertical ? parent->box.height : parent->box.width;
	if (dim <= 0)
		return 0;

	if (unit == ResizeUnitPpt)
		delta = (float)amount / 50.0f;
	else
		delta = (float)amount * 2.0f / dim;

	parent->split_ratio = MAX(0.1f, MIN(1.9f,
			parent->split_ratio + (index == 0 ? delta : -delta)));
	parent->split_fixed = 1;

	gap = (m->gaps && cfg.appearance.gaps) ? (int)cfg.appearance.gaps : 0;
	dwindle_relayout(m, gap);
	return 1;
}


static void
resize_floating_client(Client *c, uint32_t axis, int amount, int unit)
{
	struct wlr_box box = c->geom;
	int min_width = 1 + 2 * (int)c->bw;
	int min_height = min_width + c->tb;
	int dx = 0, dy = 0;

	if (unit == ResizeUnitPpt) {
		int dim = (axis & RESIZE_AXIS_HORIZONTAL)
				? c->mon->w.width : c->mon->w.height;
		amount = dim * amount / 100;
	}

	if (axis == RESIZE_AXIS_HORIZONTAL) {
		dx = -amount / 2;
		box.width += amount;
	} else if (axis == RESIZE_AXIS_VERTICAL) {
		dy = -amount / 2;
		box.height += amount;
	} else if (axis & WLR_EDGE_LEFT) {
		dx = -amount;
		box.width += amount;
	} else if (axis & WLR_EDGE_RIGHT) {
		box.width += amount;
	} else if (axis & WLR_EDGE_TOP) {
		dy = -amount;
		box.height += amount;
	} else if (axis & WLR_EDGE_BOTTOM) {
		box.height += amount;
	} else {
		return;
	}
	box.x += dx;
	box.y += dy;

	if (box.width < min_width) {
		if (axis == WLR_EDGE_LEFT)
			box.x = c->geom.x + c->geom.width - min_width;
		else if (axis == RESIZE_AXIS_HORIZONTAL)
			box.x = c->geom.x + (c->geom.width - min_width) / 2;
		else
			box.x = c->geom.x;
		box.width = min_width;
	}
	if (box.height < min_height) {
		if (axis == WLR_EDGE_TOP)
			box.y = c->geom.y + c->geom.height - min_height;
		else if (axis == RESIZE_AXIS_VERTICAL)
			box.y = c->geom.y + (c->geom.height - min_height) / 2;
		else
			box.y = c->geom.y;
		box.height = min_height;
	}

	resize(c, box, 1);
}


static void
resizeclient(int grow, uint32_t axis, int amount, int unit)
{
	Client *c = focustop(selmon);

	if (!c || c->isfullscreen || !c->mon)
		return;
	if (amount <= 0)
		amount = 10;
	if (!grow)
		amount = -amount;

	if (c->isfloating) {
		if (unit == ResizeUnitDefault)
			unit = ResizeUnitPx;
		resize_floating_client(c, axis, amount, unit);
	} else {
		if (unit == ResizeUnitDefault)
			unit = ResizeUnitPpt;
		resize_tiled_client(c, axis, amount, unit);
	}
}


static void
resizeclientset(uint32_t axis, int amount, int unit)
{
	Client *c = focustop(selmon);
	int vertical, target, current;

	if (!c || c->isfullscreen || !c->mon || amount <= 0)
		return;

	vertical = (axis & RESIZE_AXIS_VERTICAL) != 0;
	if (unit == ResizeUnitPpt)
		amount = (vertical ? c->mon->w.height : c->mon->w.width)
				* amount / 100;

	if (c->isfloating) {
		struct wlr_box box = c->geom;
		int min_size = 1 + 2 * (int)c->bw;

		amount = MAX(min_size, amount);
		if (vertical) {
			box.y -= (amount - box.height) / 2;
			box.height = amount;
		} else {
			box.x -= (amount - box.width) / 2;
			box.width = amount;
		}
		resize(c, box, 1);
		return;
	}

	current = vertical ? c->geom.height : c->geom.width;
	target = amount;
	resize_tiled_client(c, axis, target - current, ResizeUnitPx);
}


static void
move_floating_client(Client *c, int direction, int amount)
{
	struct wlr_box box = c->geom;

	switch (direction) {
	case WLR_DIRECTION_LEFT: box.x -= amount; break;
	case WLR_DIRECTION_RIGHT: box.x += amount; break;
	case WLR_DIRECTION_UP: box.y -= amount; break;
	case WLR_DIRECTION_DOWN: box.y += amount; break;
	default: return;
	}
	struct wlr_box visible;
	if (wlr_box_intersection(&visible, &box, &sgeom))
		resize(c, box, 1);
}


static void
moveclient(int direction, int amount)
{
	Client *c = focustop(selmon);
	Arg arg = {.i = direction};

	if (!c || c->isfullscreen)
		return;
	if (amount <= 0)
		amount = 10;

	if (c->isfloating) {
		move_floating_client(c, direction, amount);
		return;
	}

	/* Move within the dwindle tree; at an edge, move to the next output. */
	if (!swapdir(&arg))
		tagmon(&arg);
}


/* Flip every node in one same-direction block, not just the focused pair.
 * A three-child splith block is stored as nested horizontal nodes; all of
 * them must turn vertical for the result to match Sway's container toggle. */
static void
reorient_dwindle_block(DwindleNode *n, int old_top, int new_top)
{
	if (!dwindle_is_split(n) || n->split_top != old_top)
		return;
	n->split_top = new_top;
	n->split_fixed = 1;
	reorient_dwindle_block(n->children[0], old_top, new_top);
	reorient_dwindle_block(n->children[1], old_top, new_top);
}


static void
splitclient(int kind)
{
	Client *c = focustop(selmon);
	Monitor *m;
	DwindleNode *root, *leaf, *parent;
	int gap, top;

	if (!c || c->isfloating || c->isfullscreen || !c->mon)
		return;
	m = c->mon;
	if (m->lt[m->sellt]->arrange != dwindle)
		return;

	root = m->dwindle_root[current_tag_idx(m)];
	leaf = root ? dwindle_find_leaf(root, c) : NULL;
	if (!leaf)
		return;
	parent = leaf->parent;

	top = parent ? parent->split_top : leaf->split_top;
	switch (kind) {
	case SplitHorizontal: top = 0; break;
	case SplitVertical: top = 1; break;
	case SplitToggle: top = !top; break;
	}

	/* The direction is sticky for the next window too, including when the
	 * focused client is the only tile and has no split parent yet. */
	leaf->split_top = top;

	if (parent && dwindle_is_tabbed(parent)) {
		/* split inside a tab group turns that group into real splits. */
		dwindle_untab(&m->dwindle_root[current_tag_idx(m)], parent, top);
		monitor_update_titlebars(m);
		arrange(m);
		return;
	}

	if (parent) {
		int old_top = parent->split_top;
		DwindleNode *block = parent;

		while (dwindle_is_split(block->parent)
				&& block->parent->split_top == old_top)
			block = block->parent;
		if (top != old_top)
			reorient_dwindle_block(block, old_top, top);
		parent->split_pinned = 1;
	}

	gap = (m->gaps && cfg.appearance.gaps) ? (int)cfg.appearance.gaps : 0;
	dwindle_relayout(m, gap);
}


void
setfloating(Client *c, int floating)
{
	Client *p = client_get_parent(c);
	c->isfloating = floating;
	/* If in floating layout do not change the client's layer */
	if (!c->mon || !client_surface(c)->mapped || !c->mon->lt[c->mon->sellt]->arrange)
		return;
	wlr_scene_node_reparent(&c->scene->node, layers[c->isfullscreen ||
			(p && p->isfullscreen) ? LyrFS
			: c->isfloating ? LyrFloat : LyrTile]);
	arrange(c->mon);
	printstatus();
}


void
setfullscreen(Client *c, int fullscreen)
{
	int was_fullscreen = c->isfullscreen;
	fullscreen = !!fullscreen;
	if (c->scene && !wl_list_empty(&c->canvas_nodes))
		canvas_restore(c);
	c->isfullscreen = fullscreen;
	if (!c->mon || !client_surface(c)->mapped)
		return;
	client_update_borders(c);
	client_set_fullscreen(c, fullscreen);
	wlr_scene_node_reparent(&c->scene->node, layers[c->isfullscreen
			? LyrFS : c->isfloating ? LyrFloat : LyrTile]);

	if (fullscreen) {
		if (!was_fullscreen)
			c->prev = c->geom;
		resize(c, c->mon->m, 0);
	} else if (was_fullscreen) {
		/* restore previous size instead of arrange for floating windows since
		 * client positions are set by the user and cannot be recalculated */
		resize(c, c->prev, 0);
	}
	arrange(c->mon);
	printstatus();
}


void
setlayout(const Arg *arg)
{
	if (!selmon)
		return;
	/* arg->ui is an index into layouts[]. If out of range, just toggle. */
	if (arg && arg->ui < LENGTH(layouts)) {
		if (selmon->lt[selmon->sellt] != &layouts[arg->ui])
			selmon->sellt ^= 1;
		selmon->lt[selmon->sellt] = &layouts[arg->ui];
	} else {
		selmon->sellt ^= 1;
	}
	snprintf(selmon->ltsymbol, sizeof(selmon->ltsymbol), "%s", selmon->lt[selmon->sellt]->symbol);
	monitor_update_titlebars(selmon);
	if (selmon->lt[selmon->sellt]->arrange == tabbed) {
		Client *f = focustop(selmon);

		if (!f || f->isfloating || f->isfullscreen) {
			DwindleNode **root = &selmon->dwindle_root[current_tag_idx(selmon)];
			DwindleNode *leaf = dwindle_first_leaf(*root);

			for (; leaf; leaf = dwindle_next_leaf(leaf))
				if (leaf->client && VISIBLEON(leaf->client, selmon)
						&& !leaf->client->isfloating)
					break;
			if (leaf && leaf->client)
				focusclient(leaf->client, 1);
		}
	}
	arrange(selmon);
	printstatus();
}


/* arg > 1.0 will set mfact absolutely */

void
setmon(Client *c, Monitor *m, uint32_t newtags)
{
	Monitor *oldmon = c->mon;

	if (oldmon == m)
		return;
	canvas_leave(c);
	c->slide_start = 0;
	c->leaving = 0;
	c->mon = m;
	if (!c->isfullscreen || wlr_box_empty(&c->prev))
		c->prev = c->geom;

	/* Scene graph sends surface leave/enter events on move and resize */
	if (oldmon)
		arrange(oldmon);
	if (m) {
		c->tags = newtags ? newtags : m->tagset[m->seltags]; /* assign tags of target monitor */
		c->prev.x = (m->w.width - c->prev.width) / 2 + m->w.x;
		c->prev.y = (m->w.height - c->prev.height) / 2 + m->w.y;
		if (!c->isfullscreen)
			resize(c, c->prev, 0);
		setfullscreen(c, c->isfullscreen); /* This will call arrange(c->mon) */
		setfloating(c, c->isfloating);
	}
	focusclient(focustop(selmon), 1);
}


void
tag(const Arg *arg)
{
	settags(focustop(selmon), arg->ui);
}


static void
settags(Client *c, uint32_t newtags)
{
	newtags &= TAGMASK;
	if (!c || !c->mon || !newtags || c->tags == newtags)
		return;

	/* Capture the displayed window before canvas/layout ownership changes. */
	anim_send(c, newtags);
	canvas_leave(c);
	dwindle_remove_client(c);
	c->tags = newtags;
	focusclient(focustop(c->mon), 1);
	arrange(c->mon);
	printstatus();
}


void
tagmon(const Arg *arg)
{
	Client *sel = focustop(selmon);
	if (sel)
		setmon(sel, dirtomon(arg->i), 0);
}


void
togglefloating(const Arg *arg)
{
	Client *sel = focustop(selmon);
	/* return if fullscreen */
	if (sel && !sel->isfullscreen)
		setfloating(sel, !sel->isfloating);
}


void
togglefullscreen(const Arg *arg)
{
	Client *sel = focustop(selmon);
	if (sel)
		setfullscreen(sel, !sel->isfullscreen);
}


void
togglegaps(const Arg *arg)
{
	if (!selmon)
		return;
	selmon->gaps = !selmon->gaps;
	arrange(selmon);
}


/* swapdir is essentially focusdir but swap */

int
swapdir(const Arg *arg)
{
	Client *c, *other = NULL;
	Client *sel = focustop(selmon);
	int sx, sy, cx, cy;
	double bestdist = 1e18, dist;

	if (!sel || sel->isfloating || sel->isfullscreen)
		return 0;

	if (monitor_tabbed(selmon)) {
		int dir = (arg->i == WLR_DIRECTION_LEFT || arg->i == WLR_DIRECTION_UP)
				? -1 : 1;
		return tabbed_swap_step(selmon, dir);
	}

	/* Reorder a direct tab instead of swapping across the shared box. */
	DwindleNode *tabbed = dwindle_tabbed_ancestor(sel);
	if (tabbed && (arg->i == WLR_DIRECTION_LEFT
			|| arg->i == WLR_DIRECTION_RIGHT)) {
		DwindleNode *leaf = dwindle_find_leaf(tabbed, sel);
		if (leaf && leaf->parent == tabbed) {
			int idx = -1;
			for (int i = 0; i < tabbed->ntabs; i++)
				if (tabbed->tabs[i] == leaf) {
					idx = i;
					break;
				}
			int other_idx = idx
					+ (arg->i == WLR_DIRECTION_LEFT ? -1 : 1);
			if (idx >= 0 && other_idx >= 0 && other_idx < tabbed->ntabs) {
				DwindleNode *tmp = tabbed->tabs[idx];
				tabbed->tabs[idx] = tabbed->tabs[other_idx];
				tabbed->tabs[other_idx] = tmp;
				tabbed->active_tab = other_idx;
				arrange(selmon);
				focusclient(sel, 1);
				printstatus();
				return 1;
			}
		}
	}

	client_center(sel, &sx, &sy);

	wl_list_for_each(c, &clients, link) {
		if (c == sel || !VISIBLEON(c, selmon) || c->isfloating || c->isfullscreen)
			continue;

		client_center(c, &cx, &cy);

		switch (arg->i) {
		case WLR_DIRECTION_LEFT:  if (cx >= sx) continue; break;
		case WLR_DIRECTION_RIGHT: if (cx <= sx) continue; break;
		case WLR_DIRECTION_UP:    if (cy >= sy) continue; break;
		case WLR_DIRECTION_DOWN:  if (cy <= sy) continue; break;
		default: return 0;
		}

		dist = (double)(cx - sx) * (cx - sx) + (double)(cy - sy) * (cy - sy);
		if (dist < bestdist) {
			bestdist = dist;
			other = c;
		}
	}

	if (!other)
		return 0;

	if (selmon->lt[selmon->sellt]->arrange == dwindle) {
		int ti = current_tag_idx(selmon);
		DwindleNode **root = &selmon->dwindle_root[ti];
		if (*root) {
			DwindleNode *leaf_sel   = dwindle_find_leaf(*root, sel);
			DwindleNode *leaf_other = dwindle_find_leaf(*root, other);
			if (leaf_sel && leaf_other) {
				leaf_sel->client   = other;
				leaf_other->client = sel;
				int e = (selmon->gaps && cfg.appearance.gaps) ? (int)cfg.appearance.gaps : 0;
				dwindle_relayout(selmon, e);
			}
		}
	} else {
		struct wlr_box tmp = sel->geom;
		resize(sel,   other->geom, 0);
		resize(other, tmp,         0);
	}

	focusclient(sel, 1);
	printstatus();
	return 1;
}


void
swaptiled(Client *a, Client *b)
{
	Monitor *m;
	if (!a || !b || a == b)
		return;

	wl_list_for_each(m, &mons, link) {
		for (int i = 0; i < TAGCOUNT; i++) {
			DwindleNode **root = &m->dwindle_root[i];
			if (!*root)
				continue;
			DwindleNode *la = dwindle_find_leaf(*root, a);
			DwindleNode *lb = dwindle_find_leaf(*root, b);
			if (!la || !lb)
				continue;
			la->client = b;
			lb->client = a;
			int e = (m->gaps && cfg.appearance.gaps) ? (int)cfg.appearance.gaps : 0;
			if (i == current_tag_idx(m)) {
				dwindle_relayout(m, e);
			} else {
				(*root)->box = (struct wlr_box){
					m->w.x + e,
					m->w.y + e,
					MAX(1, m->w.width  - 2 * e),
					MAX(1, m->w.height - 2 * e),
				};
				dwindle_recalc(*root, e);
			}
		}
	}

	focusclient(a, 1);
	printstatus();
}


void
toggletag(const Arg *arg)
{
	Client *sel = focustop(selmon);
	if (sel)
		settags(sel, sel->tags ^ (arg->ui & TAGMASK));
}


void
toggleview(const Arg *arg)
{
	uint32_t newtagset;
	if (!(newtagset = selmon ? selmon->tagset[selmon->seltags] ^ (arg->ui & TAGMASK) : 0))
		return;

	selmon->tagset[selmon->seltags] = newtagset;
	focusclient(focustop(selmon), 1);
	arrange(selmon);
	printstatus();
}


/* The tile-drag target is a raw Client pointer; it must not survive the
 * target's unmap/destroy, and the indicator must disappear with it. */
static void
clear_preselect(void)
{
	preselect_target = NULL;
	preselect_edge = EDGE_NONE;
	if (preselect_indicator)
		wlr_scene_node_set_enabled(&preselect_indicator->node, false);
}


void
unmapnotify(struct wl_listener *listener, void *data)
{
	/* Called when the surface is unmapped, and should no longer be shown. */
	Client *c = wl_container_of(listener, c, unmap);
	anim_cancel_transfer(c);

	if (!client_is_unmanaged(c))
		anim_close(c);
	if (c == preselect_target)
		clear_preselect();
	if (c == grabc) {
		if (cursor_mode == CurTileDrag)
			clear_preselect();
		cursor_mode = CurNormal;
		grabc = NULL;
		tile_resize_edges = 0;
	}

	if (client_is_unmanaged(c)) {
		if (c == exclusive_focus) {
			exclusive_focus = NULL;
			focusclient(focustop(selmon), 1);
		}
	} else {
		wl_list_remove(&c->link);
		dwindle_remove_client(c);
		setmon(c, NULL, 0);
		wl_list_remove(&c->flink);
	}

	wl_list_remove(&c->new_subsurface.link);
	canvas_clear(c);
	wlr_scene_node_destroy(&c->scene->node);
	c->titlebar = NULL;
	c->titlebar_bg = NULL;
	c->titlebar_text = NULL;
	printstatus();
	motionnotify(0, NULL, 0, 0, 0, 0);
}


void
updatetitle(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, set_title);

	titlebar_update_title(c);
	if (c->mon) {
		tabbar_refresh(c->mon);
		dwindle_refresh_tabbar_for(c);
	}
	if (c == focustop(c->mon))
		printstatus();
}


void
urgent(struct wl_listener *listener, void *data)
{
	struct wlr_xdg_activation_v1_request_activate_event *event = data;
	Client *c = NULL;
	toplevel_from_wlr_surface(event->surface, &c, NULL);
	if (!c || c == focustop(selmon))
		return;

	c->isurgent = 1;
	printstatus();

	if (!client_is_unmanaged(c) && client_surface(c) && client_surface(c)->mapped) {
		client_set_border_color(c, cfg.appearance.inner_urgent_color,
				cfg.appearance.outer_urgent_color);
		if (c->mon)
			tabbar_refresh(c->mon);
	}
}


void
view(const Arg *arg)
{
	uint32_t old;

	if (!selmon || (arg->ui & TAGMASK) == selmon->tagset[selmon->seltags])
		return;
	old = selmon->tagset[selmon->seltags];
	selmon->seltags ^= 1; /* toggle sel tagset */
	if (arg->ui & TAGMASK)
		selmon->tagset[selmon->seltags] = arg->ui & TAGMASK;
	anim_view(selmon, old, selmon->tagset[selmon->seltags]);
	focusclient(focustop(selmon), 1);
	arrange(selmon);
	printstatus();
}


void
viewshift(const Arg *arg)
{
	if (!selmon)
		return;

	uint32_t cur = selmon->tagset[selmon->seltags] & TAGMASK;
	int idx = 0;
	if (cur) {
		while (!(cur & 1u)) { cur >>= 1; idx++; }
	}

	idx = (idx + arg->i) % TAGCOUNT;
	if (idx < 0)
		idx += TAGCOUNT;

	Arg a = { .ui = 1u << idx };
	view(&a);
}


void
movecenter(const Arg *arg)
{
	Client *sel = focustop(selmon);
	if (!sel || !sel->isfloating)
		return;
	if (canvas_active(sel)) {
		sel->world_x = selmon->m.x + selmon->canvas_x
				+ (selmon->w.x - selmon->m.x + selmon->w.width / 2.0) / selmon->zoom
				- sel->world_width / 2.0;
		sel->world_y = selmon->m.y + selmon->canvas_y
				+ (selmon->w.y - selmon->m.y + selmon->w.height / 2.0) / selmon->zoom
				- sel->world_height / 2.0;
		canvas_layout(selmon);
	} else {
		struct wlr_box box = sel->geom;
		box.x = selmon->w.x + (selmon->w.width - box.width) / 2;
		box.y = selmon->w.y + (selmon->w.height - box.height) / 2;
		resize(sel, box, 0);
	}
}


void
togglecanvas(const Arg *arg)
{
	(void)arg;
	/* Canvas mode is intentionally disabled. mono uses dwindle tiling only. */
}


void
tagshift(const Arg *arg)
{
	Client *sel = focustop(selmon);
	if (!sel || !selmon)
		return;

	uint32_t cur = sel->tags & TAGMASK;
	int idx = 0;
	if (cur) {
		while (!(cur & 1u)) { cur >>= 1; idx++; }
	}

	idx = (idx + arg->i) % TAGCOUNT;
	if (idx < 0)
		idx += TAGCOUNT;

	Arg a = { .ui = 1u << idx };
	tag(&a);
}



void
createpopup(struct wl_listener *listener, void *data)
{
	/* This event is raised when a client (either xdg-shell or layer-shell)
	 * creates a new popup. */
	struct wlr_xdg_popup *popup = data;
	LISTEN_STATIC(&popup->base->surface->events.commit, commitpopup);
}


static Client *
tiled_client_at(double x, double y, Client *exclude)
{
	Client *c;
	wl_list_for_each(c, &clients, link) {
		if (c == exclude || c->isfloating || c->isfullscreen)
			continue;
		if (!c->mon || !VISIBLEON(c, c->mon))
			continue;
		if (c->mon->lt[c->mon->sellt]->arrange != dwindle)
			continue;
		if (x >= c->geom.x && x < c->geom.x + c->geom.width
				&& y >= c->geom.y && y < c->geom.y + c->geom.height)
			return c;
	}
	return NULL;
}
