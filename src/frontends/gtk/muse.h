// MUSE: Roon's zone DSP page as a dialog (filters list, preset menu, one editor per filter kind).
#pragma once

#include "json.h"
#include "store.h"

#include <gtk/gtk.h>

#include <functional>
#include <string>
#include <vector>

namespace loom::gtk {

// Opens MUSE for the selected zone. `select` picks a filter by kind ("parametricEq", "peq", ...)
// or oid (screenshots).
void openMuse(const std::string &select = {});

namespace muse {

// --- shared by the editors ----------------------------------------------------------------------
Store &S();
void dspSet(const std::string &oid, const char *prop, const Jv &value);
JsonNode *copyOf(JsonObject *o, const char *key);   // member copy (nullptr when missing)
bool dragging();                                     // a graph drag is running: do not rebuild
void setDragging(bool on);
void requestRefresh();                               // re-run the dialog's rebuild (after a drag)

GtkWidget *group(const char *title = nullptr, const char *description = nullptr);
GtkWidget *spinRow(const char *name, const std::string &title, const std::string &subtitle, double lo, double hi, double step, int digits, double value,
                   std::function<void(double)> set);
GtkWidget *switchRow(const char *name, const std::string &title, const std::string &subtitle, bool on, std::function<void(bool)> set);
GtkWidget *comboRow(const char *name, const std::string &title, const std::string &subtitle, const std::vector<std::string> &labels, int selected,
                    std::function<void(int)> set);
void confirmDialog(const std::string &heading, const std::string &body, const std::string &okLabel, bool destructive, std::function<void()> fn);
// A name prompt: Save stays off while the field is blank (hint shown then).
void nameDialog(const std::string &heading, const std::string &field, const std::string &initial, const std::string &okLabel, const std::string &blankHint,
                std::function<void(const std::string &)> fn, const std::string &extraLabel = {}, std::function<void()> onExtra = {},
                const std::string &placeholder = {});
// Roon's preset name dialogs (dialog_save_dsp_preset / dialog_edit_dsp_preset): Save / Cancel, "Enter a name for your
// preset" while blank, a name another entry of `taken` has (case-insensitive) asks "Overwrite existing preset?" first;
// onDelete adds the Delete button.
void presetNameDialog(const std::string &heading, const std::string &field, const std::string &initial, const std::string &placeholder,
                      const std::vector<std::string> &taken, std::function<void(const std::string &)> fn, std::function<void()> onDelete = {});
std::vector<std::string> presetNames(const char *configKey);   // "presets" | "eqPresets"
void setExpanded(bool on);

// Parametric EQ editor for the item (kind parametricEq) or a PEQ filter: graph, bands, presets.
// `subOid` is what dspSetSpec takes, `spec` the node to start from.
GtkWidget *eqEditor(const std::string &subOid, JsonNode *spec, bool withPresets, const std::string &presetOwner);
// The same editor for an equalizer that isn't Roon's (Loom ARC): its bands stay as many as they are, `changed` gets the spec after
// every edit. eqCurve: the graph alone, not editable.
GtkWidget *eqEditorOwn(JsonNode *spec, double preMax, std::function<void(JsonNode *)> changed);
GtkWidget *eqCurve(JsonNode *spec);
// Procedural EQ operations.
GtkWidget *peqEditor(JsonObject *item);

} // namespace muse
} // namespace loom::gtk
