/* Included by monograph/main.c; do not compile separately. */

/* Dwindle tree, per-container tabs, and tile-placement helpers. */


static inline int
dwindle_is_leaf(DwindleNode *n)
{
	return n && n->kind == DWINDLE_LEAF;
}


static inline int
dwindle_is_split(DwindleNode *n)
{
	return n && n->kind == DWINDLE_SPLIT;
}


static inline int
dwindle_is_tabbed(DwindleNode *n)
{
	return n && n->kind == DWINDLE_TABBED;
}


/*
 * Returns the 0-based index of the lowest set tag bit for monitor m.
 * For single-tag views this is the exact tag. For multi-tag views it
 * picks the lowest bit */

static inline int
current_tag_idx(Monitor *m)
{
	uint32_t tags = m->tagset[m->seltags] & TAGMASK;
	if (!tags)
		return 0;
	int idx = 0;
	while (!(tags & 1u)) { tags >>= 1; idx++; }
	return idx < TAGCOUNT ? idx : 0;
}


static DwindleNode *
dwindle_new_node(int kind)
{
	DwindleNode *n = ecalloc(1, sizeof(*n));
	n->kind = kind;
	n->split_ratio = 1.0f;
	n->split_fixed = kind != DWINDLE_LEAF;
	return n;
}


static DwindleNode *
dwindle_new_leaf(Client *c)
{
	DwindleNode *n = dwindle_new_node(DWINDLE_LEAF);
	n->client = c;
	return n;
}


void
dwindle_free_tree(DwindleNode *n)
{
	if (!n)
		return;
	if (dwindle_is_split(n)) {
		dwindle_free_tree(n->children[0]);
		dwindle_free_tree(n->children[1]);
	} else if (dwindle_is_tabbed(n)) {
		for (int i = 0; i < n->ntabs; i++)
			dwindle_free_tree(n->tabs[i]);
		free(n->tabs);
		dwindle_tabbar_destroy(n);
	}
	free(n);
}


static DwindleNode *
dwindle_find_leaf(DwindleNode *n, Client *c)
{
	if (!n)
		return NULL;
	if (dwindle_is_leaf(n))
		return n->client == c ? n : NULL;
	if (dwindle_is_split(n)) {
		DwindleNode *r = dwindle_find_leaf(n->children[0], c);
		return r ? r : dwindle_find_leaf(n->children[1], c);
	}
	for (int i = 0; i < n->ntabs; i++) {
		DwindleNode *r = dwindle_find_leaf(n->tabs[i], c);
		if (r)
			return r;
	}
	return NULL;
}


static DwindleNode *
dwindle_first_leaf(DwindleNode *n)
{
	while (n) {
		if (dwindle_is_leaf(n))
			return n;
		if (dwindle_is_split(n)) {
			n = n->children[0];
		} else if (dwindle_is_tabbed(n) && n->ntabs > 0) {
			n = n->tabs[0];
		} else {
			return NULL;
		}
	}
	return NULL;
}


static DwindleNode *
dwindle_next_leaf(DwindleNode *n)
{
	while (n && n->parent) {
		DwindleNode *p = n->parent;

		if (dwindle_is_split(p)) {
			if (n == p->children[0])
				return dwindle_first_leaf(p->children[1]);
		} else if (dwindle_is_tabbed(p)) {
			int idx = -1;
			for (int i = 0; i < p->ntabs; i++)
				if (p->tabs[i] == n) {
					idx = i;
					break;
				}
			if (idx >= 0 && idx + 1 < p->ntabs)
				return dwindle_first_leaf(p->tabs[idx + 1]);
		}
		n = p;
	}
	return NULL;
}


/* Replace one child reference in a split or tabbed parent. */
static int
dwindle_replace_child(DwindleNode *parent, DwindleNode *old, DwindleNode *new_child)
{
	if (!parent)
		return 0;
	if (dwindle_is_split(parent)) {
		for (int i = 0; i < 2; i++)
			if (parent->children[i] == old) {
				parent->children[i] = new_child;
				if (new_child)
					new_child->parent = parent;
				return 1;
			}
	} else if (dwindle_is_tabbed(parent)) {
		for (int i = 0; i < parent->ntabs; i++)
			if (parent->tabs[i] == old) {
				parent->tabs[i] = new_child;
				if (new_child)
					new_child->parent = parent;
				return 1;
			}
	}
	return 0;
}


static int
dwindle_add_tab(DwindleNode *t, DwindleNode *child)
{
	DwindleNode **tabs = realloc(t->tabs, (t->ntabs + 1) * sizeof(*tabs));
	if (!tabs)
		return 0;
	t->tabs = tabs;
	t->tabs[t->ntabs++] = child;
	child->parent = t;
	return 1;
}


/* Split a box into two children without ever exceeding its bounds. Zero-size
 * children are hidden by the renderer instead of being inflated over their
 * neighbours by the minimum frame size. */
static void
dwindle_split_box(struct wlr_box box, int split_top, float ratio, int gap,
		struct wlr_box *a, struct wlr_box *b)
{
	if (!split_top) {
		int usable = box.width - gap;
		if (usable < 0)
			usable = 0;

		int w1 = (int)(usable * ratio * 0.5f);
		if (w1 < 0)
			w1 = 0;
		if (w1 > usable)
			w1 = usable;
		int w2 = usable - w1;

		*a = (struct wlr_box){box.x, box.y, w1, box.height};
		*b = (struct wlr_box){
			box.x + w1 + (usable > 0 ? gap : 0), box.y,
			w2, box.height
		};
	} else {
		int usable = box.height - gap;
		if (usable < 0)
			usable = 0;

		int h1 = (int)(usable * ratio * 0.5f);
		if (h1 < 0)
			h1 = 0;
		if (h1 > usable)
			h1 = usable;
		int h2 = usable - h1;

		*a = (struct wlr_box){box.x, box.y, box.width, h1};
		*b = (struct wlr_box){
			box.x, box.y + h1 + (usable > 0 ? gap : 0),
			box.width, h2
		};
	}
}


static void
dwindle_set_subtree_enabled(DwindleNode *n, int enabled, Monitor *m)
{
	if (!n)
		return;
	if (dwindle_is_leaf(n)) {
		Client *c = n->client;
		if (c && c->scene)
			wlr_scene_node_set_enabled(&c->scene->node,
					enabled && (VISIBLEON(c, m) || c->leaving));
		return;
	}
	if (dwindle_is_split(n)) {
		dwindle_set_subtree_enabled(n->children[0], enabled, m);
		dwindle_set_subtree_enabled(n->children[1], enabled, m);
		return;
	}
	for (int i = 0; i < n->ntabs; i++)
		dwindle_set_subtree_enabled(n->tabs[i],
				enabled && i == n->active_tab, m);
}


static void
dwindle_layout_node(DwindleNode *n, int gap, Monitor *m, Client *focused,
		int show_tabs, int in_tabs)
{
	if (!n)
		return;

	if (dwindle_is_leaf(n)) {
		Client *c = n->client;
		if (!c || c->isfullscreen)
			return;
		if (m)
			client_update_titlebar(c, in_tabs);
		if (n->box.width <= 0 || n->box.height <= 0
				|| (m && !VISIBLEON(c, m))) {
			if (c->scene)
				wlr_scene_node_set_enabled(&c->scene->node, 0);
			return;
		}
		resize(c, n->box, 0);
		return;
	}

	if (dwindle_is_split(n)) {
		dwindle_split_box(n->box, n->split_top, n->split_ratio, gap,
				&n->children[0]->box, &n->children[1]->box);
		dwindle_layout_node(n->children[0], gap, m, focused, show_tabs,
				in_tabs);
		dwindle_layout_node(n->children[1], gap, m, focused, show_tabs,
				in_tabs);
		return;
	}

	if (n->ntabs == 0)
		return;

	/* A tabbed node's active tab follows focus. */
	if (focused) {
		for (int i = 0; i < n->ntabs; i++)
			if (dwindle_find_leaf(n->tabs[i], focused)) {
				n->active_tab = i;
				break;
			}
	}
	if (n->active_tab < 0 || n->active_tab >= n->ntabs)
		n->active_tab = 0;

	int tab_h = 0;
	if (m && show_tabs) {
		tab_h = MIN(MAX(1, (int)cfg.appearance.titlebar_height),
				MAX(1, n->box.height / 3));
		if (tab_h >= n->box.height)
			tab_h = MAX(0, n->box.height - 1);
		dwindle_tabbar_update(n, m,
				(struct wlr_box){n->box.x, n->box.y,
					n->box.width, tab_h});
	} else if (m) {
		dwindle_tabbar_hide(n);
	}

	struct wlr_box content = {
		n->box.x,
		n->box.y + tab_h,
		n->box.width,
		MAX(0, n->box.height - tab_h),
	};
	for (int i = 0; i < n->ntabs; i++) {
		n->tabs[i]->box = content;
		dwindle_layout_node(n->tabs[i], gap, m, focused, show_tabs, 1);
	}

	if (m)
		for (int i = 0; i < n->ntabs; i++)
			dwindle_set_subtree_enabled(n->tabs[i],
					i == n->active_tab, m);
}


/* Recursively distribute geometry downward from node n. */
static void
dwindle_recalc(DwindleNode *n, int gap)
{
	dwindle_layout_node(n, gap, NULL, NULL, 0, 0);
}


/* Fit the tree root to the monitor work area and distribute geometry. */
static void
dwindle_relayout(Monitor *m, int gap)
{
	DwindleNode **root = &m->dwindle_root[current_tag_idx(m)];

	if (!*root)
		return;
	(*root)->box = (struct wlr_box){
		m->w.x + gap,
		m->w.y + gap,
		MAX(0, m->w.width  - 2 * gap),
		MAX(0, m->w.height - 2 * gap),
	};
	dwindle_layout_node(*root, gap, m, focustop(m), !monitor_tabbed(m), 0);
}


static void
dwindle_refresh_tabbars(DwindleNode *n, Monitor *m)
{
	if (!n)
		return;
	if (dwindle_is_split(n)) {
		dwindle_refresh_tabbars(n->children[0], m);
		dwindle_refresh_tabbars(n->children[1], m);
	} else if (dwindle_is_tabbed(n)) {
		if (n->tabbar)
			dwindle_tabbar_update(n, m, n->tabbar->area);
		for (int i = 0; i < n->ntabs; i++)
			dwindle_refresh_tabbars(n->tabs[i], m);
	}
}


static void
dwindle_hide_tabbars(DwindleNode *n)
{
	if (!n)
		return;
	if (dwindle_is_split(n)) {
		dwindle_hide_tabbars(n->children[0]);
		dwindle_hide_tabbars(n->children[1]);
	} else if (dwindle_is_tabbed(n)) {
		dwindle_tabbar_hide(n);
		for (int i = 0; i < n->ntabs; i++)
			dwindle_hide_tabbars(n->tabs[i]);
	}
}


static DwindleNode *
dwindle_tabbed_ancestor(Client *c)
{
	if (!c || !c->mon)
		return NULL;
	DwindleNode *root = c->mon->dwindle_root[current_tag_idx(c->mon)];
	DwindleNode *leaf = dwindle_find_leaf(root, c);

	for (DwindleNode *n = leaf ? leaf->parent : NULL; n; n = n->parent)
		if (dwindle_is_tabbed(n))
			return n;
	return NULL;
}


static void
dwindle_refresh_tabbar_for(Client *c)
{
	if (!c || !c->mon)
		return;
	DwindleNode *root = c->mon->dwindle_root[current_tag_idx(c->mon)];
	DwindleNode *leaf = dwindle_find_leaf(root, c);

	for (DwindleNode *n = leaf ? leaf->parent : NULL; n; n = n->parent)
		if (dwindle_is_tabbed(n) && n->tabbar)
			dwindle_tabbar_update(n, c->mon, n->tabbar->area);
}


static void
dwindle_focus_changed(Monitor *m, Client *c)
{
	if (!m || !c)
		return;
	DwindleNode *root = m->dwindle_root[current_tag_idx(m)];
	DwindleNode *leaf = dwindle_find_leaf(root, c);

	if (!leaf)
		return;
	for (DwindleNode *n = leaf->parent; n; n = n->parent) {
		if (!dwindle_is_tabbed(n))
			continue;
		for (int i = 0; i < n->ntabs; i++)
			if (dwindle_find_leaf(n->tabs[i], c)) {
				n->active_tab = i;
				break;
			}
	}
	dwindle_set_subtree_enabled(root, 1, m);
	dwindle_refresh_tabbars(root, m);
}


/* Build a binary split tree from an ordered tab list. */
static DwindleNode *
dwindle_build_split(DwindleNode **tabs, int count, int split_top,
		float first_ratio, DwindleNode *parent)
{
	if (count <= 0)
		return NULL;
	if (count == 1) {
		tabs[0]->parent = parent;
		return tabs[0];
	}

	DwindleNode *node = dwindle_new_node(DWINDLE_SPLIT);
	node->parent = parent;
	node->split_top = split_top;
	node->split_ratio = first_ratio;
	node->children[0] = tabs[0];
	tabs[0]->parent = node;
	node->children[1] = dwindle_build_split(tabs + 1, count - 1, split_top,
			1.0f, node);
	return node;
}


/* Turn a tabbed node back into dwindle splits. top < 0 keeps the remembered
 * direction; otherwise it is the direction requested by split(). */
static void
dwindle_untab(DwindleNode **root, DwindleNode *t, int top)
{
	if (!t || !dwindle_is_tabbed(t))
		return;

	DwindleNode *parent = t->parent;
	DwindleNode *new_root;
	int split_top = top >= 0 ? top : t->split_top;

	if (t->ntabs == 0) {
		if (parent)
			dwindle_replace_child(parent, t, NULL);
		else
			*root = NULL;
		free(t->tabs);
		t->tabs = NULL;
		dwindle_tabbar_destroy(t);
		free(t);
		return;
	}

	if (t->ntabs == 1) {
		new_root = t->tabs[0];
		new_root->parent = parent;
	} else {
		new_root = dwindle_build_split(t->tabs, t->ntabs, split_top,
				t->split_ratio, parent);
	}

	if (parent)
		dwindle_replace_child(parent, t, new_root);
	else
		*root = new_root;

	free(t->tabs);
	t->tabs = NULL;
	t->ntabs = 0;
	dwindle_tabbar_destroy(t);
	free(t);
}


/* Wrap a leaf or split node in a tabbed container. */
static int
dwindle_make_tabbed(DwindleNode **root, DwindleNode *node, Client *focused)
{
	if (!node || dwindle_is_tabbed(node))
		return 0;

	DwindleNode *parent = node->parent;

	if (dwindle_is_split(node)) {
		DwindleNode *a = node->children[0];
		DwindleNode *b = node->children[1];

		node->kind = DWINDLE_TABBED;
		node->children[0] = node->children[1] = NULL;
		node->tabs = ecalloc(2, sizeof(*node->tabs));
		node->tabs[0] = a;
		node->tabs[1] = b;
		node->ntabs = 2;
		a->parent = b->parent = node;
		node->active_tab = (focused && dwindle_find_leaf(b, focused)) ? 1 : 0;
		return 1;
	}

	/* A lone leaf gets a one-tab container so the next window joins it. */
	DwindleNode *t = dwindle_new_node(DWINDLE_TABBED);
	t->box = node->box;
	t->parent = parent;
	t->split_top = node->split_top;
	t->split_ratio = node->split_ratio;
	t->tabs = ecalloc(1, sizeof(*t->tabs));
	t->tabs[0] = node;
	t->ntabs = 1;
	t->active_tab = 0;
	node->parent = t;

	if (parent)
		dwindle_replace_child(parent, node, t);
	else
		*root = t;
	return 1;
}


static void
dwindle_toggle_tabbed(Client *c)
{
	if (!c || !c->mon || c->isfloating || c->isfullscreen)
		return;
	Monitor *m = c->mon;
	DwindleNode **root = &m->dwindle_root[current_tag_idx(m)];
	DwindleNode *leaf = dwindle_find_leaf(*root, c);

	if (!leaf)
		return;

	DwindleNode *parent = leaf->parent;
	if (parent && dwindle_is_tabbed(parent))
		dwindle_untab(root, parent, -1);
	else if (parent)
		dwindle_make_tabbed(root, parent, c);
	else
		dwindle_make_tabbed(root, leaf, c);

	monitor_update_titlebars(m);
	arrange(m);
}


static int
dwindle_insert_at_edge(DwindleNode **root, Client *new_c, Client *target, DwindleEdge edge)
{
	DwindleNode *opening_on = dwindle_find_leaf(*root, target);
	if (!opening_on)
		return 0;

	DwindleNode *new_leaf = dwindle_new_leaf(new_c);
	DwindleNode *new_parent = dwindle_new_node(DWINDLE_SPLIT);
	new_parent->box = opening_on->box;
	new_parent->parent = opening_on->parent;

	int new_c_first = (edge == EDGE_LEFT || edge == EDGE_TOP);
	new_parent->split_top = (edge == EDGE_TOP || edge == EDGE_BOTTOM);
	new_parent->children[new_c_first ? 0 : 1] = new_leaf;
	new_parent->children[new_c_first ? 1 : 0] = opening_on;
	new_leaf->split_top = new_parent->split_top;
	opening_on->split_top = new_parent->split_top;

	opening_on->parent = new_parent;
	new_leaf->parent = new_parent;

	if (new_parent->parent) {
		if (!dwindle_replace_child(new_parent->parent, opening_on, new_parent)) {
			opening_on->parent = new_parent->parent;
			free(new_leaf);
			free(new_parent);
			return 0;
		}
	} else {
		*root = new_parent;
	}
	return 1;
}


/*
 * Insert new_c into the tree. If the target's parent is tabbed, the new
 * window becomes another tab; otherwise it bisects the focused tile.
 */
static void
dwindle_insert(DwindleNode **root, Client *new_c, Client *focused, DwindleHint *hint)
{
	DwindleNode *new_leaf = dwindle_new_leaf(new_c);

	if (!*root) {
		*root = new_leaf;
		return;
	}

	DwindleNode *opening_on = focused
		? dwindle_find_leaf(*root, focused) : NULL;
	if (!opening_on)
		opening_on = dwindle_first_leaf(*root);

	DwindleNode *parent = opening_on->parent;
	if (parent && dwindle_is_tabbed(parent)) {
		if (!dwindle_add_tab(parent, new_leaf)) {
			free(new_leaf);
			return;
		}
		new_leaf->split_top = parent->split_top;
		parent->active_tab = parent->ntabs - 1;
		return;
	}

	int split_top = parent ? parent->split_top : opening_on->split_top;
	if (hint) {
		hint->old_box = opening_on->box;
		hint->edge = split_top ? EDGE_BOTTOM : EDGE_RIGHT;
	}

	DwindleNode *new_parent = dwindle_new_node(DWINDLE_SPLIT);
	new_parent->box = opening_on->box;
	new_parent->parent = parent;
	new_parent->split_top = split_top;
	new_parent->children[0] = opening_on;
	new_parent->children[1] = new_leaf;
	opening_on->split_top = split_top;
	new_leaf->split_top = split_top;

	opening_on->parent = new_parent;
	new_leaf->parent = new_parent;

	if (parent) {
		if (!dwindle_replace_child(parent, opening_on, new_parent)) {
			/* Should not happen; keep the old tree intact. */
			opening_on->parent = parent;
			free(new_leaf);
			free(new_parent);
			return;
		}
	} else {
		*root = new_parent;
	}
}


/*
 * Remove client c from the tree, promoting its sibling or collapsing the
 * containing tab group.
 */

static void
dwindle_remove_leaf(DwindleNode **root, DwindleNode *leaf, DwindleHint *hint)
{
	if (!leaf)
		return;

	DwindleNode *parent = leaf->parent;
	if (!parent) {
		free(leaf);
		*root = NULL;
		return;
	}

	if (dwindle_is_split(parent)) {
		int leaf_is_first = (parent->children[0] == leaf);
		DwindleNode *sibling = leaf_is_first
			? parent->children[1] : parent->children[0];
		DwindleNode *grandparent = parent->parent;

		if (hint) {
			hint->old_box = sibling->box;
			hint->edge = parent->split_top
				? (leaf_is_first ? EDGE_TOP : EDGE_BOTTOM)
				: (leaf_is_first ? EDGE_LEFT : EDGE_RIGHT);
		}

		if (grandparent)
			dwindle_replace_child(grandparent, parent, sibling);
		else
			*root = sibling;
		sibling->parent = grandparent;

		free(leaf);
		free(parent);
		return;
	}

	/* Tabbed parent: remove one tab entry. */
	int idx = -1;
	for (int i = 0; i < parent->ntabs; i++)
		if (parent->tabs[i] == leaf) {
			idx = i;
			break;
		}
	if (idx < 0) {
		free(leaf);
		return;
	}

	memmove(&parent->tabs[idx], &parent->tabs[idx + 1],
			(parent->ntabs - idx - 1) * sizeof(*parent->tabs));
	parent->ntabs--;
	free(leaf);

	if (parent->active_tab >= parent->ntabs && parent->ntabs > 0)
		parent->active_tab = parent->ntabs - 1;

	if (parent->ntabs == 0) {
		DwindleNode *grandparent = parent->parent;
		if (grandparent)
			dwindle_replace_child(grandparent, parent, NULL);
		else
			*root = NULL;
		free(parent->tabs);
		parent->tabs = NULL;
		dwindle_tabbar_destroy(parent);
		free(parent);
	} else if (parent->ntabs == 1) {
		/* Collapse a one-tab container into its remaining child. */
		DwindleNode *child = parent->tabs[0];
		DwindleNode *grandparent = parent->parent;

		if (grandparent)
			dwindle_replace_child(grandparent, parent, child);
		else
			*root = child;
		child->parent = grandparent;

		free(parent->tabs);
		parent->tabs = NULL;
		dwindle_tabbar_destroy(parent);
		free(parent);
	}
}


static void
dwindle_remove(DwindleNode **root, Client *c, DwindleHint *hint)
{
	dwindle_remove_leaf(root, dwindle_find_leaf(*root, c), hint);
}


/* Remove c from every monitor's per-tag tree and call from unmapnotify(). */

static void
dwindle_remove_client(Client *c)
{
	Monitor *m;
	wl_list_for_each(m, &mons, link)
		for (int i = 0; i < TAGCOUNT; i++) {
			dwindle_remove(&m->dwindle_root[i], c, NULL);
			/* Do not leave a freed client as the insertion anchor. */
			if (m->dwindle_focus[i] == c)
				m->dwindle_focus[i] = NULL;
		}
}


#define PRESELECT_MARGIN 0.2

static DwindleEdge
edge_at_point(struct wlr_box box, double x, double y)
{
	double rel_x = (x - box.x) / MAX(1, box.width);
	double rel_y = (y - box.y) / MAX(1, box.height);

	/* Distance from each edge, in the same normalized 0..1 space. */
	double d_left   = rel_x;
	double d_right  = 1.0 - rel_x;
	double d_top    = rel_y;
	double d_bottom = 1.0 - rel_y;

	double closest = MIN(MIN(d_left, d_right), MIN(d_top, d_bottom));
	if (closest > PRESELECT_MARGIN)
		return EDGE_NONE;

	if (closest == d_left)   return EDGE_LEFT;
	if (closest == d_right)  return EDGE_RIGHT;
	if (closest == d_top)    return EDGE_TOP;
	return EDGE_BOTTOM;
}


static struct wlr_box
preselect_indicator_box(struct wlr_box target, DwindleEdge edge)
{
	struct wlr_box r = target;
	switch (edge) {
	case EDGE_LEFT:   r.width  /= 2; break;
	case EDGE_RIGHT:  r.width  /= 2; r.x += target.width - r.width; break;
	case EDGE_TOP:    r.height /= 2; break;
	case EDGE_BOTTOM: r.height /= 2; r.y += target.height - r.height; break;
	default: break;
	}
	return r;
}


void
dwindle(Monitor *m)
{
	Client *c;
	int n = 0, e;
	Client *dragging = (cursor_mode == CurTileDrag) ? grabc : NULL;

	wl_list_for_each(c, &clients, link) {
		c->layout_leaf = NULL;
		if (c != dragging && VISIBLEON(c, m) && !c->isfloating && !c->isfullscreen)
			n++;
	}

	if (n == 0) {
		/* Keep the tree so a window can return from floating in place,
		 * but do not leave its tab bars floating over the desktop. */
		dwindle_hide_tabbars(m->dwindle_root[current_tag_idx(m)]);
		return;
	}

	e = (m->gaps && !(cfg.appearance.smart_gaps && n == 1)) ? (int)cfg.appearance.gaps : 0;

	int ti = current_tag_idx(m);
	DwindleNode **root = &m->dwindle_root[ti];

	/* Parent links allow traversal at any depth without a fixed stack.
	 * Find the successor before removal promotes and frees the parent. */
	for (DwindleNode *leaf = dwindle_first_leaf(*root), *next; leaf; leaf = next) {
		c = leaf->client;
		next = dwindle_next_leaf(leaf);
		/* unmap removes all leaves before a Client is freed. */
		if (c == dragging || (VISIBLEON(c, m) && !c->isfloating))
			c->layout_leaf = leaf;
		else
			dwindle_remove_leaf(root, leaf, NULL);
	}

	Client *focused = m->dwindle_focus[ti];

	wl_list_for_each(c, &clients, link) {
		if (!VISIBLEON(c, m) || c->isfloating || c->isfullscreen || c == dragging)
			continue;
		if (!c->layout_leaf) {
			dwindle_insert(root, c, focused, NULL);
			focused = c;
		}
	}

	dwindle_relayout(m, e);
}



int
dwindle_move_to_edge(Client *a, Client *b, DwindleEdge edge)
{
	if (!a || !b || a == b || edge == EDGE_NONE || a->mon != b->mon)
		return 0;

	DwindleNode **root = &b->mon->dwindle_root[current_tag_idx(b->mon)];
	if (!dwindle_find_leaf(*root, a) || !dwindle_find_leaf(*root, b))
		return 0;

	dwindle_remove(root, a, NULL);
	if (!dwindle_insert_at_edge(root, a, b, edge))
		return 0; /* shouldn't happen (b was just confirmed present above) */

	int e = (b->mon->gaps && cfg.appearance.gaps) ? (int)cfg.appearance.gaps : 0;
	dwindle_relayout(b->mon, e);

	focusclient(a, 1);
	printstatus();
	return 1;
}
