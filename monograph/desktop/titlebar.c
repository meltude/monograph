/* Included by monograph/main.c; do not compile separately. */

/* Per-window server-side titlebars and the tab bar used by the tabbed layout. */

#define TITLEBAR_PADDING 8

static int monitor_tabbed(Monitor *m);

static const char *
client_label(Client *c)
{
	const char *title = client_get_title(c);

	return title && title[0] ? title : client_get_appid(c);
}

static void
color_unpremultiply(const float in[4], float out[4])
{
	float a = in[3];

	if (a <= 0.0f) {
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		return;
	}
	out[0] = in[0] / a;
	out[1] = in[1] / a;
	out[2] = in[2] / a;
	out[3] = a;
}

static void
color_apply_opacity(const float in[4], float out[4], double opacity)
{
	for (int i = 0; i < 4; i++)
		out[i] = in[i] * (float)opacity;
}

static void
titlebar_refresh(Client *c)
{
	float bg[4], straight[4];
	int focused;

	if (!c || !c->titlebar || !c->titlebar_bg)
		return;
	focused = c->mon && focustop(c->mon) == c;
	color_apply_opacity(c->isurgent ? cfg.appearance.inner_urgent_color
			: focused ? cfg.appearance.titlebar_focus_bg
			: cfg.appearance.titlebar_bg, bg, c->opacity);
	wlr_scene_rect_set_color(c->titlebar_bg, bg);
	color_unpremultiply(c->isurgent || focused ? cfg.appearance.titlebar_focus_fg
			: cfg.appearance.titlebar_fg, straight);
	straight[0] *= (float)c->opacity;
	straight[1] *= (float)c->opacity;
	straight[2] *= (float)c->opacity;
	straight[3] *= (float)c->opacity;
	mono_text_set_color(c->titlebar_text, straight);
	wlr_scene_node_set_enabled(&c->titlebar->node, c->tb > 0);
}

static void
titlebar_create(Client *c)
{
	float straight[4];

	if (c->titlebar || !c->scene)
		return;
	c->titlebar = wlr_scene_tree_create(c->scene);
	c->titlebar->node.data = c;
	c->titlebar_bg = wlr_scene_rect_create(c->titlebar, 0, 0,
			cfg.appearance.titlebar_bg);
	color_unpremultiply(cfg.appearance.titlebar_fg, straight);
	c->titlebar_text = mono_text_create(c->titlebar, client_label(c),
			straight, MAX(1, (int)cfg.appearance.titlebar_height), -1);
	wlr_scene_node_set_enabled(&c->titlebar->node, 0);
	titlebar_refresh(c);
}

static void
titlebar_arrange(Client *c, int w, int h)
{
	int bw = (int)c->bw;
	int tb = c->tb;
	int text_w;

	if (!c->titlebar)
		return;
	wlr_scene_node_set_enabled(&c->titlebar->node, tb > 0);
	if (tb <= 0)
		return;
	wlr_scene_node_set_position(&c->titlebar->node, bw, bw);
	wlr_scene_rect_set_size(c->titlebar_bg, MAX(1, w - 2 * bw), tb);
	wlr_scene_node_set_position(&c->titlebar_bg->node, 0, 0);
	text_w = MAX(1, w - 2 * bw - 2 * TITLEBAR_PADDING);
	if (c->titlebar_text) {
		mono_text_set_size(c->titlebar_text, text_w, tb);
		wlr_scene_node_set_position(&c->titlebar_text->node->node,
				TITLEBAR_PADDING, 0);
	}
	titlebar_refresh(c);
}

static void
titlebar_update_title(Client *c)
{
	if (!c || !c->titlebar_text)
		return;
	mono_text_set_text(c->titlebar_text, client_label(c));
}

/* Layout changes can add or remove the per-window titlebar. Keep the frame
 * total size, letting the content area absorb the difference. */
static void
monitor_update_titlebars(Monitor *m)
{
	Client *c;

	if (!m)
		return;
	wl_list_for_each(c, &clients, link) {
		int old_tb;

		if (c->mon != m || client_is_unmanaged(c))
			continue;
		old_tb = c->tb;
		client_update_borders(c);
		if (old_tb != c->tb && c->scene && client_surface(c)->mapped)
			resize(c, c->geom, 0);
	}
}

static void
tabbar_clear(Monitor *m)
{
	Tab *tab, *tmp;

	if (!m)
		return;
	wl_list_for_each_safe(tab, tmp, &m->tabs, link) {
		wl_list_remove(&tab->link);
		wlr_scene_node_destroy(&tab->tree->node);
		free(tab);
	}
}

static void
tabbar_hide(Monitor *m)
{
	if (!m || !m->tabbar)
		return;
	tabbar_clear(m);
	wlr_scene_node_set_enabled(&m->tabbar->node, 0);
}

static void
tabbar_update(Monitor *m, struct wlr_box area)
{
	Client *focused;
	DwindleNode **root, *leaf;
	int count = 0, index = 0, x = 0;
	int tab_h = MAX(1, area.height);

	if (!m || !m->tabbar)
		return;
	m->tabbar_area = area;
	tabbar_clear(m);
	if (!monitor_tabbed(m))
		return;

	root = &m->dwindle_root[current_tag_idx(m)];
	for (leaf = dwindle_first_leaf(*root); leaf;
			leaf = dwindle_next_leaf(leaf)) {
		if (leaf->client && VISIBLEON(leaf->client, m)
				&& !leaf->client->isfloating && !leaf->client->isfullscreen)
			count++;
	}
	if (count == 0) {
		wlr_scene_node_set_enabled(&m->tabbar->node, 0);
		return;
	}

	wlr_scene_node_set_position(&m->tabbar->node, area.x, area.y);
	wlr_scene_node_set_enabled(&m->tabbar->node, 1);
	focused = focustop(m);

	for (leaf = dwindle_first_leaf(*root); leaf;
			leaf = dwindle_next_leaf(leaf)) {
		Client *c = leaf->client;
		Tab *tab;
		struct wlr_scene_tree *tree;
		struct wlr_scene_rect *bg;
		MonoText *text;
		float bg_color[4], straight[4];
		int tab_w = area.width / count;
		int tab_x = x;
		int text_w;

		if (!c || !VISIBLEON(c, m) || c->isfloating || c->isfullscreen)
			continue;
		if (index == count - 1)
			tab_w = area.width - x;

		tab = calloc(1, sizeof(*tab));
		if (!tab)
			continue;
		tree = wlr_scene_tree_create(m->tabbar);
		if (!tree) {
			free(tab);
			continue;
		}
		tree->node.data = c;
		tab->tree = tree;
		tab->client = c;

		color_apply_opacity(c->isurgent ? cfg.appearance.inner_urgent_color
				: c == focused ? cfg.appearance.titlebar_focus_bg
				: cfg.appearance.titlebar_bg, bg_color, 1.0);
		bg = wlr_scene_rect_create(tree, MAX(1, tab_w), tab_h, bg_color);
		wlr_scene_node_set_position(&bg->node, 0, 0);

		color_unpremultiply(c->isurgent || c == focused
				? cfg.appearance.titlebar_focus_fg
				: cfg.appearance.titlebar_fg, straight);
		text_w = MAX(1, tab_w - 2 * TITLEBAR_PADDING);
		text = mono_text_create(tree, client_label(c), straight, tab_h, text_w);
		if (text)
			wlr_scene_node_set_position(&text->node->node, TITLEBAR_PADDING, 0);

		wlr_scene_node_set_position(&tree->node, tab_x, 0);
		wl_list_insert(&m->tabs, &tab->link);
		x += tab_w;
		index++;
	}
	wlr_scene_node_raise_to_top(&m->tabbar->node);
}

static void
tabbar_refresh(Monitor *m)
{
	if (!m || !m->tabbar || !m->tabbar->node.enabled)
		return;
	tabbar_update(m, m->tabbar_area);
}

static void
tabbed_focus_changed(Monitor *m)
{
	Client *focused;
	DwindleNode **root, *leaf;

	if (!m || !monitor_tabbed(m))
		return;
	focused = focustop(m);
	root = &m->dwindle_root[current_tag_idx(m)];
	for (leaf = dwindle_first_leaf(*root); leaf;
			leaf = dwindle_next_leaf(leaf)) {
		Client *c = leaf->client;

		if (!c)
			continue;
		if (c->scene)
			wlr_scene_node_set_enabled(&c->scene->node,
				VISIBLEON(c, m) && c == focused);
	}
	tabbar_refresh(m);
}


/* Per-container tab bars used by nested tabbed groups inside dwindle. */

static void
dwindle_tabbar_clear(DwindleTabBar *bar)
{
	Tab *tab, *tmp;

	if (!bar)
		return;
	wl_list_for_each_safe(tab, tmp, &bar->tabs, link) {
		wl_list_remove(&tab->link);
		wlr_scene_node_destroy(&tab->tree->node);
		free(tab);
	}
}


static void
dwindle_tabbar_hide(DwindleNode *n)
{
	if (!n || !n->tabbar)
		return;
	dwindle_tabbar_clear(n->tabbar);
	wlr_scene_node_set_enabled(&n->tabbar->tree->node, 0);
}


static void
dwindle_tabbar_destroy(DwindleNode *n)
{
	if (!n || !n->tabbar)
		return;
	dwindle_tabbar_clear(n->tabbar);
	wlr_scene_node_destroy(&n->tabbar->tree->node);
	free(n->tabbar);
	n->tabbar = NULL;
}


static void
dwindle_tabbar_update(DwindleNode *n, Monitor *m, struct wlr_box area)
{
	Client *focused;

	if (!n || !dwindle_is_tabbed(n) || !m)
		return;
	if (!n->tabbar) {
		n->tabbar = calloc(1, sizeof(*n->tabbar));
		if (!n->tabbar)
			return;
		wl_list_init(&n->tabbar->tabs);
		n->tabbar->tree = wlr_scene_tree_create(layers[LyrTile]);
		if (!n->tabbar->tree) {
			free(n->tabbar);
			n->tabbar = NULL;
			return;
		}
	}

	DwindleTabBar *bar = n->tabbar;
	bar->area = area;
	dwindle_tabbar_clear(bar);

	if (monitor_tabbed(m) || n->ntabs == 0
			|| area.width <= 0 || area.height <= 0) {
		wlr_scene_node_set_enabled(&bar->tree->node, 0);
		return;
	}

	wlr_scene_node_set_position(&bar->tree->node, area.x, area.y);
	wlr_scene_node_set_enabled(&bar->tree->node, 1);
	focused = focustop(m);

	int x = 0;
	for (int i = 0; i < n->ntabs; i++) {
		DwindleNode *rep = dwindle_first_leaf(n->tabs[i]);
		Client *c = rep ? rep->client : NULL;
		int tab_w = area.width / n->ntabs;
		int text_w;
		float bg_color[4], straight[4];
		struct wlr_scene_tree *tree;
		struct wlr_scene_rect *bg;
		MonoText *text;
		Tab *tab;
		int is_focused;

		if (!c) {
			x += tab_w;
			continue;
		}
		if (i == n->ntabs - 1)
			tab_w = area.width - x;
		is_focused = focused && dwindle_find_leaf(n->tabs[i], focused);

		tab = calloc(1, sizeof(*tab));
		if (!tab) {
			x += tab_w;
			continue;
		}
		tree = wlr_scene_tree_create(bar->tree);
		if (!tree) {
			free(tab);
			x += tab_w;
			continue;
		}
		tree->node.data = c;
		tab->tree = tree;
		tab->client = c;

		color_apply_opacity(c->isurgent ? cfg.appearance.inner_urgent_color
				: is_focused ? cfg.appearance.titlebar_focus_bg
				: cfg.appearance.titlebar_bg, bg_color, 1.0);
		bg = wlr_scene_rect_create(tree, MAX(1, tab_w), area.height, bg_color);
		wlr_scene_node_set_position(&bg->node, 0, 0);

		color_unpremultiply(c->isurgent || is_focused
				? cfg.appearance.titlebar_focus_fg
				: cfg.appearance.titlebar_fg, straight);
		text_w = MAX(1, tab_w - 2 * TITLEBAR_PADDING);
		text = mono_text_create(tree, client_label(c), straight,
				area.height, text_w);
		if (text)
			wlr_scene_node_set_position(&text->node->node,
					TITLEBAR_PADDING, 0);

		wlr_scene_node_set_position(&tree->node, x, 0);
		wl_list_insert(&bar->tabs, &tab->link);
		x += tab_w;
	}
	wlr_scene_node_raise_to_top(&bar->tree->node);
}
