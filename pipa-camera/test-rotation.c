// SPDX-License-Identifier: GPL-2.0
// Exercise the real shutter and JPEG worker with a numbered grayscale target.
#include <gtk/gtk.h>
#include <assert.h>
#define gtk_widget_set_sensitive(...) ((void)0)
#define gtk_label_set_text(...) ((void)0)
#define main camera_main
#include "camera.c"
#undef main

int main(void) {
    gchar *home = g_dir_make_tmp("pipa-rotation-XXXXXX", NULL);
    assert(home && g_setenv("HOME", home, TRUE));
    assert(!strcmp(home, g_get_home_dir()));
    gchar *dir = g_build_filename(home, "Pictures", "Camera", NULL);
    width = 128;
    height = 96;
    stride = width * 5 / 4;
    guint8 *input = g_malloc0(stride * height);
    for (int i = 0; i < 1024; i++)
        preview_color.red[i] = preview_color.green[i] = preview_color.blue[i] = i / 4;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            input[y * stride + x + x / 4] = 32 + 60 * ((x >= width / 2) + 2 * (y >= height / 2));
    // Clockwise order of original quadrants starting at top left.
    const int corners[] = {0, 1, 3, 2};
    Panel panel = {.internal = TRUE};
    for (front = 0; front < 2; front++)
        for (int i = 0; i < 4; i++) {
            panel.transform = (3 + i) % 4;
            panel_done(&panel, NULL);
            assert(turns == i);
            take_photo(NULL, NULL);
            turns = (turns + 1) % 4;
            save_frame(input);
            g_thread_join(encoder);
            encoder = NULL;
            GDir *d = g_dir_open(dir, 0, NULL);
            assert(d);
            const char *name = g_dir_read_name(d);
            assert(name);
            char *file = g_build_filename(dir, name, NULL);
            g_dir_close(d);
            GdkPixbuf *out = gdk_pixbuf_new_from_file(file, NULL);
            assert(out);
            int w = gdk_pixbuf_get_width(out), h = gdk_pixbuf_get_height(out);
            assert(w == (i % 2 ? height : width) && h == (i % 2 ? width : height));
            for (int j = 0; j < 4; j++) {
                int x = (corners[j] & 1) ? w - 12 : 12, y = (corners[j] & 2) ? h - 12 : 12;
                int expected = corners[(j + (front ? 2 + i : 4 - i)) % 4];
                int actual = gdk_pixbuf_get_pixels(out)[y * gdk_pixbuf_get_rowstride(out) + 3 * x];
                assert(abs(actual - 32 - 60 * expected) < 3);
            }
            g_object_unref(out);
            assert(!unlink(file));
            g_free(file);
        }
    g_free(input);
    char *pictures = g_path_get_dirname(dir);
    assert(!rmdir(dir) && !rmdir(pictures) && !rmdir(home));
    g_free(dir);
    g_free(pictures);
    g_free(home);
    g_print("All eight JPEG orientations passed.\n");
}
