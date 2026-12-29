// MUSE: the zone's chain of filters on the left, the chosen one on the right.
#pragma once

#include "Dialog.h"
#include "Form.h"
#include "Window.h"

#include <string>
#include <vector>

namespace loom::macos9 {

class MuseWindow : public Window {
public:
    explicit MuseWindow(const Rect &where);
    void layout() override;
    void background() override;

private:
    void refresh();
    std::vector<FormRow> general() const;
    std::vector<FormRow> filter(const Json &item);
    void headphones(std::vector<FormRow> &rows, const Json &item);
    void addFilter();

    CheckList *m_list;
    Button *m_add;
    Form *m_form;
    std::vector<std::string> m_items;   // after the first line, which is about the zone
    std::string m_shown;                // empty: the zone
    std::string m_adding;               // the zone a filter was just added to: it is shown when it comes
    int m_product = -1;                 // of the headphone database
    base::Lifetime m_life;
};

} // namespace loom::macos9
