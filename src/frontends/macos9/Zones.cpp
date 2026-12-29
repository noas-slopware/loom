#include "Zones.h"

#include "App.h"
#include "Devices.h"

#include "base/Strings.h"

#include <cmath>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jstr;

namespace {

const int kFoot = 66, kLimits = 32;

std::string level(const Json &o)
{
    if (jget(o, "available") == Json(false))
        return "Not available";
    if (const std::string type = jstr(o, "controlType"); !jbool(o, "hasVolume"))
        return type == "Fixed" ? "Fixed" : type == "TemporarilyUnavailable" ? "Unavailable" : "";
    return jbool(o, "muted") ? "Muted" : base::formatDouble(jdouble(o, "volume")) + (jstr(o, "volumeType") == "db" ? " dB" : "");
}

} // namespace

ZonesWindow::ZonesWindow(Rect where) : Window(Kind::Document, "Zones", where)
{
    minWidth = 380;
    minHeight = 180;
    m_table = add<Table>(std::vector<Column>{
        {"", 32, [](const Json &r) { return std::string(jbool(r, "current") ? "✓" : ""); }, {}, teCenter},
        {"Zone", 140, [](const Json &r) { return jstr(r, "name"); }},
        {"Playing", 150, [](const Json &r) { return jstr(r, "playing"); }},
        {"Volume", 70, [](const Json &r) { return jstr(r, "level"); }, {}, teFlushRight},
        {"Kind", 120, [](const Json &r) {
             const Json &o = jget(r, "volume");
             return jstr(o, "typeText") + (jbool(o, "isPrivate") ? " (Private)" : "");
         }}});
    m_table->empty = "You don't have any zones! Go to Audio in Preferences and configure your audio devices.";
    m_table->bold = [](const Json &r) { return jbool(r, "group"); };
    m_table->open = [this](int i, bool) { App::get().backend.selectZone(jstr(m_table->rows.row(i), "zone")); };
    m_table->selectionChanged = [this] { showControls(); };
    m_play = add<BevelButton>(Glyph::Play, [this] { App::get().backend.call("playpause", Json{{"zone", jstr(m_row, "zone")}}); });
    m_name = add<Label>(kThemeSystemFont);
    m_volume = add<Slider>([this](int v) { App::get().backend.call("volume", Json{{"output", jstr(m_row, "output")}, {"value", v}, {"zone", jstr(m_row, "zone")}}); });
    m_less = add<BevelButton>("−", [this] { step("down"); });
    m_more = add<BevelButton>("+", [this] { step("up"); });
    m_less->help = "Turns the volume down by one step.";
    m_more->help = "Turns the volume up by one step.";
    m_level = add<Label>(kThemeSmallSystemFont);
    m_mute = add<CheckBox>("Mute", [this](bool) { App::get().backend.call("mute", Json{{"output", jstr(m_row, "output")}, {"zone", jstr(m_row, "zone")}}); });
    m_pauseAll = add<Button>("Pause All", [] { App::get().backend.call("pauseAllZones"); });
    m_pauseAll->help = "Pauses the music in every zone.";
    m_limits = add<Label>(kThemeSmallSystemFont);
    m_limits->set("Volume limits ensure your music doesn't get too loud.");
    m_setLimits = add<Button>("Set Limits…", [this] { setupEndpoint("volumeLimits", withoutLimits()); });
    m_setLimits->help = "Sets how loud the selected zone may get.";
    m_play->help = "Plays or pauses the music in the selected zone.";
    m_volume->help = "Sets how loud the selected zone plays.";
    m_mute->help = "Silences the selected zone. The music goes on.";
    App::get().backend.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("zones") || names.contains("currentZone"))
            refresh();
        if (names.contains("zoneSetup"))
            showControls();
    });
    refresh();
    focus(m_table);
}

void ZonesWindow::refresh()
{
    const std::string now = jstr(App::get().zone(), "id");
    Json rows = Json::array();
    if (const Json &zones = App::get().backend.prop("zones"); zones.is_array())
        for (const Json &z : zones) {
            const Json &p = jget(z, "nowPlaying"), &outputs = jget(z, "outputs");
            const std::string id = jstr(z, "id"), artist = jstr(p, "artist"), state = jstr(z, "state");
            Json row{{"zone", id}, {"name", jstr(z, "name")}, {"current", id == now}, {"state", state}, {"can", jbool(z, "canPlay") || jbool(z, "canPause")},
                     {"playing", jstr(p, "title").empty() ? "Nothing playing" : (state == "paused" ? "Paused: " : "") + jstr(p, "title") + (artist.empty() ? "" : " - " + artist)}};
            // One output is the zone itself; a group lists its own below it.
            const bool one = outputs.is_array() && outputs.size() == 1;
            if (one)
                row["volume"] = outputs[0], row["level"] = level(outputs[0]);
            row["group"] = !one && outputs.is_array() && !outputs.empty();
            rows.push_back(row);
            if (!one && outputs.is_array())
                for (const Json &o : outputs) {
                    const std::string name = jstr(o, "endpointName").empty() ? jstr(o, "name") : jstr(o, "endpointName");
                    rows.push_back({{"zone", id}, {"output", jstr(o, "id")}, {"name", "      " + (name.empty() ? "Unnamed" : name)}, {"volume", o}, {"level", level(o)}, {"state", state}, {"can", false}});
                }
        }
    if (rows == m_rows)
        return;
    const std::vector<int> chosen = m_table->selection();
    m_rows = rows;
    m_table->rows.setList(std::move(rows));
    if (!chosen.empty())
        m_table->select(chosen.front());
    showControls();
}

void ZonesWindow::showControls()
{
    const std::vector<int> chosen = m_table->selection();
    m_row = chosen.empty() ? Json::object() : m_table->rows.row(chosen.front());
    const Json volume = jget(m_row, "volume");
    if (volume.is_object() && !m_row.contains("output"))
        m_row["output"] = jstr(volume, "id");
    const bool some = !m_row.empty(), has = jbool(volume, "hasVolume");
    m_name->set(some ? std::string(jstr(m_row, "name")).substr(jstr(m_row, "name").find_first_not_of(' ')) : "Select a zone to control it");
    m_play->setGlyph(jstr(m_row, "state") == "playing" ? Glyph::Pause : Glyph::Play);
    m_play->enable(some && jbool(m_row, "can"));
    const bool steps = has || jstr(volume, "controlType") == "Incremental";
    m_less->enable(steps);
    m_more->enable(steps);
    m_volume->stopAt(has && volume.contains("softLimit") ? int(jdouble(volume, "softLimit")) : INT_MAX);
    m_volume->range(has ? int(jdouble(volume, "min")) : 0, has ? int(jdouble(volume, "max")) : 100);
    m_volume->setValue(has ? int(std::lround(jdouble(volume, "volume"))) : 0);
    m_volume->enable(has);
    m_volume->help = has ? std::format("Sets how loud the selected zone plays, from {} to {}.", jget(volume, "min").dump(), jget(volume, "max").dump()) : "Sets how loud the selected zone plays.";
    m_level->set(jstr(m_row, "level"));
    m_mute->set(jbool(volume, "muted"));
    m_mute->enable(has);
    if (const bool now = !withoutLimits().empty(); now != m_suggest) {
        m_suggest = now;
        layout();
        const Rect all = size();
        InvalWindowRect(ref(), &all);
    }
}

// The Server tells about the zone in use only.
std::string ZonesWindow::withoutLimits() const
{
    if (!jbool(m_row, "current"))
        return {};
    for (const Json &e : asArray(jget(App::get().backend.prop("zoneSetup"), "endpoints")))
        if (jbool(e, "supportsVolumeLimits")) {
            const double soft = jdouble(e, "volumeSoftLimit");
            return soft >= jdouble(e, "volumeHardLimitMax") || soft <= jdouble(e, "volumeHardLimitMin") ? jstr(e, "oid") : std::string();
        }
    return {};
}

void ZonesWindow::step(const char *dir)
{
    const Json &v = jget(m_row, "volume");
    const bool soft = v.contains("softLimit") && jdouble(v, "volume") < jdouble(v, "softLimit") && jdouble(v, "softLimit") < jdouble(v, "max");
    App::get().backend.call("volumeStep", Json{{"output", jstr(m_row, "output")}, {"dir", dir}, {"limit", soft ? "softlimit" : "hardlimit"}});
}

void ZonesWindow::layout()
{
    const Rect r = size();
    const int top = r.bottom - kFoot - (m_suggest ? kLimits : 0);
    m_limits->show(m_suggest);
    m_setLimits->show(m_suggest);
    m_limits->place(rect(12, top + kFoot + 1, r.right - 24 - m_setLimits->width(), top + kFoot + 15));
    m_setLimits->place(rect(r.right - 12 - m_setLimits->width(), top + kFoot - 4, r.right - 12, top + kFoot + 16));
    m_table->place(rect(-1, -1, r.right + 1, top));
    m_play->place(box(12, top + 8, 26, 24));
    m_name->place(rect(46, top + 12, r.right - 110, top + 28));
    m_pauseAll->place(rect(r.right - 100, top + 10, r.right - 12, top + 30));
    m_less->place(box(12, top + 38, 20, 20));
    m_volume->place(box(38, top + 40, 140, 16));
    m_more->place(box(184, top + 38, 20, 20));
    m_level->place(box(212, top + 41, 66, 14));
    m_mute->place(box(284, top + 39, m_mute->width(), 18));
}


} // namespace loom::macos9
