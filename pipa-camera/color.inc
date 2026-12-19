// SPDX-License-Identifier: GPL-2.0
// Lookup table for the full 10-bit signal before display quantization.
enum { BLACK = 16 };
typedef struct {
    guint8 red[1024], green[1024], blue[1024];
    int saturation;
} Color;
static Color preview_color;
static double multiplier = 1;
static double lift = 1.0;
static double red_gain = 1.65, blue_gain = 1.65;
static gboolean measured;

static guint8 tone(double signal) {
    // Keep midtones close to sRGB, rolling off bright boosted channels.
    double x = MAX(signal, 0.0) * lift / (255 - BLACK);
    if (x > 0.65)
        x = 1.0 - 0.35 * exp(-(x - 0.65) / 0.35);
    double value = x <= 0.0031308 ? 12.92 * x : 1.055 * pow(x, 1.0 / 2.4) - 0.055;
    return (guint8)(255 * value + 0.5);
}

static void build_color(void) {
    for (int i = 0; i < 1024; i++) {
        preview_color.red[i] = tone((i * .25 - BLACK) * red_gain);
        preview_color.green[i] = tone(i * .25 - BLACK);
        preview_color.blue[i] = tone((i * .25 - BLACK) * blue_gain);
    }
    // Suppress chroma noise at high gain instead of boosting it.
    preview_color.saturation = front ? 72 - (int)(2.4 * MIN(15., multiplier - 1))
                                     : 40 - (int)(4 * MIN(15., multiplier - 1));
}

static inline guint32 render(const Color *c, int red, int green, int blue) {
    int r = c->red[red], g = c->green[green], b = c->blue[blue];
    int y = (54 * r + 183 * g + 19 * b + 128) >> 8;
    r += (r - y) * c->saturation / 256;
    g += (g - y) * c->saturation / 256;
    b += (b - y) * c->saturation / 256;
    return (CLAMP(r, 0, 255) << 16) | (CLAMP(g, 0, 255) << 8) | CLAMP(b, 0, 255);
}

static double median_gain(const unsigned *hist, unsigned count) {
    unsigned sum = 0;
    for (int i = 0; i < 256; i++) {
        sum += hist[i];
        if (sum > count / 2)
            return i / 64.0;
    }
    return 1.0;
}

// CSI-2 RAW10 groups store four high bytes and four low pairs, LSB first.
static inline int raw10(const guint8 *group, int index) {
    return (group[index] << 2) | ((group[4] >> (2 * index)) & 3);
}
