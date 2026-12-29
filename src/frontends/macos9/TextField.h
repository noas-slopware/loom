// One line (or a page) of text to type in, in any script: MLTE. Edit menu, undo and input methods come with it.
#pragma once

#include "Window.h"

#include "base/Loop.h"

#include <MacTextEditor.h>

#include <functional>
#include <string>

namespace loom::macos9 {

class TextField : public View {
public:
    explicit TextField(Window &w, bool lines = false);
    ~TextField() override;

    std::string text() const;
    bool takeByte(char c, ScriptCode script);   // of a character in that script's encoding
    bool leaves(char c) const;   // a key that is for the window, not for the text
    void set(const std::string &text);
    void selectAll();
    std::function<void()> entered;   // Return in a field of one line
    std::function<void()> changed;
    std::function<bool()> escaped, below;   // Escape and the down arrow in a field of one line; false: nothing was done
    std::function<bool(bool back)> tabbed;
    bool passesReturn = false;       // the window gets it after `entered`: its default button
    std::function<void()> left;      // the focus went elsewhere
    void secret(bool on);            // bullets instead of what is typed

    void placed() override;
    void paint() override;
    bool click(const EventRecord &e, Point p) override;
    bool key(const EventRecord &e, char c) override;
    bool takesFocus() const override { return true; }
    void focused(bool on) override;
    void activated(bool on) override;
    bool can(Command c) const override;
    void run(Command c) override;

private:
    void paste();
    void check();
    void font(ScriptCode script, UInt32 from, UInt32 to);
    std::u16string held() const;   // by MLTE
    TXNObject m_text = nullptr;
    TXNFrameID m_frame = 0;
    bool m_lines, m_focused = false;
    char m_lead = 0;   // the first byte of two
    std::string m_last;
    std::u16string m_given, m_kept;   // the text that was set, and what MLTE made of it
    base::Timer m_caret;
};

} // namespace loom::macos9
