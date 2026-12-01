// The editors' pickers and small dialogs (edit.broo): Choose artist (with Create artist), Choose role, the remove
// objects picker, Edit credits, Add an image, the text editor and the Revert edits dialog.
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::gtk {

// popup_artist_picker ("Choose artist") over Roon's people browser; "Create artist" makes {name}. fn gets the performer
// object as loomd's lists carry it ({id, oid, name, image}) or {name} for a created one.
void pickArtist(const std::string &title, std::function<void(const J &performer)> fn);
// popup_role_picker ("Choose role"): fn(role name).
void pickRole(std::function<void(const std::string &role)> fn);
// popup_remove_objects_picker: rows (avatar, title, subtitle) the user marks; fn(the marked indexes) on Done.
void removeObjectsPicker(const std::string &title, const std::vector<std::pair<std::string, std::string>> &rows,
                         std::function<void(const std::vector<int> &)> fn);
// popup_edit_credits for one editor field `credits` (base / adds / removes). `state` is the editor's working list
// [{performer, role, removed?, added?}] and is changed in place; changed() runs after every change.
struct CreditsState {
    std::vector<J> base;              // Roon and file tag credits
    std::vector<bool> removed;
    std::vector<J> added;             // {performer, role}
};
void editCreditsDialog(const std::string &kindLabel, std::shared_ptr<CreditsState> state, std::function<void()> changed);
// dialog_edit_image ("Add an image"): fn(path of a local image file).
void editImageDialog(std::function<void(const std::string &path)> fn);
// dialog_texteditor: fn(text) on Save when it changed.
void textEditorDialog(const std::string &title, const std::string &initial, std::function<void(const std::string &)> fn);
// dialog_revert_*_edits: "Revert edits" with a checkbox per field of editInfo.revert, "Select all", "Revert", then Roon's
// confirm; fn(the chosen keys).
void revertEditsDialog(JsonArray *revertRows, std::function<void(const std::vector<std::string> &)> fn);

} // namespace loom::gtk
