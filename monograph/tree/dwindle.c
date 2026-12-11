/* Included by monograph/main.c; do not compile separately. */

/* Dwindle tree and tile-placement helpers. */



/* dwindle helpers */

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
dwindle_new_node(void)
{
	DwindleNode *n = ecalloc(1, sizeof(*n));
	n->split_ratio = 1.0f;
	return n;
}


void
dwindle_free_tree(DwindleNode *n)
{
	if (!n)
		return;
	dwindle_free_tree(n->children[0]);
	dwindle_free_tree(n->children[1]);
	free(n);
}


static DwindleNode *
dwindle_find_leaf(DwindleNode *n, Client *c)
{
	if (!n)
		return NULL;
	if (!n->is_node)
		return n->client == c ? n : NULL;
	DwindleNode *r = dwindle_find_leaf(n->children[0], c);
	return r ? r : dwindle_find_leaf(n->children[1], c);
}


static DwindleNode *
dwindle_first_leaf(DwindleNode *n)
{
	if (!n)
		return NULL;
	while (n->is_node)
		n = n->children[0];
	return n;
}


static DwindleNode *
dwindle_next_leaf(DwindleNode *n)
{
	while (n->parent && n == n->parent->children[1])
		n = n->parent;
	return n->parent ? dwindle_first_leaf(n->parent->children[1]) : NULL;
}


/*
 * Recursively distribute geometry downward from node n
 * gap is inner gap pixels between the two halves
 */

static void
dwindle_recalc(DwindleNode *n, int gap)
{
	if (!n)
		return;

	if (!n->is_node) {
		if (n->client && !n->client->isfullscreen)
			resize(n->client, n->box, 0);
		return;
	}

	/* Wider than tall -> split left/right; taller -> split top/bottom. */
	if (!n->split_fixed)
		n->split_top = (n->box.height > n->box.width);

	if (!n->split_top) {
		int w1 = MAX(1, (int)(n->box.width / 2.0f * n->split_ratio) - gap / 2);
		n->children[0]->box = (struct wlr_box){
			n->box.x, n->box.y, w1, n->box.height
		};
		n->children[1]->box = (struct wlr_box){
			n->box.x + w1 + gap, n->box.y,
			MAX(1, n->box.width - w1 - gap), n->box.height
		};
	} else {
		int h1 = MAX(1, (int)(n->box.height / 2.0f * n->split_ratio) - gap / 2);
		n->children[0]->box = (struct wlr_box){
			n->box.x, n->box.y, n->box.width, h1
		};
		n->children[1]->box = (struct wlr_box){
			n->box.x, n->box.y + h1 + gap,
			n->box.width, MAX(1, n->box.height - h1 - gap)
		};
	}

	dwindle_recalc(n->children[0], gap);
	dwindle_recalc(n->children[1], gap);
}


/* Fit the tree root to the monitor work area and distribute geometry. */
static void
dwindle_relayout_root(DwindleNode *root, struct wlr_box area, int gap)
{
	if (!root)
		return;
	root->box = (struct wlr_box){
		area.x + gap,
		area.y + gap,
		MAX(1, area.width  - 2 * gap),
		MAX(1, area.height - 2 * gap),
	};
	dwindle_recalc(root, gap);
}


static int
dwindle_insert_at_edge(DwindleNode **root, Client *new_c, Client *target, DwindleEdge edge)
{
	DwindleNode *opening_on = dwindle_find_leaf(*root, target);
	if (!opening_on)
		return 0;

	DwindleNode *new_leaf  = dwindle_new_node();
	new_leaf->client  = new_c;
	new_leaf->is_node = 0;

	DwindleNode *new_parent = dwindle_new_node();
	new_parent->is_node     = 1;
	new_parent->box         = opening_on->box;
	new_parent->parent      = opening_on->parent;

	int new_c_first = (edge == EDGE_LEFT || edge == EDGE_TOP);
	new_parent->split_top   = (edge == EDGE_TOP || edge == EDGE_BOTTOM);
	new_parent->split_fixed = 1;
	new_parent->children[new_c_first ? 0 : 1] = new_leaf;
	new_parent->children[new_c_first ? 1 : 0] = opening_on;

	opening_on->parent = new_parent;
	new_leaf->parent   = new_parent;

	if (new_parent->parent) {
		if (new_parent->parent->children[0] == opening_on)
			new_parent->parent->children[0] = new_parent;
		else
			new_parent->parent->children[1] = new_parent;
	} else {
		*root = new_parent;
	}
	return 1;
}


/*
 * Insert new_c into the tree, bisecting the focused client's node
 * It falls back to the first leaf if focused is NULL or not in the tree
 */

static void
dwindle_insert(DwindleNode **root, Client *new_c, Client *focused, DwindleHint *hint)
{
	DwindleNode *new_leaf  = dwindle_new_node();
	new_leaf->client  = new_c;
	new_leaf->is_node = 0;

	if (!*root) {
		*root = new_leaf;
		return;
	}

	DwindleNode *opening_on = focused
		? dwindle_find_leaf(*root, focused) : NULL;
	if (!opening_on)
		opening_on = dwindle_first_leaf(*root);

	/* An explicit split() also decides how the next window is placed next
	 * to this pair. The other split_fixed sources (resize, edge drop) do
	 * not pin insertion, so they keep dwindle's aspect-based behavior. */
	int inherit = opening_on->parent && opening_on->parent->split_pinned;
	int split_top = inherit
		? opening_on->parent->split_top
		: (opening_on->box.height > opening_on->box.width);
	int new_first;

	if (split_top) {
		int mid_y = opening_on->box.y + opening_on->box.height / 2;
		new_first = (cursor->y < mid_y);
	} else {
		int mid_x = opening_on->box.x + opening_on->box.width / 2;
		new_first = (cursor->x < mid_x);
	}

	if (hint) {
		hint->old_box = opening_on->box;
		hint->edge = split_top
			? (new_first ? EDGE_TOP    : EDGE_BOTTOM)
			: (new_first ? EDGE_LEFT   : EDGE_RIGHT);
	}

	DwindleNode *new_parent   = dwindle_new_node();
	new_parent->is_node       = 1;
	new_parent->box           = opening_on->box;
	new_parent->parent        = opening_on->parent;
	new_parent->split_top     = split_top;
	/* Freeze only an orientation the user explicitly asked for; aspect-made
	 * choices keep adapting on later relayouts. */
	new_parent->split_fixed   = inherit;
	new_parent->children[0]   = new_first ? new_leaf : opening_on;
	new_parent->children[1]   = new_first ? opening_on : new_leaf;

	opening_on->parent = new_parent;
	new_leaf->parent   = new_parent;

	if (new_parent->parent) {
		if (new_parent->parent->children[0] == opening_on)
			new_parent->parent->children[0] = new_parent;
		else
			new_parent->parent->children[1] = new_parent;
	} else {
		*root = new_parent;
	}
}


/*
 * Remove client c from the tree, promoting its sibling upward.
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

	int leaf_is_first = (parent->children[0] == leaf);
	DwindleNode *sibling    = leaf_is_first
		? parent->children[1] : parent->children[0];
	DwindleNode *grandparent = parent->parent;

	if (hint) {
		hint->old_box = sibling->box;
		hint->edge = parent->split_top
			? (leaf_is_first ? EDGE_TOP    : EDGE_BOTTOM)
			: (leaf_is_first ? EDGE_LEFT   : EDGE_RIGHT);
	}

	sibling->parent = grandparent;
	if (grandparent) {
		if (grandparent->children[0] == parent)
			grandparent->children[0] = sibling;
		else
			grandparent->children[1] = sibling;
	} else {
		*root = sibling;
	}

	free(leaf);
	free(parent);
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
		for (int i = 0; i < TAGCOUNT; i++)
			dwindle_remove(&m->dwindle_root[i], c, NULL);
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

	if (n == 0)
		return;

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

	dwindle_relayout_root(*root, m->w, e);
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
	dwindle_relayout_root(*root, b->mon->w, e);

	focusclient(a, 1);
	printstatus();
	return 1;
}
