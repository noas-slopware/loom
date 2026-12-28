#include "Zones.h"

#include "App.h"

#include "base/Strings.h"

#include <cmath>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jstr;

namespace {

const int kFoot = 66;

std::string level(const Json &o)
{
    if (!jbool(o, "hasVolume"))
        return {};
    return jbool(o, "muted") ? "Muted" : base::formatDouble(jdouble(o, "volume")) + (jstr(o, "volumeType") == "db" ? " dB" : "");
}

} // namespace

ZonesWindow::ZonesWindow(Rect where) : Window(Kind::Document, "Zones", where)
{
    minWidth = 380;
    minHeight = 180;
    m_table = add<Table>(std::vector<Column>{
        {"", 22, [](const Json &r) { return std::string(jbool(r, "current") ? "✓" : ""); }, {}, teCenter},
        {"Zone", 170, [](const Json &r) { return jstr(r, "name"); }},
        {"Playing", 180, [](const Json &r) { return jstr(r, "playing"); }},
        {"Volume", 60, [](const Json &r) { return jstr(r, "level"); }, {}, teFlushRight}});
    m_table->bold = [](const Json &r) { return !r.contains("output"); };
    m_table->open = [this](int i, bool) { App::get().backend.selectZone(jstr(m_table->rows.row(i), "zone")); };
    m_table->selectionChanged = [this] { showControls(); };
    m_play = add<BevelButton>(Glyph::Play, [this] { App::get().backend.call("playpause", Json{{"zone", jstr(m_row, "zone")}}); });
    m_name = add<Label>(kThemeSystemFont);
    m_volume = add<Slider>([this](int v) { App::get().backend.call("volume", Json{{"output", jstr(m_row, "output")}, {"value", v}, {"zone", jstr(m_row, "zone")}}); });
    m_level = add<Label>(kThemeSmallSystemFont);
    m_mute = add<CheckBox>("Mute", [this](bool) { App::get().backend.call("mute", Json{{"output", jstr(m_row, "output")}, {"zone", jstr(m_row, "zone")}}); });
    m_pauseAll = add<Button>("Pause All", [] { App::get().backend.call("pauseAllZones"); });
    m_pauseAll->help = "Pauses the music in every zone.";
    m_play->help = "Plays or pauses the music in the selected zone.";
    m_volume->help = "Sets how loud the selected zone plays.";
    m_mute->help = "Silences the selected zone. The music goes on.";
    App::get().backend.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("zones") || names.contains("currentZone"))
            refresh();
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
                     {"playing", (state == "paused" ? "Paused: " : "") + jstr(p, "title") + (artist.empty() ? "" : " - " + artist)}};
            // One output is the zone itself; a group lists its own below it.
            const bool one = outputs.is_array() && outputs.size() == 1;
            if (one)
                row["volume"] = outputs[0], row["level"] = level(outputs[0]);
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
    m_volume->range(has ? int(jdouble(volume, "min")) : 0, has ? int(jdouble(volume, "max")) : 100);
    m_volume->setValue(has ? int(std::lround(jdouble(volume, "volume"))) : 0);
    m_volume->enable(has);
    m_level->set(jstr(m_row, "level"));
    m_mute->set(jbool(volume, "muted"));
    m_mute->enable(has);
}

void ZonesWindow::layout()
{
    const Rect r = size();
    const int top = r.bottom - kFoot;
    m_table->place(rect(-1, -1, r.right + 1, top));
    m_play->place(box(12, top + 8, 26, 24));
    m_name->place(rect(46, top + 12, r.right - 110, top + 28));
    m_pauseAll->place(rect(r.right - 100, top + 10, r.right - 12, top + 30));
    m_volume->place(box(46, top + 40, 150, 16));
    m_level->place(box(202, top + 41, 50, 14));
    m_mute->place(box(258, top + 39, m_mute->width(), 18));
}


} // namespace loom::macos9
