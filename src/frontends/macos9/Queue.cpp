#include "Queue.h"

#include "App.h"

#include <format>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;

namespace {

const int kHead = 34, kFoot = 40;

std::string clock(int s) { return s >= 3600 ? std::format("{}:{:02}:{:02}", s / 3600, s / 60 % 60, s % 60) : std::format("{}:{:02}", s / 60, s % 60); }

std::string trackTitle(const Json &r)
{
    std::string t = jstr(r, "title");
    if (const int parts = jint(r, "partCount"); parts > 1)
        t += jint(r, "currentPart") ? std::format(" (Part {} of {})", jint(r, "currentPart"), parts) : std::format(" ({} parts)", parts);
    if (jget(r, "available").is_boolean() && !jbool(r, "available"))
        t += " (Unavailable)";
    else if (jbool(r, "corrupt"))
        t += " (Corrupt)";
    return t;
}

} // namespace

QueueWindow::QueueWindow(Rect where) : Window(Kind::Document, "Queue", where)
{
    minWidth = 340;
    minHeight = 180;
    m_head = add<Label>(kThemeSmallSystemFont);
    m_clear = add<Button>("Clear", [] { App::get().backend.call("clearQueueAuto"); });
    m_table = add<Table>(std::vector<Column>{
        {"", 24, [](const Json &r) { return std::string(jstr(r, "kind") == "now" ? "▶" : ""); }, {}, teCenter},
        {"Track", 190, trackTitle},
        {"Time", 46, [](const Json &r) { return jint(r, "length") > 0 ? clock(jint(r, "length")) : std::string(); }, {}, teFlushRight},
        {"Artist", 140, [](const Json &r) { return jstr(r, "artist"); }}});
    m_table->bold = [](const Json &r) { return jstr(r, "kind") == "now"; };
    m_table->dimmed = [](const Json &r) { return jstr(r, "kind") == "played" || jstr(r, "kind") == "skipped"; };
    m_table->open = [this](int i, bool) { App::get().backend.call("queueFrom", Json{{"id", jstr(m_table->rows.row(i), "id")}}); };
    m_table->menu = [this](Point p) { App::get().item.contextual(chosen(), p); };
    m_table->rows.setModel("queue");
    m_table->rows.reset.connect(m_life, [this] {
        m_current = -1;
        refresh();
    });
    m_radio = add<CheckBox>("Roon Radio", [](bool on) { App::get().backend.call("radio", Json{{"on", on}, {"zone", jstr(App::get().zone(), "id")}}); });
    m_radioText = add<Label>(kThemeSmallSystemFont);
    App::get().backend.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("queueInfo") || names.contains("radioInfo") || names.contains("currentZone") || names.contains("zones"))
            refresh();
    });
    refresh();
    focus(m_table);
}

void QueueWindow::refresh()
{
    const Backend &b = App::get().backend;
    const Json &q = b.prop("queueInfo"), &r = b.prop("radioInfo");
    const int left = jint(q, "trackCountRemaining");
    m_head->set(!left ? "Nothing queued" : std::format("{} {} remaining ({})", left, left == 1 ? "track" : "tracks", clock(int(jdouble(q, "lengthSecondsRemaining")))));
    const std::string clear = jstr(q, "clearLabel");
    m_clear->enable(!clear.empty());
    if (!clear.empty())
        m_clear->setTitle(clear);
    m_radio->set(jbool(r, "auto") || jbool(r, "running"));
    m_radio->enable(!jbool(r, "paused") && !App::get().zone().empty());
    const std::string seed = jstr(r, "seed");
    m_radioText->set(jbool(r, "paused") ? "Paused when loop is on" : jbool(r, "running") && !seed.empty() ? "Music similar to " + seed : "Automatically pick music based on your queue");
    // The row that plays stays in sight when the music moves on.
    if (const int now = q.contains("currentIndex") ? jint(q, "currentIndex") : -1; now != m_current && now < m_table->rows.count()) {
        m_current = now;
        if (now >= 0)
            m_table->reveal(now);
    }
    setTitle(App::get().zone().empty() ? "Queue" : "Queue: " + jstr(App::get().zone(), "name"));
}

void QueueWindow::layout()
{
    const Rect r = size();
    m_clear->place(rect(r.right - 122, 7, r.right - 12, 27));
    m_head->place(rect(12, 10, r.right - 130, 26));
    m_table->place(rect(-1, kHead, r.right + 1, r.bottom - kFoot));
    m_radio->place(box(12, r.bottom - 29, m_radio->width(), 18));
    m_radioText->place(rect(20 + m_radio->width(), r.bottom - 27, r.right - 20, r.bottom - 11));
}

void QueueWindow::background()
{
    Window::background();
    const Rect head = rect(-1, -1, size().right + 1, kHead);
    DrawThemeWindowHeader(&head, active() ? kThemeStateActive : kThemeStateInactive);
}

Chosen QueueWindow::chosen() const
{
    Chosen c;
    for (int i : m_table->selection())
        if (const std::string id = jstr(m_table->rows.row(i), "id"); !id.empty())
            c.oids.push_back(id);
    if (!c.oids.empty()) {
        c.kind = "queue";
        c.hint = Json{{"context", "queue"}, {"queueItem", true}};
    }
    return c;
}

void QueueWindow::run(Command)
{
    for (int i : m_table->selection())
        App::get().backend.call("itemAction", Json{{"kind", "queue"}, {"oid", jstr(m_table->rows.row(i), "id")}, {"action", "remove"}, {"args", Json::object()}});
}

} // namespace loom::macos9
