// The system's controls as views.
#pragma once

#include "Window.h"

#include <climits>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace loom::macos9 {

class ControlView : public View {
public:
    using View::View;
    ~ControlView() override;
    ControlRef ref() const { return m_ref; }
    void enable(bool on);
    bool enabled() const { return m_enabled; }

    void placed() override;
    void paint() override
    {
        Draw1Control(m_ref);
        over();
    }
    bool drawnByWindow() const override { return true; }
    bool click(const EventRecord &e, Point p) override;

protected:
    void dispose();             // for a control that calls back while it goes
    void made(ControlRef c);   // hidden until it has a place
    virtual void pressed(ControlPartCode) {}

    ControlRef m_ref = nullptr;

private:
    bool m_enabled = true;
};

class Button : public ControlView {
public:
    Button(Window &w, const std::string &title, std::function<void()> run);
    void setTitle(const std::string &title);
    void setDefault(bool on);
    int width() const;   // that its title needs
    void setMenu(std::function<Entries()> menu);   // opens at once, instead of `run`; {}: none
    bool click(const EventRecord &e, Point p) override;
    void over() override;

protected:
    void pressed(ControlPartCode part) override;

private:
    std::string m_title;
    std::function<void()> m_run;
    std::function<Entries()> m_menu;
};

// Pictures drawn from lines, for bevel buttons.
enum class Glyph { Back, Forward, Play, Pause, Stop, Previous, Next };

// Drawn by the Appearance Manager with a glyph or a title (in any script) on it, and tracked here.
class BevelButton : public View {
public:
    BevelButton(Window &w, Glyph glyph, std::function<void()> run) : View(w), m_glyph(glyph), m_run(std::move(run)) {}
    BevelButton(Window &w, const std::string &title, std::function<void()> run) : View(w), m_title(title), m_run(std::move(run)) {}
    void setGlyph(Glyph g);
    void setTitle(const std::string &title);
    void setOn(bool on);   // stays pressed
    void enable(bool on);
    int width() const;

    void paint() override;
    bool click(const EventRecord &e, Point p) override;
    void activated(bool) override { draw(); }

private:
    Glyph m_glyph{};
    std::string m_title;
    bool m_on = false, m_enabled = true, m_down = false;
    std::function<void()> m_run;
};

class CheckBox : public ControlView {
public:
    CheckBox(Window &w, const std::string &title, std::function<void(bool)> run);
    void set(bool on);
    int width() const;

protected:
    void pressed(ControlPartCode part) override;

private:
    std::string m_title;
    bool m_on = false;
    std::function<void(bool)> m_run;
};

class PopUp : public ControlView {
public:
    PopUp(Window &w, std::function<void(int)> chosen);
    ~PopUp() override;
    void set(const std::vector<std::string> &items, int current);
    int current() const { return m_current; }
    int width() const;   // that its longest title needs
    void chosen(std::function<void(int)> fn) { m_chosen = std::move(fn); }

protected:
    void pressed(ControlPartCode part) override;

private:
    void face();
    MenuRef m_menu = nullptr;
    ScriptCode m_script = smRoman;
    std::vector<std::string> m_items;
    int m_current = -1;
    std::function<void(int)> m_chosen;
};

class Slider : public ControlView {
public:
    // `moved` while it is dragged, `set` when it is let go.
    Slider(Window &w, std::function<void(int)> set, std::function<void(int)> moved = {});
    void range(int least, int most);
    void setValue(int v);
    bool dragging() const { return m_dragging; }
    void stopAt(int v) { m_soft = v; }   // a drag from below doesn't go past it, the next one does

protected:
    void pressed(ControlPartCode part) override;
    bool click(const EventRecord &e, Point p) override;

private:
    static pascal void action(ControlRef c, ControlPartCode part);
    void hold();
    int m_least = 0, m_most = 0, m_soft = INT_MAX, m_cap = INT_MAX;
    bool m_dragging = false;
    std::function<void(int)> m_set, m_moved;
};

class ProgressBar : public ControlView {
public:
    explicit ProgressBar(Window &w);
    void setValue(double part);   // 0 to 1
};

// A line of text on the window's background.
class Label : public View {
public:
    Label(Window &w, ThemeFontID font = kThemeSystemFont, SInt16 just = teFlushLeft) : View(w), m_font(font), m_just(just) {}
    void set(const std::string &text);
    const std::string &text() const { return m_text; }
    void paint() override;

private:
    std::string m_text;
    ThemeFontID m_font;
    SInt16 m_just;
};

} // namespace loom::macos9
