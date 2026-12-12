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


/* Fraction of a split node's box used by its first child. */
static float
dwindle_first_fraction(DwindleNode *n)
{
	return n->split_ratio * 0.5f;
}


static void
dwindle_set_first_fraction(DwindleNode *n, float f)
{
	if (f < 0.001f)
		f = 0.001f;
	else if (f > 0.999f)
		f = 0.999f;
	n->split_ratio = f * 2.0f;
}


/* Number of items in the same-direction block rooted at n. A subtree that
 * splits on the other axis counts as a single item. */
static int
dwindle_block_items(DwindleNode *n, int split_top)
{
	if (!n)
		return 0;
	if (!n->is_node || n->split_top != split_top)
		return 1;
	return dwindle_block_items(n->children[0], split_top)
		+ dwindle_block_items(n->children[1], split_top);
}


/* Build the ancestor path that shares target's split direction, together
 * with the absolute fraction each path node occupies inside that block. */
static int
dwindle_block_path(DwindleNode *target, int split_top,
		DwindleNode ***path_out, float **p_out)
{
	int depth = 1;
	for (DwindleNode *cur = target->parent;
			cur && cur->split_top == split_top; cur = cur->parent)
		depth++;

	DwindleNode **path = calloc(depth, sizeof(*path));
	float *p = calloc(depth, sizeof(*p));
	if (!path || !p) {
		free(path);
		free(p);
		return 0;
	}

	int len = 0;
	path[len++] = target;
	for (DwindleNode *cur = target->parent;
			cur && cur->split_top == split_top; cur = cur->parent)
		path[len++] = cur;

	p[len - 1] = 1.0f;
	for (int i = len - 1; i > 0; i--) {
		DwindleNode *S = path[i];
		float f = dwindle_first_fraction(S);
		p[i - 1] = p[i] * (S->children[0] == path[i - 1]
				? f : 1.0f - f);
	}

	*path_out = path;
	*p_out = p;
	return len;
}


/* Reserve 1/N of the target's direction block for a new last child, the way
 * Sway's splith/splitv containers share space between siblings. Returns the
 * first-child fraction for the new split. */
static float
dwindle_reserve_split(DwindleNode *target, int split_top)
{
	DwindleNode **path = NULL;
	float *p = NULL;
	float new_fraction = 0.5f;
	int len = dwindle_block_path(target, split_top, &path, &p);

	if (len > 0) {
		int n_old = dwindle_block_items(path[len - 1], split_top);
		float N = (float)(n_old + 1);

		for (int i = len - 1; i > 0; i--) {
			DwindleNode *S = path[i];
			DwindleNode *child = path[i - 1];
			float p_S = p[i];
			float p_first = p_S * dwindle_first_fraction(S);
			float p_first_new, p_S_new;

			if (S->children[0] == child) {
				p_first_new = p_first * (N - 1.0f) / N + 1.0f / N;
				p_S_new = p_S * (N - 1.0f) / N + 1.0f / N;
			} else {
				p_first_new = p_first * (N - 1.0f) / N;
				p_S_new = p_S * (N - 1.0f) / N + 1.0f / N;
			}
			dwindle_set_first_fraction(S, p_first_new / p_S_new);
		}

		float p_target = p[0];
		float p_split = p_target * (N - 1.0f) / N + 1.0f / N;
		if (p_split > 0.0f)
			new_fraction = (p_target * (N - 1.0f) / N) / p_split;
	}

	free(path);
	free(p);
	return new_fraction;
}


/* Give the removed leaf's fraction back to the remaining items in the same
 * direction block, preserving their relative sizes. */
static void
dwindle_reclaim_space(DwindleNode *parent, DwindleNode *leaf)
{
	int split_top = parent->split_top;
	DwindleNode **path = NULL;
	float *p = NULL;
	int len = dwindle_block_path(parent, split_top, &path, &p);

	if (len <= 0)
		return;

	float p_del = p[0] * (parent->children[0] == leaf
			? dwindle_first_fraction(parent)
			: 1.0f - dwindle_first_fraction(parent));
	if (p_del > 0.999f)
		p_del = 0.999f;

	for (int i = len - 1; i > 0; i--) {
		DwindleNode *S = path[i];
		DwindleNode *child = path[i - 1];
		float p_S = p[i];
		float p_first = p_S * dwindle_first_fraction(S);
		float denom = p_S - p_del;

		if (denom < 0.0001f)
			denom = 0.0001f;
		if (S->children[0] == child)
			dwindle_set_first_fraction(S, (p_first - p_del) / denom);
		else
			dwindle_set_first_fraction(S, p_first / denom);
	}

	free(path);
	free(p);
}


/* Split n's box between its children, honoring the node's orientation. */
static void
dwindle_assign_children(DwindleNode *n, int gap)
{
	if (!n || !n->is_node)
		return;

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

	/* split_top is sticky: it comes from the parent's splith/splitv (or
	 * from splitclient() for a lone window) and is never re-derived from
	 * the current box. */
	dwindle_assign_children(n, gap);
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
	new_leaf->split_top   = new_parent->split_top;
	opening_on->split_top = new_parent->split_top;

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

	/* In Sway, a new window joins the focused container's splith/splitv
	 * block as its last child. A lone window keeps the direction chosen
	 * by splitclient() until it gets a parent. */
	int split_top = opening_on->parent
		? opening_on->parent->split_top
		: opening_on->split_top;
	float first_fraction = dwindle_reserve_split(opening_on, split_top);

	if (hint) {
		hint->old_box = opening_on->box;
		hint->edge = split_top ? EDGE_BOTTOM : EDGE_RIGHT;
	}

	DwindleNode *new_parent   = dwindle_new_node();
	new_parent->is_node       = 1;
	new_parent->box           = opening_on->box;
	new_parent->parent        = opening_on->parent;
	new_parent->split_top     = split_top;
	new_parent->split_fixed   = 1;
	new_parent->split_ratio   = first_fraction * 2.0f;
	new_parent->children[0]   = opening_on;
	new_parent->children[1]   = new_leaf;

	/* The direction is sticky; both leaves carry it so the next insert
	 * next to either one keeps the same axis. */
	opening_on->split_top = split_top;
	new_leaf->split_top   = split_top;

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

	dwindle_reclaim_space(parent, leaf);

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
