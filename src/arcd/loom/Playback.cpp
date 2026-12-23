#include "Playback.h"

#include "Rows.h"

#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <unistd.h>

namespace arc::loomapi {

using namespace loom::base;
using loom::daemon2::DaemonState;

namespace {

// The machine's own name, as its settings show it, else the host name.
std::string machineName()
{
    if (const auto info = readFile("/etc/machine-info"))
        for (std::string line : split(*info, '\n'))
            if (line.starts_with("PRETTY_HOSTNAME=")) {
                line = trimmed(line.substr(16));
                if (line.size() >= 2 && (line.front() == '"' || line.front() == '\'') && line.back() == line.front())
                    line = line.substr(1, line.size() - 2);
                if (!line.empty())
                    return line;
            }
    char host[256] = {};
    gethostname(host, sizeof host - 1);
    return *host ? host : "This computer";
}

struct Quality { const char *name, *label, *tone; };
Quality qualityOf(const std::string &q)
{
    if (q == "lossless")
        return {"Lossless", "Lossless", "purple"};
    if (q == "enhanced")
        return {"Enhanced", "Enhanced", "blue"};
    if (q == "high")
        return {"HighQuality", "High quality", "green"};
    return {"LowQuality", "Lossy", "yellow"};
}

// Roon's stage name and its "Learn more" text (win_signal_path), by arcd's stage type.
struct Stage { const char *kind, *learnMore; };
Stage stageOf(const std::string &type)
{
    static const std::map<std::string, Stage> stages = {
        {"source", {"Source", "Describes the file or streaming format, sample rate, bit-depth, and channel count of the source media."}},
        {"upgrade_bit_depth", {"UpgradeBitDepth", "If MUSE features like volume leveling, crossfade, sample conversion, and others are enabled, the stream is converted to 64bit floating point for the highest processing quality."}},
        {"volume_leveling", {"VolumeNormalization", "Volume leveling uses R128 data to adjust track volume, maintaining a consistent perceived loudness from track to track."}},
        {"pcm_sample_rate_conversion", {"SampleRateConversion", "A sample rate converter is changing the sample rate of the audio stream, because of your Sample rate conversion settings or to stay compatible with your audio hardware."}},
        {"dsd_to_pcm", {"DsdToPcm", "Audio is being converted from DSD to PCM."}},
        {"truncate", {"Truncate", "The bit-depth of the audio stream is being reduced before transmission to your audio hardware. The signal is dithered in this phase in order to maximize linearity."}},
        {"headroom_management", {"HeadroomGain", "The audio stream has been attenuated to create headroom for DSP"}},
        {"parametric_eq", {"ParametricEQ", "Tailors the frequency response to the listener's preference using a parametric equalizer"}},
        {"headphone_eq", {"OpenHeadphones", "An EQ compensation curve to optimize your headphones"}},
        {"output", {"Output", "Describes the hardware and streaming technology that is used to render the audio stream"}}};
    const auto it = stages.find(type);
    return it == stages.end() ? Stage {"ProceduralEQ", ""} : it->second;
}

std::string idOf(const Json &args) { return jstr(args, "id"); }

} // namespace

Playback::Playback(LoomApi &api) : m_api(api), m_state(api.state()), m_zoneName(machineName())
{
    api.follow({"nowPlaying", "player", "muse", "outputs"}, [this] {
        publishZone();
        publishInfo();
        publishSignalPath();
        loadLyrics();
    });
    api.startingChanged.connect(m_life, [this] { publishZone(); });
    api.follow({"radio"}, [this] { publishRadio(); publishZone(); });
    api.followModel("queue", [this] { publishQueue(); });

    // Every transport call may name a zone; there is only this one.
    const auto transport = [&api](const std::string &name, std::function<void(const Json &, Reply)> fn) {
        api.on(name, [fn](const Json &args, Reply reply) {
            const std::string zone = jstr(args, "zone");
            if (!zone.empty() && zone != kZoneId)
                return reply(false, "ARC plays on this machine only");
            fn(args, std::move(reply));
        });
    };
    for (const char *name : {"playpause", "next", "previous", "stop"})
        transport(name, [&api, name = std::string(name)](const Json &, Reply reply) { api.native(name, Json::object(), reply); });
    transport("seek", [&api](const Json &a, Reply reply) { api.native("seek", {{"sec", jget(a, "seconds")}}, reply); });
    transport("shuffle", [&api](const Json &a, Reply reply) { api.native("setShuffle", {{"on", jbool(a, "on")}}, reply); });
    transport("loop", [&api](const Json &a, Reply reply) {
        const std::string m = jstr(a, "mode");
        api.native("setRepeat", {{"mode", m == "loop" ? "all" : m == "loop_one" ? "one" : "off"}}, reply);
    });
    // The one output's volume; `output` is always "arc". A step without a size is one point, as the slider's.
    api.on("volume", [&api](const Json &a, Reply reply) { api.native("setVolume", {{"value", jget(a, "value")}}, reply); });
    api.on("volumeStep", [&api](const Json &a, Reply reply) {
        const double step = std::max(1.0, jdouble(a, "step"));
        api.native("setVolume", {{"step", jstr(a, "dir") == "down" ? -step : step}}, reply);
    });
    const auto muted = [&api] { return jbool(jget(api.arc("outputs"), "volume"), "muted"); };
    api.on("mute", [&api, muted](const Json &, Reply reply) { api.native("setVolume", {{"muted", !muted()}}, reply); });
    api.on("muteAll", [&api](const Json &a, Reply reply) { api.native("setVolume", {{"muted", jboolOr(a, "on", true)}}, reply); });
    api.on("pauseAllZones", [&api](const Json &, Reply reply) { api.native("pause", Json::object(), reply); });

    // The queue. Rows are named by their id.
    api.on("queueFrom", [&api](const Json &a, Reply reply) { api.native("jumpToRow", {{"id", idOf(a)}}, reply); });
    api.on("removeQueueItem", [&api](const Json &a, Reply reply) { api.native("removeQueueRows", {{"ids", {idOf(a)}}}, reply); });
    api.on("clearQueue", [&api](const Json &a, Reply reply) { api.native(jbool(a, "all") ? "clearQueue" : "clearUpcoming", Json::object(), reply); });
    api.on("clearQueueAuto", [this, &api](const Json &, Reply reply) {
        const bool all = jstr(m_state.props.get("queueInfo"), "clearLabel") == "Clear all";
        api.native(all ? "clearQueue" : "clearUpcoming", Json::object(), reply);
    });
    api.on("queueMoveItems", [&api](const Json &a, Reply reply) {
        api.native("moveQueueRows", {{"ids", jget(a, "ids")}, {"relativeTo", jget(a, "relativeTo")}, {"where", jget(a, "where")}}, reply);
    });
    // Dropped on a row: it takes that row's place, so a row that moves down ends up after it.
    api.on("moveQueueItem", [&api](const Json &a, Reply reply) {
        const std::string id = idOf(a), on = jstr(a, "on");
        int from = -1, to = -1, at = 0;
        for (const Json &row : api.arcRows("queue")) {
            if (jstr(row, "id") == id)
                from = at;
            if (jstr(row, "id") == on)
                to = at;
            ++at;
        }
        if (from < 0 || to < 0 || from == to)
            return reply(true, Json::object());
        api.native("moveQueueRows", {{"ids", {id}}, {"relativeTo", on}, {"where", to > from ? "after" : "before"}}, reply);
    });
    api.on("queueMoveTo", [&api](const Json &a, Reply reply) {
        std::string playing;
        for (const Json &row : api.arcRows("queue"))
            if (jbool(row, "current"))
                playing = jstr(row, "id");
        Json move = {{"ids", jget(a, "ids")}, {"where", "after"}, {"relativeTo", ""}};
        if (jstr(a, "to") == "next" && !playing.empty())
            move["relativeTo"] = playing;
        api.native("moveQueueRows", move, reply);
    });

    // Roon Radio: the session arcd runs. A row or pick goes to the Core by its track id.
    api.on("radio", [&api](const Json &a, Reply reply) { api.native("setRoonRadio", {{"on", jbool(a, "on")}}, reply); });
    api.on("setRadioLibraryOnly", [&api](const Json &a, Reply reply) { api.native("setRoonRadio", {{"limitToLibrary", jbool(a, "on")}}, reply); });
    api.on("setRadioExplicitFilter", [&api](const Json &a, Reply reply) { api.native("setRoonRadio", {{"filterExplicitContent", jbool(a, "on")}}, reply); });
    api.alias("endRadio", "endRadio");
    const auto feedback = [&api](const Json &a, Json body, Reply reply, bool thanks) {
        Json ids = Json::array();
        for (const std::string &id : jget(a, "ids").is_array() ? jstringList(jget(a, "ids")) : std::vector<std::string> {idOf(a)}) {
            std::string track = id;   // a pick is named by its track, a queue row by the row
            for (const Json &row : api.arcRows("queue"))
                if (jstr(row, "id") == id)
                    track = jstr(row, "trackId");
            ids.push_back(track);
        }
        body["trackIds"] = ids;
        api.native("radioFeedback", body, [&api, reply, thanks](bool ok, const Json &r) {
            if (ok && thanks)
                api.state().notify("Got it! your feedback helps improve Roon");
            reply(ok, r);
        });
    };
    api.on("radioThumb", [feedback](const Json &a, Reply reply) { feedback(a, {{"op", "thumbsup"}, {"value", !jhas(a, "up") || jbool(a, "up")}}, reply, false); });
    api.on("radioThumbDown", [feedback](const Json &a, Reply reply) { feedback(a, {{"op", "thumbsdown"}}, reply, true); });
    api.on("radioFeedback", [feedback](const Json &a, Reply reply) { feedback(a, {{"op", "feedback"}, {"feedbackType", jget(a, "key")}}, reply, true); });
    api.on("radioPickAnother", [feedback](const Json &a, Reply reply) { feedback(a, {{"op", "pickanother"}}, reply, false); });
    api.on("radioAddToQueue", [&api](const Json &a, Reply reply) { api.native("radioTake", {{"trackId", idOf(a)}}, reply); });
    api.on("radioRecommendation", [this](const Json &, Reply reply) {
        publishRadio();
        reply(true, Json::object());
    });
}

void Playback::publish()
{
    publishInfo();
    publishQueue();
}

void Playback::setDetails(const std::string &track, const Json &more)
{
    if (track == m_detailsTrack && more == m_details)
        return;
    m_detailsTrack = track;
    m_details = more;
    publishInfo();
}

void Playback::publishZone()
{
    const Json &now = m_api.arc("nowPlaying"), &player = m_api.arc("player");
    const bool station = !jstr(now, "stationId").empty(), any = station || !jstr(now, "trackId").empty();
    std::string state = textOr(player, "state", "stopped");
    if (state == "buffering")
        state = "loading";
    else if (state == "stopped" && jhas(now, "position"))
        state = "paused";   // the queue of the last run, where it was left
    if (state != "playing" && m_api.isStarting())
        state = "loading";
    const std::string repeat = jstr(player, "repeat");
    const Json output = jget(m_api.arc("muse"), "output");
    Json np = Json::object();
    if (any)
        np = {{"title", jget(now, "title")}, {"artist", station ? jget(now, "liveTitle") : jget(now, "artist")}, {"album", jget(now, "album")},
              {"image", imageKey(jget(now, "imageUri"))}, {"length", int(jdouble(now, "lengthSeconds"))},
              {"position", state == "playing" ? m_state.position() : jhas(now, "position") ? jdouble(now, "position") : m_state.position()}};
    const std::string outName = textOr(output, "name", "Output");
    const Json &volume = jget(m_api.arc("outputs"), "volume");
    const bool hasVolume = jhas(volume, "type") && jstr(volume, "type") != "none";
    Json zone = {{"id", kZoneId}, {"name", m_zoneName}, {"state", state}, {"device", "speaker"}, {"mode", "Track"},
                 {"loop", repeat == "all" ? "loop" : repeat == "one" ? "loop_one" : "disabled"},
                 {"shuffle", jbool(player, "shuffle")}, {"radio", jbool(m_api.arc("radio"), "autoRadio")},
                 {"canPlay", any && state != "playing"}, {"canPause", state == "playing" || state == "loading"}, {"canSeek", any && !station},
                 {"canNext", jbool(player, "canNext")}, {"canPrevious", jbool(player, "canPrevious")}, {"canSkip", false}, {"canUndo", false},
                 {"outputs", Json::array({{{"id", kZoneId}, {"name", outName}, {"endpointName", outName}, {"hasVolume", hasVolume}, {"volumeType", hasVolume ? "number" : ""},
                                           {"volume", hasVolume ? jget(volume, "value") : Json(0)}, {"min", 0}, {"max", 100}, {"step", 1}, {"muted", hasVolume && jbool(volume, "muted")},
                                           {"available", jboolOr(m_api.arc("outputs"), "available", true)}, {"controlType", hasVolume ? "Number" : "Fixed"}, {"supportsStandby", false}, {"linkCandidates", Json::array()}}})},
                 {"canGroup", false}, {"nowPlaying", np}};
    // A restored queue has not played yet, so the player's clock says nothing about it.
    if (state == "paused" && jhas(now, "position") && m_state.position() != jdouble(now, "position"))
        m_state.setPlayback(jdouble(now, "position"), false);
    m_state.setZones(Json::array({zone}));
}

void Playback::publishInfo()
{
    const Json &now = m_api.arc("nowPlaying");
    const std::string track = jstr(now, "trackId");
    if (track.empty()) {
        m_state.props.set("nowPlayingInfo", Json::object());
        return;
    }
    Json info = creditsOf(now);
    info["oid"] = info["trackKey"] = track;
    info["albumKey"] = jstr(now, "albumId");
    info["albumTitle"] = jstr(now, "album");
    info["image"] = imageKey(jget(now, "imageUri"));
    info["favorite"] = has("favorite", "track", track);
    info["banned"] = has("banned", "track", track);
    info["listenLater"] = has("listenLater", "track", track);
    const Json &path = jget(now, "signalPath");
    const Json &src = path.is_array() && !path.empty() ? path.front() : jget(now, "info");
    const Json &audio = jget(now, "info");
    info["format"] = path.is_array() && !path.empty()
        ? formatText(jstr(src, "format"), jint(src, "sample_rate"), jint(src, "bits_per_sample"))
        : formatText(jstr(audio, "codec"), jint(audio, "rate"), jint(audio, "bits"));
    if (const Json &w = jget(now, "composition"); w.is_object())
        info["workKey"] = jstr(w, "compositionId");
    if (track == m_detailsTrack)
        info.update(m_details);
    m_state.props.set("nowPlayingInfo", info);
}

void Playback::publishSignalPath()
{
    const Json &now = m_api.arc("nowPlaying");
    const Json &pipeline = jget(now, "pipeline");
    if (!pipeline.is_array() || pipeline.empty()) {
        m_state.props.set("signalPath", Json::object());
        return;
    }
    const Quality all = qualityOf(jstr(jget(now, "quality"), "tier"));
    Json stages = Json::array();
    for (const Json &s : pipeline) {
        const Quality q = qualityOf(jstr(s, "quality"));
        const Stage st = stageOf(jstr(s, "type"));
        stages.push_back({{"uid", int(stages.size()) + 1}, {"kind", st.kind}, {"title", jget(s, "title")}, {"subtitle", jget(s, "detail")},
                          {"quality", q.name}, {"label", q.label}, {"tone", q.tone}, {"learnMore", st.learnMore}});
    }
    const Json endpoint = {{"id", kZoneId}, {"name", textOr(jget(m_api.arc("muse"), "output"), "name", "Output")}, {"available", true},
                           {"quality", all.name}, {"label", all.label}, {"tone", all.tone}, {"clipping", false}, {"processingSpeed", nullptr},
                           {"dropoutCount", 0}, {"dropoutSeconds", 0}, {"supportsMuse", true}, {"stages", stages}};
    m_state.props.set("signalPath", {{"quality", all.name}, {"label", all.label}, {"tone", all.tone}, {"tooltip", all.label}, {"clickable", true},
                                     {"clipping", false}, {"dropoutCount", 0}, {"dropoutSeconds", 0}, {"endpoints", Json::array({endpoint})}});
}

void Playback::publishQueue()
{
    const std::vector<Json> &queue = m_api.arcRows("queue");
    int current = -1;
    for (size_t i = 0; i < queue.size(); ++i)
        if (jbool(queue[i], "current"))
            current = int(i);
    Json rows = Json::array();
    double all = 0, left = 0;
    for (size_t i = 0; i < queue.size(); ++i) {
        const Json &r = queue[i];
        const std::string track = jstr(r, "trackId");
        const double length = jdouble(r, "lengthSeconds");
        all += length;
        if (int(i) >= current)
            left += length;
        Json artists = Json::array();
        for (const Json &a : jget(r, "artists"))
            artists.push_back(person(a));
        const bool played = int(i) < current;
        rows.push_back({{"id", jget(r, "id")}, {"trackOid", track}, {"title", jget(r, "title")}, {"artist", jget(r, "artist")},
                        {"album", jget(r, "album")}, {"image", imageKey(jget(r, "imageUri"))}, {"length", int(length)},
                        {"played", played}, {"current", int(i) == current}, {"fromRadio", jbool(r, "fromRadio")}, {"addedBy", ""},
                        {"kind", played ? "played" : int(i) == current ? "now" : "upcoming"}, {"thumbsUp", false}, {"partCount", 0},
                        {"viewParts", false}, {"available", true}, {"corrupt", false}, {"favorite", has("favorite", "track", track)},
                        {"banned", has("banned", "track", track)}, {"hasLyrics", jbool(r, "hasLyrics")}, {"artists", artists}});
    }
    m_state.models.rows("queue")->setRows(rows);
    const int count = int(queue.size());
    const int remaining = count - std::max(current, 0);
    // Roon's rule: with nothing after the playing track the link clears everything.
    const std::string clear = count == 0 ? "" : current >= 0 && current + 1 < count ? "Clear upcoming" : "Clear all";
    m_state.props.set("queueInfo", {{"count", count}, {"currentIndex", current}, {"trackCountRemaining", remaining}, {"lengthSeconds", all},
                                    {"lengthSecondsRemaining", left}, {"clearLabel", clear}, {"liveRadio", false}});
}

void Playback::publishRadio()
{
    const Json &r = m_api.arc("radio");
    const std::string repeat = jstr(m_api.arc("player"), "repeat");
    const bool running = jstr(r, "state") == "active", loading = jbool(r, "requesting") && jget(r, "upcoming").empty();
    m_state.props.set("radioInfo", {{"auto", jbool(r, "autoRadio")}, {"canAutoNow", true}, {"channel", false},
                                    {"loop", repeat == "all" ? 1 : repeat == "one" ? 2 : 0}, {"paused", !repeat.empty() && repeat != "off"},
                                    {"running", running}, {"recomputing", loading}, {"status", running ? "Playing" : ""},
                                    {"libraryOnly", jbool(r, "limitToLibrary")}, {"supportsLibraryOnly", true},
                                    {"explicitFilter", jbool(r, "filterExplicitContent")}, {"supportsExplicitFilter", true},
                                    {"supportsFeedback", running && jbool(r, "supportsFeedback")},
                                    {"seed", jget(r, "description").is_string() ? jget(r, "description") : Json("")}});
    Json items = Json::array();
    if (running)
        for (const Json &t : jget(r, "upcoming")) {
            const Json &album = jget(t, "album");
            items.push_back({{"id", jget(t, "trackId")}, {"trackOid", jget(t, "trackId")}, {"title", jget(t, "title")}, {"workTitle", ""},
                             {"artist", jget(album, "albumArtist")}, {"image", imageKey(jget(album, "imageUri"))}, {"albumKey", jget(album, "albumId")},
                             {"length", jget(t, "lengthSeconds")}});
        }
    m_state.props.set("radioRecommendation", {{"zone", kZoneId}, {"loading", loading}, {"item", items.empty() ? Json() : items.front()},
                                              {"items", items}, {"reloadable", running}});
}

void Playback::loadLyrics()
{
    const Json &now = m_api.arc("nowPlaying");
    const std::string track = jstr(now, "trackId");
    // The two flags may come after the track (its details are asked for).
    const bool any = jbool(now, "hasLyrics") || jbool(now, "hasLRC");
    const std::string want = any ? track : std::string();
    if (want == m_lyricsTrack)
        return;
    m_lyricsTrack = want;
    m_state.clearLyricsData();
    if (want.empty())
        return;
    const bool lrc = jbool(now, "hasLRC"), plain = jbool(now, "hasLyrics");
    const auto done = [this, want, g = m_life.guard()](const std::string &timed, const Json &r) {
        if (!g || m_lyricsTrack != want)
            return;
        m_state.setLyricsData(timed, jstr(r, "text"), "Roon");
        m_state.props.set("lyricsCredit", {{"trackOid", want}, {"author", jget(r, "author")}, {"publisher", jget(r, "publisher")}});
    };
    const auto text = [this, want, plain, done](const Json &timed) {
        if (!plain)
            return done(jstr(timed, "lrcText"), {{"author", jget(timed, "author")}, {"publisher", jget(timed, "publisher")}});
        m_api.native("lyrics", {{"trackId", want}, {"lrc", false}}, [timed, done](bool ok, const Json &r) { done(jstr(timed, "lrcText"), ok ? r : timed); });
    };
    if (!lrc)
        return text(Json::object());
    m_api.native("lyrics", {{"trackId", want}, {"lrc", true}}, [text](bool ok, const Json &r) { text(ok && r.is_object() ? r : Json::object()); });
}

} // namespace arc::loomapi
