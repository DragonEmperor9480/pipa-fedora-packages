// SPDX-License-Identifier: GPL-2.0
#define main camera_main
#include "camera.c"
#undef main
#include <assert.h>

int main(void) {
    // Check all four low-bit positions independently.
    const guint8 group[] = {16, 16, 16, 16, 0xe4};
    for (int i = 0; i < 4; i++)
        assert(raw10(group, i) == 64 + i);
    width = 256;
    height = 192;
    Photo shot = {.noise = 16, .raw = g_new(guint16, width * height)};
    GRand *rng = g_rand_new_with_seed(123);
    double before = 0, after = 0;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            int n = g_rand_int_range(rng, -20, 21);
            int level = x < 128 ? 128 : 448;
            shot.raw[y * width + x] = level + n;
            if (x > 3 && x < 124 && y > 3 && y < height - 4)
                before += n * n;
        }
    shot.raw[width * 20 + 180] = 1023;
    filter_photo(&shot);
    assert(shot.raw[width * 20 + 180] < 480);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            int level = x < 128 ? 128 : 448;
            int n = shot.raw[y * width + x] - level;
            if (x > 3 && x < 124 && y > 3 && y < height - 4)
                after += n * n;
            assert(abs(n) <= 20);
        }
    assert(after < before * .4);
    printf("Synthetic flat-region RMS after/before: %.3f, step edge retained\n",
           sqrt(after / before));
    g_free(shot.raw);
    g_rand_free(rng);
    return 0;
}
