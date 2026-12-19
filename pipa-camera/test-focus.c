// SPDX-License-Identifier: GPL-2.0
#include <gtk/gtk.h>
#include <assert.h>
#define gtk_label_set_text(...) ((void)0)
#define main camera_main
#include "camera.c"
#undef main

static void simulate(int peak, gboolean flat) {
    guint8 *src = g_malloc0(stride * height);
    focus_at(pw / 2, ph / 2);
    for (frames = 0; frames < 180 && af.state == AF_SCAN; frames++) {
        int contrast = flat ? 0 : MAX(0, 90 - abs(af.position - peak) / 2);
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++)
                src[y * stride + x + x / 4] = 120 + ((x / 4) % 2 ? contrast : -contrast);
        focus_frame(src);
        assert(af.position >= 0 && af.position <= 800);
    }
    assert(af.state != AF_SCAN);
    g_free(src);
}
int main(void) {
    width = height = 512;
    pw = ph = 128;
    stride = 640;
    lens = open("/dev/null", O_WRONLY);
    assert(lens >= 0);
    simulate(335, FALSE);
    assert(af.state == AF_LOCK && abs(af.position - 335) <= 10);
    int keep = af.position;
    simulate(0, TRUE);
    assert(af.state == AF_WEAK && af.position == keep);
    simulate(631, FALSE);
    assert(af.state == AF_LOCK && abs(af.position - 631) <= 10);
    close(lens);
    g_print("Focus peak and low-contrast tests passed.\n");
}
