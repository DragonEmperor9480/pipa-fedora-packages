// SPDX-License-Identifier: GPL-2.0
// Green-site contrast on the unfiltered RAW10 image. The motor is optional.
static int lens = -1;
enum { AF_IDLE, AF_SCAN, AF_LOCK, AF_WEAK };
static struct {
    int phase, state, x, y, position, previous, best, step, end, wait, count;
    double peak, floor, sum;
    gboolean verify;
    gint64 visible_until;
} af;

static void focus_status(const char *msg) {
    if (status && !requested)
        gtk_label_set_text(GTK_LABEL(status), msg);
}
static gboolean position_lens(int code) {
    guint16 le = GUINT16_TO_LE(code);
    if (write(lens, &le, sizeof(le)) != sizeof(le)) {
        perror("CN3927");
        close(lens);
        lens = -1;
        af.state = AF_IDLE;
        af.wait = 0;
        focus_status("Focus unavailable");
        return FALSE;
    }
    af.wait = abs(code - af.position) > 180 ? 4 : 3;
    af.position = code;
    af.count = 0;
    af.sum = 0;
    return TRUE;
}
static void focus_at(int x, int y) {
    if (lens < 0)
        return;
    af.x = CLAMP(x, 50, pw - 51);
    af.y = CLAMP(y, 50, ph - 51);
    af.step = 75;
    af.end = 750;
    af.floor = G_MAXDOUBLE;
    af.peak = -1;
    af.phase = 0;
    af.verify = FALSE;
    af.state = AF_SCAN;
    focus_status("Focusing…");
    position_lens(150);
}
static gboolean tap_focus(GtkWidget *w, GdkEventButton *e, gpointer data) {
    if (lens < 0 || requested || e->button != 1)
        return FALSE;
    double a = gtk_widget_get_allocated_width(w), b = gtk_widget_get_allocated_height(w);
    double rw = turns % 2 ? ph : pw, rh = turns % 2 ? pw : ph;
    double scale = MIN(a / rw, b / rh);
    double x = .5 + (e->x - a * .5) / (rw * scale), y = .5 + (e->y - b * .5) / (rh * scale);
    if (x < 0 || x >= 1 || y < 0 || y >= 1)
        return FALSE;
    for (unsigned i = 0; i < turns; i++) {
        double t = x;
        x = y;
        y = 1 - t;
    }
    focus_at(x * pw, y * ph);
    return TRUE;
}
static inline int green(const guint8 *src, int x, int y) {
    const guint8 *p = src + y * stride + x + x / 4;
    return p[0] + p[stride + 1];
}
static double contrast(const guint8 *src) {
    double energy = 0, signal = 0;
    int cx = 4 * af.x, cy = 4 * af.y;
    for (int y = cy - 192; y < cy + 192; y += 2)
        for (int x = cx - 192; x < cx + 192; x += 2) {
            int dx = green(src, x + 2, y) - green(src, x - 2, y);
            int dy = green(src, x, y + 2) - green(src, x, y - 2);
            energy += dx * dx + dy * dy;
            signal += MAX(8, green(src, x, y) - 32);
        }
    return energy / signal;
}
static void finish_focus(gboolean ok) {
    if (limit || g_getenv("PIPA_DEBUG"))
        g_printerr("Focus %s at frame %u\n", ok ? "locked" : "uncertain", frames);
    if (ok)
        af.previous = af.position;
    else if (!position_lens(af.previous))
        return;
    af.state = ok ? AF_LOCK : AF_WEAK;
    af.visible_until = g_get_monotonic_time() + 1600000;
    focus_status(ok ? "Focused · tap to refocus" : "Low contrast · tap again");
}
static void focus_frame(const guint8 *src) {
    if (lens < 0)
        return;
    if (frames == 16 && af.state == AF_IDLE && !requested)
        focus_at(pw / 2, ph / 2);
    if (status && requested && af.state == AF_SCAN && !af.count && af.wait == 1)
        gtk_label_set_text(GTK_LABEL(status), "Waiting for focus…");
    if (af.wait > 0) {
        --af.wait;
        return;
    }
    if (af.state != AF_SCAN)
        return;
    if (af.phase) {
        int stage = af.phase--;
        if (stage == 2)
            position_lens(af.best - 20);
        else
            position_lens(af.best);
        return;
    }
    // Do not score the first frame group after reversing travel.
    if (!af.verify && af.step == 20 && af.peak < 0 && af.count == 0 &&
        af.position == MAX(120, af.best - 100)) {
        position_lens(af.position + 20);
        return;
    }
    af.sum += contrast(src);
    if (++af.count < 2)
        return;
    double score = af.sum / af.count;
    if (limit || g_getenv("PIPA_DEBUG"))
        g_printerr("AF %d %.3f%s\n", af.position, score, af.verify ? " verify" : "");
    if (af.verify) {
        finish_focus(score >= af.peak * .76 && score > af.floor * 1.1);
        return;
    }
    if (score > af.peak) {
        af.peak = score;
        af.best = af.position;
    }
    af.floor = MIN(af.floor, score);
    if (af.position + af.step <= af.end) {
        position_lens(af.position + af.step);
        return;
    }
    if (af.peak <= af.floor * 1.14) {
        finish_focus(FALSE);
        return;
    }
    if (af.step == 75) {
        // Reproduce the final direction and step size before scoring.

        af.step = 20;
        af.end = MIN(790, af.best + 60);
        af.peak = -1;
        position_lens(MAX(120, af.best - 100));
        return;
    }
    af.verify = TRUE;
    af.phase = 2;
    position_lens(MAX(0, af.best - 110));
}
