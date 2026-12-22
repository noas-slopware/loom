// arc-decode-test <url> <out.f32> [start seconds] [tracks]: arcd's Decoder on its own: `tracks` jobs of the same URL
// back to back (the first from `start`), then the end of the stream. Writes the PCM the sink would get (float32
// interleaved) and prints "frames <n> rate <r> channels <c>". Run by decode_test.py against a local Range server.
#include "base/Loop.h"
#include "player/AudioQueue.h"
#include "player/Decoder.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace arc;
using namespace arc::player;

int main(int argc, char **argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: arc-decode-test <url> <out.f32> [start] [tracks]\n");
        return 64;
    }
    const std::string url = argv[1];
    const double start = argc > 3 ? std::atof(argv[3]) : 0;
    const int tracks = argc > 4 ? std::atoi(argv[4]) : 1;
    FILE *out = std::fopen(argv[2], "wb");
    if (!out)
        return 2;

    auto &loop = loom::base::Loop::instance();
    AudioQueue queue(4.0);
    std::atomic<bool> done {false}, failed {false};
    PlayEvents ev;
    ev.streamFinished = [&] { done = true; };
    queue.setEvents(ev);
    Decoder dec(queue, loop);
    dec.onError = [&](uint64_t, const std::string &err, bool) {
        std::fprintf(stderr, "decode error: %s\n", err.c_str());
        failed = true;
        loop.quit(1);
    };
    for (int i = 0; i < tracks; ++i) {
        TrackJob job;
        job.serial = uint64_t(i + 1);
        job.request.url = url;
        job.request.timeoutMs = 0;
        job.start = i == 0 ? start : 0;
        dec.enqueue(job);
    }
    TrackJob end;
    end.serial = uint64_t(tracks + 1);
    end.endOfStream = true;
    dec.enqueue(end);

    // The sink's side: read everything the decoder queues, in its format, until the stream ends.
    size_t frames = 0;
    PcmFormat fmt;
    std::thread consumer([&] {
        std::vector<float> buf;
        while (!done && queue.waitForData()) {
            const PcmFormat f = queue.headFormat();
            if (!f.valid())
                continue;
            fmt = f;
            buf.resize(4096 * size_t(f.channels));
            const size_t n = queue.read(buf.data(), 4096, f);
            std::fwrite(buf.data(), sizeof(float), n * size_t(f.channels), out);
            frames += n;
        }
        loop.post([&] { loop.quit(failed ? 1 : 0); });
    });
    const int rc = loop.run();
    queue.stop();
    consumer.join();
    std::fclose(out);
    std::printf("frames %zu rate %d channels %d\n", frames, fmt.rate, fmt.channels);
    return rc;
}
