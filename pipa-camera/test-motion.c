// SPDX-License-Identifier: GPL-2.0
#define main camera_main
#include "camera.c"
#undef main
#include <assert.h>

int main(void) {
    front = 1;
    pw = 816;
    ph = 612;
    multiplier = 16;
    current_front = g_new(guint32, pw * ph);
    image = g_new0(guint32, pw * ph);
    for (int i = 0; i < pw * ph; i++)
        current_front[i] = 0x505050;
    clean_front();
    frames = 25;
    // A 9-level change previously retained 75% of the old frame.
    for (int x = 0; x < 80; x++)
        for (int y = 0; y < 80; y++)
            current_front[y * pw + x] = 0x595959;
    clean_front();
    assert(image[32 * pw + 32] == 0x595959);
    assert(moving_tiles == 100 && !motion_hold);
    for (int i = 0; i < pw * ph; i++)
        current_front[i] = 0x505050;
    clean_front();
    assert(image[32 * pw + 32] == 0x505050 && motion_hold == 30);
    shorter = TRUE;
    assert(exposure_cap(2520, 758) == 1516);
    front = 0;
    assert(exposure_cap(3190, 952) == 3190);
    front = 1;
    for (int i = 0; i < 31; i++)
        clean_front();
    assert(!motion_hold && !moving_tiles);
    // Isolated noise in a still region should still be averaged.
    current_front[1234] = 0x595959;
    clean_front();
    assert(image[1234] < 0x595959);
    g_free(image);
    g_free(current_front);
    g_print("Motion bypass, exposure hold and static filtering passed.\n");
}
