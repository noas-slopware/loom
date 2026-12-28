#include "RadioNotice.h"

#include "App.h"
#include "Controls.h"
#include "Images.h"
#include "Queue.h"

#include <cmath>
#include <format>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jstr;

namespace {
const int kWidth = 320, kHeight = 112;
const int kShow = 30, kAsk = 60;   // seconds before the end

Rect corner()
{
    BitMap screen;
    GetQDGlobalsScreenBits(&screen);
    return box(screen.bounds.right - kWidth - 16, screen.bounds.bottom - kHeight - 40, kWidth, kHeight);
}

std::string titleOf(const Json &item) { return jstr(item, "workTitle").empty() ? jstr(item, "title") : jstr(item, "workTitle"); }
} // namespace

class RadioNoticeWindow : public Window {
public:
    explicit RadioNoticeWindow(std::function<void()> dismiss) : Window(Kind::Utility, "Roon Radio", corner()), m_dismiss(std::move(dismiss))
    {
        m_cover = add<PictureView>("", 48);
        m_when = add<Label>(kThemeSmallSystemFont);
        m_title = add<Label>(kThemeSmallEmphasizedSystemFont);
        m_artist = add<Label>(kThemeSmallSystemFont);
        m_add = add<Button>("Add to Queue", [this] {
            App::get().backend.call("radioAddToQueue", Json{{"id", jget(m_item, "id")}});
            App::get().message("Added to the queue: " + titleOf(m_item));
        });
        m_other = add<Button>("Pick Another", [this] {
            const Json item = m_item;   // the next one may come before the question is asked
            App::get().backend.call("radioPickAnother", Json{{"id", jget(item, "id")}});
            if (jbool(App::get().backend.prop("radioInfo"), "supportsFeedback"))
                askWhy(jstr(item, "id"), titleOf(item));
        });
        m_never = add<CheckBox>("Don’t show this again", [this](bool) {
            App::get().backend.call("setSetting", Json{{"key", "prefs.radioNotifications"}, {"value", false}});
            m_dismiss();
        });
    }

    void set(const Json &item, int seconds)
    {
        m_item = item;
        m_cover->set(jstr(item, "image"));
        m_when->set(std::format("Coming up in {} {}:", seconds, seconds == 1 ? "second" : "seconds"));
        m_title->set(titleOf(item));
        m_artist->set(jstr(item, "artist"));
        if (!IsWindowVisible(ref())) {
            m_never->set(false);
            layout();
            ShowWindow(ref());
        }
    }

    void layout() override
    {
        const Rect r = size();
        m_cover->place(box(12, 8, 48, 48));
        m_when->place(rect(68, 8, r.right - 12, 22));
        m_title->place(rect(68, 24, r.right - 12, 38));
        m_artist->place(rect(68, 40, r.right - 12, 54));
        m_other->place(rect(r.right - 12 - m_other->width(), 60, r.right - 12, 80));
        m_add->place(rect(m_other->frame.left - 12 - m_add->width(), 60, m_other->frame.left - 12, 80));
        m_never->place(box(12, 88, m_never->width(), 18));
    }

    bool closing() override
    {
        m_dismiss();
        return false;
    }

private:
    std::function<void()> m_dismiss;
    Json m_item;
    PictureView *m_cover;
    Label *m_when, *m_title, *m_artist;
    Button *m_add, *m_other;
    CheckBox *m_never;
};

RadioNotice::RadioNotice()
{
    Backend &b = Backend::get();
    b.state.positionChanged.connect(m_life, [this] { check(); });   // comes only while music plays
    b.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("radioRecommendation") || names.contains("radioInfo") || names.contains("queueInfo") || names.contains("prefs") || names.contains("currentZone") || names.contains("zones"))
            check();
    });
}

RadioNotice::~RadioNotice() = default;

void RadioNotice::check()
{
    const Backend &b = Backend::get();
    const Json &radio = b.prop("radioInfo"), &queue = b.prop("queueInfo"), &prefs = b.prop("prefs"), &next = b.prop("radioRecommendation");
    int left = 0;
    if (jbool(radio, "auto") && (!prefs.contains("radioNotifications") || jbool(prefs, "radioNotifications")))
        if (const Json zone = b.state.currentZone(); jstr(zone, "state") == "playing" && jstr(zone, "mode") != "Channel" && (jstr(zone, "loop").empty() || jstr(zone, "loop") == "disabled"))
            left = int(std::lround(jdouble(queue, "lengthSecondsRemaining") - b.state.position()));
    // The Core makes suggestions only for someone who looks.
    if (const bool ask = left > 0 && left <= kAsk; ask != m_asked) {
        m_asked = ask;
        wantSuggestions(ask);
    }
    const bool due = left > 0 && left <= kShow;
    if (!due)
        m_dismissed = false;
    const Json &item = jget(next, "item");
    if (due && !m_dismissed && item.is_object() && !item.empty() && !jbool(next, "loading")) {
        if (!m_window)
            m_window = std::make_unique<RadioNoticeWindow>([this] {
                m_dismissed = true;
                HideWindow(m_window->ref());
            });
        m_window->set(item, left);
    } else if (m_window && IsWindowVisible(m_window->ref())) {
        HideWindow(m_window->ref());
    }
}

} // namespace loom::macos9
