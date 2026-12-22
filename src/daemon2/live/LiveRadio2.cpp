// LiveSource2: Roon Radio (Zone.AutoSwim + the Swim session) and the queue header, read from the
// broker graph the way the official queue pane does (queue.broo), so they work without the
// extension link. Port of src/daemon/LiveRadio.cpp. See docs/ipc-protocol.md "Roon Radio and the queue".
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Session.h"

#include "base/Json.h"
#include "base/Strings.h"

#include <format>
#include <set>
#include <string>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jboolOr;
using loom::base::jget;
using loom::base::jstr;
using loom::base::juint64;

namespace {
std::vector<std::string> stringsOf(const ObjectGraph &g, const Value &v)
{
    std::vector<std::string> out;
    for (const Value &s : g.decodeInlineList(v.toByteArray(), PropType::String))
        if (!s.toString().empty())
            out.push_back(s.toString());
    return out;
}
std::vector<std::string> titlesOf(const ObjectGraph &g, const Value &v)
{
    std::vector<std::string> out;
    for (const Value &m : g.decodeInlineList(v.toByteArray()))
        for (const char *f : {"Title", "Name", "DisplayName"}) {
            const std::string t = m[f].toString();
            if (!t.empty()) {
                out.push_back(t);
                break;
            }
        }
    return out;
}

// "Playing music similar to A, B and C" / "Shuffling A" (queue.broo radio running panel).
std::string seedText(const ObjectGraph &g, const ValueMap &desc, bool libraryOnly)
{
    if (desc.empty())
        return {};
    auto at = [&](const char *f) -> const Value & {
        static const Value none;
        const auto it = desc.find(f);
        return it == desc.end() ? none : it->second;
    };
    std::vector<std::string> seeds;
    for (const char *f : {"Performers", "Composers", "Genres", "Labels", "Playlists"})
        for (std::string &s : stringsOf(g, at(f)))
            seeds.push_back(std::move(s));
    for (const char *f : {"Albums", "Tracks", "Works", "Performances", "Tags"})
        for (std::string &s : titlesOf(g, at(f)))
            seeds.push_back(std::move(s));
    {
        // QStringList::removeDuplicates(): the first of each stays.
        std::set<std::string> seen;
        std::vector<std::string> unique;
        for (std::string &s : seeds)
            if (seen.insert(s).second)
                unique.push_back(std::move(s));
        seeds = std::move(unique);
    }
    if (seeds.empty())
        return {};
    std::string names;
    if (seeds.size() == 1)
        names = seeds.front();
    else if (seeds.size() <= 3)
        names = loom::base::join(std::vector<std::string>(seeds.begin(), seeds.end() - 1), ", ") + " and " + seeds.back();
    else
        names = loom::base::join(std::vector<std::string>(seeds.begin(), seeds.begin() + 3), ", ") + " and others";
    std::string out = at("LimitToSeed").toBool() ? "Shuffling " + names
                                                 : "Playing music similar to " + names;
    if (libraryOnly)
        out += " limited to library";
    return out;
}
} // namespace

void LiveSource2::publishRadio()
{
    const RoonObject *zone = internalZone();
    if (!zone) {
        m_roon.setRadioInfo(Json::object());
        m_roon.setQueueInfo(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *swim = g.object(zone->ref("Swim"));
    const int loop = zone->field("Loop").toInt();          // LoopMode: Disabled 0, Loop 1, LoopOne 2
    const bool channel = zone->field("Mode").toInt() == 1; // ZoneMode: Track 0, Channel 1
    const bool running = swim && swim->field("IsEnabled").toBool() && !channel;
    const bool libraryOnly = swim && swim->field("LibraryOnly").toBool();
    Json radio = Json::object();
    radio["auto"] = zone->field("AutoSwim").toBool();
    radio["canAutoNow"] = zone->field("CanAutoSwimNow").toBool();
    radio["running"] = running;
    radio["channel"] = channel;
    radio["loop"] = loop;
    radio["paused"] = loop != 0 || channel;
    radio["status"] = swim ? swim->str("SwimStatus") : std::string();
    radio["recomputing"] = swim && swim->field("IsRecomputing").toBool();
    radio["supportsLibraryOnly"] = swim && swim->field("SupportsLibraryOnly").toBool();
    radio["libraryOnly"] = libraryOnly;
    radio["supportsExplicitFilter"] = swim && swim->field("SupportsExplicitFilter").toBool();
    radio["explicitFilter"] = swim && swim->field("ExplicitFilter").toBool();
    radio["supportsFeedback"] = swim && swim->field("SupportsFeedback").toBool();
    radio["debugId"] = swim ? swim->str("DebugId") : std::string();
    radio["seed"] = swim ? seedText(g, swim->field("Description").toMap(), libraryOnly) : std::string();
    m_roon.setRadioInfo(radio);

    // Queue header (queue.broo): remaining tracks/time from the Queue object; Clear's label rule.
    const RoonObject *q = g.object(zone->ref("Queue"));
    const Value curV = q ? q->field("CurrentItemIndex") : Value();
    const int count = q ? q->field("Count").toInt() : 0;
    const int current = curV.isValid() ? curV.toInt() : -1;
    // ZoneState wire ordinal (Roon.Broker.Api.ZoneState): Playing 0, Loading 1, Paused 2, Stopped 3.
    const int state = zone->field("State").toInt();
    const bool idle = state == 2 || state == 3;
    const int remaining = q ? q->field("TrackCountRemaining").toInt() : 0;
    std::string clearLabel;
    if (count > 0) {
        if (current >= 0 && current <= count - 2)
            clearLabel = "Clear upcoming";
        else if (current == count - 1 && !idle)
            clearLabel = "Clear all";
        else
            clearLabel = remaining != 0 ? "Clear upcoming" : "Clear all";
    }
    Json queue = Json::object();
    queue["count"] = count;
    queue["currentIndex"] = current;
    queue["trackCountRemaining"] = remaining;
    queue["lengthSecondsRemaining"] = q ? q->field("LengthSecondsRemaining").toDouble() : 0.0;
    queue["lengthSeconds"] = q ? q->field("LengthSeconds").toDouble() : 0.0;
    queue["clearLabel"] = clearLabel;
    queue["liveRadio"] = channel;
    m_roon.setQueueInfo(queue);
}

bool LiveSource2::handleRadioCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{"radio", "endRadio", "setRadioLibraryOnly",
                                            "setRadioExplicitFilter", "clearQueueAuto",
                                            "radioThumb", "queueMoveTo"};
    if (!mine.contains(command))
        return false;
    const RoonObject *zone = internalZone();
    if (!zone)
        return command != "radio";   // "radio" falls back to the extension link
    const ObjectGraph &g = m_session->graph();
    const uint64_t swim = zone->ref("Swim");
    const auto life = m_life.guard();
    auto done = [this, life](const std::string &what) {
        return [this, life, what](const CallResult &r) {
            if (!life)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon couldn't {} ({}).", what, r.status));
            publishRadio();
        };
    };
    const std::string cb = "ResultCallback";
    if (command == "radio") {
        m_session->callNoReply(zone->oid, "Zone", "SetAutoSwim", {"bool"},
                               Args().boolean(loom::base::jbool(args, "on")).data());
        // SetAutoSwim only decides whether a radio may start; one that runs goes on until Swim.Clear (Roon's "End").
        // Off comes first, or the Core would start a new radio at once.
        const RoonObject *sw = g.object(swim);
        if (!loom::base::jbool(args, "on") && sw && sw->field("IsEnabled").toBool())
            m_session->callNoReply(swim, "Swim", "Clear", {}, {});
    } else if (command == "endRadio") {
        if (swim)
            m_session->callNoReply(swim, "Swim", "Clear", {}, {});
    } else if (command == "setRadioLibraryOnly" || command == "setRadioExplicitFilter") {
        if (swim)
            m_session->call(swim, "Swim", command == "setRadioLibraryOnly" ? "SetLibraryOnly" : "SetExplicitFilter",
                            {"bool", cb}, Args().boolean(loom::base::jbool(args, "on")).data(),
                            done("change Roon Radio"), 10000);
    } else if (command == "radioThumb") {
        const uint64_t item = juint64(args, "id");
        if (swim && item && g.object(item))
            m_session->callNoReply(swim, "Swim", "SetThumbsUp", {"TransportItem", "bool"},
                                   Args().ref(item).boolean(jboolOr(args, "up", true)).data());
    } else if (command == "clearQueueAuto") {
        // What Roon's "Clear upcoming"/"Clear all" link does: the Core decides with mode "auto".
        m_session->callNoReply(zone->oid, "Zone", "Clear", {"string"}, Args().str("auto").data());
        m_queueRefresh.start();
    } else if (command == "queueMoveTo") {
        // {ids:[TransportItem oid], to:"next"|"end"}: the selection bar's Move to next / Move to end.
        const RoonObject *q = g.object(zone->ref("Queue"));
        std::vector<uint64_t> ids;
        for (const Json &v : asArray(jget(args, "ids")))
            if (const uint64_t id = juint64(v); id && g.object(id))
                ids.push_back(id);
        if (!q || ids.empty())
            return true;
        const bool next = jstr(args, "to") == "next";
        const Value curV = q->field("CurrentItemIndex");
        const int current = curV.isValid() ? curV.toInt() : -1;
        // InsertionPoint: Beginning 0, End 1, After 2, Before 3 (Roon.Broker.Api.InsertionPoint).
        uint64_t relative = 0;
        int point = 1;
        if (next && current >= 0 && size_t(current) < m_queueItems.size()) {
            point = 2;
            relative = m_queueItems.at(current);
        } else if (next) {
            point = 0;
        }
        m_session->call(q->oid, "Queue", "MoveItems",
                        {"IEnumerable<TransportItem>", "InsertionPoint", "TransportItem", cb},
                        Args().refCollection(ids).enumValue(point).ref(relative).data(), done("move the tracks"), 10000);
    }
    return true;
}

} // namespace loom::daemon2
