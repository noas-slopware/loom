// A sound card for arcd's tests, as an ALSA plugin: it runs in real time, takes only the rates, formats and channels its
// configuration names, and writes to a file what a listener would have heard: frames dropped before their time came
// aren't in it. Files next to that one steer it: "<file>.busy" (it can't be opened), "<file>.gone" (it is unplugged).
// "<file>.log" gets a line per opening: "<rate> <channels> <format>", and "closed".
#include <alsa/asoundlib.h>
#include <alsa/pcm_external.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    snd_pcm_ioplug_t io;
    char path[512];
    FILE *out;
    char *ring;
    size_t frame;
    int64_t started;                 // ns, 0: not running
    snd_pcm_uframes_t base, heard;   // frames since prepare
} fake_t;

static int64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static int flag(const fake_t *f, const char *name)
{
    char p[600];
    snprintf(p, sizeof p, "%s.%s", f->path, name);
    return access(p, F_OK) == 0;
}

static void note(const fake_t *f, const char *text)
{
    char p[600];
    snprintf(p, sizeof p, "%s.log", f->path);
    FILE *l = fopen(p, "a");
    fprintf(l, "%s\n", text);
    fclose(l);
}

// Up to where it has played by now; -EPIPE when it ran out of frames.
static int advance(fake_t *f)
{
    if (!f->started)
        return 0;
    const snd_pcm_uframes_t due = f->base + (snd_pcm_uframes_t)((now_ns() - f->started) / 1e9 * f->io.rate);
    const snd_pcm_uframes_t written = f->io.appl_ptr;
    const snd_pcm_uframes_t to = due < written ? due : written;
    for (; f->heard < to; ++f->heard)
        fwrite(f->ring + (f->heard % f->io.buffer_size) * f->frame, f->frame, 1, f->out);
    fflush(f->out);
    return due > written ? -EPIPE : 0;
}

static int fake_start(snd_pcm_ioplug_t *io)
{
    fake_t *f = io->private_data;
    f->started = now_ns();
    f->base = f->heard;
    return 0;
}

static int fake_stop(snd_pcm_ioplug_t *io)
{
    fake_t *f = io->private_data;
    advance(f);
    f->started = 0;
    return 0;
}

static int fake_pause(snd_pcm_ioplug_t *io, int enable)
{
    if (enable)
        fake_stop(io);
    else
        fake_start(io);
    return 0;
}

static snd_pcm_sframes_t fake_pointer(snd_pcm_ioplug_t *io)
{
    fake_t *f = io->private_data;
    if (flag(f, "gone")) {
        snd_pcm_ioplug_set_state(io, SND_PCM_STATE_DISCONNECTED);
        return -ENODEV;
    }
    if (advance(f) < 0 && io->state != SND_PCM_STATE_DRAINING)
        return -EPIPE;
    return (snd_pcm_sframes_t)(f->heard % io->buffer_size);
}

static snd_pcm_sframes_t fake_transfer(snd_pcm_ioplug_t *io, const snd_pcm_channel_area_t *areas, snd_pcm_uframes_t offset, snd_pcm_uframes_t size)
{
    fake_t *f = io->private_data;
    const char *src = (const char *)areas->addr + (areas->first + areas->step * offset) / 8;
    for (snd_pcm_uframes_t i = 0; i < size; ++i)
        memcpy(f->ring + ((io->appl_ptr + i) % io->buffer_size) * f->frame, src + i * f->frame, f->frame);
    return (snd_pcm_sframes_t)size;
}

static int fake_prepare(snd_pcm_ioplug_t *io)
{
    fake_t *f = io->private_data;
    if (flag(f, "gone"))
        return -ENODEV;
    f->started = 0;
    f->heard = f->base = 0;
    free(f->ring);
    f->frame = (size_t)snd_pcm_format_physical_width(io->format) / 8 * io->channels;
    f->ring = calloc(io->buffer_size, f->frame);
    return 0;
}

static int fake_params(snd_pcm_ioplug_t *io, snd_pcm_hw_params_t *params)
{
    char line[100];
    snprintf(line, sizeof line, "%u %u %s", io->rate, io->channels, snd_pcm_format_name(io->format));
    note(io->private_data, line);
    return 0;
}

static int fake_drain(snd_pcm_ioplug_t *io)
{
    fake_t *f = io->private_data;
    if (!f->started)
        fake_start(io);
    while (f->heard < io->appl_ptr && !flag(f, "gone")) {
        usleep(2000);
        advance(f);
    }
    f->started = 0;
    return 0;
}

static int fake_revents(snd_pcm_ioplug_t *io, struct pollfd *pfd, unsigned int n, unsigned short *revents)
{
    uint64_t ticks;
    *revents = 0;
    if (pfd[0].revents & POLLIN)
        (void)!read(io->poll_fd, &ticks, sizeof ticks);
    if (flag(io->private_data, "gone"))
        *revents = POLLERR | POLLHUP;
    else if (pfd[0].revents && snd_pcm_avail_update(io->pcm) != 0)
        *revents = POLLOUT;
    return 0;
}

static int fake_close(snd_pcm_ioplug_t *io)
{
    fake_t *f = io->private_data;
    note(f, "closed");
    fclose(f->out);
    close(io->poll_fd);
    free(f->ring);
    free(f);
    return 0;
}

static const snd_pcm_ioplug_callback_t callbacks = {
    .start = fake_start, .stop = fake_stop, .pointer = fake_pointer, .transfer = fake_transfer, .close = fake_close,
    .hw_params = fake_params, .prepare = fake_prepare, .drain = fake_drain, .poll_revents = fake_revents,
    .pause = fake_pause,
};

static unsigned int numbers(snd_config_t *list, unsigned int *out, int formats)
{
    unsigned int n = 0;
    snd_config_iterator_t i, next;
    snd_config_for_each(i, next, list) {
        const char *s;
        long v;
        if (formats && snd_config_get_string(snd_config_iterator_entry(i), &s) >= 0)
            out[n++] = (unsigned int)snd_pcm_format_value(s);
        else if (!formats && snd_config_get_integer(snd_config_iterator_entry(i), &v) >= 0)
            out[n++] = (unsigned int)v;
    }
    return n;
}

SND_PCM_PLUGIN_DEFINE_FUNC(arcfake)
{
    fake_t *f = calloc(1, sizeof *f);
    unsigned int rates[16], formats[8], channels[8], access[2] = {SND_PCM_ACCESS_RW_INTERLEAVED, SND_PCM_ACCESS_MMAP_INTERLEAVED}, nr = 0, nf = 0, nc = 0;
    snd_config_iterator_t i, next;
    snd_config_for_each(i, next, conf) {
        snd_config_t *n = snd_config_iterator_entry(i);
        const char *id, *s;
        if (snd_config_get_id(n, &id) < 0)
            continue;
        if (!strcmp(id, "file") && snd_config_get_string(n, &s) >= 0)
            snprintf(f->path, sizeof f->path, "%s", s);
        else if (!strcmp(id, "rates"))
            nr = numbers(n, rates, 0);
        else if (!strcmp(id, "formats"))
            nf = numbers(n, formats, 1);
        else if (!strcmp(id, "channels"))
            nc = numbers(n, channels, 0);
    }
    if (flag(f, "gone") || flag(f, "busy")) {
        const int r = flag(f, "gone") ? -ENODEV : -EBUSY;
        free(f);
        return r;
    }
    f->out = fopen(f->path, "ab");
    f->io.version = SND_PCM_IOPLUG_VERSION;
    f->io.name = "arcd's fake DAC";
    f->io.callback = &callbacks;
    f->io.private_data = f;
    f->io.mmap_rw = 0;
    f->io.poll_fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    f->io.poll_events = POLLIN;
    const struct itimerspec tick = {{0, 5000000}, {0, 5000000}};
    timerfd_settime(f->io.poll_fd, 0, &tick, NULL);
    int r = snd_pcm_ioplug_create(&f->io, name, stream, mode);
    if (r < 0)
        return r;
    snd_pcm_ioplug_set_param_list(&f->io, SND_PCM_IOPLUG_HW_ACCESS, 2, access);
    snd_pcm_ioplug_set_param_list(&f->io, SND_PCM_IOPLUG_HW_FORMAT, nf, formats);
    snd_pcm_ioplug_set_param_list(&f->io, SND_PCM_IOPLUG_HW_RATE, nr, rates);
    snd_pcm_ioplug_set_param_list(&f->io, SND_PCM_IOPLUG_HW_CHANNELS, nc, channels);
    snd_pcm_ioplug_set_param_minmax(&f->io, SND_PCM_IOPLUG_HW_BUFFER_BYTES, 4096, 4 << 20);
    snd_pcm_ioplug_set_param_minmax(&f->io, SND_PCM_IOPLUG_HW_PERIOD_BYTES, 1024, 1 << 20);
    snd_pcm_ioplug_set_param_minmax(&f->io, SND_PCM_IOPLUG_HW_PERIODS, 2, 64);
    *pcmp = f->io.pcm;
    return 0;
}
SND_PCM_PLUGIN_SYMBOL(arcfake);
