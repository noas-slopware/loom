// The Year On Record music (Soundtrack2): the seam of the loop, and what the player asks the Core for, without a Core or a sound
// device. With LOOM_SOUNDTRACK_PLAY=<seconds> it also plays an invented track through PipeWire (soundtrack_pipewire.py, in a
// private one).
#include "Harness.h"

#include "daemon2/live/Soundtrack2.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <numbers>

#include <unistd.h>

using namespace loom::daemon2;
using loom::base::Bytes;
using loom::base::Loop;

namespace {
SoundClip clip(int rate = 1000, int channels = 1, int64_t frames = 5000)
{
    SoundClip c;
    c.handle = "h";
    c.rate = rate;
    c.channels = channels;
    c.frames = frames;
    return c;
}
int16_t sampleAt(int64_t frame) { return int16_t(1000 + frame % 20000); }

struct FakeOutput : SoundOutput {
    std::vector<float> got;
    int64_t capacity = 0, out = 0;
    double gain = -1;
    bool playing = false;
    void write(const std::vector<float> &s) override { got.insert(got.end(), s.begin(), s.end()); }
    int64_t room() const override { return capacity - (int64_t(got.size()) - out); }
    int64_t played() const override { return out; }
    void setGain(double g) override { gain = g; }
    void play() override { playing = true; }
    void pause() override { playing = false; }
    void hear(int64_t n)
    {
        out += n;
        onRoom();
    }
};

// A Core with one mono track of 1000 frames a second.
struct FakeCore {
    SoundClip track = clip();
    int64_t realFrames = 5000;
    std::vector<int64_t> opens;
    std::vector<std::pair<std::string, int64_t>> closes;
    std::string openStatus, readStatus;
    int reads = 0, handles = 0, outputs = 0;
    int64_t at = 0;
    FakeOutput *output = nullptr;
    int takes = 0, changes = 0;
    std::unique_ptr<Soundtrack> player;

    FakeCore()
    {
        Soundtrack::Source s;
        s.open = [this](int64_t from, auto cb) {
            opens.push_back(from);
            at = from;
            SoundClip c = track;
            c.handle = "h" + std::to_string(++handles);
            const std::string status = openStatus;
            Loop::instance().invokeLater([=] { cb(status, c); });
        };
        s.read = [this](const std::string &, int n, int64_t, auto cb) {
            ++reads;
            Bytes b;
            for (int i = 0; i < n && at < realFrames; ++i, ++at) {
                const uint16_t v = uint16_t(sampleAt(at));
                b.push_back(char(v & 0xff));
                b.push_back(char(v >> 8));
            }
            const std::string status = std::exchange(readStatus, {});
            Loop::instance().invokeLater([=] { cb(status, status.empty() ? b : Bytes()); });
        };
        s.close = [this](const std::string &h, int64_t heard) { closes.emplace_back(h, heard); };
        player = std::make_unique<Soundtrack>(std::move(s), [this](int, int, int) {
            ++outputs;
            auto o = std::make_unique<FakeOutput>();
            o->capacity = 4000;
            output = o.get();
            return o;
        }, 0.5);
        player->onTakesOutput = [this] { ++takes; };
        player->onChanged = [this] { ++changes; };
    }
    void settle()
    {
        for (int i = 0; i < 40; ++i)
            Loop::instance().processEvents(0);
    }
};
bool near(double a, double b) { return std::abs(a - b) < 1e-4; }
} // namespace

TEST_CASE(whatCanLoop)
{
    CHECK(SoundLoop::of(clip()).has_value());
    CHECK(!SoundLoop::of(clip(1000, 1, 1999)).has_value());
    CHECK(!SoundLoop::of(clip(1000, 6)).has_value());
    CHECK(!SoundLoop::of(clip(1000, 1, -1)).has_value());   // neither a length nor an end
    SoundClip c = clip(44100, 2, 44100 * 200);
    CHECK_EQ(SoundLoop::of(c)->fadeFrames(), 2205);
    c.noiseStartMs = 1500;
    c.noiseEndMs = 900000;   // past the end of the track
    CHECK_EQ(SoundLoop::of(c)->nextFrame(), int64_t(0));
    CHECK_EQ(SoundLoop::of(c)->passFramesLeft(), int64_t(44100 * 200));
}

TEST_CASE(seamKeepsTheLevelAndTheTime)
{
    SoundClip c = clip(1000, 1, 5000);
    c.noiseStartMs = 1000;
    c.noiseEndMs = 4000;
    SoundLoop l = *SoundLoop::of(c);
    const int fade = l.fadeFrames();
    CHECK_EQ(fade, 50);
    const std::vector<float> ones(4000, 1.0f);
    const std::vector<float> first = l.take(ones);
    CHECK_EQ(first.size(), size_t(3000));   // the silence before it is gone
    CHECK(near(first[0], std::sin(std::numbers::pi / 2 * 0.5 / 50)));
    CHECK(near(first[1500], 1));
    CHECK(near(first[2975], std::sin(std::numbers::pi / 2 * 25.5 / 50) + std::cos(std::numbers::pi / 2 * 25.5 / 50)));
    CHECK_EQ(l.nextFrame(), int64_t(1050));   // the seam has played the head already
    CHECK_EQ(l.passFramesLeft(), int64_t(2950));
    CHECK_EQ(l.take(std::vector<float>(2950, 1.0f)).size(), size_t(2950));
    CHECK_EQ(l.nextFrame(), int64_t(1050));
}

TEST_CASE(loopsAndClosesWhatWasHeard)
{
    FakeCore core;
    core.player->start();
    core.player->start();   // the second one does nothing
    core.settle();
    CHECK_EQ(core.opens.size(), size_t(1));
    CHECK_EQ(core.player->state(), "playing");
    CHECK(core.output->playing);
    CHECK_EQ(core.takes, 1);
    CHECK(near(core.output->gain, 0.125));
    CHECK_EQ(core.output->got.size(), size_t(4000));   // the buffer is full, no more is read
    CHECK(near(core.output->got[500], sampleAt(500) / 32768.0));
    core.output->hear(3000);
    core.settle();
    CHECK_EQ(core.opens.size(), size_t(2));
    CHECK_EQ(core.opens[1], int64_t(50));
    CHECK(near(core.output->got[5000], sampleAt(50) / 32768.0));
    CHECK(core.closes.empty());   // the first pass is still in the buffer
    core.output->hear(2500);
    core.settle();
    CHECK_EQ(core.closes.size(), size_t(1));
    CHECK_EQ(core.closes[0].second, int64_t(5000));
    core.player.reset();
    CHECK_EQ(core.closes.size(), size_t(2));
    CHECK_EQ(core.closes[1].second, int64_t(500));
}

TEST_CASE(shortTrackIsPaddedToTheSeam)
{
    FakeCore core;
    core.realFrames = 4200;   // less than the Core said
    core.player->start();
    core.settle();
    core.output->hear(4000);
    core.settle();
    CHECK(near(core.output->got[4500], 0));
    CHECK_EQ(core.opens.size(), size_t(2));
}

TEST_CASE(lostHandleIsOpenedAgainOnce)
{
    FakeCore core;
    core.player->start();
    core.settle();
    core.readStatus = "NotFound";
    core.output->hear(1000);
    core.settle();
    CHECK_EQ(core.opens.size(), size_t(3));   // again from there, then the next pass
    CHECK_EQ(core.opens[1], int64_t(4000));
    CHECK_EQ(core.player->state(), "playing");
    CHECK_EQ(core.output->got.size(), size_t(5000));
    CHECK(near(core.output->got[4500], sampleAt(4500) / 32768.0));
}

TEST_CASE(noTrackIsNoMusic)
{
    FakeCore core;
    core.openStatus = "NotFound";
    core.player->start();
    core.settle();
    CHECK_EQ(core.player->state(), "");
    CHECK_EQ(core.outputs, 0);
    CHECK_EQ(core.takes, 0);   // nothing pauses for music that doesn't come
}

TEST_CASE(lostOutputEndsIt)
{
    FakeCore core;
    core.player->start();
    core.settle();
    core.output->onLost();
    core.settle();
    CHECK_EQ(core.player->state(), "");
    CHECK_EQ(core.closes.size(), size_t(1));
}

TEST_CASE(whoPausesIt)
{
    FakeCore core;
    core.player->start();
    core.settle();
    core.player->setSharing(true);
    CHECK_EQ(core.player->state(), "paused");
    core.player->setSharing(false);
    CHECK_EQ(core.player->state(), "playing");
    CHECK_EQ(core.takes, 2);
    core.player->pause();
    core.player->setSharing(true);
    core.player->setSharing(false);
    CHECK_EQ(core.player->state(), "paused");   // by hand: it stays
    core.player->resume();
    core.player->setSharing(true);
    core.player->roonStartedHere();
    core.player->setSharing(false);
    CHECK_EQ(core.player->state(), "paused");   // the zone took over
    CHECK(!core.output->playing);
}

TEST_CASE(pausedWhileItLoads)
{
    FakeCore core;
    core.player->start();
    core.player->roonStartedHere();
    core.settle();
    CHECK_EQ(core.player->state(), "paused");
    CHECK_EQ(core.takes, 0);
    CHECK(!core.output->playing);
}

TEST_CASE(closedWhileItLoads)
{
    FakeCore core;
    core.player->start();
    core.player.reset();
    core.settle();
    CHECK_EQ(core.closes.size(), size_t(1));
}

TEST_CASE(volumeAndMute)
{
    const std::string dir = std::filesystem::temp_directory_path() / ("loom-soundtrack-" + std::to_string(getpid()));
    std::filesystem::create_directory(dir);
    const std::string file = dir + "/Loom.conf";
    SoundtrackVolume v;
    v.load(file);
    CHECK(near(v.slider, 0.5));
    v.set(0.3);
    v.setMuted(true);
    CHECK(near(v.slider, 0));
    v.save(file);
    SoundtrackVolume next;
    next.load(file);
    CHECK(near(next.slider, 0.3));   // muted last time, heard this time
    v.setMuted(false);
    CHECK(near(v.slider, 0.3));
    v.set(0);
    v.setMuted(false);
    CHECK(near(v.slider, 0.3));
    v.set(7);
    CHECK(near(v.slider, 1));
    std::filesystem::remove(file);
    std::filesystem::remove(dir);
}

// A 500 Hz sine: plays, pauses half way for two seconds, and goes on.
TEST_CASE(throughPipeWire)
{
    const char *seconds = std::getenv("LOOM_SOUNDTRACK_PLAY");
    if (!seconds)
        return;
    const int64_t total = std::atoi(seconds) * 1000;
    Soundtrack::Source s;
    int64_t at = 0;
    int opens = 0;
    const SoundClip c = clip(48000, 2, 48000 * 5);
    s.open = [&](int64_t from, auto cb) { at = from; ++opens; Loop::instance().invokeLater([=] { cb("", c); }); };
    s.read = [&](const std::string &, int n, int64_t, auto cb) {
        Bytes b;
        for (int i = 0; i < n; ++i, ++at)
            for (int ch = 0; ch < 2; ++ch) {
                const auto v = uint16_t(int16_t(16000 * std::sin(2 * std::numbers::pi * 500 * double(at) / 48000)));
                b.push_back(char(v & 0xff));
                b.push_back(char(v >> 8));
            }
        Loop::instance().invokeLater([=] { cb("", b); });
    };
    s.close = [](const std::string &, int64_t) {};
    Soundtrack player(std::move(s), [](int r, int ch, int n) { return SoundOutput::pipeWire(r, ch, n); }, 1.0);
    player.start();
    const int64_t t0 = Loop::nowMs();
    loom::base::Timer pause, resume, end;
    for (loom::base::Timer *t : {&pause, &resume, &end})
        t->setSingleShot(true);
    pause.setCallback([&] { player.pause(); });
    resume.setCallback([&] { player.resume(); });
    bool done = false;
    end.setCallback([&] { done = true; });
    pause.start(int(total / 2));
    resume.start(int(total / 2 + 2000));
    end.start(int(total));
    int wakeups = 0;
    while (!done) {
        Loop::instance().processEvents(-1);
        ++wakeups;
    }
    CHECK_EQ(player.state(), "playing");
    CHECK(opens >= 2);
    std::printf("played %lld ms, %d opens, %d wakeups of the main loop\n", (long long)(Loop::nowMs() - t0), opens, wakeups);
}

HARNESS_MAIN()
