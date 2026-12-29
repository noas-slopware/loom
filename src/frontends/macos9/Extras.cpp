#include "Extras.h"

#include "AlbumParts.h"
#include "App.h"
#include "FormRows.h"
#include "Pages.h"
#include "Sheets.h"

#include "base/System.h"
#include "daemon2/Ipc.h"
#include "daemon2/live/HttpFetch2.h"

#include <Movies.h>

#include <algorithm>
#include <format>
#include <memory>
#include <set>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;

namespace {

const Json &prop(const std::string &name) { return Backend::get().prop(name); }
void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }
std::string lasting(int minutes) { return minutes >= 60 ? std::format("{} h {:02} min", minutes / 60, minutes % 60) : std::to_string(minutes) + " min"; }

// The movie that plays, and the file it plays from.
struct Playing {
    Movie movie = nullptr;
    short file = 0;
    FSSpec spec{};
    base::Timer tasks;   // runs only while it plays

    ~Playing() { end(); }
    void end()
    {
        tasks.stop();
        if (movie) {
            StopMovie(movie);
            DisposeMovie(movie);
        }
        if (file) {
            CloseMovieFile(file);
            FSpDelete(&spec);
        }
        movie = nullptr;
        file = 0;
    }
};

Playing &playing()
{
    static Playing p;
    return p;
}

// QuickTime plays what is in a file; "" when it does.
std::string startMovie(const std::string &bytes, const std::string &name)
{
    long version = 0;
    if (Gestalt(gestaltQuickTimeVersion, &version) != noErr || (static_cast<unsigned long>(version) >> 24) < 6)
        return "Playing clips needs QuickTime 6 or later.";
    static const OSErr entered = EnterMovies();
    if (entered != noErr)
        return "QuickTime didn't start.";
    Playing &p = playing();
    p.end();
    short volume = 0;
    long folder = 0;
    if (FindFolder(kOnSystemDisk, kTemporaryFolderType, kCreateFolder, &volume, &folder) != noErr)
        return "There is no place for temporary files.";
    Str255 file;
    file[0] = static_cast<unsigned char>(std::min<size_t>(name.size(), 31));
    std::copy_n(name.begin(), file[0], file + 1);
    FSMakeFSSpec(volume, folder, file, &p.spec);
    FSpDelete(&p.spec);
    short out = 0;
    long count = long(bytes.size());
    if (FSpCreate(&p.spec, 'TVOD', 'M4A ', smSystemScript) != noErr || FSpOpenDF(&p.spec, fsWrPerm, &out) != noErr)
        return "The clip couldn't be saved.";
    const OSErr written = FSWrite(out, &count, bytes.data());
    FSClose(out);
    if (written != noErr) {
        FSpDelete(&p.spec);
        return "The clip couldn't be saved.";
    }
    short id = 0;
    if (OpenMovieFile(&p.spec, &p.file, fsRdPerm) != noErr || NewMovieFromFile(&p.movie, p.file, &id, nullptr, newMovieActive, nullptr) != noErr) {
        p.movie = nullptr;
        if (!p.file)
            FSpDelete(&p.spec);
        p.end();
        return "QuickTime can't play this clip.";
    }
    StartMovie(p.movie);
    return {};
}

} // namespace

SoundClip &SoundClip::get()
{
    static SoundClip c;
    return c;
}

void SoundClip::finish(const std::string &problem)
{
    playing().end();
    m_url.clear();
    ++m_turn;
    if (const auto f = std::exchange(m_stopped, {}))
        f(problem);
}

void SoundClip::stop()
{
    if (!m_url.empty())
        finish({});
}

void SoundClip::play(const std::string &url, std::function<void(const std::string &)> stopped)
{
    stop();
    m_url = url;
    m_stopped = std::move(stopped);
    const uint64_t turn = ++m_turn;
    daemon2::net::httpFetchAsync(base::Loop::instance(), {.url = url, .timeoutMs = 30000}, [this, turn](std::optional<daemon2::net::HttpResponse> r) {
        if (turn != m_turn)
            return;
        if (!r || r->status != 200 || r->body.empty())
            return finish("The clip couldn't be loaded.");
        if (const std::string problem = startMovie(std::string(r->body.begin(), r->body.end()), "Loom Legacy SoundClip"); !problem.empty())
            return finish(problem);
        base::Timer &t = playing().tasks;
        t.setInterval(100);
        t.setCallback([this] {
            MoviesTask(playing().movie, 0);
            if (IsMovieDone(playing().movie))
                finish({});
        });
        t.start();
    });
}

void essentialsDialog(const std::string &artist, int at)
{
    call("essentialsDeckLoad", Json{{"focus", at}});
    const ListDialog l = listDialog("Essentials", 500, 280, {{"", 32, [](const Json &r) { return std::string(!SoundClip::get().now().empty() && SoundClip::get().now() == jstr(r, "clipUrl") ? "♪" : ""); }, {}, teCenter},
                                                             {"Track", 170, [](const Json &r) { return jstr(r, "trackTitle"); }},
                                                             {"Album", 150, [](const Json &r) { return jstr(r, "subtitle"); }},
                                                             {"Shared By", 100, [](const Json &r) { return jstr(r, "sharer").empty() ? jstr(jget(r, "sharer"), "name") : jstr(r, "sharer"); }}}, false);
    const auto life = std::make_shared<bool>(true);   // of the dialog
    const auto fill = [l, artist] {
        const Json &cards = asArray(jget(prop("essentialsDeck"), "cards"));
        l.note->set(cards.empty() ? "Loading…" : "The Essentials of " + artist + ". They play on this Mac, not in your zone.");
        l.table->rows.setList(cards);
    };
    const auto play = [l, fill, alive = std::weak_ptr<bool>(life)] {
        const Json r = chosenRow(l.table);
        const std::string url = jstr(r, "clipUrl");
        if (url.empty())
            return false;
        if (SoundClip::get().now() == url) {
            SoundClip::get().stop();
            return false;
        }
        SoundClip::get().play(url, [fill, alive](const std::string &problem) {
            if (alive.expired())
                return;
            fill();
            if (!problem.empty())
                ask(problem, "", {{"OK"}});
        });
        fill();
        return false;
    };
    l.table->open = [play](int, bool) { play(); };
    const auto done = [life = life] {
        SoundClip::get().stop();
        call("essentialsDeckClear");
        return true;
    };
    l.table->selectionChanged = [l] {
        if (const auto s = l.table->selection(); !s.empty())
            call("essentialsDeckLoad", Json{{"focus", s[0]}});
    };
    l.dialog->button("Play/Stop", play);
    l.dialog->cancelButton("Done", [done] { done(); });
    l.dialog->sideButton("Album", [l, done] {
        const std::string key = jstr(chosenRow(l.table), "albumKey");
        if (key.empty())
            return false;
        App::get().open("album", Json{{"key", key}});
        return done();
    });
    l.dialog->needs(l.table);
    l.dialog->sideButton("Listen Later", [l] {
        if (const Json r = chosenRow(l.table); jbool(r, "listenLaterReady"))
            call("essentialsListenLater", Json{{"index", jget(r, "index")}});
        return false;
    });
    l.dialog->needs(l.table);
    l.dialog->sideButton("About Drops…", [] {
        ask("Drops is a music discovery app built around short song clips.", "Each Drop is a 10-30 second clip of a song with visuals and a caption from the person who shared it, so you can hear exactly what they heard in it.\n\nMake your own Drops, save finds to collections, and follow people whose taste you love.", {{"OK"}}, false);
        return false;
    });
    l.dialog->watch(std::set<std::string>{"essentialsDeck"}, fill);
    l.dialog->layout();
    fill();
    l.table->select(at);
}

namespace {

// Rows of {title | name, minutes}, the most played first.
ListDialog playedList(const std::string &title, const std::string &what)
{
    return listDialog(title, 520, 300, {{"#", 44, [](const Json &r) { return jstr(r, "_n"); }, {}, teFlushRight},
                                        {what, 330, [](const Json &r) { return jstr(r, "title").empty() ? jstr(r, "name") : jstr(r, "title"); }},
                                        {"Played", 100, [](const Json &r) { return lasting(jint(r, "minutes")); }, {}, teFlushRight}}, false);
}

Json numbered(const Json &rows)
{
    Json out = asArray(rows);
    int n = 0;
    for (Json &r : out)
        r["_n"] = std::to_string(++n);
    return out;
}

PopUp *popUpOver(const ListDialog &l, std::function<void(int)> chosen)
{
    auto *p = l.dialog->add<PopUp>(std::move(chosen));
    l.dialog->arrange = [l, p](Rect r) {
        p->place(rect(r.right - 130, r.top, r.right, r.top + 20));
        const int right = r.right - 136, height = l.note->fit(right - r.left);
        l.note->place(rect(r.left, r.top + 4, right, r.top + 4 + height));
        l.table->place(rect(r.left, r.top + std::max(28, height + 12), r.right, r.bottom));
    };
    return p;
}

} // namespace

void mostPlayedDialog(const std::string &kind, const std::string &title)
{
    static const std::vector<std::string> periods = {"week", "month", "year", "alltime"};
    const Json &now = prop("homeStatsPeriod");
    const std::string first = now.is_string() ? now.get<std::string>() : "week";
    call("homeStatsMore", Json{{"kind", kind}, {"period", first}});
    const ListDialog l = playedList(title, kind == "albums" ? "Release" : kind == "genres" ? "Genre" : "Artist");
    PopUp *p = popUpOver(l, [kind](int i) { call("homeStatsMore", Json{{"kind", kind}, {"period", periods[size_t(i)]}}); });
    p->set({"Last Week", "Last Month", "Last Year", "All Time"}, int(std::max<ptrdiff_t>(0, std::find(periods.begin(), periods.end(), first) - periods.begin())));
    const auto fill = [l, kind] {
        const Json &m = prop("homeStatsMore");
        const bool here = jstr(m, "kind") == kind;
        const Json &rows = asArray(jget(m, "rows"));
        l.note->set(!here || jbool(m, "loading") ? "Loading…" : jbool(m, "failed") ? "Roon didn't answer." : rows.empty() ? "Nothing was played." : "");
        l.table->rows.setList(here ? numbered(rows) : Json::array());
    };
    l.table->open = [l, kind](int i, bool apart) {
        const Json r = l.table->rows.row(i);
        App::get().close(l.dialog);
        openItem(r, kind == "albums" ? "album" : kind == "genres" ? "genre" : "artist", apart);
    };
    l.dialog->button("Done", [] {
        call("homeStatsMoreClear");
        return true;
    });
    l.dialog->watch(std::set<std::string>{"homeStatsMore"}, fill);
    l.dialog->layout();
    fill();
}

void listeningDialog(int first, int last)
{
    call("listeningDetails", Json{{"first", first}, {"last", last}});
    const auto shown = std::make_shared<std::string>("performers");
    const ListDialog l = playedList("Recent Listening", "Name");
    const auto fill = [l, shown] {
        const Json &d = prop("listeningDetails");
        const Json &rows = asArray(jget(d, *shown));
        l.note->set(jbool(d, "loading") || d.empty() ? "Loading…" : rows.empty() ? jstr(d, "header") + "  Nothing was played." : jstr(d, "header"));
        l.table->rows.setList(numbered(rows));
    };
    PopUp *p = popUpOver(l, [shown, fill](int i) {
        *shown = i == 1 ? "albums" : i == 2 ? "genres" : "performers";
        fill();
    });
    p->set({"Artists", "Albums", "Genres"}, 0);
    l.table->open = [l, shown](int i, bool apart) {
        const Json r = l.table->rows.row(i);
        App::get().close(l.dialog);
        openItem(r, *shown == "albums" ? "album" : *shown == "genres" ? "genre" : "artist", apart);
    };
    l.dialog->button("Done", [] {
        call("listeningDetailsClear");
        return true;
    });
    l.dialog->watch(std::set<std::string>{"listeningDetails"}, fill);
    l.dialog->layout();
    fill();
}

// ---- pictures to share: what is on it, then the picture the Core makes of that

void shareCard(const std::string &kind, const std::string &oid, const Json &about)
{
    struct Card {
        std::string comment, author;
        bool artist = true, album = true, track = true, date = false, genres = false, review = false, asked = false;
        std::set<int> lyrics;
        std::string rating;              // "editorial", "yours", or none
        Json credits = Json::array(), albums = Json::array(), similar = Json::array();
    };
    const auto c = std::make_shared<Card>();
    for (const Json &p : asArray(prop("profiles")))
        if (jget(p, "id") == prop("profileId"))
            c->author = jstr(p, "name");
    call("shareCardOpen", Json{{"kind", kind}, {"oid", oid}});
    if (kind == "track")
        call("shareCardLyrics");
    const std::string what = kind == "artist" ? "artist" : kind == "track" ? "track" : "album";
    const auto rows = [=](FormDialog &d) {
        const Json &s = prop("shareCard");
        std::vector<FormRow> f;
        if (jbool(s, "failed") || !jstr(s, "error").empty())
            f.push_back(note("Roon couldn't make the picture."));
        else if (jbool(s, "generating"))
            f.push_back(note("Making the picture…"));
        f.push_back(field("comment", "Comment", c->comment, [c](const std::string &t) { c->comment = t; }));
        f.push_back(field("name", "Your name", c->author, [c](const std::string &t) { c->author = t; }));
        if (!jstr(about, "artist").empty() || kind == "artist")
            f.push_back(check("Share artist", c->artist, [c](bool on) { c->artist = on; }));
        if (kind != "artist")
            f.push_back(check("Share album title", c->album, [c](bool on) { c->album = on; }));
        if (kind == "track")
            f.push_back(check("Share track title", c->track, [c](bool on) { c->track = on; }));
        if (!jstr(about, "date").empty())
            f.push_back(check("Share date", c->date, [c](bool on) { c->date = on; }));
        if (!asArray(jget(about, "genres")).empty())
            f.push_back(check("Share genres", c->genres, [c](bool on) { c->genres = on; }));
        if (kind == "album" && (jint(about, "rating") > 0 || jint(about, "profileRating") > 0)) {
            std::vector<Option> ratings = {{"Do not show rating", ""}};
            if (jint(about, "rating") > 0)
                ratings.push_back({"Editorial rating", "editorial"});
            if (jint(about, "profileRating") > 0)
                ratings.push_back({"Your rating", "yours"});
            f.push_back(choice("rating", "Share rating", ratings, c->rating, [c](const Json &v) { c->rating = v.get<std::string>(); }));
        }
        const auto pick = [&](Json Card::*list, const char *title, const char *pool, const std::string &one, const std::string &detail) {
            const Json from = asArray(jget(about, pool));
            if (from.empty())
                return;
            const Json now = (*c).*list;
            f.push_back(head(title));
            const auto text = [](const Json &x) { return firstOf(x, {"title", "name"}) + (jstr(x, "role").empty() ? "" : ", " + jstr(x, "role")); };
            for (size_t i = 0; i < now.size(); ++i)
                f.push_back(buttons({{"Remove", [c, list, i, d = &d] {
                                          ((*c).*list).erase(i);
                                          d->redo();
                                      }}}, text(now[i])));
            f.push_back(buttons({{one + "…", [c, list, from, text, one, detail, d = &d] {
                                      const ListDialog l = listDialog(one, 360, 280, {{"Name", 200, [](const Json &r) { return firstOf(r, {"title", "name"}); }}, {detail, 110, [](const Json &r) { return firstOf(r, {"role", "date", "year"}); }}}, true);
                                      l.table->rows.setList(from);
                                      l.filter->changed = [l] { l.table->rows.filter(l.filter->text()); };
                                      const auto add = [l, c, list, d, alive = d->life()] {
                                          const Json r = chosenRow(l.table);
                                          if (r.empty() || !alive)
                                              return false;
                                          Json &to = (*c).*list;
                                          if (std::find(to.begin(), to.end(), r) == to.end())
                                              to.push_back(r);
                                          d->redo();
                                          return true;
                                      };
                                      l.dialog->button("Add", add);
                                      l.dialog->needs(l.table);
                                      l.dialog->cancelButton();
                                      l.table->open = [l, add](int, bool) {
                                          if (add())
                                              App::get().close(l.dialog);
                                      };
                                      l.dialog->layout();
                                  }}}));
        };
        pick(&Card::credits, "Share credits", "credits", "Add Credit", "Role");
        pick(&Card::albums, "Share albums", "albums", "Add Album", "Released");
        pick(&Card::similar, "Share related artists", "similar", "Add Artist", "");
        if (kind == "album")
            f.push_back(check("Share album review", c->review, [c](bool on) { c->review = on; }));
        if (const Json &lines = asArray(jget(s, "lyricsLines")); kind == "track" && !lines.empty()) {
            f.push_back(head("Lyrics", "Up to 8 lines."));
            for (int i = 0; i < int(lines.size()); ++i) {
                const std::string text = lines[size_t(i)].is_string() ? lines[size_t(i)].get<std::string>() : jstr(lines[size_t(i)], "text");
                if (text.empty())
                    continue;
                FormRow r = check(text, c->lyrics.contains(i), [c, i, d = &d](bool on) {
                    on ? void(c->lyrics.insert(i)) : void(c->lyrics.erase(i));
                    d->redo();
                });
                r.enabled = c->lyrics.contains(i) || c->lyrics.size() < 8;
                f.push_back(std::move(r));
            }
        }
        return f;
    };
    showForm("Share a Picture of This " + std::string(what == "artist" ? "Artist" : what == "track" ? "Track" : "Album"), 420, 300, {"shareCard"}, rows, [=](FormDialog &d) {
        d.button("Make Picture", [=, form = d.form] {
            form->commit();
            const auto list = [](const Json &genres) {
                Json out = Json::array();
                for (const Json &g : asArray(genres))
                    out.push_back(g.is_string() ? g : Json(jstr(g, "name")));
                return out;
            };
            Json a{{"quote", c->comment}, {"author", c->author}, {"credits", c->credits}};
            if (!c->rating.empty())
                a["rating"] = jint(about, c->rating == "yours" ? "profileRating" : "rating");
            const std::string title = jstr(about, "title"), artist = jstr(about, "artist"), album = jstr(about, "album");
            if (c->artist)
                a["artistName"] = kind == "artist" ? title : artist;
            if (kind != "artist" && c->album)
                a["albumTitle"] = kind == "album" ? title : album;
            if (kind == "track" && c->track)
                a["trackTitle"] = title;
            if (c->date)
                a["date"] = jstr(about, "date");
            if (c->genres)
                a["genres"] = list(jget(about, "genres"));
            if (kind == "album")
                a["review"] = c->review;
            if (kind == "track") {
                Json lines = Json::array();
                const Json &all = asArray(jget(prop("shareCard"), "lyricsLines"));
                for (const int i : c->lyrics)
                    if (size_t(i) < all.size())
                        lines.push_back(all[size_t(i)].is_string() ? all[size_t(i)] : Json(jstr(all[size_t(i)], "text")));
                a["lyrics"] = std::move(lines);
            }
            if (kind == "artist") {
                a["albums"] = c->albums;
                a["similar"] = c->similar;
            }
            c->asked = true;
            call("shareCardGenerate", a);
            return false;
        });
        d.cancelButton("Done", [] { call("shareCardClose"); });
        d.enableDefault(false);
        d.watch(std::set<std::string>{"shareCard"}, [c, title = jstr(about, "title"), d = &d] {
            const Json &s = prop("shareCard");
            d->enableDefault(jbool(s, "ready") && !jbool(s, "generating"));
            if (!c->asked || !jbool(s, "generated") || jstr(s, "imageUrl").empty())
                return;
            c->asked = false;
            showPicture(jstr(s, "imageUrl"), title, true);
            call("shareCardShared");
        });
    });
}

} // namespace loom::macos9
