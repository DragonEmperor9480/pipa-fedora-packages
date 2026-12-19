// SPDX-License-Identifier: GPL-2.0
#include "engine.inc"
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <sys/file.h>
#include <signal.h>

static struct pw_main_loop *mainloop;
static struct pw_loop *loop;
static struct pw_stream *stream;
static struct spa_source *input, *retry;
static int media = -1;
static gboolean active;
static unsigned sent;

static void stop_capture(void) {
    if (input) {
        pw_loop_destroy_source(loop, input);
        input = NULL;
        g_printerr("Released %s after %u frames (%u delivered)\n", front ? "front" : "rear", frames,
                   sent);
    }
    close_sensor();
    if (media >= 0)
        close(media);
    media = -1;
}
static void quit(void *data, int sig) { pw_main_loop_quit(mainloop); }
static void ready(void *data, int fd, uint32_t mask) {
    unsigned before = frames;
    if ((mask & (SPA_IO_ERR | SPA_IO_HUP)) || !read_frame(G_IO_IN)) {
        g_printerr("Camera read failed\n");
        stop_capture();
        return;
    }
    if (frames != before)
        pw_stream_trigger_process(stream);
}
static void acquire(void *data, uint64_t count) {
    if (!active)
        return;
    if (input && g_get_monotonic_time() - last < 4000000)
        return;
    if (input)
        stop_capture();
    media = open("/dev/media0", O_RDWR | O_CLOEXEC);
    if (media < 0 || flock(media, LOCK_EX | LOCK_NB))
        goto fail;
    char dev[128], video[128];
    FILE *route = popen(front ? "./route front" : "./route rear", "r");
    if (!route)
        goto fail;
    int n = fscanf(route, "%127s %127s", dev, video);
    if (pclose(route) || n != 2 || !open_sensor(dev, video))
        goto fail;
    last = g_get_monotonic_time();
    sent = 0;
    input = pw_loop_add_io(loop, camera, SPA_IO_IN | SPA_IO_ERR | SPA_IO_HUP, false, ready, NULL);
    if (!input)
        goto fail;
    g_printerr("Streaming %s\n", front ? "front" : "rear");
    return;
fail:
    stop_capture();
}
static void state(void *data, enum pw_stream_state old, enum pw_stream_state now,
                  const char *error) {
    active = now == PW_STREAM_STATE_STREAMING;
    struct timespec first = {0, 1000000}, interval = {0, 350000000};
    pw_loop_update_timer(loop, retry, active ? &first : NULL, active ? &interval : NULL, false);
    if (!active)
        stop_capture();
    if (now == PW_STREAM_STATE_ERROR || now == PW_STREAM_STATE_UNCONNECTED) {
        if (error)
            g_printerr("%s\n", error);
        pw_main_loop_quit(mainloop);
    }
}
static void params(void *data, uint32_t id, const struct spa_pod *param) {
    if (id != SPA_PARAM_Format || !param)
        return;
    uint8_t buf[512];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
    const struct spa_pod *p = spa_pod_builder_add_object(
        &b, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_buffers,
        SPA_POD_CHOICE_RANGE_Int(16, 8, 24), SPA_PARAM_BUFFERS_blocks, SPA_POD_Int(1),
        SPA_PARAM_BUFFERS_size, SPA_POD_Int(pw * ph * 2), SPA_PARAM_BUFFERS_stride,
        SPA_POD_Int(pw * 2));
    const struct spa_pod *options[] = {p, spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header), SPA_PARAM_META_size, SPA_POD_Int(sizeof(struct spa_meta_header)))};
    pw_stream_update_params(stream, options, 2);
}
// BT.601 limited-range YUY2. Send unmirrored selfies so the viewer can mirror locally.
static void process(void *data) {
    if (!input || !frames)
        return;
    struct pw_buffer *b = pw_stream_dequeue_buffer(stream);
    if (!b)
        return;
    gint64 entry=g_get_monotonic_time();
    struct spa_data *d = &b->buffer->datas[0];
    guint8 *out = d->data;
    d->chunk->size = 0;
    if (out && d->maxsize >= (unsigned)(pw * ph * 2)) {
        for (int y = 0; y < ph; y++)
            for (int x = 0; x < pw; x += 2) {
                const guint32 *p = image + y * pw + (front ? pw - 1 - x : x);
                int a = p[0], c = p[front ? -1 : 1];
                int r = a >> 16, g = (a >> 8) & 255, bl = a & 255;
                int r2 = c >> 16, g2 = (c >> 8) & 255, b2 = c & 255;
                out[0] = 16 + ((66 * r + 129 * g + 25 * bl + 128) >> 8);
                out[2] = 16 + ((66 * r2 + 129 * g2 + 25 * b2 + 128) >> 8);
                r += r2;
                g += g2;
                bl += b2;
                out[1] = 128 + ((-38 * r - 74 * g + 112 * bl + 256) >> 9);
                out[3] = 128 + ((112 * r - 94 * g - 18 * bl + 256) >> 9);
                out += 4;
            }
        d->chunk->offset = 0;
        d->chunk->stride = pw * 2;
        d->chunk->size = pw * ph * 2;
        struct spa_meta_header *hdr = spa_buffer_find_meta_data(b->buffer, SPA_META_Header, sizeof(*hdr));
        if (hdr) *hdr = (struct spa_meta_header){.pts=capture_time*1000,.seq=frames};
        b->size = 1;
        sent++;
        if (g_getenv("PIPA_TIMING"))
            g_printerr("timing %u %ld %ld %ld\n",frames,last-capture_time,entry-last,g_get_monotonic_time()-entry);
    }
    pw_stream_queue_buffer(stream, b);
}
static const struct pw_stream_events events = {PW_VERSION_STREAM_EVENTS, .state_changed = state,
                                               .param_changed = params, .process = process};
int main(int argc, char **argv) {
    if (argc != 2 || (strcmp(argv[1], "front") && strcmp(argv[1], "rear")))
        return 2;
    select_sensor(!strcmp(argv[1], "front"));
    pw_init(&argc, &argv);
    mainloop = pw_main_loop_new(NULL);
    loop = pw_main_loop_get_loop(mainloop);
    pw_loop_add_signal(loop, SIGTERM, quit, NULL);
    pw_loop_add_signal(loop, SIGINT, quit, NULL);
    retry = pw_loop_add_timer(loop, acquire, NULL);
    const char *name = front ? "Pipa Front" : "Pipa Rear";
    stream = pw_stream_new_simple(
        loop, name,
        pw_properties_new("media.type", "Video", "media.category", "Capture", "media.role",
                          "Camera", "media.class", "Video/Source", "node.name",
                          front ? "pipa.front" : "pipa.rear", "node.description", name, "node.nick",
                          name, "node.pause-on-idle", "true", "api.libcamera.location",
                          front ? "front" : "back", "priority.session", front ? "1100" : "1000",
                          NULL),
        &events, NULL);
    if (!stream)
        return 1;
    uint8_t buf[1024];
    struct spa_pod_builder builder = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
    struct spa_video_info_raw info = {
        .format = SPA_VIDEO_FORMAT_YUY2, .size = {pw, ph}, .framerate = {30, 1}};
    const struct spa_pod *fmt = spa_format_video_raw_build(&builder, SPA_PARAM_EnumFormat, &info);
    if (pw_stream_connect(stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                          PW_STREAM_FLAG_DRIVER | PW_STREAM_FLAG_MAP_BUFFERS, &fmt, 1) < 0)
        return 1;
    pw_main_loop_run(mainloop);
    stop_capture();
    pw_stream_destroy(stream);
    pw_main_loop_destroy(mainloop);
    pw_deinit();
    return 0;
}
