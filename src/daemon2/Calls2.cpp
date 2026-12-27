#include "Calls2.h"

#include "base/Log.h"

namespace loom::daemon2 {

using namespace loom::base;

void callMethod(DaemonState &state, DaemonCommands &commands, const std::string &method, const Json &args)
{
    if (method == "chooseSort") {
        commands.chooseSort(jstr(args, "page"), jstr(args, "key"));
        return;
    }
    // View state the daemon's own queries read: applied here so the source sees it.
    if (method == "albumsView") {
        state.setAlbumsView(args);
        return;
    }
    if (method == "browserView") {
        const Json &view = jget(args, "view");
        state.setBrowserView(jstr(args, "page"), view.is_object() ? view : Json::object());
        return;
    }
    if (method == "loadList" && jstr(args, "name") == "tags") {
        Json view = args;
        view.erase("name");
        commands.setTagsView(view);
        return;
    }
    if (method == "refreshShelves") {
        commands.refreshShelves();
        return;
    }
    if (method == "setPref") {
        commands.setPref(jstr(args, "key"), jget(args, "value"));
        return;
    }
    if (method == "setSetting") {
        const std::string key = jstr(args, "key");
        if (!commands.applySetting(key, jget(args, "value")))
            logWarning("loomd: setSetting rejected: {}", key);
        // Re-send the prop even when nothing changed, so a client that guessed ahead is corrected.
        state.props.resend(key.substr(0, key.find('.')));
        return;
    }
    // The sheet / preview maps live here too: a client that closes one clears this copy, or
    // opening the same one again would not change the prop and never reach the frontends.
    if (method == "clearTrackSheet") {
        state.setTrackSheet(Json::object());
        return;
    }
    if (method == "clearDeletePreview") {
        state.setDeletePreview(Json::object());
        state.command(method, args);   // the source drops the pending delete list too
        return;
    }
    if (!method.empty())
        state.command(method, args);
}

} // namespace loom::daemon2
