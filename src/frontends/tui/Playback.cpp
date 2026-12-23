// Footer and Now Playing extras: volume and endpoints, signal path, sleep timer, loop / shuffle / stop,
// the play toast with Undo, Roon Radio's "coming up" bar, alerts and Core messages.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>
#include <cmath>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::formatTime;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }

std::string levelText(const Json &o)
{
    const std::string unit = jstr(o, "volumeType") == "db" ? " dB" : "";
    return base::formatDouble(jdouble(o, "volume")) + unit;
}
} // namespace

// --- transport extras -----------------------------------------------------------------------------------------------

void App::cycleLoop()
{
    const std::string cur = jstr(zone(), "loop");
    const std::string next = cur == "disabled" || cur.empty() ? "loop" : cur == "loop" ? "loop_one" : "disabled";
    m_ipc.call("loop", Json{{"mode", next}});
    showMessage(std::string("Loop: ") + (next == "disabled" ? "off" : next == "loop" ? "all" : "one"), 2000);
}

void App::toggleShuffle()
{
    m_ipc.call("shuffle", Json{{"on", !jbool(zone(), "shuffle")}});
    showMessage(std::string("Shuffle: ") + (jbool(zone(), "shuffle") ? "off" : "on"), 2000);
}

void App::playFeedbackChanged()
{
    const Json &pf = m_store.prop("playFeedback");
    if (jstr(pf, "text").empty())
        return;
    showMessage(s(pf, "text") + (jbool(pf, "undo") && jbool(zone(), "canUndo") ? "   u: Undo" : ""), 6000);
}

// Roon Radio's "Coming up in N seconds" bar (drawn in the line above the player), and the prompt that asks to turn the bars off
// after a few of them. Returns the text, empty when no bar shows.
std::string App::comingUp()
{
    const Json &ri = m_store.prop("radioInfo"), &qi = m_store.prop("queueInfo"), &rp = m_store.prop("radioPopups");
    if (!jbool(ri, "auto") || jbool(qi, "liveRadio") || jbool(rp, "hideRadioPopup") || jstr(zone(), "loop") != "disabled" || jstr(zone(), "mode") == "Channel" || !m_store.playing())
        return {};
    const double rem = jdouble(qi, "lengthSecondsRemaining") - m_store.position();
    if (rem <= 0 || rem > 15 || jint(qi, "trackCountRemaining") > 1 || m_comingDismissed == jstr(zone(), "nowPlaying") + jstr(jget(zone(), "nowPlaying"), "title"))
        return {};
    const std::string track = jstr(jget(zone(), "nowPlaying"), "title");
    if (m_comingTrack != track) {   // a new bar: the count of bars Roon keeps goes up
        m_comingTrack = track;
        const int n = jint(rp, "count") + 1;
        m_ipc.call("setSetting", Json{{"key", "radioPopups"}, {"value", Json{{"count", n}}}});
        if (n >= 3 && !jbool(rp, "hideDisablePopup") && m_confirmText.empty()) {
            m_ipc.call("setSetting", Json{{"key", "radioPopups"}, {"value", Json{{"hideDisablePopup", true}}}});   // asked once: n is "Keep notifications enabled"
            confirm("Disable Roon Radio notifications? You can turn them back on in Settings > Setup. (y: Disable Roon Radio notifications, n: Keep notifications enabled)", [this] { m_ipc.call("setSetting", Json{{"key", "radioPopups"}, {"value", Json{{"hideRadioPopup", true}}}}); });
        }
    }
    const int secs = int(rem + 0.5);
    return "Coming up in " + std::to_string(secs) + (secs == 1 ? " second" : " seconds") + " (Roon Radio)   x: dismiss";
}

// --- volume --------------------------------------------------------------------------------------------------------

void App::volumeStep(const std::string &output, const std::string &dir)
{
    const Json &z = zone();
    double soft = 0, hard = 0, vol = 0;
    for (const auto &o : jget(z, "outputs"))
        if (jstr(o, "id") == output) {
            soft = jdouble(o, "softLimit");
            hard = jdouble(o, "max");
            vol = jdouble(o, "volume");
        }
    const bool underSoft = dir == "up" && vol < soft && soft < hard;
    m_ipc.call("volumeStep", Json{{"output", output}, {"dir", dir}, {"limit", underSoft ? "softlimit" : "hardlimit"}});
}

void App::openVolumePanel()
{
    auto ids = std::make_shared<std::vector<std::string>>();   // output id of each row (for the arrow keys)
    pushPanel("Volume", [this, ids](std::vector<PRow> &rows) {
        ids->clear();
        const Json &z = zone();
        const Json &outs = jget(z, "outputs");
        rows.push_back(pHead(arcMode() ? s(arcOutput(), "name") : s(z, "name")));
        ids->push_back("");
        auto add = [&](PRow r, const std::string &oid) {
            rows.push_back(std::move(r));
            ids->resize(rows.size());
            (*ids)[rows.size() - 1] = oid;
        };
        if (!outs.is_array() || outs.empty()) {
            rows.push_back(pText("No zone selected", true));
            return;
        }
        // The endpoints with a level first (Roon's sort_endpoints_for_new_volume_control).
        std::vector<Json> order;
        for (int pass = 0; pass < 2; ++pass)
            for (const auto &o : outs)
                if ((jbool(o, "hasVolume") || jstr(o, "controlType") == "Incremental") == (pass == 0))
                    order.push_back(o);
        for (const auto &o : order) {
            const std::string oid = jstr(o, "id"), type = jstr(o, "controlType");
            if (outs.size() > 1) {
                rows.push_back(pText(""));
                ids->resize(rows.size());
                add(pItem(s(o, "endpointName").empty() ? "Unnamed" : s(o, "endpointName"), "Rename", [this, oid, n = jstr(o, "endpointName")] {
                    openPrompt("Rename endpoint", n, [this, oid](const std::string &name) { m_ipc.call("outputRename", Json{{"output", oid}, {"name", base::trimmed(name)}}); });
                }), oid);
            }
            if (!jbool(o, "available")) {
                rows.push_back(pText("Audio device is unavailable"));
                rows.back().err = true;
            } else if (type == "TemporarilyUnavailable") {
                rows.push_back(pText("Volume control is unavailable", true));
            } else if (type == "Incremental") {
                add(pItem("Volume down", "-", [this, oid] { volumeStep(oid, "down"); }), oid);
                add(pItem("Volume up", "+", [this, oid] { volumeStep(oid, "up"); }), oid);
            } else if (jbool(o, "hasVolume")) {
                add(pField("Level", levelText(o) + (jbool(o, "muted") ? "  (muted)" : ""), [this, oid, o] {
                    openPrompt("Volume (" + base::formatDouble(jdouble(o, "min")) + " to " + base::formatDouble(jdouble(o, "max")) + ")", base::formatDouble(jdouble(o, "volume")), [this, oid](const std::string &v) {
                        if (auto d = base::parseDouble(base::trimmed(v)))
                            m_ipc.call("volume", Json{{"output", oid}, {"value", *d}, {"zone", jstr(zone(), "id")}});
                    });
                }), oid);
                add(pToggle("Mute", jbool(o, "muted"), [this, oid] { m_ipc.call("mute", Json{{"output", oid}, {"zone", jstr(zone(), "id")}}); }), oid);
            } else {
                rows.push_back(pText("Volume control is fixed", true));
            }
            if (jbool(o, "supportsStandby"))
                add(pToggle(outs.size() > 1 ? "Standby: " + s(o, "name") : "Standby", jbool(o, "isStandby"), [this, oid] { m_ipc.call("standby", Json{{"output", oid}}); }), oid);
            if (jbool(o, "supportsVolumeLimits") && jbool(o, "available") && jint(o, "softLimit") >= jint(o, "max") && !jbool(m_store.prop("zoneSetup"), "limitsNagHidden"))
            {
                rows.push_back(pText("Volume limits ensure your music doesn't get too loud.", true));
                rows.push_back(pItem("Set limits now", "", [this, oid] {
                    for (const auto &ep : jget(m_store.prop("zoneSetup"), "endpoints"))
                        openZoneSetup("volumeLimits", jstr(ep, "oid"));
                    (void)oid;
                }));
            }
        }
        if (outs.size() > 1) {
            bool all = true;
            for (const auto &o : outs)
                all = all && jbool(o, "muted");
            rows.push_back(pItem(all ? "UnMute all" : "Mute all", "", [this, all] { m_ipc.call("muteAll", Json{{"on", !all}}); }));
        }
        if (arcMode()) {
            rows.push_back(pText(""));
            rows.push_back(pItem("Outputs", "", [this] { openOutputs(); }));
            rows.push_back(pItem("MUSE", "", [this] { go(View::Muse); }));
            return;
        }
        rows.push_back(pHead("Zone"));
        rows.push_back(pItem("Sleep timer", jbool(m_store.prop("zoneSettings"), "sleepOn") ? "on" : "", [this] { openSleepTimer(); }));
        rows.push_back(pItem("Display zone", "", [this] { openDisplays(); }));
        const Json &cfg = jget(m_store.prop("zoneDsp"), "config");
        rows.push_back(pItem("MUSE", cfg.is_object() && !jbool(cfg, "isBypass") ? "on" : "", [this] { go(View::Muse); }));
        if (jget(z, "mode").is_string() && !jstr(z, "mode").starts_with("AudioInput"))
            rows.push_back(pItem("Transfer zone", "", [this] { openTransfer(); }));
        rows.push_back(pItem("Device setup", "", [this] { openDeviceSetupFor(""); }));
        rows.push_back(pItem("Zone settings", "", [this] { openZoneSettings(); }));
    }, "Left / Right or - / +: volume of the row's endpoint   Enter: choose   Esc: close", nullptr, [this, ids](const InputEvent &e, Panel &p) {
        const int sel = p.st.sel;
        if (sel < 0 || sel >= int(ids->size()) || (*ids)[size_t(sel)].empty())
            return false;
        const std::string oid = (*ids)[size_t(sel)];
        if (e.key == KeyLeft || e.key == '-' || e.key == 'h') {
            volumeStep(oid, "down");
            return true;
        }
        if (e.key == KeyRight || e.key == '+' || e.key == '=' || e.key == 'l') {
            volumeStep(oid, "up");
            return true;
        }
        return false;
    });
}

// --- signal path ---------------------------------------------------------------------------------------------------------

void App::openSignalPath()
{
    auto open = std::make_shared<std::string>();
    pushPanel("Signal path", [this, open](std::vector<PRow> &rows) {
        const Json &sp = m_store.prop("signalPath");
        rows.push_back(pHead(jstr(sp, "label").empty() ? "Signal path" : "Signal path: " + s(sp, "label")));
        rows.push_back(pText("Click on any stage of the path to Learn more", true));
        for (const auto &ep : jget(sp, "endpoints")) {
            std::string head = s(ep, "name");
            if (jbool(ep, "clipping"))
                head += "   Clipping";
            if (!jget(ep, "processingSpeed").is_null() && jint(ep, "processingSpeed") < 100)
                head += "   Processing speed: " + base::formatDouble(jdouble(ep, "processingSpeed") / 100.0) + "x";
            rows.push_back(pHead(head));
            for (const auto &st : jget(ep, "stages")) {
                const std::string uid = jstr(st, "uid"), learn = jstr(st, "learnMore");
                PRow r = pItem(std::string("● ") + s(st, "title"), s(st, "subtitle"), [open, uid] { *open = *open == uid ? std::string() : uid; });
                rows.push_back(r);
                if (*open == uid && !learn.empty())
                    addWrapped(rows, learn, true, 3);
            }
        }
    }, "Enter: learn more about a stage   Esc: close");
}

// --- sleep timer -------------------------------------------------------------------------------------------------------------

void App::openSleepTimer()
{
    pushPanel("Sleep timer", [this](std::vector<PRow> &rows) {
        const Json &zs = m_store.prop("zoneSettings");
        rows.push_back(pHead(s(zone(), "name")));
        const bool pending = jbool(zs, "sleepPendingAtTrackEnd") || jbool(zone(), "sleepPendingAtTrackEnd");
        if (pending) {
            rows.push_back(pText("Playback will stop at the end of this track"));
        } else if (jbool(zs, "sleepOn")) {
            const int mins = jint(zs, "sleepMinutes");
            rows.push_back(pText(mins == 1 ? "Playback stops in 1 minute" : "Playback stops in " + std::to_string(mins) + " minutes"));
        }
        static const std::pair<int, const char *> stops[] = {{15, "15 min"}, {30, "30 min"}, {45, "45 min"}, {60, "1 hr"}, {120, "2 hrs"}};
        for (const auto &[mins, label] : stops)
            rows.push_back(pItem(std::string("Set sleep timer: ") + label, jint(zs, "sleepMinutes") == mins && jbool(zs, "sleepOn") ? "on" : "", [this, mins = mins] {
                m_ipc.call("zoneSetting", Json{{"key", "sleep"}, {"value", mins}});
            }));
        if (jbool(zs, "sleepOn") || pending)
            rows.push_back(pItem("Cancel sleep timer", "", [this] { m_ipc.call("zoneSetting", Json{{"key", "sleep"}, {"value", 0}}); }));
    });
}

// --- alerts and messages ---------------------------------------------------------------------------------------------------------

void App::openAlerts()
{
    pushPanel("Alerts", [this](std::vector<PRow> &rows) {
        const Json &al = m_store.prop("alerts");
        const Json &items = jget(al, "items");
        if (!items.is_array() || items.empty())
            rows.push_back(pText("Nothing needs your attention.", true));
        for (const auto &a : items) {
            const std::string sev = jstr(a, "severity");
            rows.push_back(pHead((sev == "warning" ? "⚠ " : sev == "error" ? "✕ " : sev == "progress" ? "◌ " : "● ") + s(a, "title")));
            if (!s(a, "text").empty())
                addWrapped(rows, jstr(a, "text"), false, 1);
            const Json &pr = jget(a, "progress");
            if (pr.is_object() && jint(pr, "total") > 0)
                rows.push_back(pText(std::to_string(jint(pr, "done")) + " of " + std::to_string(jint(pr, "total")), true));
            if (jbool(a, "complete"))
                rows.push_back(pText("Completed", true));
        }
        const Json &ns = jget(al, "nextScheduled");
        if (ns.is_object() && !s(ns, "text").empty()) {
            rows.push_back(pHead("Background work"));
            rows.push_back(pText(s(ns, "text"), true));
        }
    }, "Esc: close");
}

void App::openMessages()
{
    pushPanel("Messages", [this](std::vector<PRow> &rows) {
        const Json &cm = m_store.prop("coreMessages");
        if (jget(cm, "hero").is_object() && !jget(cm, "hero").empty()) {
            const Json &h = jget(cm, "hero");
            rows.push_back(pHead(s(h, "title")));
            addWrapped(rows, jstr(h, "text"));
        }
        const Json &items = jget(cm, "items");
        if (!items.is_array() || items.empty())
            rows.push_back(pText("No messages.", true));
        for (const auto &m : items) {
            rows.push_back(pHead(s(m, "title")));
            addWrapped(rows, jstr(m, "text"), false, 1);
        }
    });
}

} // namespace loom::tui
