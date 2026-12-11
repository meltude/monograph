/* Included by monograph/main.c; do not compile separately. */

/* Tabbed layout: all tiled clients share one frame, with a tab bar. */

static int
monitor_tabbed(Monitor *m)
{
	return m && m->lt[m->sellt] && m->lt[m->sellt]->arrange == tabbed;
}

static void
tabbed(Monitor *m)
{
	Client *focused;
	DwindleNode **root, *leaf;
	struct wlr_box area, client_area;
	int e, count = 0;

	if (!m->wlr_output->enabled)
		return;

	/* Reuse the dwindle tree for membership and tab order, then stack all
	 * tiled leaves in the same client area. Only the focused tab is shown. */
	dwindle(m);
	focused = focustop(m);
	root = &m->dwindle_root[current_tag_idx(m)];
	for (leaf = dwindle_first_leaf(*root); leaf;
			leaf = dwindle_next_leaf(leaf)) {
		if (leaf->client && VISIBLEON(leaf->client, m)
				&& !leaf->client->isfloating && !leaf->client->isfullscreen)
			count++;
	}
	if (count == 0) {
		tabbar_hide(m);
		return;
	}

	e = (m->gaps && !(cfg.appearance.smart_gaps && count == 1))
			? (int)cfg.appearance.gaps : 0;
	area = (struct wlr_box){
		m->w.x + e,
		m->w.y + e,
		MAX(1, m->w.width - 2 * e),
		MAX(1, m->w.height - 2 * e),
	};
	int tab_h = MIN(MAX(1, (int)cfg.appearance.titlebar_height),
			MAX(1, area.height / 3));
	client_area = (struct wlr_box){
		area.x,
		area.y + tab_h,
		area.width,
		MAX(1, area.height - tab_h),
	};

	for (leaf = dwindle_first_leaf(*root); leaf;
			leaf = dwindle_next_leaf(leaf)) {
		Client *c = leaf->client;

		if (!c || !VISIBLEON(c, m) || c->isfloating || c->isfullscreen)
			continue;
		resize(c, client_area, 0);
		if (c->scene)
			wlr_scene_node_set_enabled(&c->scene->node,
					c == focused || c->leaving);
	}

	tabbar_update(m, (struct wlr_box){area.x, area.y, area.width, tab_h});
}

/* Left/right (or up/down) in tabbed mode walks the tab order, not window
 * coordinates, since every tiled window occupies the same box. */
static void
tabbed_focus_step(Monitor *m, int direction)
{
	DwindleNode **root, *leaf, *target = NULL, *previous = NULL;
	Client *focused = focustop(m);

	if (!m)
		return;
	root = &m->dwindle_root[current_tag_idx(m)];
	leaf = dwindle_find_leaf(*root, focused);
	if (!leaf) {
		target = dwindle_first_leaf(*root);
	} else if (direction > 0) {
		target = dwindle_next_leaf(leaf);
	} else {
		for (DwindleNode *it = dwindle_first_leaf(*root); it;
				it = dwindle_next_leaf(it)) {
			if (it == leaf)
				break;
			previous = it;
		}
		target = previous;
	}
	if (target && target->client)
		focusclient(target->client, 1);
}

/* Move the focused tab one slot in the tab order. */
static int
tabbed_swap_step(Monitor *m, int direction)
{
	DwindleNode **root, *leaf, *target = NULL, *previous = NULL;
	Client *focused = focustop(m);

	if (!m)
		return 0;
	root = &m->dwindle_root[current_tag_idx(m)];
	leaf = dwindle_find_leaf(*root, focused);
	if (!leaf)
		return 0;

	if (direction > 0) {
		target = dwindle_next_leaf(leaf);
	} else {
		for (DwindleNode *it = dwindle_first_leaf(*root); it;
				it = dwindle_next_leaf(it)) {
			if (it == leaf)
				break;
			previous = it;
		}
		target = previous;
	}
	if (!target)
		return 0;

	Client *swap = target->client;
	target->client = leaf->client;
	leaf->client = swap;
	arrange(m);
	focusclient(focused, 1);
	return 1;
}
