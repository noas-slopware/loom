// A view higher than its place, with a scroll bar: grids, the source list, pages. White, as a window's contents are.
#pragma once

#include "Window.h"

namespace loom::macos9 {

class Scroller : public View {
public:
    explicit Scroller(Window &w);
    ~Scroller() override;

    int offset() const { return m_offset; }
    void scrollTo(int offset);
    void reveal(int top, int bottom);   // in the contents
    bool barWhenNeeded = false;         // no scroll bar while everything fits

    void paint() override;
    void placed() override;
    bool click(const EventRecord &e, Point p) override;
    bool key(const EventRecord &e, char c) override;
    void activated(bool on) override;
    bool takesFocus() const override { return true; }

protected:
    virtual int contentHeight() const = 0;
    // The part of the contents from `top` to `bottom`, already erased. `r`: where the contents are, whose top is at -offset.
    virtual void paintContent(const Rect &r, int top, int bottom) = 0;
    virtual bool clickContent(const EventRecord &, Point) { return true; }   // from the contents' top left
    virtual void scrolled() {}
    void contentChanged();   // height or everything: bar and picture
    void redrawContent(int top, int bottom);
    Rect inner() const;      // without the bar
    int lineHeight = 16;
    bool dialogGround = false;   // on a dialog's background, not on white
    void ground();               // the background's colours again

private:
    static pascal void barAction(ControlRef bar, ControlPartCode part);
    void updateBar();
    void paintRange(int top, int bottom);

    ControlRef m_bar = nullptr;
    int m_offset = 0;
    int m_held = 0;   // where it was before the contents got too short for it: a list being asked for again
};

} // namespace loom::macos9
