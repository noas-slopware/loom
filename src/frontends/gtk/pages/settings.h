// Settings: an AdwPreferencesDialog (Roon / General / Audio) with subpages, plus the building
// blocks the Now Playing "Customize" dialog shares (reorderable rows, prompts, scroll keeping).
#pragma once

#include "../app.h"
#include "../widgets.h"

#include <adwaita.h>

#include <functional>
#include <string>
#include <vector>

namespace loom::gtk {

// where: "" | "core" | "storage" | "general" | "audio" | "<page>/<subpage>" with the subpages albumDisplay,
// languages, editorial (general) and authorizations (core). Opens the dialog, or moves the open one.
void openSettings(const std::string &where = {});
// The saved "This device" prefs (hide pointer, text size) applied to the window; called at startup and on change.
void applyClientPrefs();
int clientTextSize();   // 0 small, 1 normal, 2 large, 3 extra large
// The open Settings dialog, or nullptr (screenshots scroll inside it).
GtkWidget *settingsDialogWidget();

namespace sui {

Store &st();
GtkWidget *parentWidget();            // the Settings dialog when it is open, else the window
void presentOver(AdwDialog *dialog);
void setDialog(AdwPreferencesDialog *dialog);
AdwPreferencesDialog *dialog();
void pushSubpage(AdwNavigationPage *page);

// --- rows -------------------------------------------------------------------------------------
GtkWidget *group(GtkWidget *page, const char *title = nullptr, const char *description = nullptr);
GtkWidget *actionRow(const std::string &title, const std::string &subtitle = {});
void setSubtitle(GtkWidget *row, const std::string &subtitle);
GtkWidget *rowButton(const char *text, std::function<void()> fn, std::initializer_list<const char *> classes = {});
GtkWidget *navRow(const std::string &title, const std::string &subtitle, std::function<void()> open);
GtkWidget *checkMark();               // the "current" mark of choice rows
// A switch bound to props: get() reads the current value, set() writes it.
GtkWidget *switchRow(GtkWidget *group, const char *title, const char *subtitle, std::function<bool()> get, std::function<void(bool)> set,
                     std::initializer_list<const char *> props);
GtkWidget *propSwitch(GtkWidget *group, const char *title, const char *key, bool def, const char *subtitle = nullptr);
GtkWidget *prefSwitch(GtkWidget *group, const char *title, const char *pref, bool def, const char *subtitle = nullptr);
struct Choice {
    std::string label, value;
};
GtkWidget *comboRow(GtkWidget *group, const char *title, const char *subtitle, const std::vector<Choice> &choices, std::function<std::string()> get,
                    std::function<void(const std::string &)> set, std::initializer_list<const char *> props);
// Rows a group rebuilds from props; the static rows in front stay.
void dynamicRows(GtkWidget *group, std::initializer_list<const char *> props, std::function<void(std::vector<GtkWidget *> &)> build);

// --- ordering ---------------------------------------------------------------------------------
GtkWidget *dragHandle();
// Dragging `handle` onto another row of the same list calls move(from, to) with list indices.
void makeReorderable(GtkWidget *row, GtkWidget *handle, int index, std::function<void(int, int)> move);
// Runs rebuild and puts the scroller around `inside` back where it was.
void keepScroll(GtkWidget *inside, const std::function<void()> &rebuild);

// --- dialogs ----------------------------------------------------------------------------------
struct PromptOptions {
    std::string heading, body, initial, confirm = "Save", placeholder;
    bool allowEmpty = false;
    std::string extraLabel;                       // a second response (Clear, ...)
    std::function<void()> onExtra;
    std::function<void(const std::string &)> onConfirm;
};
void prompt(const PromptOptions &options);
void confirm(const std::string &heading, const std::string &body, const std::string &label, bool destructive, std::function<void()> fn);

// --- subpages and dialogs of the Settings dialog ----------------------------------------------
AdwNavigationPage *albumDisplayPage();
AdwNavigationPage *languagesPage();
AdwNavigationPage *editorialPage();
AdwNavigationPage *authorizationsPage();
void profileDialog(JsonObject *profile);          // nullptr = create
void raatflectorDialog();
GtkWidget *storagePage();                         // Settings > Storage
// Settings > Roon: the Roon Server card and the rows that open Setup / Roon ARC / Backups / Library / Services.
void serverGroups(GtkWidget *page);
// "setup" | "arc" | "backups" | "library" | "services" | "skipped" | "import", or nullptr.
AdwNavigationPage *serverSubpage(const std::string &name);
// The folder picker of the Storage page, for anything that needs a folder of the Core's own filesystem
// (done(entry oid, path)). Sends storageCloseBrowse when it closes.
void pickCoreFolder(std::function<void(const std::string &entry, const std::string &path)> done);
void openStorageForm(JsonObject *location);       // Add (nullptr) / Edit dialog

} // namespace sui
} // namespace loom::gtk
