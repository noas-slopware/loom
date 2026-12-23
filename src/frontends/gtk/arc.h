// What only Loom ARC (--arc, arcd) has: its props and calls (docs/arc-ipc.md, "arcd's own names"), the sign-in screens, the output
// picker, downloads, MUSE on this device and its Settings tabs. Nothing here runs with loomd.
#pragma once

#include "json.h"
#include "store.h"

#include "base/ArcWords.h"

#include <gtk/gtk.h>

#include <functional>
#include <string>
#include <vector>

namespace loom::gtk::arc {

bool active();                                     // this window is Loom ARC
JsonObject *obj(const char *name);             // arcd's prop "arc:<name>" as an object, nullptr without one
JsonObject *muse(const char *block = nullptr); // muse.settings, or one block of it
bool museOn();                                 // any block of MUSE changes the sound

// call: nobody waits, a failure is shown as a toast. request: done(ok, result or reason).
void call(const char *method, const J &args = J());
void request(const char *method, const J &args, LoomIpcClient::ReplyCallback done);
// Page code that waits for an answer: done runs only while `owner` still exists.
void requestFor(gpointer owner, const char *method, const J &args, LoomIpcClient::ReplyCallback done);

// ---- downloads (type: album | playlist)
JsonObject *downloadOf(const std::string &type, const std::string &id);
void download(const std::string &type, const std::string &id, bool force = false);   // asks first on a metered connection
void removeDownload(const std::string &type, const std::string &id);
GtkWidget *downloadButton(const std::string &type, const std::string &id, bool downloadable);
std::string statusText(JsonObject *row);

// ---- the shell's parts
GtkWidget *signInScreen(GtkWidget *shell);     // the whole window until there is an account, a server and a profile; hides `shell` meanwhile
std::string outputName();                      // what plays: the output's name
GtkWidget *outputButton(bool showName);        // where the zone button would be
void fillOutputs(GtkWidget *box, GtkWidget *popover);
GtkWidget *continueCard();                     // Home's Continue Listening
const char *presetIcon(const std::string &wire);
extern const std::vector<std::pair<const char *, const char *>> kPresetIcons;   // wire name, icon

// ---- Settings
GtkWidget *accountTab();
GtkWidget *playbackTab();

// Rows for these pages' own groups, from the words of base/ArcWords.h.
GtkWidget *wordRow(GtkWidget *group, const char *title, const char *subtitle, const arcwords::Words &words, std::function<std::string()> get,
                   std::function<void(const std::string &)> set, std::initializer_list<const char *> props);
// A screenshot run opens a step or dialog by name.
bool shot(const std::string &what);

} // namespace loom::gtk::arc
