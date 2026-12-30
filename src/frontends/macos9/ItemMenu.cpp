#include "ItemMenu.h"

#include "AlbumParts.h"
#include "App.h"
#include "Dialog.h"
#include "Editors.h"
#include "Focus.h"
#include "Pages.h"
#include "Sheets.h"
#include "Transfer.h"
#include "Table.h"

#include "base/Strings.h"
#include "daemon2/Ipc.h"

#include <algorithm>
#include <memory>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;

namespace {

void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }

std::string plainKind(const std::string &k) { return k == "composer" ? "artist" : k; }

// {oid} for one, {oids} for more, neither for the open page's own. A folder is always a list: the tracks in it.
Json target(const std::string &kind, const std::vector<std::string> &oids)
{
    Json a{{"kind", kind}};
    if (oids.size() > 1 || (kind == "folder" && !oids.empty()))
        a["oids"] = oids;
    else
        a["oid"] = oids.empty() ? std::string() : oids[0];
    return a;
}

} // namespace

void act(const std::string &kind, const std::vector<std::string> &oids, const std::string &action, Json args)
{
    Json a = target(kind, oids);
    a["action"] = action;
    a["args"] = std::move(args);
    call("itemAction", a);
}

namespace {


void focusBrowser(const std::string &page, const std::string &column, const std::string &id, const std::string &text)
{
    const Json view{{"focus", Json::array({Json{{"column", column}, {"id", id}, {"text", text}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}};
    setView(page, view);
    App::get().open(page);
}

// The entries that have nothing behind them on this Mac (yet).
bool leftOut(const Json &e, const std::string &kind)
{
    const std::string id = jstr(e, "id");
    return id.starts_with("arc") || id == "contributeEssentials" || (id == "edit" && !canEdit(kind));
}

// How often this profile has played a track.
void setPlayCount(const std::string &oid, const std::string &title, int plays)
{
    auto made = std::make_unique<Dialog>("Set Play Count", 380, 122);
    Dialog *d = made.get();
    auto *label = d->add<Paragraph>("Times this profile has played “" + title + "”:");
    auto *field = d->add<TextField>();
    field->set(std::to_string(plays));
    const auto number = [field] {
        const auto n = base::parseInt32(base::trimmed(field->text()));
        return n && *n >= 0 ? *n : -1;
    };
    d->button("Set", [oid, number] {
        call("trackPlayCount", Json{{"oid", oid}, {"count", number()}});
        return true;
    });
    d->cancelButton();
    d->sideButton("Use Recorded Plays", [oid] {
        call("trackPlayCount", Json{{"oid", oid}, {"count", nullptr}});
        return true;
    });
    field->changed = [d, number] { d->enableDefault(number() >= 0); };
    d->arrange = [label, field](Rect r) {
        const int h = label->fit(widthOf(r));
        label->place(box(r.left, r.top, widthOf(r), h));
        field->place(rect(r.left, r.top + h + 6, r.left + 90, r.top + h + 28));
    };
    App::get().show(std::move(made));
    d->focus(field);
    field->selectAll();
}

void runEntry(const Json &tm, const Json &e, const std::vector<std::string> &oids)
{
    App &app = App::get();
    const std::string id = jstr(e, "id"), kind = jstr(tm, "kind"), ck = plainKind(kind), title = jstr(tm, "title");
    const Json &c = jget(e, "call"), &open = jget(e, "open"), &hint = jget(tm, "hint");
    const std::string oid = oids.empty() ? std::string() : oids[0];
    if (id == "addTag") {
        pickTags(kind == "queue" ? "queue" : ck, oids);
    } else if (id == "removeFromTag") {
        call("loadTagsFor", target(ck, oids));
        call("tagItem", Json{{"tag", jstr(hint, "tagOid")}, {"on", false}});
    } else if (id == "removeFromPlaylist") {
        act(kind, oids, "removeFromPlaylist", Json{{"item", jstr(hint, "playlistItem")}});
    } else if (id == "goAlbum") {
        app.open("album", Json{{"key", jstr(open, "key")}});
    } else if (id == "goArtist" || id == "goComposer" || id == "goPerformer") {
        app.open("artist", jstr(open, "key").empty() ? Json{{"oid", jstr(open, "oid")}} : Json{{"key", jstr(open, "key")}});
    } else if (id == "goWork") {
        app.open("work", Json{{"key", jstr(open, "key")}});
    } else if (id == "viewAlbums" || id == "viewTracks") {
        focusBrowser(id == "viewAlbums" ? "albums" : "tracks", kind == "composer" ? "composers" : "performers", jstr(open, "performer"), title);
    } else if (id == "edit") {
        Json about = hint.is_object() ? hint : Json::object();
        about["title"] = title;
        editItems(kind, oids, about);
    } else if (id == "deleteTag") {
        const size_t n = std::max<size_t>(1, oids.size());
        ask(n == 1 ? "Are you sure you want to delete the tag “" + title + "”?" : "Are you sure you want to delete " + std::to_string(n) + " tags?", "The music stays in your library.",
            {{"Cancel"}, {"Delete", [oids, oid, n] {
                              n == 1 ? call("deleteTag", Json{{"oid", oid}}) : call("deleteTags", Json{{"oids", oids}});
                              call("loadList", Json{{"name", "tags"}});
                          }}});
    } else if (id == "deletePlaylist") {
        const size_t n = std::max<size_t>(1, oids.size());
        ask(n == 1 ? "Are you sure you want to delete the playlist “" + title + "”?" : "Are you sure you want to delete " + std::to_string(n) + " playlists?", n == 1 ? "Playlists from your hard drive will be permanently deleted. Playlists from streaming services will be removed from that service." : "Deleting playlists cannot be undone.",
            {{"Cancel"}, {"Delete", [oids, oid, n] { n == 1 ? call("deletePlaylist", Json{{"oid", oid}}) : call("deletePlaylists", Json{{"oids", oids}}); }}});
    } else if (id == "setPlayCount") {
        setPlayCount(jstr(e, "oid").empty() ? oid : jstr(e, "oid"), title, jint(e, "plays"));
    } else if (id == "copy") {
        copyToFolder(oid, title + " (copy)");
    } else if (id == "move") {
        movePlaylists({oid});
    } else if (id == "share" || id == "shareLink") {
        const Json &args = jget(c, "args");
        const std::string k = jstr(args, "kind");
        shareItem(k.empty() ? (ck == "album" || ck == "artist" ? ck : "track") : k, jstr(args, "oid").empty() ? oid : jstr(args, "oid"), jget(jget(tm, "menu"), "header"));
    } else if (id == "export") {
        exportItems(ck, title, jstr(c, "method").empty() ? "itemExport" : jstr(c, "method"), jget(c, "args").is_object() ? jget(c, "args") : target(ck, oids));
    } else if (id == "goFolder") {
        call(jstr(c, "method"), jget(c, "args"));   // folderResolved opens it
    } else if (c.is_object()) {
        call(jstr(c, "method"), jget(c, "args"));
    } else if (open.is_object()) {
        openItem(open, jstr(open, "page"), false);
    }
}

} // namespace

ItemMenu::ItemMenu()
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(300);
    m_soon.setCallback([this] { request(); });
    Backend::get().changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("trackMenu"))
            answered();
    });
}

void ItemMenu::about(Chosen c)
{
    if (c == m_now)
        return;
    m_now = std::move(c);
    m_answer.reset();
    m_wait.clear();
    m_then.clear();
    m_open = false;
    m_now.kind.empty() ? m_soon.stop() : m_soon.start();
}

void ItemMenu::openAt(Point where)
{
    Entries all = std::move(m_first), item = m_answer ? build(m_answer) : Entries{};
    if (!all.empty() && !item.empty())
        all.push_back(line());
    all.insert(all.end(), std::make_move_iterator(item.begin()), std::make_move_iterator(item.end()));
    contextualMenu(where, all);
}

void ItemMenu::contextual(Chosen c, Point where, Entries first)
{
    if (c.kind.empty())
        return;
    m_first = std::move(first);
    if (c == m_now && ready()) {
        openAt(where);
        return;
    }
    m_now = std::move(c);
    m_answer.reset();
    m_then.clear();
    m_where = where;
    m_soon.stop();
    request();
    m_open = true;
}

void ItemMenu::request()
{
    Json a = target(m_now.kind, m_now.oids);
    if (!m_now.all.empty()) {
        a.erase("oid");
        a["page"] = m_now.all;
        a["all"] = true;
    }
    Json hint = m_now.hint;
    hint["smallscreen"] = false;
    hint["plainRows"] = true;   // no hearts and links in a table's rows and under covers
    hint["req"] = m_wait = std::to_string(++m_count);   // comes back as trackMenu.req
    a["hint"] = hint;
    call("itemMenu", a);
}

void ItemMenu::answered()
{
    const Json &tm = Backend::get().prop("trackMenu");
    if (m_wait.empty() || jstr(tm, "req") != m_wait || !jget(tm, "menu").is_object())
        return;
    const bool others = !m_now.all.empty() || m_now.kind == "folder";   // the tracks it stands for
    auto answer = std::make_shared<Answer>(tm, others ? std::vector<std::string>() : m_now.oids);
    if (others)
        for (const Json &o : asArray(jget(tm, "oids")))
            answer->oids.push_back(o.is_string() ? o.get<std::string>() : std::to_string(o.get<uint64_t>()));
    if (answer->oids.empty() && !jstr(tm, "oid").empty())
        answer->oids = {jstr(tm, "oid")};
    answer->menu.erase("oids");
    answer->menu["hint"] = m_now.hint;
    m_answer = std::move(answer);
    if (std::exchange(m_open, false))
        openAt(m_where);
    if (const std::string text = std::exchange(m_then, {}); !text.empty()) {
        for (const Entry &e : build(m_answer))
            if (e.text == text && e.enabled && e.run)
                return e.run();
        SysBeep(30);
    }
}

void ItemMenu::whenReady(const std::string &text)
{
    m_then = text;
    if (m_soon.isActive()) {
        m_soon.stop();
        request();
    }
}

Entries ItemMenu::entries() const
{
    if (ready())
        return build(m_answer);
    return {{.text = m_now.kind.empty() ? "Nothing Selected" : "One Moment…", .run = {}, .enabled = false}};
}

Entries ItemMenu::build(const std::shared_ptr<const Answer> &answer)
{
    const Json &tm = answer->menu;
    const std::vector<std::string> &oids = answer->oids;
    const Json &menu = jget(tm, "menu"), &head = jget(menu, "header");
    const std::string kind = jstr(tm, "kind"), ck = plainKind(kind), heart = jstr(head, "heart");
    const std::string oid = oids.empty() ? std::string() : oids[0];
    Entries out;
    for (const Json &p : jget(menu, "play")) {
        const std::string how = jstr(p, "how");
        out.push_back({.text = capitals(jstr(p, "label")) + (how == "queue" ? queueTime() : ""), .run = [answer, kind, oid, how] {
                           const Json &tm = answer->menu;
                           const std::vector<std::string> &oids = answer->oids;
                           const Json &hint = jget(tm, "hint");
                           const bool from = how.ends_with("FromHere");
                           if (from && hint.contains("trackIndex"))
                               call("playAlbumTrack", Json{{"index", jget(hint, "trackIndex")}, {"how", how}});
                           else if (from && !jstr(hint, "playlistItem").empty())
                               call("playPlaylist", Json{{"how", how}, {"from", jstr(hint, "playlistItem")}, {"playlist", ""}});
                           else if (oids.size() > 1)
                               call("playSelection", Json{{"kind", kind}, {"oids", oids}, {"how", how}});
                           else if (kind == "album")
                               call("playAlbum", Json{{"key", jstr(tm, "albumKey").empty() ? oid : jstr(tm, "albumKey")}, {"how", how}});
                           else if (kind == "playlist")
                               call("playPlaylist", Json{{"how", how}, {"from", ""}, {"playlist", oid}});
                           else if (kind == "work")
                               call("playWork", Json{{"how", how}, {"oid", oid}});
                           else
                               act(kind, oids, how);
                       }});
    }
    if (!out.empty())
        out.push_back(line());
    if (!heart.empty())
        out.push_back({.text = "Favorite", .run = [ck, answer, heart] { act(ck, answer->oids, heart); }, .checked = heart != "favorite"});
    for (const Json &q : jget(menu, "quick")) {
        const std::string id = jstr(q, "id");
        const bool selected = jbool(q, "selected");
        out.push_back({.text = capitals(jstr(q, "label")) + (id == "playlist" || id == "tag" ? "…" : ""), .run = [answer, id, kind, ck, oid, selected] {
                           const Json &tm = answer->menu;
                           const std::vector<std::string> &oids = answer->oids;
                           if (id == "library" && kind == "station") {
                               const auto change = [oid](bool on) { call("stationLibrary", Json{{"oid", oid}, {"add", on}}); };
                               if (selected)
                                   ask("Are you sure you want to remove 1 station from your library?", "", {{"Cancel"}, {"Delete Station", [change] { change(false); }}});
                               else
                                   change(true);
                           } else if (id == "library") {
                               selected ? call("previewDelete", target(ck, oids)) : act(ck, oids, "addLibrary");
                           } else if (id == "playlist") {
                               pickPlaylist(ck, oids);
                           } else if (id == "listenLater") {
                               if (!selected && !jbool(tm, "listenLater")) {
                                   act(ck, oids, "listenLater");
                               } else if (oids.size() > 1) {
                                   act(ck, oids, "removeListenLater");
                               } else {
                                   const bool queue = kind == "queue";
                                   call("removeListenLater", Json{{"kind", queue ? "track" : ck}, {"oid", queue ? jstr(tm, "trackOid") : oid}, {"title", jstr(tm, "title")}});
                               }
                           } else {
                               pickTags(kind == "queue" ? "queue" : ck, oids);
                           }
                       }, .enabled = jbool(q, "enabled")});
    }
    bool first = true;
    for (const Json &e : jget(menu, "entries")) {   // not asArray: that is a copy, and each names all the ids
        if (leftOut(e, kind))
            continue;
        if (std::exchange(first, false) && !out.empty())
            out.push_back(line());
        const std::string id = jstr(e, "id");
        const bool names = id == "goArtist" || id == "goComposer" || id == "goPerformer" || id == "goWork";   // somebody's or something's
        out.push_back({.text = (names && jstr(e, "label") != "Go to composition" ? jstr(e, "label") : capitals(jstr(e, "label"))) + (id == "addTag" || id == "setPlayCount" ? "…" : ""), .run = [answer, e = &e] { runEntry(answer->menu, *e, answer->oids); }});
    }
    if (ck == "playlist" && oids.size() > 1) {
        size_t own = 0;   // a service's, as on Home, are not among them
        for (const Json &p : asArray(Backend::get().prop("playlistRows")))
            own += (jbool(p, "editable") || jbool(p, "smart")) && std::find(oids.begin(), oids.end(), jstr(p, "oid")) != oids.end();
        if (own == oids.size())
            out.push_back({.text = "Move…", .run = [oids] { movePlaylists(oids); }});
        out.push_back({.text = "Copy…", .run = [oids] { copyPlaylists(oids); }});
    }
    if (canMerge(ck, oids.size()))
        out.push_back({.text = kind == "work" ? "Merge Compositions…" : kind == "composer" ? "Merge Composers…" : "Merge Artists…", .run = [kind, answer] { mergeItems(kind, answer->oids); }});
    if (ck == "album" && oids.size() >= 2 && oids.size() <= 30)
        out.push_back({.text = "Group Alternate Versions…", .run = [oids] {
                           ask("Group these " + std::to_string(oids.size()) + " albums as versions of the same album?", "They appear as a single cover then. The others are under Versions in the album’s own menu.",
                               {{"Group", [oids] { call("versionsGroup", Json{{"oids", oids}}); }}, {"Cancel"}}, false);
                       }});
    return out;
}

// ---- tags

void pickTags(const std::string &kind, const std::vector<std::string> &oids)
{
    call("loadTagsFor", target(kind, oids));
    auto d = std::make_unique<Dialog>("Add to Tag", 340, 310);
    Dialog *raw = d.get();
    struct Shown {
        std::string group = "mine";
        std::vector<std::string> groups, names, tags;
    };
    const auto st = std::make_shared<Shown>();
    const auto refill = std::make_shared<std::function<void()>>();
    auto *whose = raw->add<PopUp>([st, refill](int i) {
        st->group = st->groups[size_t(i)];
        (*refill)();
    });
    auto *label = raw->add<Label>(kThemeSystemFont, teFlushRight);
    label->set("Find:");
    auto *find = raw->add<TextField>();
    auto *list = raw->add<CheckList>();
    raw->button("Done", [] { return true; });
    raw->sideButton("New Tag…", [] {
        askText("New Tag", "Name:", "", "Create", [](const std::string &name) { call("createTag", Json{{"name", name}, {"forAlbum", true}}); });
        return false;
    });
    raw->framed = {list};
    raw->arrange = [=](Rect r) {
        whose->place(box(r.left, r.top, 130, 20));
        label->place(rect(r.left + 134, r.top + 2, r.left + 176, r.top + 18));
        find->place(rect(r.left + 182, r.top, r.right, r.top + 22));
        list->place(rect(r.left, r.top + 32, r.right, r.bottom));
    };
    const auto fill = [=] {
        // One's own, those other profiles share, and each profile's.
        const Json tags = asArray(Backend::get().prop("tags"));
        const auto groupOf = [](const Json &t) { return jget(t, "mine") != Json(false) ? std::string("mine") : jbool(t, "shared") ? std::string("shared") : "p:" + jstr(t, "profile"); };
        std::vector<std::string> groups = {"mine"}, names = {"My Tags"};
        for (const Json &t : tags)
            if (const std::string g = groupOf(t); std::find(groups.begin(), groups.end(), g) == groups.end()) {
                groups.push_back(g);
                names.push_back(g == "shared" ? "Shared Tags" : jstr(t, "profileName").empty() ? "Profile" : jstr(t, "profileName"));
            }
        auto at = std::find(groups.begin(), groups.end(), st->group);
        if (at == groups.end())
            at = groups.begin();
        st->group = *at;
        if (names != st->names)
            whose->set(names, int(at - groups.begin()));
        st->groups = groups;
        st->names = names;
        const std::string q = base::toLowerAscii(base::trimmed(find->text()));
        std::vector<CheckList::Line> lines;
        st->tags.clear();
        for (const Json &t : tags)
            if (groupOf(t) == st->group && (q.empty() || base::toLowerAscii(jstr(t, "name")).find(q) != std::string::npos)) {
                lines.push_back({jstr(t, "name"), jbool(t, "partial") ? "Some" : "", jbool(t, "checked") ? 1 : jbool(t, "partial") ? 2 : 0});
                st->tags.push_back(jstr(t, "oid"));
            }
        list->empty = q.empty() ? "No tags yet" : "No tag is called that";
        list->set(std::move(lines));
    };
    *refill = fill;
    find->changed = fill;
    list->toggle = [st](int i) {
        if (size_t(i) >= st->tags.size())
            return;
        for (const Json &t : asArray(Backend::get().prop("tags")))
            if (jstr(t, "oid") == st->tags[size_t(i)])
                call("tagTarget", Json{{"tag", jstr(t, "oid")}, {"on", !jbool(t, "checked")}});
    };
    raw->watch({"tags"}, fill);
    fill();
    App::get().show(std::move(d));
    raw->focus(list);
}

// ---- playlists

// Roon looks for duplicates before it adds; its words and buttons come with the answer.
void addTo(const std::string &kind, const std::vector<std::string> &oids, const std::string &playlist, const std::string &name, const std::string &folder)
{
    const bool made = playlist.empty();
    const auto add = [=](bool onlyNew) {
        Json args = made ? Json{{"name", name}} : Json{{"playlist", playlist}};
        if (!folder.empty())
            args["folder"] = folder;
        if (onlyNew)
            args["excludeDuplicates"] = true;
        act(kind, oids, made ? "newPlaylist" : "playlist", args);
    };
    if (oids.empty() || kind == "tag" || kind == "genre" || kind == "folder") {
        add(false);
        return;
    }
    struct Wait {
        base::Lifetime life;
        bool done = false;
    };
    static std::unique_ptr<Wait> wait;   // one question at a time
    wait = std::make_unique<Wait>();
    Backend::get().changed.connect(wait->life, [=](const std::set<std::string> &names) {
        const Json pd = Backend::get().prop("playlistDuplicates");
        if (wait->done || !names.contains("playlistDuplicates") || !pd.is_object() || jstr(pd, "playlist") != playlist || (made && jstr(pd, "name") != name))
            return;
        wait->done = true;
        call("clearPlaylistDuplicates");
        if (jint(pd, "duplicates") <= 0) {
            add(false);
            return;
        }
        std::vector<Answer> answers;
        for (const Json &b : asArray(jget(pd, "buttons"))) {
            const std::string a = jstr(b, "action");
            answers.push_back({jstr(b, "label"), a == "add" ? std::function<void()>([add] { add(false); }) : a == "addNew" ? std::function<void()>([add] { add(true); }) : std::function<void()>()});
        }
        if (answers.empty())
            answers = {{"Skip Duplicates", [add] { add(true); }}, {"Add Anyway", [add] { add(false); }}};
        answers.push_back({"Cancel"});
        ask(firstOf(pd, {"text", "title"}), jstr(pd, "detail"), std::move(answers));
    });
    Json c = made ? Json{{"newPlaylist", true}, {"name", name}} : Json{{"playlist", playlist}};
    c["kind"] = kind == "artist" ? "performers" : kind == "playlist" ? "playlists" : kind == "performance" ? "performances" : "media";
    c["oids"] = oids;
    call("checkPlaylistDuplicates", c);
}


void newPlaylist(const std::string &in)
{
    askPlaylist("New Playlist", "Create", "", in, [](const std::string &name, const std::string &folder) { call("createPlaylist", Json{{"name", name}, {"folder", folder}}); });
}

void pickPlaylist(const std::string &kind, const std::vector<std::string> &oids)
{
    auto d = std::make_unique<Dialog>("Add to Playlist", 420, 300);
    Dialog *raw = d.get();
    auto *order = raw->add<PopUp>([](int) {});
    auto *find = raw->add<TextField>();
    auto *findLabel = raw->add<Label>(kThemeSmallSystemFont, teFlushRight);
    findLabel->set("Filter:");
    auto *list = raw->add<Table>(std::vector<Column>{{"Playlist", 230, [](const Json &r) { return jstr(r, "title"); }}, {"Contents", 140, [](const Json &r) { return jstr(r, "subtitle"); }}});
    const auto recent = std::make_shared<bool>(true);
    const auto folder = std::make_shared<std::string>();   // "": all of them
    const auto again = std::make_shared<std::function<void()>>();
    auto *within = raw->add<Button>("Folder", [] {});
    within->setMenu([=] {
        const auto show = [=](const std::string &id, const std::string &title) {
            return Entry{.text = title, .run = [=] {
                             *folder = id;
                             (*again)();
                         }, .checked = *folder == id};
        };
        Entries out = {show("", "All Playlists")};
        for (const Json &f : asArray(Backend::get().prop("playlistFolders")))
            out.push_back(show(jstr(f, "id"), jstr(f, "name")));
        return out;
    });
    const auto fill = [=] {
        const std::string q = base::toLowerAscii(base::trimmed(find->text()));
        std::vector<Json> v;
        for (const Json &p : asArray(Backend::get().prop("playlistRows"))) {
            const bool editable = !p.contains("editable") || jbool(p, "editable");
            if (editable && !jbool(p, "smart") && (folder->empty() || jstr(p, "folderId") == *folder) && (q.empty() || base::toLowerAscii(jstr(p, "title")).find(q) != std::string::npos))
                v.push_back(p);
        }
        const auto when = [](const Json &p) { return jget(p, "modified").is_number() ? jget(p, "modified").get<int64_t>() : 0; };
        std::stable_sort(v.begin(), v.end(), [&](const Json &a, const Json &b) { return *recent ? when(a) > when(b) : jstr(a, "sortKey") < jstr(b, "sortKey"); });
        list->rows.setList(Json(std::move(v)));
        raw->enableDefault(false);
    };
    *again = fill;
    order->set({"Recent", "By Name"}, 0);
    order->chosen([=](int i) {
        *recent = i == 0;
        fill();
    });
    find->changed = fill;
    raw->button("Add", [=] {
        const auto s = list->selection();
        if (s.empty())
            return false;
        addTo(kind, oids, jstr(list->rows.row(s[0]), "oid"), "");
        return true;
    });
    raw->cancelButton();
    if (kind != "artist" && kind != "playlist")
        raw->sideButton("New Playlist…", [=] {
            askPlaylist("New Playlist", "Create", base::trimmed(find->text()), *folder, [=](const std::string &name, const std::string &in) {
                addTo(kind, oids, "", name, in);
                App::get().close(raw);
            });
            return false;
        });
    list->selectionChanged = [=] { raw->enableDefault(list->selected() > 0); };
    list->open = [raw](int, bool) { raw->press(0); };
    raw->arrange = [=](Rect r) {
        order->place(box(r.left, r.top + 1, 90, 20));
        within->show(!asArray(Backend::get().prop("playlistFolders")).empty());
        within->place(box(r.left + 96, r.top + 1, within->width(), 20));
        findLabel->place(rect(r.right - 212, r.top + 3, r.right - 166, r.top + 19));
        find->place(rect(r.right - 160, r.top, r.right, r.top + 22));
        list->place(rect(r.left, r.top + 30, r.right, r.bottom));
    };
    raw->framed = {list};
    raw->watch({"playlistRows", "playlistFolders"}, fill);
    fill();
    App::get().show(std::move(d));
    raw->focus(find);
}

} // namespace loom::macos9
