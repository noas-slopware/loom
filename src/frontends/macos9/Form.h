// A scrolling column of settings: check boxes, pop-up menus, text and number fields, sliders, buttons. The rows are data
// and are drawn with the system's own control pictures; only the field that is being typed in is a real one.
#pragma once

#include "Page.h"
#include "Scroller.h"
#include "TextField.h"

#include <functional>
#include <string>
#include <vector>

namespace loom::macos9 {

struct FormRow {
    enum class Kind { Head, Note, Fact, Check, Choice, Text, Number, Slide, Buttons, Picture };
    Kind kind = Kind::Note;
    std::string id = {};             // keeps a field open when the rows are made anew
    std::string label = {};          // left of the control; of a check box: its title
    std::string help = {};           // small, under it
    bool enabled = true;

    std::function<Entries()> more = {};   // a little menu at the right end: where the value comes from, ...

    bool on = false, radio = false;                     // Check
    std::function<void(bool)> toggled = {};
    std::vector<std::string> options = {};              // Choice; after a tab: a title among them
    int current = -1;
    std::function<void(int)> chosen = {};
    std::string text = {}, unit = {};                   // Text; Note, Fact: the text itself
    bool secret = false;
    std::function<void(const std::string &)> entered = {};   // when the field is left
    std::function<void(const std::string &)> typing = {};    // at every change until then
    double value = 0, least = 0, most = 0, step = 1;    // Number, Slide
    std::function<void(double)> set = {};
    std::vector<Action> actions = {};                   // Buttons
    int height = 0;                                     // Picture
    std::function<void(const Rect &)> paint = {};
    std::function<void(const Rect &, Point, const std::function<void()> &redraw)> press = {};   // tracks the mouse
};

class Form : public Scroller {
public:
    explicit Form(Window &w);

    void set(std::vector<FormRow> rows);
    void restart();
    void commit();   // what is being typed
    bool start();    // with typing, when a text comes first; false: nothing to go by yet
    bool empty() const { return m_rows.empty(); }
    std::function<void()> changed = {};   // after a check box or a pop-up menu was used and the rows are still the old ones

    void placed() override;
    bool key(const EventRecord &e, char c) override;

protected:
    int contentHeight() const override { return m_height; }
    friend class FormDialog;
    void paintContent(const Rect &r, int top, int bottom) override;
    bool clickContent(const EventRecord &e, Point p) override;
    void scrolled() override;

private:
    void typed();
    void pressed(Point p) override;
    struct Laid {
        int top, height, control, helpTop;   // `control`: the height of its first part
        std::vector<Piece> label, help;
        int labelScript = 0, helpScript = 0;
    };
    void lay();
    int controlLeft() const { return m_left; }
    int controlRight() const { return m_width - 14; }
    Rect moreBox(size_t i) const;       // in the contents
    Rect controlBox(size_t i) const;    // in the contents
    std::vector<Rect> buttonBoxes(size_t i) const;
    void drawRow(size_t i, const Rect &r);
    void edit(int i);
    bool editNext(bool back);   // the text after the one being typed, around the end
    void stopEditing(bool keep);
    void slide(size_t i, const EventRecord &e);
    void press(size_t i, size_t button);
    std::string valueText(const FormRow &row) const;

    std::vector<FormRow> m_rows;
    std::vector<Laid> m_laid;
    int m_width = 0, m_height = 0, m_left = 90;   // m_left: where the controls begin
    int m_at = -1;        // the row the keyboard is at
    unsigned m_made = 0;  // how often the rows were made
    void act(const std::function<void()> &run);
    int m_editing = -1;
    int m_down = -1;      // the button that is pressed
    int m_moved = 0;      // how far what is being clicked went when the text before it was taken
    bool m_gone = false;  // it isn't there anymore
    TextField *m_field;
};

} // namespace loom::macos9
