// SPDX-License-Identifier: GPL-2.0
static GThread *encoder;
static gboolean requested, closing;
static unsigned shutter_turns;
static gboolean saved(gpointer msg) {
    if (!closing) {
        gtk_label_set_text(GTK_LABEL(status), msg);
        gtk_widget_set_sensitive(shutter, TRUE);
        gtk_widget_set_sensitive(swap, TRUE);
    }
    return G_SOURCE_REMOVE;
}
static void report_photo(char *msg) {
    g_printerr("%s\n", msg);
    g_idle_add_full(G_PRIORITY_DEFAULT, saved, msg, g_free);
}
static void take_photo(GtkButton *button, gpointer data) {
    gtk_widget_set_sensitive(shutter, FALSE);
    gtk_widget_set_sensitive(swap, FALSE);
    gtk_label_set_text(GTK_LABEL(status), "Saving…");
    // The preview is mirrored for selfies, the saved image isn't.
    shutter_turns = front ? (4 - turns) % 4 : turns;
    requested = TRUE;
}
static GdkPixbuf *demosaic(const guint16 *src, const Color *color) {
    GdkPixbuf *out = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, width, height);
    if (!out)
        return NULL;
    int stride = gdk_pixbuf_get_rowstride(out);
    guint8 *dst = gdk_pixbuf_get_pixels(out);
    for (int y = 0; y < height; y++) {
        const guint16 *row = src + y * width;
        const guint16 *up = row + (y ? -width : width);
        const guint16 *down = row + (y + 1 < height ? width : -width);
        for (int x = 0; x < width; x++) {
            int l = x ? x - 1 : 1;
            int r = x + 1 < width ? x + 1 : x - 1;
            int h = row[l] + row[r], v = up[x] + down[x];
            int red, green, blue;
            if ((x ^ y) & 1) {
                int opposite = (up[l] + up[r] + down[l] + down[r] + 2) / 4;
                red = (y & 1) ? row[x] : opposite;
                blue = (y & 1) ? opposite : row[x];
                // Interpolate along strong edges, average both axes in flat areas.
                int dh = abs(row[l] - row[r]), dv = abs(up[x] - down[x]);
                if (dh + 48 < dv)
                    green = (h + 1) / 2;
                else if (dv + 48 < dh)
                    green = (v + 1) / 2;
                else
                    green = (h + v + 2) / 4;
            } else {
                green = row[x];
                red = ((y & 1) ? h + 1 : v + 1) / 2;
                blue = ((y & 1) ? v + 1 : h + 1) / 2;
            }
            if (!front) {
                int temp = red;
                red = blue;
                blue = temp;
            }
            guint8 *p = front ? dst + (height - 1 - y) * stride + 3 * (width - 1 - x)
                              : dst + y * stride + 3 * x;
            guint32 pixel = render(color, red, green, blue);
            p[0] = pixel >> 16;
            p[1] = pixel >> 8;
            p[2] = pixel;
        }
    }
    return out;
}

typedef struct {
    Color color;
    unsigned rotation;
    int noise;
    guint16 *raw;
} Photo;

// Same-colour filtering before interpolation keeps a single hot site
// from spilling into the adjacent RGB pixels.
static void filter_photo(Photo *shot) {
    int t = 4 * shot->noise;
    if (!t && !front)
        return;
    guint16 *src = g_memdup2(shot->raw, sizeof(guint16) * width * height);
    for (int y = 2; y < height - 2; y++)
        for (int x = 2; x < width - 2; x++) {
            int i = y * width + x;
            int c = src[i], a = src[i - 2], b = src[i + 2], d = src[i - 2 * width],
                e = src[i + 2 * width];
            int hi = MAX(MAX(a, b), MAX(d, e)), lo = MIN(MIN(a, b), MIN(d, e));
            if (c > hi * 1.6 + 32)
                shot->raw[i] = (a + b + d + e + 2) / 4;
            else if (front && t) {
                // Accept neighbors separately so a single noisy site does not
                // defeat smoothing. Keep samples across strong edges out.
                int sum = 2 * c, n = 2;
                for (int j = -2; j <= 2; j += 2)
                    for (int k = -2; k <= 2; k += 2) {
                        if (j == 0 && k == 0)
                            continue;
                        int sample = src[i + j * width + k];
                        if (abs(sample - c) < t) {
                            sum += sample;
                            n++;
                        }
                    }
                shot->raw[i] = (sum + n / 2) / n;
            } else if (MAX(hi, c) - MIN(lo, c) < t)
                shot->raw[i] = (a + b + d + e + 2 * c + 3) / 6;
        }
    g_free(src);
}
static gpointer save_jpeg(gpointer data) {
    Photo *photo = data;
    filter_photo(photo);
    GdkPixbuf *image = demosaic(photo->raw, &photo->color);
    if (image && photo->rotation) {
        GdkPixbuf *rotated = gdk_pixbuf_rotate_simple(image, (4 - photo->rotation) * 90);
        g_object_unref(image);
        image = rotated;
    }
    g_free(photo->raw);
    g_free(data);
    if (!image) {
        report_photo(g_strdup("Unable to allocate photo"));
        return NULL;
    }
    GDateTime *now = g_date_time_new_now_local();
    char *name = g_date_time_format(now, "PIPA_%Y%m%d_%H%M%S_%f.jpg");
    g_date_time_unref(now);
    char *dir = g_build_filename(g_get_home_dir(), "Pictures", "Camera", NULL);
    char *path = g_build_filename(dir, name, NULL);
    char *tmp = g_build_filename(dir, ".capture-XXXXXX", NULL);
    GError *error = NULL;
    gboolean ok = FALSE;
    if (g_mkdir_with_parents(dir, 0700) == 0) {
        int fd = g_mkstemp(tmp);
        if (fd >= 0) {
            close(fd);
            if (gdk_pixbuf_save(image, tmp, "jpeg", &error, "quality", "95", NULL))
                ok = link(tmp, path) == 0;
            unlink(tmp);
        }
    }
    if (error) {
        g_printerr("JPEG: %s\n", error->message);
        g_error_free(error);
    }
    g_object_unref(image);
    report_photo(g_strdup(ok ? "Saved to Pictures/Camera" : "Could not save photo"));
    g_free(tmp);
    g_free(path);
    g_free(dir);
    g_free(name);
    return NULL;
}

static void save_frame(const guint8 *src) {
    requested = FALSE;
    if (encoder)
        g_thread_join(encoder);
    Photo *shot = g_new(Photo, 1);
    shot->rotation = shutter_turns;
    shot->color = preview_color;
    shot->noise = multiplier > 8 ? 16 : multiplier > 3 ? 9 : 0;
    shot->raw = g_new(guint16, width * height);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x += 4)
            for (int i = 0; i < 4; i++)
                shot->raw[y * width + x + i] = raw10(src + y * stride + x + x / 4, i);
    if (front)
        correct_still(src, shot->raw);
    encoder = g_thread_new("jpeg", save_jpeg, shot);
}
