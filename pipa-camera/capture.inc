// Packed RAW10 on a single CAMSS capture plane.
static struct {
    void *ptr;
    size_t length;
} buffers[4];
static int camera = -1;
static enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
static unsigned limit, dropped;
static gint64 start_time, conversion_us;

static int camera_ioctl(unsigned long op, void *data) {
    int rc;
    do
        rc = ioctl(camera, op, data);
    while (rc < 0 && errno == EINTR);
    return rc;
}

static gboolean start_camera(const char *path, unsigned width, unsigned height) {
    struct v4l2_format fmt = {.type = type};
    struct v4l2_pix_format_mplane *pix = &fmt.fmt.pix_mp;
    struct v4l2_requestbuffers req = {
        .count = G_N_ELEMENTS(buffers), .type = type, .memory = V4L2_MEMORY_MMAP};
    camera = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (camera < 0 || camera_ioctl(VIDIOC_G_FMT, &fmt))
        return FALSE;
    if (pix->pixelformat != (front ? V4L2_PIX_FMT_SGBRG10P : V4L2_PIX_FMT_SGRBG10P) ||
        pix->width != width || pix->height != height || pix->num_planes != 1 ||
        (stride = pix->plane_fmt[0].bytesperline) < width * 5 / 4) {
        errno = EINVAL;
        return FALSE;
    }
    if (camera_ioctl(VIDIOC_REQBUFS, &req))
        return FALSE;
    if (req.count < 2 || req.count > G_N_ELEMENTS(buffers)) {
        errno = ENOBUFS;
        return FALSE;
    }
    for (unsigned i = 0; i < req.count; i++) {
        struct v4l2_plane plane = {0};
        struct v4l2_buffer buf = {
            .type = type, .memory = V4L2_MEMORY_MMAP, .index = i, .length = 1, .m.planes = &plane};
        if (camera_ioctl(VIDIOC_QUERYBUF, &buf))
            return FALSE;
        buffers[i].length = plane.length;
        buffers[i].ptr = mmap(NULL, plane.length, PROT_READ | PROT_WRITE, MAP_SHARED, camera,
                              plane.m.mem_offset);
        if (buffers[i].ptr == MAP_FAILED || camera_ioctl(VIDIOC_QBUF, &buf))
            return FALSE;
    }
    return camera_ioctl(VIDIOC_STREAMON, &type) == 0;
}

static void release_camera(void) {
    if (camera < 0)
        return;
    camera_ioctl(VIDIOC_STREAMOFF, &type);
    for (unsigned i = 0; i < G_N_ELEMENTS(buffers); i++)
        if (buffers[i].length && buffers[i].ptr != MAP_FAILED)
            munmap(buffers[i].ptr, buffers[i].length);
    memset(buffers, 0, sizeof(buffers));
    close(camera);
    camera = -1;
}
