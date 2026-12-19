// SPDX-License-Identifier: GPL-2.0
// HI846 only. Input is tightly packed RAW10. Keep counters, never images.
#include <stdio.h>
#include <stdint.h>
enum { W = 3264, H = 2448, N = 20 };
static uint8_t row[W * 5 / 4], hits[H][W];
int main(void) {
    for (int n = 0; n < N + 4; n++) {
        unsigned lit = 0;
        for (int y = 0; y < H; y++) {
            if (fread(row, 1, sizeof(row), stdin) != sizeof(row))
                return 1;
            if (n < 4)
                continue;
            for (int x = 0; x < W; x++) {
                unsigned v = row[x + x / 4];
                lit += v > 25;
                hits[y][x] += v >= 32;
            }
        }
        if (n >= 4 && lit > W * H / 1000) {
            fprintf(stderr,
                    "Too bright for calibration (%u samples above 25). Cover the lens fully.\n",
                    lit);
            return 2;
        }
    }
    unsigned count = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (hits[y][x] >= 16) {
                if (++count > 4096)
                    return 3;
                printf("%d %d\n", x, y);
            }
    fprintf(stderr, "%u repeatable bright sites in %d dark frames\n", count, N);
}
