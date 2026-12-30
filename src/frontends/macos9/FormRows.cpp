#include "FormRows.h"

#include "App.h"

#include "daemon2/Ipc.h"

namespace loom::macos9 {

using base::jget;
using base::jstr;

std::vector<Option> optionsOf(const Json &list)
{
    std::vector<Option> out;
    for (const Json &o : daemon2::asArray(list))
        out.push_back({!jstr(o, "label").empty() ? jstr(o, "label") : !jstr(o, "title").empty() ? jstr(o, "title") : jstr(o, "name"), jget(o, "value")});
    return out;
}

FormRow needed(FormRow row, Dialog &d)
{
    row.typing = [&d](const std::string &t) { d.enableDefault(!base::trimmed(t).empty()); };
    row.typing(row.text);
    return row;
}

FormRow choice(std::string id, std::string label, const std::vector<Option> &options, const Json &now, std::function<void(const Json &)> fn)
{
    FormRow row{.kind = FormRow::Kind::Choice, .id = std::move(id), .label = std::move(label)};
    std::vector<Json> values;
    for (const Option &o : options) {
        if (o.value == now)
            row.current = int(values.size());
        row.options.push_back(o.label);
        values.push_back(o.value);
    }
    row.chosen = [values, fn = std::move(fn)](int i) { fn(values[size_t(i)]); };
    return row;
}

FormDialog::FormDialog(const std::string &title, int width, int height, std::set<std::string> props, std::function<std::vector<FormRow>(FormDialog &)> rows)
    : Dialog(title, width, height), form(add<Form>()), m_rows(std::move(rows))
{
    beforePress = [this] { form->commit(); };
    form->changed = [this] { redo(); };
    arrange = [this](Rect r) { form->place(rect(0, 1, size().right, r.bottom)); };
    if (!props.empty())
        watch(std::move(props), [this] { redo(); });
    focus(form);
}

FormDialog::~FormDialog()
{
    if (closed)
        closed();
}

void FormDialog::redo()
{
    form->set(m_rows(*this));
    // Typing can start right away, but not where it would change something without a way back.
    if (!m_started && canCancel() && IsWindowVisible(ref()))
        m_started = form->start();
}

int dialogRoom()
{
    BitMap screen;
    GetQDGlobalsScreenBits(&screen);
    return heightOf(screen.bounds) - 20 - 24 - 32;   // the menu bar, the title, the Control Strip
}

void FormDialog::fit()
{
    if (oneSize)
        return;
    layout();   // or the form has no width yet, and no height
    Rect now;
    GetWindowBounds(ref(), kWindowContentRgn, &now);
    const int more = form->contentHeight() - heightOf(form->frame), room = dialogRoom();
    if (more <= 0 || heightOf(now) + more > room)
        return;
    MoveWindow(ref(), now.left, short(std::max(20 + 24, now.top - more / 2)), false);
    SizeWindow(ref(), widthOf(now), short(heightOf(now) + more), true);
    layout();
}

FormDialog *showForm(const std::string &title, int width, int height, std::set<std::string> props, std::function<std::vector<FormRow>(FormDialog &)> rows, const std::function<void(FormDialog &)> &buttons)
{
    auto d = std::make_unique<FormDialog>(title, width, height, std::move(props), std::move(rows));
    FormDialog *raw = d.get();
    if (buttons)
        buttons(*raw);
    else
        raw->button("Done", {});
    raw->redo();
    raw->fit();
    App::get().show(std::unique_ptr<Dialog>(std::move(d)));
    raw->redo();
    return raw;
}

void ListNote::set(const std::string &text)
{
    if (text == m_now)
        return;
    redraw();
    Paragraph::set(m_now = text);
    window.layout();
    fit(widthOf(frame));   // where its place stayed the same
    redraw();
}

void ListNote::paint()
{
    SetThemeTextColor(window.active() ? kThemeTextColorDialogActive : kThemeTextColorDialogInactive, 32, true);
    Paragraph::paint();
}

ListDialog listDialog(const std::string &title, int width, int height, std::vector<Column> columns, bool filter)
{
    auto d = std::make_unique<Dialog>(title, width, height);
    Dialog *raw = d.get();
    ListDialog l{raw, raw->add<Table>(std::move(columns)), filter ? raw->add<TextField>() : nullptr, raw->add<ListNote>()};
    raw->framed = {l.table};
    raw->arrange = [l](Rect r) {
        const int field = l.filter ? 170 : 0;
        const int right = r.right - (field ? field + 12 : 0), height = l.note->fit(right - r.left);
        l.note->place(rect(r.left, r.top + 4, right, r.top + 4 + height));
        if (l.filter)
            l.filter->place(rect(r.right - field, r.top, r.right, r.top + 22));
        l.table->place(rect(r.left, r.top + std::max(28, height + 12), r.right, r.bottom));
    };
    App::get().show(std::move(d));
    raw->focus(l.table);
    return l;
}

Json chosenRow(Table *t)
{
    const auto at = t->selection();
    return at.empty() ? Json::object() : t->rows.row(at.front());
}

Point mouse()
{
    Point p;
    GetGlobalMouse(&p);
    return p;
}

} // namespace loom::macos9
