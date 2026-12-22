// loomd's edits (docs/arc-ipc.md, "Menus and edits") as ARC's: changes queued for the next /sync, which goes out at once while
// the Core is there and waits while it isn't.
#pragma once

#include "Items.h"
#include "Lists.h"
#include "LoomApi.h"
#include "Markers.h"
#include "Play.h"

#include <string>
#include <vector>

namespace arc::loomapi {

class Edits {
public:
    Edits(LoomApi &api, Items &items, Lists &lists, Markers &markers, Play &play);

private:
    void itemCalls();
    void tagCalls();
    void playlistCalls();
    void deleteCalls();

    void action(const Json &args, Reply reply);
    void mark(const std::vector<Item> &items, const std::string &action, Reply reply);
    void listenLater(const std::vector<Item> &items, bool on, Reply reply);
    void library(std::vector<Item> items, Reply reply);
    void toPlaylist(const std::vector<Item> &items, const Json &args, bool fresh, Reply reply);
    void play(const std::vector<Item> &items, const std::string &how, Reply reply);
    void queueRow(const std::string &id, const std::string &action, Reply reply);
    void sheet(const Item &track, const std::string &kind, Reply reply);
    void duplicates(const Json &args, Reply reply);
    void saveMix(const std::string &id, const std::string &name, const std::string &folder, Reply reply);
    void removeFromOpen(const std::vector<std::string> &rows, const std::string &said, Reply reply);
    void send(const Json &mutations, const std::string &said, Reply reply);
    void showDelete();
    // Shows the open playlist again once the Core has the change.
    void reopen(const std::string &playlist);
    void say(const std::string &text) { m_api.controller().notify(text); }
    // "Title" of one item, "3 albums" of more.
    static std::string what(const std::vector<Item> &items);

    LoomApi &m_api;
    Items &m_items;
    Lists &m_lists;
    Markers &m_markers;
    Play &m_play;
    std::vector<Item> m_deleting;   // the delete dialog's rows
    std::vector<bool> m_ticked;
    uint64_t m_deleteSeq = 0, m_duplicateSeq = 0, m_shareSeq = 0, m_sheetSeq = 0;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
