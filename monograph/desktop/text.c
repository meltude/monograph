/* Included by monograph/main.c; do not compile separately. */

/* Small Cairo/Pango text renderer for titlebars and tab labels. */

typedef struct MonoCairoBuffer {
	struct wlr_buffer base;
	cairo_surface_t *surface;
	cairo_t *cr;
} MonoCairoBuffer;

struct MonoText {
	struct wlr_scene_buffer *node;
	char *text;
	float color[4];
	int width;   /* destination width; -1 = natural */
	int height;  /* destination height */
	float scale;
	enum wl_output_subpixel subpixel;
	struct wl_listener outputs_update;
	struct wl_listener destroy;
};

static void
mono_cairo_buffer_destroy(struct wlr_buffer *wlr_buffer)
{
	MonoCairoBuffer *buffer = wl_container_of(wlr_buffer, buffer, base);

	cairo_surface_destroy(buffer->surface);
	cairo_destroy(buffer->cr);
	free(buffer);
}

static bool
mono_cairo_buffer_begin_access(struct wlr_buffer *wlr_buffer, uint32_t flags,
		void **data, uint32_t *format, size_t *stride)
{
	MonoCairoBuffer *buffer = wl_container_of(wlr_buffer, buffer, base);

	*data = cairo_image_surface_get_data(buffer->surface);
	*stride = cairo_image_surface_get_stride(buffer->surface);
	*format = DRM_FORMAT_ARGB8888;
	return true;
}

static void
mono_cairo_buffer_end_access(struct wlr_buffer *wlr_buffer)
{
}

static const struct wlr_buffer_impl mono_cairo_buffer_impl = {
	.destroy = mono_cairo_buffer_destroy,
	.begin_data_ptr_access = mono_cairo_buffer_begin_access,
	.end_data_ptr_access = mono_cairo_buffer_end_access,
};

static float
mono_text_clamp_scale(MonoText *text)
{
	return text->scale > 0 ? text->scale : 1.0f;
}

static void
mono_text_render(MonoText *text)
{
	if (!text->node)
		return;
	if (!text->text || !text->text[0] || text->height <= 0 || text->width == 0) {
		wlr_scene_buffer_set_buffer(text->node, NULL);
		return;
	}

	float scale = mono_text_clamp_scale(text);
	int usable = text->width > 0 ? text->width : -1;
	PangoFontDescription *desc = pango_font_description_from_string(
			cfg.appearance.font[0] ? cfg.appearance.font : "monospace 10");
	if (!desc)
		return;

	/* Measure once, then draw at output scale. */
	cairo_surface_t *measure_surface = cairo_recording_surface_create(
			CAIRO_CONTENT_COLOR_ALPHA, NULL);
	cairo_t *measure_cr = cairo_create(measure_surface);
	PangoContext *pctx = pango_cairo_create_context(measure_cr);
	PangoLayout *measure = pango_layout_new(pctx);
	pango_layout_set_font_description(measure, desc);
	pango_layout_set_text(measure, text->text, -1);
	pango_layout_set_ellipsize(measure, PANGO_ELLIPSIZE_END);
	if (usable > 0)
		pango_layout_set_width(measure, usable * PANGO_SCALE);
	int text_w = 0, text_h = 0;
	pango_layout_get_pixel_size(measure, &text_w, &text_h);
	g_object_unref(measure);
	g_object_unref(pctx);
	cairo_destroy(measure_cr);
	cairo_surface_destroy(measure_surface);

	int dest_w = usable > 0 ? usable : MAX(1, text_w);
	int dest_h = MAX(1, text->height);
	int pixel_w = MAX(1, (int)ceil(dest_w * scale));
	int pixel_h = MAX(1, (int)ceil(dest_h * scale));

	cairo_surface_t *surface = cairo_image_surface_create(
			CAIRO_FORMAT_ARGB32, pixel_w, pixel_h);
	if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(surface);
		pango_font_description_free(desc);
		wlr_scene_buffer_set_buffer(text->node, NULL);
		return;
	}

	MonoCairoBuffer *buffer = calloc(1, sizeof(*buffer));
	if (!buffer) {
		cairo_surface_destroy(surface);
		pango_font_description_free(desc);
		return;
	}

	buffer->cr = cairo_create(surface);
	cairo_set_antialias(buffer->cr, CAIRO_ANTIALIAS_BEST);
	cairo_set_source_rgba(buffer->cr, text->color[0], text->color[1],
			text->color[2], text->color[3]);

	PangoContext *ctx = pango_cairo_create_context(buffer->cr);
	PangoLayout *layout = pango_layout_new(ctx);
	pango_layout_set_font_description(layout, desc);
	pango_layout_set_text(layout, text->text, -1);
	pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
	if (usable > 0)
		pango_layout_set_width(layout, usable * PANGO_SCALE);
	int line_w = 0, line_h = 0;
	pango_layout_get_pixel_size(layout, &line_w, &line_h);
	pango_cairo_update_layout(buffer->cr, layout);
	cairo_scale(buffer->cr, scale, scale);
	cairo_move_to(buffer->cr, 0, (dest_h - line_h) / 2.0);
	pango_cairo_show_layout(buffer->cr, layout);
	cairo_surface_flush(surface);

	g_object_unref(layout);
	g_object_unref(ctx);
	pango_font_description_free(desc);

	wlr_buffer_init(&buffer->base, &mono_cairo_buffer_impl, pixel_w, pixel_h);
	buffer->surface = surface;
	wlr_scene_buffer_set_dest_size(text->node, dest_w, dest_h);
	wlr_scene_buffer_set_buffer(text->node, &buffer->base);
	wlr_buffer_drop(&buffer->base);
}

static void
mono_text_outputs_update(struct wl_listener *listener, void *data)
{
	MonoText *text = wl_container_of(listener, text, outputs_update);
	struct wlr_scene_outputs_update_event *event = data;
	float scale = 0;
	enum wl_output_subpixel subpixel = WL_OUTPUT_SUBPIXEL_UNKNOWN;

	for (size_t i = 0; i < event->size; i++) {
		struct wlr_scene_output *output = event->active[i];

		if (subpixel == WL_OUTPUT_SUBPIXEL_UNKNOWN)
			subpixel = output->output->subpixel;
		else if (subpixel != output->output->subpixel)
			subpixel = WL_OUTPUT_SUBPIXEL_NONE;
		if (scale < output->output->scale)
			scale = output->output->scale;
	}

	if (scale <= 0)
		return;
	if (scale != text->scale || subpixel != text->subpixel) {
		text->scale = scale;
		text->subpixel = subpixel;
		mono_text_render(text);
	}
}

static void
mono_text_destroy(struct wl_listener *listener, void *data)
{
	MonoText *text = wl_container_of(listener, text, destroy);

	wl_list_remove(&text->outputs_update.link);
	wl_list_remove(&text->destroy.link);
	free(text->text);
	free(text);
}

static MonoText *
mono_text_create(struct wlr_scene_tree *parent, const char *value,
		const float color[4], int height, int width)
{
	MonoText *text = calloc(1, sizeof(*text));
	if (!text)
		return NULL;

	text->node = wlr_scene_buffer_create(parent, NULL);
	if (!text->node) {
		free(text);
		return NULL;
	}
	text->text = strdup(value ? value : "");
	if (!text->text) {
		wlr_scene_node_destroy(&text->node->node);
		free(text);
		return NULL;
	}
	text->height = height;
	text->width = width;
	text->scale = 1.0f;
	memcpy(text->color, color, sizeof(text->color));
	text->outputs_update.notify = mono_text_outputs_update;
	wl_signal_add(&text->node->events.outputs_update, &text->outputs_update);
	text->destroy.notify = mono_text_destroy;
	wl_signal_add(&text->node->node.events.destroy, &text->destroy);
	mono_text_render(text);
	return text;
}

static void
mono_text_set_text(MonoText *text, const char *value)
{
	char *copy;

	if (!text || !value || !strcmp(text->text, value))
		return;
	copy = strdup(value);
	if (!copy)
		return;
	free(text->text);
	text->text = copy;
	mono_text_render(text);
}

static void
mono_text_set_color(MonoText *text, const float color[4])
{
	if (!text || !memcmp(text->color, color, sizeof(text->color)))
		return;
	memcpy(text->color, color, sizeof(text->color));
	mono_text_render(text);
}

static void
mono_text_set_size(MonoText *text, int width, int height)
{
	if (!text || (text->width == width && text->height == height))
		return;
	text->width = width;
	text->height = height;
	mono_text_render(text);
}
