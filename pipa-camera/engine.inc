// SPDX-License-Identifier: GPL-2.0
#include <gtk/gtk.h>
#include <glib-unix.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <math.h>
#include <unistd.h>

static int front, sensor = -1, width, height, pw, ph;
static unsigned stride;
static unsigned frames, draws, sequence;
static gint64 last;
static GtkWidget *status, *shutter, *swap;
static guint32 *image;
#include "capture.inc"
#include "color.inc"
#include "front.inc"

static int get_ctrl(unsigned id) {
    struct v4l2_control c = {.id = id};
    if (ioctl(sensor, VIDIOC_G_CTRL, &c) < 0) {
        perror("read sensor");
        exit(1);
    }
    return c.value;
}
static void set_ctrl(unsigned id, int value) {
    struct v4l2_control c = {.id = id, .value = value};
    if (ioctl(sensor, VIDIOC_S_CTRL, &c) < 0)
        perror("sensor control");
}
static int lines, gain, period, maxlines;

static void exposure(double target) {
    int t = CLAMP((int)round(target), 6, exposure_cap(maxlines, period));
    if (t >= period)
        t = t / period * period;
    int g = front ? CLAMP((int)round(16 * (target / t - 1)), 0, 240)
                  : CLAMP((int)round(128 * target / t), 128, 1984);
    if (t != lines)
        set_ctrl(V4L2_CID_EXPOSURE, t);
    if (g != gain)
        set_ctrl(V4L2_CID_ANALOGUE_GAIN, g);
    lines = t;
    gain = g;
    multiplier = front ? 1 + g / 16. : g / 128.;
}
// Four high bytes then one byte containing the four low pairs.

static void meter(const guint8 *src) {
    unsigned rh[256] = {0}, bh[256] = {0}, lum[256] = {0}, n = 0, total = 0, valid = 0;
    for (int y = 16; y < height - 8; y += 48)
        for (int x = 16; x < width - 8; x += 48) {
            int r = 0, g = 0, b = 0, peak = 0;
            for (int j = y; j < y + 8; j += 2)
                for (int i = x; i < x + 8; i += 2) {
                    const guint8 *p = src + j * stride + i + i / 4;
                    int a = p[1], d = p[stride];
                    r += front ? d : a;
                    b += front ? a : d;
                    g += p[0] + p[stride + 1];
                    peak = MAX(peak, MAX(MAX(a, d), MAX(p[0], p[stride + 1])));
                }
            g /= 2;
            lum[g / 16]++;
            n++;
            r -= 16 * BLACK;
            g -= 16 * BLACK;
            b -= 16 * BLACK;
            if (peak >= 248 || g < 12 * 16 || MIN(r, b) < 5 * 16)
                continue;
            int rr = (64 * g + r / 2) / r, bb = (64 * g + b / 2) / b;
            if (rr < 48 || rr > 210 || bb < 48 || bb > 230 || rr + bb < 140 || rr + bb > 340)
                continue;
            unsigned w = MIN(8, 1 + g / 256);
            w *= w;
            rh[rr] += w;
            bh[bb] += w;
            total += w;
            valid++;
        }
    if (valid >= 48) {
        double k = measured ? 0.42 : 1;
        red_gain += k * (median_gain(rh, total) - red_gain);
        blue_gain += k * (median_gain(bh, total) - blue_gain);
        measured = TRUE;
    }
    int mid = 0, bright = 0;
    unsigned sum = 0;
    for (int i = 0; i < 256; i++) {
        sum += lum[i];
        if (sum < n / 2)
            mid = i + 1;
        if (sum < n * 97 / 100)
            bright = i + 1;
    }
    double level = MAX(MAX(mid - BLACK, 1), (bright - BLACK) * 0.24);
    gboolean change = front && shorter != (motion_hold > 0);
    if (change) {
        shorter = motion_hold > 0;
        motion_ignore = 12;
    }
    // Lift low light only after analogue exposure is exhausted.
    double target_lift = multiplier >= 15 ? CLAMP(44. / level, 1., shorter ? 2.55 : 1.85) : 1.;
    lift += .5 * (target_lift - lift);
    build_color();
    double ratio = 54. / level;
    if (mid >= 245)
        ratio = 0.16;
    if (change || fabs(ratio - 1) > 0.10)
        exposure(lines * multiplier * CLAMP(pow(ratio, .82), .15, 6.));
    if (front && (limit || g_getenv("PIPA_DEBUG")))
        g_printerr("moving %u short %d exposure %.1f ms\n", moving_tiles, shorter,
                   lines * 10. / period);
    if (limit)
        g_printerr("%u mid %d high %d lines %d gain %.2f AWB %.2f %.2f (%u)\n", frames, mid, bright,
                   lines, multiplier, red_gain, blue_gain, valid);
}
// Average same-color sites, then smooth only small changes between frames.
static void preview(const guint8 *src) {
    int threshold = multiplier > 4 ? 26 : 13;
    for (int y = 0; y < ph; y++)
        for (int x = 0; x < pw; x++) {
            const guint8 *p = src + 4 * y * stride + 5 * x;
            int a = 0, b = 0, g = 0, ma = 0, mb = 0, mg = 0;
            for (int j = 0; j < 2; j++, p += 2 * stride) {
                int a0 = raw10(p, 1), a1 = raw10(p, 3);
                int b0 = raw10(p + stride, 0), b1 = raw10(p + stride, 2);
                a += a0 + a1;
                b += b0 + b1;
                ma = MAX(ma, MAX(a0, a1));
                mb = MAX(mb, MAX(b0, b1));
                int g0 = raw10(p, 0), g1 = raw10(p, 2), g2 = raw10(p + stride, 1),
                    g3 = raw10(p + stride, 3);
                g += g0 + g1 + g2 + g3;
                if (front)
                    mg = MAX(mg, MAX(MAX(g0, g1), MAX(g2, g3)));
            }
            if (front && 4 * mg > g + 160)
                g = (g - mg) * 8 / 7;
            if (multiplier > 3) {
                if (2 * ma > a + 80)
                    a = (a - ma) * 4 / 3;
                if (2 * mb > b + 80)
                    b = (b - mb) * 4 / 3;
            }
            int r = ((front ? b : a) + 2) / 4, bl = ((front ? a : b) + 2) / 4;
            guint32 v = render(&preview_color, r, (g + 4) / 8, bl);
            if (front) {
                current_front[(ph - 1 - y) * pw + x] = v;
                continue;
            }
            guint32 *out = image + y * pw + x;
            if (frames) {
                guint32 old = *out;
                int delta = abs((int)(v >> 16) - (int)(old >> 16)) +
                            abs((int)((v >> 8) & 255) - (int)((old >> 8) & 255)) +
                            abs((int)(v & 255) - (int)(old & 255));
                if (delta < 3 * threshold) {
                    v = (old & v) + (((old ^ v) & 0xfefefe) >> 1);
                    // Longer integration only in quiet, noisy regions.
                    if (multiplier > 8 && delta < threshold)
                        v = (old & v) + (((old ^ v) & 0xfefefe) >> 1);
                }
            }
            *out = v;
        }
    if (front) {
        correct_preview(src);
        clean_front();
    }
}
#include "orientation.inc"
#include "photo.inc"
#include "focus.inc"

static gint64 capture_time;
static gboolean read_frame(GIOCondition condition) {
    struct v4l2_plane plane = {0};
    struct v4l2_buffer buf = {
        .type = type, .memory = V4L2_MEMORY_MMAP, .length = 1, .m.planes = &plane};
    if (camera_ioctl(VIDIOC_DQBUF, &buf)) {
        if (errno == EAGAIN && (condition & G_IO_IN))
            return TRUE;
        goto fail;
    }
    // A stalled consumer can leave completed frames waiting on CAMSS.
    // Keep the freshest available sample without waiting for a new frame.
    for (unsigned i=1;i<G_N_ELEMENTS(buffers);i++){
        struct v4l2_plane next_plane={0};
        struct v4l2_buffer next={.type=type,.memory=V4L2_MEMORY_MMAP,.length=1,.m.planes=&next_plane};
        if(camera_ioctl(VIDIOC_DQBUF,&next)){
            if(errno==EAGAIN)break;
            goto fail;
        }
        if(camera_ioctl(VIDIOC_QBUF,&buf))goto fail;
        plane=next_plane;
        buf=next;
        buf.m.planes=&plane;
    }
    if (buf.index >= G_N_ELEMENTS(buffers) || plane.data_offset ||
        plane.bytesused > buffers[buf.index].length)
        goto fail;
    if (!(buf.flags & V4L2_BUF_FLAG_ERROR) && plane.bytesused >= stride * height) {
        const guint8 *src = buffers[buf.index].ptr;
        last = g_get_monotonic_time();
        capture_time = (gint64)buf.timestamp.tv_sec*1000000 + buf.timestamp.tv_usec;
        if ((buf.flags & V4L2_BUF_FLAG_TIMESTAMP_MASK) != V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC ||
            !capture_time || capture_time>last) capture_time=last;
        if (!frames)
            start_time = last;
        else
            dropped += buf.sequence - sequence - 1;
        sequence = buf.sequence;
        if (frames % 5 == 0 && af.state != AF_SCAN)
            meter(src);
        preview(src);
        focus_frame(src);
        if (requested && af.state != AF_SCAN && !af.wait)
            save_frame(src);
        conversion_us += g_get_monotonic_time() - last;
        frames++;
    }
    if (camera_ioctl(VIDIOC_QBUF, &buf))
        goto fail;
    return TRUE;
fail:
    return FALSE;
}
static int oldgain, oldlines, oldigital;
static void select_sensor(gboolean is_front) {
    front = is_front;
    width = front ? 3264 : 4208;
    height = front ? 2448 : 3120;
    pw = width / 4;
    ph = height / 4;
}
static gboolean open_sensor(const char *dev, const char *video) {
    frames = dropped = draws = defect_count = 0;
    conversion_us = 0;
    measured = shorter = FALSE;
    red_gain = blue_gain = 1.65;
    lift = 1.;
    motion_hold = motion_ignore = 0;
    memset(defect_mask, 0, sizeof(defect_mask));
    memset(bypass, 0, sizeof(bypass));
    memset(&af, 0, sizeof(af));
    sensor = open(dev, O_RDWR | O_CLOEXEC);
    if (sensor < 0) {
        perror("sensor");
        return FALSE;
    }
    oldgain = get_ctrl(V4L2_CID_ANALOGUE_GAIN), oldlines = get_ctrl(V4L2_CID_EXPOSURE),
    oldigital = get_ctrl(V4L2_CID_DIGITAL_GAIN);
    int length = width + get_ctrl(V4L2_CID_HBLANK);
    period = lround((front ? 2880000. : 4480000.) / length);
    maxlines = height + get_ctrl(V4L2_CID_VBLANK) - (front ? 6 : 8);
    gain = -1;
    lines = -1;
    exposure(period * 2);
    if (!front)
        set_ctrl(V4L2_CID_DIGITAL_GAIN, 1024);
    if (!start_camera(video, width, height)) {
        perror("start");
        return FALSE;
    }

    build_color();
    image = g_new0(guint32, pw * ph);
    if (front) {
        load_map();
        current_front = g_new(guint32, pw * ph);
    }
    if (!front)
        lens = open("/dev/pipa-lens", O_WRONLY | O_CLOEXEC);
    return TRUE;
}
static void close_sensor(void) {
    if (sensor < 0)
        return;
    if (lens >= 0)
        close(lens);
    release_camera();
    set_ctrl(V4L2_CID_EXPOSURE, oldlines);
    set_ctrl(V4L2_CID_ANALOGUE_GAIN, oldgain);
    if (!front)
        set_ctrl(V4L2_CID_DIGITAL_GAIN, oldigital);
    close(sensor);
    lens = sensor = -1;
    g_clear_pointer(&current_front, g_free);
    g_clear_pointer(&image, g_free);
}
