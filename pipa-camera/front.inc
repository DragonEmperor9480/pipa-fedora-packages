// SPDX-License-Identifier: GPL-2.0
// Calibration is specific to the physical HI846, unflipped full resolution.
typedef struct {
    int x, y;
} Site;
static Site defects[4096];
static unsigned defect_count;
static guint16 defect_mask[2448 / 4][3264 / 4];
static guint32 *current_front;
static void load_map(void) {
    gchar *path = g_build_filename(g_get_user_config_dir(), "pipa-camera", "hi846.map", NULL);
    FILE *f = fopen(path, "r");
    g_free(path);
    if (!f)
        return;
    int x, y;
    while (defect_count < G_N_ELEMENTS(defects) && fscanf(f, "%d %d", &x, &y) == 2)
        if (x >= 0 && y >= 0 && x < width && y < height) {
            defects[defect_count++] = (Site){x, y};
            defect_mask[y / 4][x / 4] |= 1u << (4 * (y % 4) + x % 4);
        }
    fclose(f);
    if (limit)
        g_printerr("HI846: %u mapped defects\n", defect_count);
}

// Replace a bad site with the middle pair of its four same-phase neighbors.
// Mirror the neighbor positions at the sensor border.
static int replacement(const guint8 *src, int x, int y) {
    int xl = x >= 2 ? x - 2 : x + 2, xr = x + 2 < width ? x + 2 : x - 2;
    int yu = y >= 2 ? y - 2 : y + 2, yd = y + 2 < height ? y + 2 : y - 2;
    int a = raw10(src + y * stride + xl / 4 * 5, xl % 4),
        b = raw10(src + y * stride + xr / 4 * 5, xr % 4);
    int c = raw10(src + yu * stride + x / 4 * 5, x % 4),
        d = raw10(src + yd * stride + x / 4 * 5, x % 4);
    return (a + b + c + d - MIN(MIN(a, b), MIN(c, d)) - MAX(MAX(a, b), MAX(c, d)) + 1) / 2;
}
static void correct_still(const guint8 *src, guint16 *pixels) {
    for (unsigned i = 0; i < defect_count; i++) {
        int x = defects[i].x, y = defects[i].y;
        pixels[y * width + x] = replacement(src, x, y);
    }
}
// Recompute only affected preview tiles. Never write to camera DMA buffers.
static void correct_preview(const guint8 *src) {
    for (unsigned i = 0; i < defect_count; i++) {
        int x = defects[i].x / 4, y = defects[i].y / 4;
        int sum[3] = {0};
        for (int j = y * 4; j < y * 4 + 4; j++)
            for (int k = x * 4; k < x * 4 + 4; k++) {
                int v = raw10(src + j * stride + x * 5, k % 4);
                if (defect_mask[y][x] & (1u << (4 * (j % 4) + k % 4)))
                    v = replacement(src, k, j);
                sum[1 + (k & 1) - (j & 1)] += v;
            }
        current_front[(ph - 1 - y) * pw + x] =
            render(&preview_color, (sum[0] + 2) / 4, (sum[1] + 4) / 8, (sum[2] + 2) / 4);
    }
}
static inline guint32 mix_half(guint32 a, guint32 b) {
    // Round rather than slowly biasing repeated averages toward black.
    return (a | b) - (((a ^ b) & 0xfefefe) >> 1);
}
static inline int channel_delta(guint32 a, guint32 b) {
    return abs((int)(a >> 16) - (int)(b >> 16)) +
           abs((int)((a >> 8) & 255) - (int)((b >> 8) & 255)) +
           abs((int)(a & 255) - (int)(b & 255));
}
#include "motion.inc"
static void clean_front(void) {
    motion_map();
    int threshold = multiplier > 8 ? 28 : multiplier > 3 ? 18 : 10;
    for (int y = 0; y < ph; y++)
        for (int x = 0; x < pw; x++) {
            int i = y * pw + x;
            const guint32 *p = current_front + i;
            guint32 v = *p;
            if (multiplier > 3 && x && y && x + 1 < pw && y + 1 < ph) {
                // Smooth chroma across small fluctuations, preserving edges in luma.
                guint32 avg = mix_half(mix_half(p[-1], p[1]), mix_half(p[-pw], p[pw]));
                int dr = (int)(v >> 16) - (int)(avg >> 16);
                int dg = (int)((v >> 8) & 255) - (int)((avg >> 8) & 255);
                int db = (int)(v & 255) - (int)(avg & 255);
                int dy = (dr + 2 * dg + db) / 4;
                if (abs(dy) < threshold && abs(dr) + abs(dg) + abs(db) < threshold * 4) {
                    int luma = abs(dy) < threshold / 2 ? dy / 4 : dy * 3 / 4;
                    int r = (avg >> 16) + luma + (dr - dy) / 4;
                    int g = ((avg >> 8) & 255) + luma + (dg - dy) / 4;
                    int b = (avg & 255) + luma + (db - dy) / 4;
                    v = (CLAMP(r, 0, 255) << 16) | (CLAMP(g, 0, 255) << 8) | CLAMP(b, 0, 255);
                }
            }
            if (frames && !bypass[y / TILE][x / TILE]) {
                guint32 old = image[i];
                int delta = channel_delta(v, old);
                if (delta < 3 * threshold) {
                    guint32 mid = mix_half(v, old);
                    if (multiplier > 3 && delta < threshold)
                        v = (old & mid) + (((old ^ mid) & 0xfefefe) >> 1);
                    else
                        v = mid;
                }
            }
            image[i] = v;
        }
    for (int y = 0; y * TILE < ph; y++)
        for (int x = 0; x * TILE < pw; x++)
            if (bypass[y][x])
                bypass[y][x]--;
}
