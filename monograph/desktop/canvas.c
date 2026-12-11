/* Included by monograph/main.c; do not compile separately. */

/* Canvas transform code. Canvas mode is disabled, but the visual
 * transform helpers are retained. */


static int
canvas_active(Client *c)
{
	(void)c;
	return 0;
}


static void
canvas_cancel_grab(Client *c)
{
	if (grabc != c || (cursor_mode != CurMove && cursor_mode != CurResize))
		return;
	cursor_mode = CurNormal;
	grabc = NULL;
	wlr_cursor_set_xcursor(cursor, cursor_mgr, "default");
}


static const struct wlr_addon_interface canvas_node_impl = {
	.name = "monograph canvas transform", .destroy = canvas_node_destroy,
};

static CanvasNodeState *
canvas_node_state(struct wlr_scene_node *node)
{
	struct wlr_addon *addon = wlr_addon_find(&node->addons, NULL, &canvas_node_impl);
	return addon ? wl_container_of(addon, (CanvasNodeState *)NULL, addon) : NULL;
}


static bool
canvas_buffer_accepts_input(struct wlr_scene_buffer *buffer, double *sx, double *sy)
{
	CanvasNodeState *state = canvas_node_state(&buffer->node);
	if (!state)
		return true;
	*sx = (*sx + state->clip_x) / state->scale_x;
	*sy = (*sy + state->clip_y) / state->scale_y;
	return !state->accepts_input || state->accepts_input(buffer, sx, sy);
}


static void
canvas_node_remove(CanvasNodeState *state)
{
	wlr_addon_finish(&state->addon);
	wl_list_remove(&state->surface_commit.link);
	wl_list_remove(&state->link);
	free(state);
}


/* Crop a transformed leaf to its monitor. Source coordinates
 * remain buffer-local, including for rotated or viewport-cropped buffers. */
static struct wlr_box
scene_clip_node(struct wlr_scene_node *node, struct wlr_fbox src,
		struct wlr_box box, const struct wlr_box *clip)
{
	struct wlr_box visible;

	if (!clip)
		return (struct wlr_box){0, 0, box.width, box.height};
	if (!wlr_box_intersection(&visible, &box, clip)) {
		wlr_scene_node_set_enabled(node, false);
		return (struct wlr_box){0};
	}
	visible.x -= box.x;
	visible.y -= box.y;
	wlr_scene_node_set_position(node, node->x + visible.x, node->y + visible.y);
	if (node->type == WLR_SCENE_NODE_RECT) {
		wlr_scene_rect_set_size(wlr_scene_rect_from_node(node),
				visible.width, visible.height);
	} else if (node->type == WLR_SCENE_NODE_BUFFER) {
		struct wlr_scene_buffer *buffer = wlr_scene_buffer_from_node(node);
		int bw, bh;

		if (!buffer->buffer)
			return visible;
		bw = buffer->buffer->width;
		bh = buffer->buffer->height;
		if (wlr_fbox_empty(&src))
			src = (struct wlr_fbox){0, 0, bw, bh};
		wlr_fbox_transform(&src, &src, buffer->transform, bw, bh);
		src.x += src.width * visible.x / box.width;
		src.y += src.height * visible.y / box.height;
		src.width *= (double)visible.width / box.width;
		src.height *= (double)visible.height / box.height;
		wlr_output_transform_coords(buffer->transform, &bw, &bh);
		wlr_fbox_transform(&src, &src,
				wlr_output_transform_invert(buffer->transform), bw, bh);
		wlr_scene_buffer_set_source_box(buffer, &src);
		wlr_scene_buffer_set_dest_size(buffer, visible.width, visible.height);
	}
	return visible;
}


static void
canvas_transform_tree(Client *c, struct wlr_scene_tree *tree,
		double scale_x, double scale_y, int lx, int ly,
		const struct wlr_box *clip, int capture_native)
{
	struct wlr_scene_node *node;
	/* Borders keep their thickness while the application's current content
	 * stretches to follow the animated frame. The outer scale is pop/zoom. */
	if (tree == c->scene_surface) {
		scale_x *= c->content_scale_x;
		scale_y *= c->content_scale_y;
	}
	wl_list_for_each(node, &tree->children, link) {
		CanvasNodeState *state = canvas_node_state(node);
		int created = !state;
		if (!state) {
			state = ecalloc(1, sizeof(*state));
			state->client = c;
			state->node = node;
			wl_list_init(&state->surface_commit.link);
			wlr_addon_init(&state->addon, &node->addons, NULL, &canvas_node_impl);
			if (node->type == WLR_SCENE_NODE_BUFFER) {
				struct wlr_scene_surface *surface = wlr_scene_surface_try_from_buffer(
						wlr_scene_buffer_from_node(node));
				if (surface) {
					state->surface_commit.notify = canvas_surface_commit;
					wl_signal_add(&surface->surface->events.commit, &state->surface_commit);
				}
			}
			wl_list_insert(&c->canvas_nodes, &state->link);
		}
		/* Capture only after native layout; zoom reuses these baselines. */
		if (capture_native || created) {
			state->x = node->x;
			state->y = node->y;
			state->enabled = node->enabled;
			if (node->type == WLR_SCENE_NODE_BUFFER) {
				struct wlr_scene_buffer *buffer = wlr_scene_buffer_from_node(node);
				state->dst_width = buffer->dst_width;
				state->dst_height = buffer->dst_height;
				state->src_box = buffer->src_box;
				state->filter_mode = buffer->filter_mode;
				state->accepts_input = buffer->point_accepts_input;
				if (buffer->buffer) {
					state->width = buffer->buffer->width;
					state->height = buffer->buffer->height;
					wlr_output_transform_coords(buffer->transform, &state->width, &state->height);
				}
			} else if (node->type == WLR_SCENE_NODE_RECT) {
				struct wlr_scene_rect *rect = wlr_scene_rect_from_node(node);
				state->width = rect->width;
				state->height = rect->height;
			}
		}

		state->generation = c->canvas_generation;
		state->scale_x = scale_x;
		state->scale_y = scale_y;
		state->clip_x = state->clip_y = 0;
		int x = (int)round(state->x * scale_x);
		int y = (int)round(state->y * scale_y);
		wlr_scene_node_set_position(node, x, y);

		if (node->type == WLR_SCENE_NODE_BUFFER) {
			struct wlr_scene_buffer *buffer = wlr_scene_buffer_from_node(node);
			/* Preserve the scene helper's native viewport and subsurface clip. */
			int w = state->dst_width > 0 ? state->dst_width : state->width;
			int h = state->dst_height > 0 ? state->dst_height : state->height;
			if (w > 0 && h > 0) {
				state->scale_x = (double)MAX(1, (int)round(w * scale_x)) / w;
				state->scale_y = (double)MAX(1, (int)round(h * scale_y)) / h;
				w = MAX(1, (int)round(w * scale_x));
				h = MAX(1, (int)round(h * scale_y));
				buffer->point_accepts_input = canvas_buffer_accepts_input;
				wlr_scene_buffer_set_source_box(buffer, &state->src_box);
				wlr_scene_buffer_set_dest_size(buffer, w, h);
				wlr_scene_buffer_set_filter_mode(buffer, WLR_SCALE_FILTER_BILINEAR);
				wlr_scene_node_set_enabled(node, state->enabled);
				struct wlr_box visible = scene_clip_node(node, state->src_box,
						(struct wlr_box){lx + x, ly + y, w, h}, clip);
				state->clip_x = visible.x;
				state->clip_y = visible.y;
			}
		} else if (node->type == WLR_SCENE_NODE_RECT) {
			int w = MAX(0, (int)round(state->width * scale_x));
			int h = MAX(0, (int)round(state->height * scale_y));
			wlr_scene_rect_set_size(wlr_scene_rect_from_node(node), w, h);
			wlr_scene_node_set_enabled(node, state->enabled);
			scene_clip_node(node, (struct wlr_fbox){0},
					(struct wlr_box){lx + x, ly + y, w, h}, clip);
		} else if (node->type == WLR_SCENE_NODE_TREE) {
			canvas_transform_tree(c, wlr_scene_tree_from_node(node),
					scale_x, scale_y, lx + x, ly + y, clip, capture_native);
		}
	}
}


static void
canvas_apply(Client *c, double scale, int capture_native)
{
	CanvasNodeState *state, *tmp;
	c->canvas_generation++;
	canvas_transform_tree(c, c->scene, scale, scale,
			c->scene->node.x, c->scene->node.y,
			c->slide_start ? &c->mon->m : NULL, capture_native);
	wl_list_for_each_safe(state, tmp, &c->canvas_nodes, link) {
		if (state->generation != c->canvas_generation)
			canvas_node_remove(state);
	}
	c->canvas_applied = 1;
	c->canvas_clipped = c->slide_start != 0;
	c->visual_scale = scale;
}


static void
canvas_restore_tree(Client *c, struct wlr_scene_tree *tree)
{
	struct wlr_scene_node *node;
	wl_list_for_each(node, &tree->children, link) {
		CanvasNodeState *state = canvas_node_state(node);
		if (state) {
			wlr_scene_node_set_position(node, state->x, state->y);
			/* Only clipping changes leaf visibility. Subsurface trees keep
			 * the live map/unmap state managed by their scene helpers. */
			if (node->type != WLR_SCENE_NODE_TREE)
				wlr_scene_node_set_enabled(node, state->enabled);
			if (node->type == WLR_SCENE_NODE_BUFFER) {
				struct wlr_scene_buffer *buffer = wlr_scene_buffer_from_node(node);
				wlr_scene_buffer_set_source_box(buffer, &state->src_box);
				wlr_scene_buffer_set_dest_size(buffer, state->dst_width, state->dst_height);
				wlr_scene_buffer_set_filter_mode(buffer, state->filter_mode);
				buffer->point_accepts_input = state->accepts_input;
			} else if (node->type == WLR_SCENE_NODE_RECT) {
				wlr_scene_rect_set_size(wlr_scene_rect_from_node(node),
						state->width, state->height);
			}
		}
		if (node->type == WLR_SCENE_NODE_TREE)
			canvas_restore_tree(c, wlr_scene_tree_from_node(node));
	}
}


static void
canvas_unapply(Client *c)
{
	if (c->scene && c->canvas_applied)
		canvas_restore_tree(c, c->scene);
	c->canvas_applied = c->canvas_clipped = 0;
	c->visual_scale = 1.0;
}


static void
canvas_restore(Client *c)
{
	c->render_valid = 0;
	canvas_unapply(c);
	CanvasNodeState *state, *tmp;
	wl_list_for_each_safe(state, tmp, &c->canvas_nodes, link)
		canvas_node_remove(state);
}


/* Take c out of canvas placement. Its world position is converted back to
 * the on-screen position, so a later canvas_layout maps it to the same world
 * point, and the floating state from before canvas is restored. */
static void
canvas_leave(Client *c)
{
	Monitor *m = c->mon;
	struct wlr_box *box;

	canvas_cancel_grab(c);
	if (c->scene)
		canvas_restore(c);
	if (!c->incanvas)
		return;
	c->incanvas = 0;

	/* While fullscreen, geom is the monitor and prev holds the world box */
	box = c->isfullscreen ? &c->prev : &c->geom;
	if (c->world_set && m) {
		box->x = m->m.x + (int)round((c->world_x - m->m.x - m->canvas_x) * m->zoom);
		box->y = m->m.y + (int)round((c->world_y - m->m.y - m->canvas_y) * m->zoom);
	}
	c->world_set = 0;
	c->isfloating = c->canvas_wasfloating;
	if (c->isfullscreen || !c->scene)
		return;
	wlr_scene_node_reparent(&c->scene->node,
			layers[c->isfloating ? LyrFloat : LyrTile]);
	if (c->isfloating && m && client_surface(c)->mapped)
		resize(c, c->geom, 0);
}


static void
canvas_clear(Client *c)
{
	c->render_valid = 0;
	CanvasNodeState *state, *tmp;
	if (c->canvas_refresh) {
		wl_event_source_remove(c->canvas_refresh);
		c->canvas_refresh = NULL;
	}
	wl_list_for_each_safe(state, tmp, &c->canvas_nodes, link)
		canvas_node_remove(state);
	c->canvas_applied = c->canvas_clipped = 0;
}


static void
canvas_node_destroy(struct wlr_addon *addon)
{
	CanvasNodeState *state = wl_container_of(addon, state, addon);
	((Client *)state->client)->render_valid = 0;
	canvas_node_remove(state);
}


static void
canvas_new_subsurface(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, new_subsurface);
	c->render_valid = 0;
	if (!wl_list_empty(&c->canvas_nodes) && !c->canvas_refresh)
		c->canvas_refresh = wl_event_loop_add_idle(event_loop,
				canvas_refresh_idle, c);
}


static void
canvas_surface_commit(struct wl_listener *listener, void *data)
{
	CanvasNodeState *state = wl_container_of(listener, state, surface_commit);
	Client *c = state->client;
	c->render_valid = 0;
	struct wlr_scene_buffer *buffer = wlr_scene_buffer_from_node(state->node);

	/* Scene helpers restored native geometry for this buffer. Keep that as
	 * the baseline, then recompute stretch against the newly committed size. */
	state->x = state->node->x;
	state->y = state->node->y;
	state->src_box = buffer->src_box;
	state->dst_width = buffer->dst_width;
	state->dst_height = buffer->dst_height;
	if (buffer->buffer) {
		state->width = buffer->buffer->width;
		state->height = buffer->buffer->height;
		wlr_output_transform_coords(buffer->transform, &state->width, &state->height);
	}
	/* Multiple surface listeners can still be dispatching this commit; keep
	 * their states alive and render once the whole surface tree is updated. */
	if (!c->canvas_refresh)
		c->canvas_refresh = wl_event_loop_add_idle(event_loop, canvas_refresh_idle, c);
}


static void
canvas_refresh_idle(void *data)
{
	Client *c = data;
	c->canvas_refresh = NULL;
	c->render_valid = 0;
	client_render(c);
}


/* layout entry point */

void
canvas_layout(Monitor *m)
{
	Client *c;
	backdrop_update(m);
	wl_list_for_each(c, &clients, link) {
		if (c->mon != m || !VISIBLEON(c, m) || !canvas_active(c))
			continue;
		if (!c->world_set) {
			struct wlr_box from = wlr_box_empty(&c->rendered) ? c->geom : c->rendered;
			double from_scale = client_frame_scale(c, anim_now());
			c->world_x = m->m.x + m->canvas_x
					+ (from.x - m->m.x) / m->zoom;
			c->world_y = m->m.y + m->canvas_y
					+ (from.y - m->m.y) / m->zoom;
			c->world_width = c->geom.width;
			c->world_height = c->geom.height;
			c->world_set = 1;
			c->geom_from = (struct wlr_box){(int)round(c->world_x), (int)round(c->world_y),
					MAX(1, (int)round(from.width / m->zoom)),
					MAX(1, (int)round(from.height / m->zoom))};
			c->geom_scale_from = from_scale / m->zoom;
			c->geom_start = (c->geom_from.width != c->geom.width
					|| c->geom_from.height != c->geom.height || c->geom_scale_from != 1.0)
					? anim_start(m) : 0;
		}
		if (!c->incanvas) {
			c->incanvas = 1;
			c->canvas_wasfloating = c->isfloating;
		}
		if (!c->isfloating) {
			c->isfloating = 1;
			wlr_scene_node_reparent(&c->scene->node, layers[LyrFloat]);
		}
		c->geom.x = (int)round(c->world_x);
		c->geom.y = (int)round(c->world_y);
		c->geom.width = MAX(1, (int)round(c->world_width));
		c->geom.height = MAX(1, (int)round(c->world_height));
		client_render(c);
	}
}

