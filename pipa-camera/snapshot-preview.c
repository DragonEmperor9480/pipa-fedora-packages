// SPDX-License-Identifier: LGPL-2.1-or-later
// Loaded only by the Pipa Snapshot launcher. Adjust the GTK preview sink,
// never the camera source, recording branch or system-wide GStreamer settings.
#include <gst/gst.h>
#define PACKAGE "pipa-preview"
typedef struct { GstTracer parent; } PipaPreview;
typedef struct { GstTracerClass parent; } PipaPreviewClass;
G_DEFINE_TYPE(PipaPreview, pipa_preview, GST_TYPE_TRACER)

static void before_state(GstTracer *self, guint64 timestamp, GstElement *el,
                         GstStateChange transition) {
    if (transition != GST_STATE_CHANGE_READY_TO_PAUSED)
        return;
    GstElementFactory *factory = gst_element_get_factory(el);
    if (!factory || g_strcmp0(gst_plugin_feature_get_name(factory), "gtk4paintablesink"))
        return;
    g_object_set(el, "processing-deadline", (guint64)0, NULL);
    GST_INFO_OBJECT(el, "Pipa immediate viewfinder enabled");
}
static void pipa_preview_init(PipaPreview *self) {
    gst_tracing_register_hook(GST_TRACER(self), "element-change-state-pre",
                              G_CALLBACK(before_state));
}
static void pipa_preview_class_init(PipaPreviewClass *klass) {}
static gboolean init(GstPlugin *plugin) {
    return gst_tracer_register(plugin, "pipapreview", pipa_preview_get_type());
}
GST_PLUGIN_DEFINE(GST_VERSION_MAJOR,GST_VERSION_MINOR,pipapreview,
                  "Immediate GTK preview for Snapshot", init,"1.0","LGPL",PACKAGE,
                  "https://gstreamer.freedesktop.org/")
