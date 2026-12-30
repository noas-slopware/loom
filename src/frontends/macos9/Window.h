// A window and the views in it. A view draws itself, takes clicks and keys, and does the commands it knows.
#pragma once

#include "Backend.h"
#include "ItemMenu.h"
#include "Menu.h"
#include "Ui.h"

#include <memory>
#include <string>
#include <vector>

namespace loom::macos9 {

class Window;

struct Dragged;   // Drag.h

class View {
public:
    explicit View(Window &w) : window(w) {}
    virtual ~View() = default;
    View(const View &) = delete;
    View &operator=(const View &) = delete;

    void place(const Rect &r);
    void show(bool on);
    bool shown() const { return m_shown; }
    void redraw();   // at the next update event
    void draw();     // now

    // With the window's port set and clipped to `frame`.
    virtual void paint() {}
    virtual void over() {}   // on top of a control, after the Control Manager drew it
    virtual void placed() {}
    virtual void pressed(Point) {}   // a click on it is coming, and the focus with it
    virtual bool click(const EventRecord &, Point) { return false; }
    virtual void contextual(const EventRecord &, Point) {}
    virtual bool key(const EventRecord &, char) { return false; }
    virtual bool takesFocus() const { return false; }
    virtual void focused(bool) {}
    virtual void activated(bool) {}
    virtual bool drawnByWindow() const { return false; }   // a control: the Control Manager draws it in updates
    virtual bool can(Command) const { return false; }
    virtual void run(Command) {}
    // For something dragged over this view: which part of it takes it, -1 for none, and that part's box in the window.
    virtual int dropAt(const Dragged &, Point) { return -1; }
    virtual Rect dropBox(int) const { return frame; }
    virtual void dropped(const Dragged &, int) {}

    Window &window;
    Rect frame{};
    std::string help;   // for Balloon Help

private:
    bool m_shown = true;
};

class Window {
public:
    enum class Kind { Document, Fixed, Utility, Modal };
    // `where`: the content on the screen; moved and cut to fit on it.
    Window(Kind kind, const std::string &title, Rect where);
    virtual ~Window();
    Window(const Window &) = delete;
    Window &operator=(const Window &) = delete;
    static Window *of(WindowRef ref);
    static Window *front();
    static void updateAll();   // now, before something holds the machine, like a menu

    WindowRef ref() const { return m_ref; }
    CGrafPtr port() const { return GetWindowPort(m_ref); }
    Rect size() const;   // the content, from 0, 0
    bool active() const { return m_active; }
    // While one of these lives nothing is drawn as it changes: whoever made it has the whole window drawn afterwards.
    struct Still {
        explicit Still(Window &w) : window(w) { ++w.m_still; }
        ~Still() { --window.m_still; }
        Still(const Still &) = delete;
        Still &operator=(const Still &) = delete;
        Window &window;
    };
    bool still() const { return m_still > 0; }
    bool floats() const { return m_floats; }
    void bring();
    void setTitle(const std::string &title, const std::string &otherwise = {});   // `otherwise`: where the system can't draw it
    const std::string &title() const { return m_title; }

    template <typename T, typename... A>
    T *add(A &&...args)
    {
        auto v = std::make_unique<T>(*this, std::forward<A>(args)...);
        T *raw = v.get();
        m_views.push_back(std::move(v));
        return raw;
    }
    void remove(View *v);   // after the current event
    void focus(View *v);
    View *focus() const { return m_focus; }
    View *viewAt(Point p) const;   // the topmost one there

    // From the application.
    bool handle(const EventRecord &e);   // false: a key nobody wanted
    void grow(Point where);
    void zoom(Point where, short part);
    void drag(Point where);
    bool canRun(Command c) const;
    void runCommand(Command c);

    virtual void layout() {}
    virtual void background();   // under the views
    virtual void opened() {}     // came to the front
    virtual bool can(Command) const { return false; }
    virtual void run(Command) {}
    virtual Chosen chosen() const { return {}; }   // what the Item menu is about
    virtual bool click(Point) { return false; }   // where no view is
    virtual bool otherKey(char) { return false; }   // that no view wanted
    virtual bool closing() { return true; }   // the close box; false: stay

    int minWidth = 200, minHeight = 100;
    base::Guard life() const { return m_life.guard(); }

private:
    friend class View;
    void resized();
    void update();

    WindowRef m_ref = nullptr;
    std::string m_title;
    std::vector<std::unique_ptr<View>> m_views;
    View *m_focus = nullptr;
    bool m_active = false, m_drops = false, m_floats = false;
    int m_still = 0;
    base::Lifetime m_life;
};

} // namespace loom::macos9
