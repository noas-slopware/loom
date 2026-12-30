// Short ways to say a form's rows, and a dialog that is nothing but a form.
#pragma once

#include "Dialog.h"
#include "Form.h"
#include "Page.h"
#include "Table.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace loom::macos9 {

inline FormRow head(std::string title, std::string help = {}) { return {.kind = FormRow::Kind::Head, .label = std::move(title), .help = std::move(help)}; }
inline FormRow note(std::string text) { return {.kind = FormRow::Kind::Note, .text = std::move(text)}; }
inline FormRow fact(std::string label, std::string text) { return {.kind = FormRow::Kind::Fact, .label = std::move(label), .text = std::move(text)}; }
inline FormRow check(std::string label, bool on, std::function<void(bool)> fn, std::string help = {})
{
    return {.kind = FormRow::Kind::Check, .label = std::move(label), .help = std::move(help), .on = on, .toggled = std::move(fn)};
}
inline FormRow buttons(std::vector<Action> actions, std::string label = {}, std::string help = {}) { return {.kind = FormRow::Kind::Buttons, .label = std::move(label), .help = std::move(help), .actions = std::move(actions)}; }
inline FormRow field(std::string id, std::string label, std::string text, std::function<void(const std::string &)> fn, bool secret = false)
{
    return {.kind = FormRow::Kind::Text, .id = std::move(id), .label = std::move(label), .text = std::move(text), .secret = secret, .entered = std::move(fn)};
}
// A text the dialog can't do without: its default button waits for it.
FormRow needed(FormRow row, Dialog &d);
inline FormRow number(std::string id, std::string label, double value, double least, double most, std::string unit, std::function<void(double)> fn)
{
    return {.kind = FormRow::Kind::Number, .id = std::move(id), .label = std::move(label), .unit = std::move(unit), .value = value, .least = least, .most = most, .set = std::move(fn)};
}

struct Option {
    std::string label;
    Json value;
};
std::vector<Option> optionsOf(const Json &list);   // [{label | title | name, value}]
FormRow choice(std::string id, std::string label, const std::vector<Option> &options, const Json &now, std::function<void(const Json &)> fn);

int dialogRoom();   // the height a dialog can have on this screen

class FormDialog : public Dialog {
public:
    // `rows` is asked again when one of `props` changes, and by redo().
    FormDialog(const std::string &title, int width, int height, std::set<std::string> props, std::function<std::vector<FormRow>(FormDialog &)> rows);
    ~FormDialog() override;
    void redo();
    void fit();   // taller when all of it can be seen then
    bool oneSize = false;   // fit() leaves it alone: what it shows changes while it is open
    Form *form;
    std::function<void()> closed;

private:
    std::function<std::vector<FormRow>(FormDialog &)> m_rows;
    bool m_started = false;
};
// Made, given its buttons by `buttons` and shown.
FormDialog *showForm(const std::string &title, int width, int height, std::set<std::string> props, std::function<std::vector<FormRow>(FormDialog &)> rows,
                     const std::function<void(FormDialog &)> &buttons = {});   // none: Done

// A dialog that is a list, with a line above it and perhaps a field to filter it. It is shown already: its buttons come
// after it, then layout().
// The line above a list. It takes as many lines as it needs, and the list gets the rest.
class ListNote : public Paragraph {
public:
    explicit ListNote(Window &dialog) : Paragraph(dialog, "") {}
    void set(const std::string &text);
    void placed() override { fit(widthOf(frame)); }
    void paint() override;

private:
    std::string m_now;
};

struct ListDialog {
    Dialog *dialog;
    Table *table;
    TextField *filter;   // or nullptr
    ListNote *note;
};
ListDialog listDialog(const std::string &title, int width, int height, std::vector<Column> columns, bool filter);
Json chosenRow(Table *t);   // {} for none
Point mouse();              // global, for a menu under a button

} // namespace loom::macos9
