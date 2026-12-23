// ARC's own words and lists for the frontends that aren't Qt (the QML ones have the same in frontends/shared/arc/ArcFmt.js):
// the wire values arcd takes (docs/arcd-ipc.md) with ARC's names for them. Header-only.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace loom::arcwords {

struct Word {
    const char *value, *text;
};
using Words = std::vector<Word>;

// Streaming and download quality.
inline const Words kQuality = {
    {"original", "Original Format"},
    {"cd", "CD Quality"},
    {"lossyHigh", "Balanced"},
    {"lossy", "Bandwidth Optimized"},
};
inline const Words kLeveling = {
    {"off", "Off"},
    {"auto", "Auto"},
    {"track", "Track"},
    {"album", "Album"},
};
// MUSE choices (docs/arc-protocol.md 19.1).
inline const Words kSrcModes = {
    {"for_compatibility_only", "For Compatibility Only"},
    {"max_pcm_rate", "Max PCM Rate"},
    {"max_pcm_rate_power_of_2", "Max PCM Rate (Power of 2)"},
    {"fixed_rate", "Fixed Rate"},
};
inline const Words kSrcFilters = {
    {"minimum_phase_precise", "Precise, Minimum Phase (default)"},
    {"minimum_phase_smooth", "Smooth, Minimum Phase"},
    {"linear_phase_precise", "Precise, Linear Phase"},
    {"linear_phase_smooth", "Smooth, Linear Phase"},
};
inline const Words kDsdFilters = {
    {"lowpass_30KHz", "Recommended (30kHz Low Pass Filter)"},
    {"lowpass_24KHz", "24kHz Low Pass Filter"},
    {"lowpass_50KHz", "50kHz Low Pass Filter"},
    {"unfiltered", "Unfiltered"},
};
inline const Words kModulators = {
    {"5th_order_clans", "5th order (CLANS) (default)"},
    {"7th_order_clans", "7th order (CLANS)"},
    {"5th_order", "5th order"},
    {"7th_order", "7th order"},
};
inline const Words kHeadroom = {
    {"auto", "Automatic"},
    {"manual", "Manual"},
    {"off", "Off"},
};
// arcd sends DSD as PCM or over PCM (DoP, sound cards only); ARC's two other strategies need hardware support it doesn't have.
inline const Words kDsdStrategy = {
    {"convert_to_pcm", "Convert to PCM"},
    {"dop", "DSD over PCM v1.0 (DoP)"},
};
inline const Words kBandTypes = {
    {"peak_dip", "Peak/Dip"},
    {"low_shelf", "Low shelf"},
    {"high_shelf", "High shelf"},
    {"low_pass", "Low pass"},
    {"high_pass", "High pass"},
    {"band_pass", "Band pass"},
    {"band_stop", "Band stop"},
};

inline std::string text(const Words &list, std::string_view value)
{
    for (const Word &w : list)
        if (value == w.value)
            return w.text;
    return std::string(value);
}

// ARC's app languages, in their own names.
inline const Words kLanguages = {
    {"en", "English"},
    {"de", "Deutsch"},
    {"fr", "Français"},
    {"nl", "Nederlands"},
    {"pl", "Polski"},
    {"sv", "Svenska"},
    {"no", "Norsk"},
    {"ru", "Русский"},
    {"it", "Italiano"},
    {"hu", "Magyar"},
    {"zh-hans", "简体中文"},
    {"ja", "日本語"},
    {"ko", "한국어"},
    {"es", "Español"},
    {"zh-hant", "繁體中文"},
    {"pt", "Português Brasileiro"},
};

// The blocks of MUSE: the page's id, the key in muse.settings, title, what it does.
struct Block {
    const char *id, *key, *title, *help;
    bool switchable;
};
inline constexpr Block kBlocks[] = {
    {"eq", "parametric_eq", "Equalizer", "", true},
    {"hpeq", "headphone_eq", "Headphone EQ", "Curves from OPRA, an open community directory that corrects the sound of many headphone models.", true},
    {"crossfeed", "crossfeed", "Crossfeed", "Lets a little of each channel into the other ear, like speakers in a room do. You hear it most in early stereo recordings.", true},
    {"leveling", "volume_leveling", "Volume leveling", "Plays everything at about the same loudness, from each track's measured level (EBU R128).", true},
    {"balance", "balance", "Balance", "Turns one side down, to match your hearing or your headphones.", true},
    {"src", "sample_rate_conversion", "Sample rate conversion", "When and how the sample rate is changed before the music goes out.", false},
    {"dsd", "dsd", "DSD", "How DSD is turned into PCM for an output that doesn't take DSD, or when another part of MUSE is on.", false},
    {"headroom", "headroom_management", "Headroom management", "Turns the signal down a little so that the equalizer and the rest of MUSE can't clip.", false},
};
inline const Block *block(std::string_view id)
{
    for (const Block &b : kBlocks)
        if (id == b.id)
            return &b;
    return nullptr;
}

inline std::string db(double v, int digits = 1)
{
    char b[32];
    std::snprintf(b, sizeof b, "%s%.*f dB", v > 0 ? "+" : "", digits, v);
    return b;
}

// "1.2 GB"
inline std::string bytes(double n)
{
    static const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    size_t i = 0;
    for (; n >= 1000 && i + 1 < std::size(units); ++i)
        n /= 1000;
    char b[32];
    std::snprintf(b, sizeof b, "%.*f %s", i ? 1 : 0, n, units[i]);
    return b;
}

inline std::string sampleRate(int hz)
{
    char b[32];
    std::snprintf(b, sizeof b, "%g kHz", hz / 1000.0);
    return b;
}

// Smart Downloads (docs/arc-protocol.md 17.4). "<N> days of music": hours below a day, rounded up.
inline std::string durationOfMusic(double seconds)
{
    const long h = long(std::ceil(seconds / 3600));
    if (h < 24)
        return std::to_string(h) + (h == 1 ? " hour of music" : " hours of music");
    const long d = long(std::ceil(double(h) / 24));
    return std::to_string(d) + (d == 1 ? " day of music" : " days of music");
}
// ARC's slider for their storage isn't linear: position^(20/7) of the range, in whole gigabytes.
inline double smartBytes(double pos, double lo, double hi) { return std::max(lo, std::round((lo + (hi - lo) * std::pow(pos, 20.0 / 7)) / 1e9) * 1e9); }
inline double smartPos(double bytes, double lo, double hi) { return std::pow(std::clamp((bytes - lo) / std::max(1.0, hi - lo), 0.0, 1.0), 7.0 / 20); }

// The fun line for a duration of music, ARC's 23 tiers with two texts each.
struct FunTier {
    int hours;
    const char *text[2];
};
inline constexpr FunTier kFunTiers[] = {
    {1, {"🚗 Enough music for a drive from San Francisco to Palo Alto", "🚂 Enough music for a train journey from London to Oxford"}},
    {2, {"🚂 Enough music for a train journey from Washington DC to Philadelphia", "⛵️ Enough music for a sail from Porto to the Douro valley"}},
    {4, {"🧩 Enough music to complete a 1000-piece jigsaw puzzle", "🎒 Enough time for a 10 mile hike"}},
    {8, {"🛩️ Enough music for a flight from Paris to Mombasa", "🛩️ Enough music for a flight from New York to London"}},
    {12, {"🚂 Enough music for a train journey from Madrid to Marseille", "🛩️ Enough music for a flight from San Francisco to Tokyo"}},
    {16, {"🚗 Enough music for a drive from Vancouver to San Francisco", "🚂 Enough music for a train journey from Paris to Budapest"}},
    {20, {"🛩️ Enough time for the world's longest nonstop flight (New York to Singapore)", "🚗 Enough for a nonstop drive from Los Angeles to Chicago"}},
    {24, {"🚗 Enough music for a nonstop drive from Chicago to Phoenix", "🚗 Enough music for a nonstop drive from Berlin to Istanbul"}},
    {48, {"🛩️ Enough music for a hypothetical flight around the world", "🚗 Enough music for a drive from Rio de Janeiro to Asunción"}},
    {72, {"🚗 Enough music for a drive from Nordkapp to Gibraltar", "🏺 Enough music to learn the basics of pottery"}},
    {96, {"🚗 Enough music for a leisurely drive from Bogotá to Lima", "⛵️ Enough music for a sail from Los Angeles to Cabo San Lucas"}},
    {120, {"🚗 Enough music for a scenic drive from Scotland to Greece", "🧘🏽 Enough music to soundtrack a yoga retreat"}},
    {144, {"🏡 Enough time to build an elaborate treehouse", "🚂 Enough music to travel the entire Trans-Siberian Railway"}},
    {168, {"⛵️ Enough time for a sail across the Atlantic", "🚗 Enough music for a drive from Portugal to Siberia"}},
    {336, {"🏖️ Enough time for a long, well deserved vacation", "🤸🏼 Enough time to learn the basics of capoeira"}},
    {504, {"🎨 Enough time to get the gist of watercolor painting", "🗽 Enough time to weld a metal sculpture"}},
    {720, {"📖 Enough time to write a novella", "🥶 Enough time to get lost in Alaska"}},
    {2160, {"📝 Enough time to become pretty decent at forgery", "⛺️ Enough time to send your kids to summer camp"}},
    {4320, {"📖 Enough time to write your first great novel", "🚂 Enough time to traverse the entire global railway system"}},
    {8760, {"👟 Enough time to walk from Cape Town to Magadan, Russia", "🎤 Enough time to watch every Beatles show in Hamburg"}},
    {17520, {"🚗 Enough time to drive around the Earth multiple times", "🗣️ Enough time to become fluent in a new language"}},
    {43800, {"🌴 Enough time for a cork tree to mature for harvest", "👽 Enough time to fly to Mars and back"}},
    {87600, {"🕰️ Enough music for a lifetime", "🛸 Enough time to space travel to Pluto"}},
};
// From the longest tier down, the first strictly shorter than the duration (else the first); one of its two texts.
inline std::string funLine(double seconds, int pick)
{
    const FunTier *tier = &kFunTiers[0];
    for (const FunTier &t : kFunTiers)
        if (t.hours < seconds / 3600)
            tier = &t;
    return tier->text[pick & 1];
}

} // namespace loom::arcwords
