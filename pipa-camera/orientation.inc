// SPDX-License-Identifier: GPL-2.0
// KWin rotates the physical panel for us. Follow its output transform so
// manual rotation and rotation lock also work, without claiming a sensor.
#include <gdk/gdkwayland.h>
#include <wayland-client.h>

static unsigned turns; // Clockwise quarter turns from the working landscape preview.
static struct wl_registry *registry;
static GHashTable *outputs;

typedef struct {
    struct wl_output *output;
    unsigned transform;
    gboolean internal;
} Panel;

static void panel_geometry(void *data, struct wl_output *output, int32_t x, int32_t y, int32_t w,
                           int32_t h, int32_t subpixel, const char *make, const char *model,
                           int32_t transform) {
    Panel *panel = data;
    panel->transform = transform;
}
static void panel_name(void *data, struct wl_output *output, const char *name) {
    ((Panel *)data)->internal = !strcmp(name, "DSI-1");
}
static void panel_done(void *data, struct wl_output *output) {
    Panel *panel = data;
    if (!panel->internal)
        return;
    // In the Pad 6's right-up landscape position KWin reports transform 270.
    turns = (panel->transform + 4 - WL_OUTPUT_TRANSFORM_270) % 4;
    if (limit || g_getenv("PIPA_DEBUG"))
        g_printerr("DSI-1 transform %u preview %u degrees CW\n", panel->transform, 90 * turns);
}
static void panel_mode(void *d, struct wl_output *o, uint32_t flags, int32_t w, int32_t h,
                       int32_t hz) {}
static void panel_scale(void *d, struct wl_output *o, int32_t scale) {}
static void panel_description(void *d, struct wl_output *o, const char *s) {}
static const struct wl_output_listener panel_events = {
    .geometry = panel_geometry,
    .mode = panel_mode,
    .scale = panel_scale,
    .name = panel_name,
    .description = panel_description,
    .done = panel_done,
};
static void free_panel(gpointer data) {
    Panel *panel = data;
    wl_output_release(panel->output);
    g_free(panel);
}
static void output_added(void *data, struct wl_registry *reg, uint32_t id, const char *interface,
                         uint32_t version) {
    if (strcmp(interface, "wl_output") || version < 4)
        return;
    Panel *p = g_new0(Panel, 1);
    p->output = wl_registry_bind(reg, id, &wl_output_interface, 4);
    wl_output_add_listener(p->output, &panel_events, p);
    g_hash_table_insert(outputs, GUINT_TO_POINTER(id), p);
}
static void output_removed(void *data, struct wl_registry *reg, uint32_t id) {
    g_hash_table_remove(outputs, GUINT_TO_POINTER(id));
}
static const struct wl_registry_listener output_events = {output_added, output_removed};
static void watch_orientation(void) {
    struct wl_display *display = gdk_wayland_display_get_wl_display(gdk_display_get_default());
    outputs = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, free_panel);
    registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &output_events, NULL);
    // Receive globals, then the first geometry, before exposing the shutter.
    wl_display_roundtrip(display);
    wl_display_roundtrip(display);
}
static void stop_orientation(void) {
    wl_registry_destroy(registry);
    g_hash_table_unref(outputs);
}
