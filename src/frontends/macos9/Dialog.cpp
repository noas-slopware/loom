#include "Dialog.h"

#include "App.h"
#include "Text.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::macos9 {

namespace {

const int kEdge = 14, kButton = 20;

Rect middle(int width, int height)
{
    BitMap screen;
    GetQDGlobalsScreenBits(&screen);
    const Rect &s = screen.bounds;
    return box((widthOf(s) - width) / 2, GetMBarHeight() + 22 + (heightOf(s) - GetMBarHeight() - height) / 4, width, height);
}

// The system's caution or note picture.
class Sign : public View {
public:
    Sign(Window &w, OSType which) : View(w) { GetIconRef(kOnSystemDisk, kSystemIconsCreator, which, &m_icon); }
    ~Sign() override
    {
        if (m_icon)
            ReleaseIconRef(m_icon);
    }
    void paint() override
    {
        if (m_icon)
            PlotIconRef(&frame, kAlignNone, kTransformNone, kIconServicesNormalUsageFlag, m_icon);
    }

private:
    IconRef m_icon = nullptr;
};

} // namespace

Dialog::Dialog(const std::string &title, int width, int height) : Window(Kind::Modal, title, middle(width, height)) {}

void Dialog::button(const std::string &title, std::function<bool()> run)
{
    const size_t i = m_choices.size();
    auto *b = add<Button>(title, [this, i] { press(i); });
    if (!i)
        b->setDefault(true);
    m_choices.push_back({b, std::move(run), false, title});
}

void Dialog::cancelButton(const std::string &title, std::function<void()> run)
{
    m_cancel = int(m_choices.size());
    button(title, [this, run = std::move(run)] {
        if (mayCancel && !mayCancel())
            return false;
        if (run)
            run();
        return true;
    });
}

void Dialog::sideButton(const std::string &title, std::function<bool()> run)
{
    button(title, std::move(run));
    m_choices.back().side = true;
}

void Dialog::needs(Table *list)
{
    const bool first = std::none_of(m_choices.begin(), m_choices.end(), [&](const Choice &c) { return c.needs == list; });
    m_choices.back().needs = list;
    const auto look = [this, list] {
        for (const Choice &c : m_choices)
            if (c.needs == list)
                c.button->enable(list->selected() > 0);
    };
    look();
    if (first)
        list->selectionChanged = [look, before = list->selectionChanged] {
            if (before)
                before();
            look();
        };
}

void Dialog::watch(std::set<std::string> props, std::function<void()> changed)
{
    watch([props = std::move(props)](const std::set<std::string> &names) { return std::any_of(props.begin(), props.end(), [&](const std::string &p) { return names.contains(p); }); }, std::move(changed));
}

void Dialog::watch(std::function<bool(const std::set<std::string> &)> which, std::function<void()> changed)
{
    Backend::get().changed.connect(m_watch, [which = std::move(which), changed = std::move(changed)](const std::set<std::string> &names) {
        if (which(names))
            changed();
    });
}

void Dialog::enable(const std::string &title, bool on)
{
    for (const Choice &c : m_choices)
        if (c.title == title)
            c.button->enable(on);
}

void Dialog::enableDefault(bool on)
{
    if (!m_choices.empty())
        m_choices[0].button->enable(on);
}

void Dialog::press(size_t i)
{
    if (beforePress && (int(i) != m_cancel || mayCancel))   // what is still being typed is a change, too
        beforePress();
    if (i < m_choices.size() && m_choices[i].button->enabled())
        if (const auto run = m_choices[i].run; !run || run())
            App::get().close(this);
}

void Dialog::cancel()
{
    if (m_cancel >= 0)
        press(size_t(m_cancel));
    else if (std::count_if(m_choices.begin(), m_choices.end(), [](const Choice &c) { return !c.side; }) == 1)   // only "Done" or "OK"
        press(0);
}

bool Dialog::otherKey(char c)
{
    if (c == kReturnCharCode || c == kEnterCharCode)
        press(0);
    else if (c == kEscapeCharCode)
        cancel();
    return true;   // nothing goes on to the windows behind
}

void Dialog::layout()
{
    Rect all = size();
    // As wide as its buttons need.
    int need = 2 * kEdge - 12;
    for (const Choice &c : m_choices)
        need += std::max(58, c.button->width()) + 12;
    if (need > all.right) {
        Rect now;
        GetWindowBounds(ref(), kWindowContentRgn, &now);
        MoveWindow(ref(), short(std::max(8, now.left - (need - all.right) / 2)), now.top, false);
        SizeWindow(ref(), short(need), all.bottom, true);
        all = size();
        InvalWindowRect(ref(), &all);
    }
    int right = all.right - kEdge, left = kEdge;
    const int top = all.bottom - kEdge - kButton;
    for (const Choice &c : m_choices) {
        const int w = std::max(58, c.button->width());
        c.button->place(c.side ? box(left, top, w, kButton) : box(right - w, top, w, kButton));
        (c.side ? left : right) += c.side ? w + 12 : -(w + 12);
    }
    if (arrange)
        arrange(rect(kEdge, kEdge, all.right - kEdge, m_choices.empty() ? all.bottom - kEdge : top - 14));
}

void Dialog::background()
{
    Window::background();
    for (const View *v : framed)
        if (v->shown())
            DrawThemeListBoxFrame(&v->frame, active() ? kThemeStateActive : kThemeStateInactive);
}

// ---- check boxes

void CheckList::set(std::vector<Line> lines)
{
    if (lines == m_lines && (empty == m_said || !lines.empty()))
        return;
    m_said = empty;
    // The keyboard stays at its line when that went elsewhere, to the nearest one of the same name.
    if (m_at >= 0 && m_at < int(m_lines.size())) {
        const Line &was = m_lines[size_t(m_at)];
        int to = -1;
        for (int i = 0; i < int(lines.size()); ++i)
            if (lines[size_t(i)].text == was.text && lines[size_t(i)].depth == was.depth && (to < 0 || std::abs(i - m_at) < std::abs(to - m_at)))
                to = i;
        if (to >= 0)
            m_at = to;
    }
    m_lines = std::move(lines);
    m_folds = std::any_of(m_lines.begin(), m_lines.end(), [](const Line &l) { return l.fold >= 0; });
    m_at = std::clamp(m_at, 0, std::max(0, int(m_lines.size()) - 1));
    contentChanged();
}

void CheckList::setCurrent(int i)
{
    if (i == m_at)
        return;
    m_at = i;
    redraw();
}

void CheckList::paintContent(const Rect &r, int top, int bottom)
{
    const bool active = window.active();
    if (m_lines.empty())
        drawText(empty, rect(r.left + 8, r.top + 6, r.right - 8, r.top + 22), kThemeViewsFont);
    for (int i = std::max(0, (top - 2) / 18); i < int(m_lines.size()) && 2 + i * 18 < bottom; ++i) {
        const Line &l = m_lines[size_t(i)];
        const int y = r.top + 2 + i * 18, in = indent(l);
        const Rect b = box(r.left + 6 + in, y + 2, 14, 14);
        if (picked && i == m_at) {
            const Rect all = rect(r.left, y, r.right, y + 18);
            RGBColor c;
            LMGetHiliteRGB(&c);
            if (!active)
                c = {0xDDDD, 0xDDDD, 0xDDDD};
            RGBBackColor(&c);
            EraseRect(&all);
        }
        const ThemeButtonDrawInfo info = {ThemeDrawState(active && l.enabled ? kThemeStateActive : kThemeStateInactive),
                                          ThemeButtonValue(l.state == 1 ? kThemeButtonOn : l.state == 2 ? kThemeButtonMixed : kThemeButtonOff), kThemeAdornmentNone};
        if (l.fold >= 0) {
            const Rect t = box(r.left + in - 10, y + 3, 12, 12);
            const ThemeButtonDrawInfo triangle = {ThemeDrawState(active ? kThemeStateActive : kThemeStateInactive), ThemeButtonValue(l.fold ? kThemeDisclosureDown : kThemeDisclosureRight), kThemeAdornmentNone};
            DrawThemeButton(&t, kThemeDisclosureButton, &triangle, nullptr, nullptr, nullptr, 0);
        }
        if (l.state >= 0)
            DrawThemeButton(&b, kThemeCheckBox, &info, nullptr, nullptr, nullptr, 0);
        const int note = l.note.empty() ? 0 : widthOf(r) / 3;
        if (!l.enabled && !picked) {
            const RGBColor grey = {0x7777, 0x7777, 0x7777};
            RGBForeColor(&grey);
        }
        drawText(l.text, rect(r.left + in + (l.state < 0 ? 8 : 26), y, r.right - 8 - note, y + 18), kThemeViewsFont);
        if (note)
            drawText(l.note, rect(r.right - note, y, r.right - 6, y + 18), kThemeViewsFont, teFlushRight);
        ForeColor(blackColor);
        BackColor(whiteColor);
        if (!picked && i == m_at && window.focus() == this && active) {
            const Rect f = rect(r.left + in + 23, y + 1, r.right - 5, y + 17);
            Pattern grey;
            PenPat(GetQDGlobalsGray(&grey));
            FrameRect(&f);
            PenNormal();
        }
    }
}

bool CheckList::clickContent(const EventRecord &, Point p)
{
    const int i = (p.v - 2) / 18;
    if (p.v < 2 || i >= int(m_lines.size()))
        return true;
    m_at = i;
    redraw();
    const Line &l = m_lines[size_t(i)];
    if (l.fold >= 0 && p.h < indent(l) + 4) {
        if (fold)
            fold(i);
        return true;
    }
    if (picked && (p.h > 23 || m_lines[size_t(i)].state < 0))
        picked(i);
    else if (m_lines[size_t(i)].enabled && toggle)
        toggle(i);
    return true;
}

bool CheckList::key(const EventRecord &e, char c)
{
    if (c == ' ' && m_at < int(m_lines.size())) {
        if (m_lines[size_t(m_at)].enabled && toggle)
            toggle(m_at);
        return true;
    }
    if ((c == kLeftArrowCharCode || c == kRightArrowCharCode) && m_at < int(m_lines.size()) && fold) {
        if (m_lines[size_t(m_at)].fold == (c == kLeftArrowCharCode ? 1 : 0))
            fold(m_at);
        return true;
    }
    if (c == kUpArrowCharCode || c == kDownArrowCharCode) {
        m_at = std::clamp(m_at + (c == kUpArrowCharCode ? -1 : 1), 0, std::max(0, int(m_lines.size()) - 1));
        reveal(m_at * 18, m_at * 18 + 22);
        redraw();
        if (picked)
            picked(m_at);
        return true;
    }
    return Scroller::key(e, c);
}

// ---- questions

void ask(const std::string &question, const std::string &more, std::vector<Answer> answers, bool caution)
{
    const int width = 380, text = width - 2 * kEdge - 46;
    auto d = std::make_unique<Dialog>("", width, 120);
    auto *sign = d->add<Sign>(OSType(caution ? kAlertCautionIcon : kAlertNoteIcon));
    auto *a = d->add<Paragraph>(question);
    auto *b = d->add<Paragraph>(more);
    const int first = a->fit(text), second = more.empty() ? 0 : b->fit(text);
    const bool named = std::any_of(answers.begin(), answers.end(), [](const Answer &x) { return x.title == "Cancel"; });
    for (size_t i = 0; i < answers.size(); ++i) {
        const auto run = answers[i].run;
        if (named ? answers[i].title == "Cancel" : i + 1 == answers.size())
            d->cancelButton(answers[i].title, run);
        else
            d->button(answers[i].title, [run] {
                if (run)
                    run();
                return true;
            });
    }
    d->arrange = [=](Rect r) {
        sign->place(box(r.left, r.top, 32, 32));
        a->place(box(r.left + 46, r.top, text, first));
        b->place(box(r.left + 46, r.top + first + 8, text, second));
    };
    SizeWindow(d->ref(), short(width), short(std::max(32, first + (second ? second + 8 : 0)) + 2 * kEdge + 14 + kButton), true);
    App::get().show(std::move(d));
}

void askLongText(const std::string &title, const std::string &value, const std::string &ok, std::function<void(const std::string &)> then)
{
    auto d = std::make_unique<Dialog>(title, 440, 260);
    Dialog *raw = d.get();
    auto *f = raw->add<TextField>(true);
    f->set(value);
    raw->button(ok, [f, then] {
        then(f->text());
        return true;
    });
    raw->cancelButton();
    raw->mayCancel = [raw, f, was = f->text()] {
        if (f->text() == was)
            return true;
        ask("Are you sure you want to leave without saving your changes?", "", {{"Don't Leave"}, {"Leave", [raw, f, was] {
                                                                                     f->set(was);
                                                                                     raw->cancel();
                                                                                 }}});
        return false;
    };
    raw->arrange = [f](Rect r) { f->place(r); };
    App::get().show(std::move(d));
    raw->focus(f);
}

void askText(const std::string &title, const std::string &label, const std::string &value, const std::string &ok, std::function<void(const std::string &)> then)
{
    auto d = std::make_unique<Dialog>(title, 340, 108);
    auto *l = d->add<Label>();
    l->set(label);
    auto *f = d->add<TextField>();
    f->set(value);
    Dialog *raw = d.get();
    raw->button(ok, [f, then] {
        const std::string t = base::trimmed(f->text());
        if (t.empty())
            return false;
        then(t);
        return true;
    });
    raw->cancelButton();
    f->changed = [raw, f] { raw->enableDefault(!base::trimmed(f->text()).empty()); };
    raw->enableDefault(!base::trimmed(value).empty());
    raw->arrange = [=](Rect r) {
        l->place(rect(r.left, r.top, r.right, r.top + 16));
        f->place(rect(r.left, r.top + 21, r.right, r.top + 43));
    };
    App::get().show(std::move(d));
    raw->focus(f);
    f->selectAll();
}

} // namespace loom::macos9
