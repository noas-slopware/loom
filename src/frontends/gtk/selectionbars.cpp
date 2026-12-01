// The actions of Roon's selection bar for library tracks and albums (My Tracks, an album's track list, My Albums).
// reports/menus-library-extensions.md a.1, b.4: select all / none, count, play, more, Edit, Merge, Remove, Delete.
// Hide / Unhide, Rescan, Re-identify and Re-analyze live in the editor's "Your file" section for one item; for several they are here.
#include "menus.h"

#include "app.h"
#include "selection.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

// Play now / Add next / Queue for the selection, in the list's order. The calls take one item, so "Play now" is the first one now and
// the rest queued, "Add next" goes backwards so they end up in order.
void playSelection(Selection *sel, const SelectionTarget &t, const std::string &how)
{
    std::vector<std::string> ids = sel->ordered();
    if (ids.empty())
        return;
    auto one = [&](const std::string &id, const std::string &action) {
        if (t.kind == "album") {
            JsonObject *r = t.row ? t.row(id) : nullptr;
            if (r && !jstr(r, "key").empty())
                S().call("playAlbum", J{{"key", jstr(r, "key")}, {"how", action}});
        } else {
            S().call("trackAction", J{{"oid", id}, {"action", action}});
        }
    };
    if (how == "next") {
        for (auto it = ids.rbegin(); it != ids.rend(); ++it)
            one(*it, "next");
    } else if (how == "queue") {
        for (const std::string &id : ids)
            one(id, "queue");
    } else {
        one(ids.front(), "now");
        for (size_t i = 1; i < ids.size(); ++i)
            one(ids[i], "queue");
    }
}

} // namespace

void librarySelectionActions(Selection &sel, const SelectionTarget &t)
{
    Selection *self = &sel;
    const bool alb = t.kind == "album";
    const std::string kind = t.kind;

    SelAction play;
    play.label = "Play";
    play.icon = "media-playback-start-symbolic";
    play.name = "sel-play";
    play.tip = "Play the selected items.";
    play.choices = [] {
        return std::vector<std::pair<std::string, std::string>>{{"Play now", "now"}, {"Add next", "next"}, {"Queue", "queue"}};
    };
    play.run = [self, t](const std::vector<std::string> &, const std::string &how) { playSelection(self, t, how); };

    SelAction edit;
    edit.label = "Edit";
    edit.icon = "document-edit-symbolic";
    edit.name = "sel-edit";
    edit.tip = alb ? "Edit the selected albums." : "Edit the selected tracks.";
    edit.choices = [self, alb] {
        std::vector<std::pair<std::string, std::string>> v;
        if (self->ids.size() == 1)
            v.emplace_back(alb ? "Edit album…" : "Edit track…", "edit");
        const std::string n = alb ? "albums" : "tracks";
        v.emplace_back("Hide " + n, "hide");
        v.emplace_back("Unhide " + n, "unhide");
        v.emplace_back("Rescan " + n, "rescan");
        v.emplace_back("Re-identify " + n, "reidentify");
        v.emplace_back("Re-analyze " + n, "reanalyze");
        if (alb && self->ids.size() >= 2)
            v.emplace_back("Group alternate versions", "group");
        return v;
    };
    edit.run = [self, kind](const std::vector<std::string> &ids, const std::string &what) {
        if (what == "edit") {
            if (ids.size() == 1)
                openMetadataEditor(kind, ids.front());
            return;
        }
        if (what == "hide" || what == "unhide")
            S().call("libHide", J{{"kind", kind}, {"oids", Jv::strings(ids)}, {"hide", what == "hide"}});
        else if (what == "group")
            S().call("versionsGroup", J{{"oids", Jv::strings(ids)}});
        else
            S().call(what == "rescan" ? "libReScan" : what == "reidentify" ? "libReIdentify" : "libReAnalyze", J{{"kind", kind}, {"oids", Jv::strings(ids)}});
        self->setOn(false);
    };

    SelAction more;
    more.label = "More";
    more.icon = "view-more-symbolic";
    more.name = "sel-more";
    more.tip = "The menu of the selected item. Select one to use it.";
    more.enabled = [](size_t n) { return n == 1; };
    more.run = [self, t](const std::vector<std::string> &ids, const std::string &) {
        if (ids.size() == 1 && t.menu)
            t.menu(self->button("sel-more"), ids.front());
    };

    SelAction del;
    del.label = "Delete…";
    del.icon = "user-trash-symbolic";
    del.name = "sel-delete";
    del.destructive = true;
    del.tip = "Remove from your library or delete the files. Select one at a time.";
    del.enabled = [](size_t n) { return n == 1; };
    del.run = [kind](const std::vector<std::string> &ids, const std::string &) {
        if (ids.size() == 1)
            S().call("previewDelete", J{{"kind", kind}, {"oid", ids.front()}});
    };

    sel.actions = {play, edit, more, del};
}

} // namespace loom::gtk
