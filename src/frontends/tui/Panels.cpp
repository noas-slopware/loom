// Panels: the generic page the TUI uses for settings, pickers, dialogs and editors (rows rebuilt from
// the live props every frame), plus the one-line prompt and word wrapping.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jstr;
using client2::displayWidth;
using client2::sanitize;

PRow pHead(std::string t)
{
    PRow r;
    r.kind = PRow::Head;
    r.text = std::move(t);
    return r;
}

PRow pText(std::string t, bool dim)
{
    PRow r;
    r.text = std::move(t);
    r.dim = dim;
    return r;
}

PRow pItem(std::string t, std::string right, std::function<void()> act, std::function<void()> alt)
{
    PRow r;
    r.kind = PRow::Item;
    r.text = std::move(t);
    r.right = std::move(right);
    r.act = std::move(act);
    r.alt = std::move(alt);
    return r;
}

PRow pToggle(std::string t, bool on, std::function<void()> act)
{
    PRow r;
    r.kind = PRow::Toggle;
    r.text = std::move(t);
    r.on = on;
    r.act = std::move(act);
    return r;
}

PRow pField(std::string label, std::string value, std::function<void()> act)
{
    PRow r;
    r.kind = PRow::Field;
    r.text = std::move(label);
    r.right = std::move(value);
    r.act = std::move(act);
    return r;
}

std::vector<std::string> App::wrap(const std::string &text, int width) const
{
    std::vector<std::string> out;
    width = std::max(8, width);
    for (const std::string &para : base::split(sanitize(text), '\n')) {
        std::string line;
        for (const std::string &word : base::split(para, ' ')) {
            if (word.empty())
                continue;
            if (!line.empty() && displayWidth(line) + 1 + displayWidth(word) > width) {
                out.push_back(line);
                line.clear();
            }
            line += (line.empty() ? "" : " ") + word;
            if (displayWidth(line) > width)
                line = client2::truncateCols(line, width);
        }
        out.push_back(line);
    }
    return out;
}

void App::addWrapped(std::vector<PRow> &rows, const std::string &text, bool dim, int indent) const
{
    for (const std::string &l : wrap(text, m_screen.cols() - 6 - indent))
        rows.push_back(pText(std::string(size_t(indent), ' ') + l, dim));
}

void App::pushPanel(const std::string &title, std::function<void(std::vector<PRow> &)> build, const std::string &hint,
                    std::function<void()> onClose, std::function<bool(const InputEvent &, Panel &)> onKey)
{
    auto p = std::make_unique<Panel>();
    p->title = title;
    p->build = std::move(build);
    p->hint = hint;
    p->onClose = std::move(onClose);
    p->onKey = std::move(onKey);
    m_panels.push_back(std::move(p));
    scheduleRender();
}

void App::popPanel()
{
    if (m_panels.empty())
        return;
    auto close = std::move(m_panels.back()->onClose);
    m_panels.pop_back();
    if (close)
        close();
    scheduleRender();
}

void App::closePanels()
{
    while (!m_panels.empty())
        popPanel();
}

static bool selectable(const PRow &r) { return (r.kind == PRow::Item || r.kind == PRow::Toggle || r.kind == PRow::Field) && r.enabled; }

int App::panelPictureCols(const Panel &p, int rows) const
{
    if (p.picture.empty() || m_screen.cols() < 76)
        return 0;
    return std::min(m_screen.cols() * 2 / 5, coverCols(std::clamp(rows - 9, 4, 18))) + 2;
}

void App::drawPanel(const Rect &r)
{
    Panel &p = *m_panels.back();
    p.rows.clear();
    p.build(p.rows);
    const Style dim = Style{}.withFg(m_theme.dim);
    const int side = panelPictureCols(p, m_screen.rows());
    const int W = r.w - side;
    if (side) {
        const int cw = m_caps.cellW > 0 ? m_caps.cellW : 8, ch = m_caps.cellH > 0 ? m_caps.cellH : 16;
        drawCover({W, r.y + 1, side - 2, std::min(r.h - 3, std::max(1, (side - 2) * cw / ch))}, p.picture, 512);
    }
    m_screen.text(2, r.y, p.title, Style{}.withFg(m_theme.accent).with(AttrBold), W - 4);
    const std::string back = "Esc: back";
    if (displayWidth(p.title) + displayWidth(back) + 6 < W && !((m_arcSetup || m_setup) && m_panels.size() == 1))
        m_screen.text(W - displayWidth(back) - 2, r.y, back, dim);
    const Rect list{0, r.y + 1, W, r.h - 2};
    const int n = int(p.rows.size());
    ListState &st = p.st;
    bool anySel = false;
    for (const auto &rw : p.rows)
        anySel = anySel || selectable(rw);
    p.scrollOnly = !anySel;
    if (!anySel && n)
        st.sel = std::clamp(st.top, 0, n - 1);   // a page of text: the keys move the top line
    // Keep the selection on a selectable row.
    if (n && anySel) {
        st.sel = std::clamp(st.sel, 0, n - 1);
        if (!selectable(p.rows[size_t(st.sel)])) {
            int i = st.sel;
            while (i < n && !selectable(p.rows[size_t(i)]))
                ++i;
            if (i == n) {
                i = st.sel;
                while (i >= 0 && !selectable(p.rows[size_t(i)]))
                    --i;
            }
            if (i >= 0 && i < n)
                st.sel = i;
        }
    }
    st.clamp(n, list.h);
    // Show headers above the selection too when scrolling up.
    if (st.top > 0 && st.top == st.sel && p.rows[size_t(st.top - 1)].kind == PRow::Head)
        st.top--;
    scrollTarget(list, st, n);
    for (int i = 0; i < list.h && st.top + i < n; ++i) {
        const int idx = st.top + i;
        PRow &row = p.rows[size_t(idx)];
        const int y = list.y + i;
        const bool sel = idx == st.sel && selectable(row);
        const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        if (row.kind == PRow::Head) {
            m_screen.text(2, y, row.text, Style{}.withFg(m_theme.accent).with(AttrBold), W - 4);
            continue;
        }
        if (row.kind == PRow::Text) {
            m_screen.text(3, y, row.text, row.err ? Style{}.withFg(m_theme.red) : row.dim ? dim : Style{}, W - 5);
            continue;
        }
        listRow({0, y, W, 1}, sel, st, idx, [act = row.act] {
            if (act)
                act();
        }, [alt = row.alt] {
            if (alt)
                alt();
        });
        int x = 3;
        const Style tone = !row.enabled ? base.withFg(m_theme.dim) : row.err ? base.withFg(m_theme.red) : sel ? base.with(AttrBold) : base;
        if (row.kind == PRow::Toggle) {
            m_screen.text(x, y, row.on ? "[x] " : "[ ] ", base.withFg(row.on ? m_theme.accent : m_theme.dim));
            x += 4;
        }
        if (row.kind == PRow::Field) {
            const int lw = std::min(W / 2, displayWidth(row.text) + 2);

            m_screen.text(x, y, row.text, tone, lw);
            m_screen.text(x + lw, y, row.right, base.withFg(m_theme.accent), W - x - lw - 2);
            continue;
        }
        const int rw = displayWidth(row.right);
        const int used = m_screen.text(x, y, row.text, tone, W - x - 2 - (rw ? rw + 2 : 0));
        (void)used;
        if (rw)
            m_screen.text(W - rw - 2, y, row.right, base.withFg(m_theme.dim));
    }
    if (n > list.h)
        m_screen.text(W - 1, list.y + (list.h - 1) * st.top / std::max(1, n - list.h), "┃", dim);
    std::string hint = p.hint.empty() ? "j/k move  Enter / Space choose  M menu  Esc back" : p.hint;
    m_screen.text(2, r.y + r.h - 1, hint, dim, r.w - 4);
}

bool App::handlePanel(const InputEvent &e)
{
    Panel &p = *m_panels.back();
    const int k = e.key;
    const bool ctrl = e.mods & ModCtrl;
    if (p.onKey && p.onKey(e, p))
        return true;
    const int n = int(p.rows.size());
    auto move = [&](int dir, int count) {
        int i = p.st.sel;
        for (int c = 0; c < count; ++c) {
            int j = i + dir;
            while (j >= 0 && j < n && !selectable(p.rows[size_t(j)]))
                j += dir;
            if (j < 0 || j >= n)
                break;
            i = j;
        }
        p.st.sel = i;
    };
    const int page = std::max(1, m_screen.rows() - 10);
    auto scroll = [&](int d) { p.st.top = std::max(0, p.st.top + d); };
    if (k == KeyEscape || k == KeyBackspace || k == 'q' || k == KeyLeft || k == 'h') {
        popPanel();
    } else if (k == KeyDown || k == 'j') {
        p.scrollOnly ? scroll(1) : move(1, 1);
    } else if (k == KeyUp || k == 'k') {
        p.scrollOnly ? scroll(-1) : move(-1, 1);
    } else if (k == KeyPageDown || (ctrl && k == 'd')) {
        p.scrollOnly ? scroll(page) : move(1, page);
    } else if (k == KeyPageUp || (ctrl && k == 'u')) {
        p.scrollOnly ? scroll(-page) : move(-1, page);
    } else if (k == 'g' || k == KeyHome) {
        p.st.sel = 0;
        move(1, 0);
        if (n && !selectable(p.rows[0]))
            move(1, 1);
    } else if (k == 'G' || k == KeyEnd) {
        p.st.sel = n - 1;
        if (n && !selectable(p.rows[size_t(n - 1)]))
            move(-1, 1);
    } else if (p.st.sel >= 0 && p.st.sel < n && ((k == KeyEnter || k == KeyRight || k == 'l') || (k == ' ' && p.rows[size_t(p.st.sel)].kind == PRow::Toggle))) {
        const PRow &r = p.rows[size_t(p.st.sel)];
        if (selectable(r) && r.act) {
            auto fn = r.act;
            fn();
        }
    } else if ((k == 'M' || k == '.') && p.st.sel >= 0 && p.st.sel < n && p.rows[size_t(p.st.sel)].alt && !(k == '.')) {
        auto fn = p.rows[size_t(p.st.sel)].alt;
        fn();
    } else {
        return false;
    }
    return true;
}

// OSC 52: the terminal puts the text on the clipboard (most do; tmux needs set-clipboard on).
void App::copyText(const std::string &text)
{
    static const char *tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string b;
    size_t i = 0;
    for (; i + 2 < text.size(); i += 3) {
        const unsigned v = (uint8_t(text[i]) << 16) | (uint8_t(text[i + 1]) << 8) | uint8_t(text[i + 2]);
        b += tbl[v >> 18 & 63];
        b += tbl[v >> 12 & 63];
        b += tbl[v >> 6 & 63];
        b += tbl[v & 63];
    }
    if (i + 1 == text.size()) {
        const unsigned v = uint8_t(text[i]) << 16;
        b += tbl[v >> 18 & 63];
        b += tbl[v >> 12 & 63];
        b += "==";
    } else if (i + 2 == text.size()) {
        const unsigned v = (uint8_t(text[i]) << 16) | (uint8_t(text[i + 1]) << 8);
        b += tbl[v >> 18 & 63];
        b += tbl[v >> 12 & 63];
        b += tbl[v >> 6 & 63];
        b += '=';
    }
    Term::write("\x1b]52;c;" + b + "\x07");
}

// --- one-line prompt ---------------------------------------------------------------------------------------

void App::openPrompt(const std::string &title, const std::string &initial, std::function<void(const std::string &)> submit, bool secret)
{
    m_prompt.secret = secret;
    m_prompt.active = true;
    m_prompt.title = title;
    m_prompt.text = initial;
    m_prompt.submit = std::move(submit);
    scheduleRender();
}

void App::drawPrompt()
{
    const int W = m_screen.cols(), H = m_screen.rows();
    const int w = std::min(W - 2, std::max(40, displayWidth(m_prompt.title) + 6));
    const Rect box{(W - w) / 2, std::max(1, H / 2 - 2), w, 4};
    m_images->addOccluder(box);
    m_screen.fill(box, Style{});
    m_screen.box(box, Style{}.withFg(m_theme.rule));
    m_screen.text(box.x + 2, box.y, " " + m_prompt.title + " ", Style{}.with(AttrBold), w - 4);
    const std::string shown = client2::truncateCols(m_prompt.secret ? std::string(size_t(client2::displayWidth(m_prompt.text)), '*') : m_prompt.text, w - 6);
    const int used = m_screen.text(box.x + 2, box.y + 1, shown, Style{});
    m_screen.text(box.x + 2 + used, box.y + 1, "▏", Style{}.withFg(m_theme.accent));
    m_screen.text(box.x + 2, box.y + 2, "Enter: OK   Esc: cancel", Style{}.withFg(m_theme.dim), w - 4);
}

} // namespace loom::tui
