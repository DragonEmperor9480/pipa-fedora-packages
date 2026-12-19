// SPDX-License-Identifier: GPL-2.0
#include "engine.inc"
static GtkWidget *area;
static int result;
#include "display.inc"

static gboolean receive(gint fd, GIOCondition condition, gpointer unused) {
    if (!read_frame(condition))
        goto fail;
    gtk_gl_area_queue_render(GTK_GL_AREA(area));
    if (limit && frames >= limit) {
        gtk_main_quit();
        return FALSE;
    }
    return TRUE;
fail:
    perror("CAMSS");
    result = 1;
    gtk_main_quit();
    return FALSE;
}
static gboolean watchdog(gpointer data) {
    if (frames > 15 && gtk_gl_area_get_error(GTK_GL_AREA(area))) {
        g_printerr("GL preview unavailable\n");
        result = 1;
        gtk_main_quit();
        return FALSE;
    }
    if (!limit && frames > 45 && !gtk_window_is_active(GTK_WINDOW(data))) {
        gtk_main_quit();
        return FALSE;
    }
    if (g_get_monotonic_time() - last > 4000000) {
        result = 1;
        gtk_main_quit();
        return FALSE;
    }
    return TRUE;
}
static void change(GtkButton *button, gpointer data) {
    result = 42;
    gtk_main_quit();
}
int main(int argc, char **argv) {
    if (argc < 4)
        return 1;
    select_sensor(!strcmp(argv[1], "front"));
    if (argc > 4)
        limit = atoi(argv[4]);
    g_set_prgname("pipa-camera");
    gtk_init(&argc, &argv);
    if (!open_sensor(argv[2], argv[3])) {
        close_sensor();
        return 1;
    }
    watch_orientation();
    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), "Pipa Camera");
    gtk_window_set_default_size(GTK_WINDOW(window), turns % 2 ? 740 : 960, turns % 2 ? 1000 : 780);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0),
              *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_container_add(GTK_CONTAINER(window), box);
    area = gtk_gl_area_new();
    gtk_gl_area_set_use_es(GTK_GL_AREA(area), TRUE);
    gtk_gl_area_set_required_version(GTK_GL_AREA(area), 3, 0);
    gtk_box_pack_start(GTK_BOX(box), area, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), bar, FALSE, FALSE, 10);
    swap = gtk_button_new_with_label(front ? "Switch to rear" : "Switch to front");
    shutter = gtk_button_new_with_label("Take photo");
    status = gtk_label_new(front ? "Front · 8 MP" : "Rear · 13 MP");
    GtkWidget *close_button = gtk_button_new_with_label("Close");
    gtk_widget_set_size_request(shutter, 160, 54);
    gtk_box_pack_start(GTK_BOX(bar), swap, TRUE, TRUE, 6);
    gtk_box_pack_start(GTK_BOX(bar), shutter, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bar), status, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bar), close_button, FALSE, TRUE, 6);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(close_button, "clicked", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(swap, "clicked", G_CALLBACK(change), NULL);
    g_signal_connect(shutter, "clicked", G_CALLBACK(take_photo), NULL);
    g_signal_connect(area, "render", G_CALLBACK(display), NULL);
    if (!front) {

        if (lens >= 0) {
            gtk_widget_add_events(area, GDK_BUTTON_PRESS_MASK);
            g_signal_connect(area, "button-press-event", G_CALLBACK(tap_focus), NULL);
            focus_status("Rear · tap to focus");
        } else if (limit)
            perror("lens");
    }
    gtk_widget_show_all(window);
    gtk_window_present(GTK_WINDOW(window));
    last = g_get_monotonic_time();
    g_timeout_add_seconds(1, watchdog, window);
    g_unix_fd_add(camera, G_IO_IN | G_IO_ERR | G_IO_HUP, receive, NULL);
    gtk_main();
    closing = TRUE;
    stop_orientation();
    if (frames > 1)
        g_printerr("%u frames %u draws %u skipped %.1f fps %.2f ms/frame\n", frames, draws, dropped,
                   (frames - 1) * 1e6 / (last - start_time), conversion_us / 1000. / frames);
    close_sensor();
    if (encoder)
        g_thread_join(encoder);
    return result;
}
