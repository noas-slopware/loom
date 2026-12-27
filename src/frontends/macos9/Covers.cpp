#include "Covers.h"

#include "base/Loop.h"

#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>

#include <jpeglib.h>

namespace loom::macos9 {

using loom::base::Bytes;

struct CoverDecoder::Job {
    bool busy = false;
    Bytes jpeg;
    Done done;
    Cover cover;
    std::vector<uint64_t> room;   // libjpeg's memory: a task can't ask the system for any
    bool good = false;
};

} // namespace loom::macos9

namespace {

using loom::base::Bytes;
using Job = loom::macos9::CoverDecoder::Job;

// The task's own.
jpeg_decompress_struct t_info;
char *t_free, *t_end;
jmp_buf t_failed;

void *take(size_t size)
{
    size = (size + 15) & ~size_t(15);
    if (size > size_t(t_end - t_free))
        return nullptr;   // libjpeg stops with an error then
    char *const p = t_free;
    t_free += size;
    return p;
}

void fail(j_common_ptr) { longjmp(t_failed, 1); }
void say(j_common_ptr, int) {}

// In the task: libjpeg, memcpy and nothing else.
void decodeInTask(void *message)
{
    Job &job = *static_cast<Job *>(message);
    job.good = false;
    t_free = reinterpret_cast<char *>(job.room.data());
    t_end = t_free + job.room.size() * sizeof job.room[0];
    static jpeg_error_mgr errors;
    t_info.err = jpeg_std_error(&errors);
    errors.error_exit = fail;
    errors.emit_message = say;   // a cover cut short still shows what there is
    if (setjmp(t_failed))
        return;   // its memory is the job's: nothing to give back
    jpeg_create_decompress(&t_info);
    jpeg_mem_src(&t_info, reinterpret_cast<const unsigned char *>(job.jpeg.data()), job.jpeg.size());
    jpeg_read_header(&t_info, TRUE);
    t_info.out_color_space = JCS_EXT_XRGB;
    t_info.dct_method = JDCT_ISLOW;
    jpeg_start_decompress(&t_info);
    if (int(t_info.output_width) != job.cover.width || int(t_info.output_height) != job.cover.height)
        return;
    while (t_info.output_scanline < t_info.output_height) {
        JSAMPROW row = reinterpret_cast<JSAMPROW>(job.cover.pixels.get() + size_t(t_info.output_scanline) * t_info.output_width);
        jpeg_read_scanlines(&t_info, &row, 1);
    }
    job.good = true;
}

// Size and needs of a JPEG, from its markers. False: none, or one no cover looks like.
bool measure(const Bytes &d, int *width, int *height, size_t *room)
{
    const auto at = [&](size_t i) { return i < d.size() ? unsigned(static_cast<unsigned char>(d[i])) : 0u; };
    const auto two = [&](size_t i) { return at(i) << 8 | at(i + 1); };
    if (two(0) != 0xffd8)
        return false;
    unsigned parts = 0;
    bool whole = false;   // libjpeg keeps the whole picture's coefficients, as the scans add to them
    *width = *height = 0;
    for (size_t i = 2; i + 4 < d.size();) {
        if (at(i) != 0xff)
            return false;
        const unsigned marker = at(i + 1);
        if (marker == 0xff) {   // filling
            ++i;
            continue;
        }
        if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc) {
            *height = int(two(i + 5));
            *width = int(two(i + 7));
            parts = at(i + 9);
            whole = marker != 0xc0 && marker != 0xc1;
        } else if (marker == 0xda) {
            whole = whole || at(i + 4) < parts;
            break;
        }
        i += 2 + std::max(2u, two(i + 2));
    }
    constexpr int kMost = 4000;   // a row of a GWorld has to stay below 16 KB
    if (*width < 1 || *height < 1 || *width > kMost || *height > kMost || (parts != 1 && parts != 3))
        return false;
    *room = 96 * 1024 + size_t(*width + 64) * 96 + (whole ? size_t(*width + 32) * size_t(*height + 32) * 2 * parts : 0);
    return true;
}

} // namespace

// libjpeg's jmemnobs.c with one more case: the task's decoder gets its memory from the job. Export and import, on main, go on
// with malloc.
extern "C" {

void *jpeg_get_small(j_common_ptr info, size_t size) { return info == reinterpret_cast<j_common_ptr>(&t_info) ? take(size) : std::malloc(size); }
void *jpeg_get_large(j_common_ptr info, size_t size) { return jpeg_get_small(info, size); }
void jpeg_free_small(j_common_ptr info, void *p, size_t)
{
    if (info != reinterpret_cast<j_common_ptr>(&t_info))
        std::free(p);
}
void jpeg_free_large(j_common_ptr info, void *p, size_t size) { jpeg_free_small(info, p, size); }
size_t jpeg_mem_available(j_common_ptr info, size_t, size_t most, size_t already)
{
    if (!info->mem->max_memory_to_use)
        return most;
    return size_t(info->mem->max_memory_to_use) > already ? size_t(info->mem->max_memory_to_use) - already : 0;
}
struct backing_store_struct;
void jpeg_open_backing_store(j_common_ptr info, backing_store_struct *, long) { info->err->error_exit(info); }
long jpeg_mem_init(j_common_ptr) { return 0; }
void jpeg_mem_term(j_common_ptr) {}
}

namespace loom::macos9 {

CoverDecoder::CoverDecoder()
{
    for (auto &j : m_jobs)
        j = std::make_unique<Job>();
    m_worker = std::make_unique<loom::base::Worker>(decodeInTask, [this](void *m) { finished(static_cast<Job *>(m)); });
}

CoverDecoder::~CoverDecoder() = default;

void CoverDecoder::decode(Bytes jpeg, Done done)
{
    m_waiting.push_back({std::move(jpeg), std::move(done)});
    if (m_waiting.size() == 1)
        loom::base::Loop::instance().invokeLater([this, alive = m_life.guard()] {
            if (alive)
                next();
        });
}

void CoverDecoder::next()
{
    const loom::base::Guard alive = m_life.guard();
    for (auto &slot : m_jobs) {
        Job &job = *slot;
        while (!job.busy && !m_waiting.empty()) {
            Waiting w = std::move(m_waiting.front());
            m_waiting.pop_front();
            size_t room = 0;
            if (measure(w.jpeg, &job.cover.width, &job.cover.height, &room))
                job.cover.pixels.reset(new (std::nothrow) uint32_t[size_t(job.cover.width) * size_t(job.cover.height)]);
            if (!job.cover.pixels) {
                job.cover = {};
                w.done({});
                if (!alive)
                    return;
                continue;
            }
            if (job.room.size() < room / 8 + 1)
                job.room.resize(room / 8 + 1);
            job.jpeg = std::move(w.jpeg);
            job.done = std::move(w.done);
            job.busy = true;
            if (m_worker->ok()) {
                m_worker->send(&job);
            } else {
                loom::base::Loop::instance().invokeLater([this, alive, &job] {
                    if (!alive)
                        return;
                    decodeInTask(&job);
                    finished(&job);
                });
            }
        }
    }
}

void CoverDecoder::finished(Job *job)
{
    Cover cover = std::exchange(job->cover, {});
    const Done done = std::exchange(job->done, {});
    job->jpeg = Bytes();
    job->busy = false;
    if (job->room.size() > 64 * 1024)   // 512 KB: a big progressive one
        job->room = {};
    if (!job->good)
        cover = {};
    const loom::base::Guard alive = m_life.guard();
    next();
    if (alive)
        done(std::move(cover));
}

} // namespace loom::macos9
