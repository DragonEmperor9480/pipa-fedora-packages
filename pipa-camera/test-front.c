// SPDX-License-Identifier: GPL-2.0
#define main camera_main
#include "camera.c"
#undef main
#include <assert.h>

int main(void) {
    front = 1;
    width = height = 32;
    pw = ph = 8;
    stride = 40;
    guint8 raw[32 * 40] = {0};
    guint16 still[32 * 32];
    guint32 tiles[64], output[64];
    current_front = tiles;
    image = output;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            raw[y * stride + x + x / 4] = 40;
            still[y * width + x] = 160;
        }
    red_gain = blue_gain = 1;
    multiplier = 16;
    build_color();
    assert(preview_color.saturation == 36);
    // Borders, two bad sites in one tile, and all four Bayer phases.
    Site bad[] = {{0, 0}, {1, 0}, {14, 13}, {31, 31}, {23, 25}};
    for (unsigned i = 0; i < G_N_ELEMENTS(bad); i++) {
        int x = bad[i].x, y = bad[i].y;
        raw[y * stride + x + x / 4] = 255;
        still[y * width + x] = 1020;
        defects[defect_count++] = bad[i];
        defect_mask[y / 4][x / 4] |= 1u << (4 * (y % 4) + x % 4);
    }
    correct_still(raw, still);
    preview(raw);
    for (int i = 0; i < 1024; i++)
        assert(still[i] == 160);
    for (int i = 0; i < 64; i++)
        assert(output[i] == render(&preview_color, 160, 160, 160));
    // A moving high-contrast edge should not blend with the previous frame.
    frames = 1;
    for (int i = 0; i < 64; i++)
        tiles[i] = i % 8 < 4 ? 0x101010 : 0xd0d0d0;
    clean_front();
    for (int i = 0; i < 64; i++)
        assert(output[i] == tiles[i]);
    front = 0;
    build_color();
    assert(preview_color.saturation == -20);
    g_print("Front map, motion, edge and saturation tests passed.\n");
}
