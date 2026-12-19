// SPDX-License-Identifier: GPL-2.0
// HI846 preview (816 x 612). Compare block means before temporal filtering.
// Signed averages suppress uncorrelated sensor noise. Expand moving regions
// to include both sides of a moving edge and hold them briefly after it passes.
enum { TILE = 8, COLS = 102, ROWS = 77 };
static guint8 bypass[ROWS][COLS];
static int motion_hold, motion_ignore;
static gboolean shorter;
static unsigned moving_tiles;

static void motion_map(void) {
    static guint8 history[ROWS][COLS][3];
    int threshold = multiplier > 8 ? 6 : 4;
    unsigned count = 0;
    for (int by = 0; by * TILE < ph; by++) {
        for (int bx = 0; bx * TILE < pw; bx++) {
            int red = 0, green = 0, blue = 0;
            int endx = MIN(pw, (bx + 1) * TILE), endy = MIN(ph, (by + 1) * TILE);
            int n = (endx - bx * TILE) * (endy - by * TILE);
            for (int y = by * TILE; y < endy; y++)
                for (int x = bx * TILE; x < endx; x++) {
                    guint32 v = current_front[y * pw + x];
                    red += v >> 16;
                    green += (v >> 8) & 255;
                    blue += v & 255;
                }
            guint8 *prev = history[by][bx];
            int r = (red + n / 2) / n, g = (green + n / 2) / n, b = (blue + n / 2) / n;
            int dr = r - prev[0], dg = g - prev[1], db = b - prev[2];
            prev[0] = r;
            prev[1] = g;
            prev[2] = b;
            if (!frames)
                continue;
            if (abs(dr + 2 * dg + db) < 4 * threshold &&
                abs(dr) + abs(dg) + abs(db) < 5 * threshold)
                continue;
            count++;
            for (int j = MAX(0, by - 1); j <= MIN(ROWS - 1, by + 1); j++)
                for (int k = MAX(0, bx - 1); k <= MIN(COLS - 1, bx + 1); k++)
                    bypass[j][k] = 3;
        }
    }
    moving_tiles = count;
    if (motion_ignore)
        motion_ignore--;
    if (motion_hold)
        motion_hold--;
    // Require sustained motion. Ignore flashes from exposure or white balance changes.
    static int streak;
    if (frames >= 20 && !motion_ignore && count >= 45 && count < 5000) {
        if (++streak >= 2)
            motion_hold = 30;
    } else
        streak = 0;
}
static int exposure_cap(int normal, int period_lines) {
    return front && shorter ? MIN(normal, 2 * period_lines) : normal;
}
