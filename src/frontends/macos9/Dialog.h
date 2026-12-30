// Movable modal dialogs. The rest of the application goes on under them: nothing here waits for an answer, what comes
// after it is in the functions.
#pragma once

#include "Controls.h"
#include "Page.h"
#include "Scroller.h"
#include "Table.h"
#include "TextField.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace loom::macos9 {

class Dialog : public Window {
public:
    Dialog(const std::string &title, int width, int height);

    // From the right to the left, the first is the default one. `run` returns false to keep the dialog open.
    void button(const std::string &title, std::function<bool()> run);
    void cancelButton(const std::string &title = "Cancel", std::function<void()> run = {});
    void sideButton(const std::string &title, std::function<bool()> run);   // at the left end
    void needs(Table *list);   // the button made last is there for the selected line
    void watch(std::set<std::string> props, std::function<void()> changed);   // while the dialog is open
    void watch(std::function<bool(const std::set<std::string> &)> which, std::function<void()> changed);
    std::function<bool()> mayCancel;     // false: it asks first, and cancels again itself
    std::function<void()> beforePress;   // of any button; of Cancel only when it may ask
    void enableDefault(bool on);
    void enable(const std::string &title, bool on);   // the button with this title
    void press(size_t i);
    void cancel();
    bool canCancel() const { return m_cancel >= 0; }

    void layout() override;
    bool otherKey(char c) override;
    void background() override;
    std::vector<View *> framed;          // lists, with a list box's frame around them
    std::function<void(Rect)> arrange;   // the views in the room above the buttons

private:
    struct Choice {
        Button *button;
        std::function<bool()> run;
        bool side;
        std::string title;
        Table *needs = nullptr;
    };
    std::vector<Choice> m_choices;
    int m_cancel = -1;
    base::Lifetime m_watch;
};

// Lines with a check box each.
class CheckList : public Scroller {
public:
    struct Line {
        std::string text, note = {};
        int state = 0;   // 0 off, 1 on, 2 some, -1 no box
        bool enabled = true;
        int depth = 0;
        int fold = -1;   // a triangle before the box: 0 closed, 1 open, -1 none (its place is kept while any line has one)
        bool operator==(const Line &) const = default;
    };
    using Scroller::Scroller;
    void set(std::vector<Line> lines);
    int current() const { return m_at; }
    void setCurrent(int i);
    std::function<void(int)> picked;   // set: a click beside the box picks the line instead of turning it on or off
    std::function<void(int)> toggle;
    std::function<void(int)> fold;
    std::string empty = "Nothing to show";
    bool key(const EventRecord &e, char c) override;

protected:
    int contentHeight() const override { return int(m_lines.size()) * 18 + 4; }
    void paintContent(const Rect &r, int top, int bottom) override;
    bool clickContent(const EventRecord &e, Point p) override;

private:
    int indent(const Line &l) const { return m_folds ? 16 + l.depth * 16 : 0; }
    std::vector<Line> m_lines;
    std::string m_said;   // `empty` as it is on the screen
    bool m_folds = false;
    int m_at = 0;
};

struct Answer {
    std::string title;
    std::function<void()> run = {};
};
// An alert. The first answer is the default one, Escape is the one called Cancel (or the last).
void ask(const std::string &question, const std::string &more, std::vector<Answer> answers, bool caution = true);
// One line of text.
// The same with a field of many lines, which may be left empty.
void askLongText(const std::string &title, const std::string &value, const std::string &ok, std::function<void(const std::string &)> then);
void askText(const std::string &title, const std::string &label, const std::string &value, const std::string &ok, std::function<void(const std::string &)> then);

} // namespace loom::macos9
