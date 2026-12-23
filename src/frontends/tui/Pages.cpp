// Detail pages beyond the album and artist lists: the album / artist info panels (facts, review, credits,
// versions, strips), composition, mix, tag, playlist and genre pages. Rows come from the live props.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::formatTime;
using client2::sanitize;

namespace {

std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }

std::string stars(int halves)
{
    if (halves <= 0)
        return "not rated";
    std::string out;
    for (int i = 0; i < 5; ++i)
        out += halves >= 2 * (i + 1) ? "★" : halves == 2 * i + 1 ? "½" : "☆";
    return out;
}

} // namespace

// A section of album / artist / work cards: Enter opens (or plays a track), M opens the card's item menu.
void App::addStrip(std::vector<PRow> &rows, const std::string &title, const Json &items, const std::string &kindDefault, const std::string &context)
{
    if (!items.is_array() || items.empty())
        return;
    rows.push_back(pHead(sanitize(title)));
    for (const auto &it : items) {
        const Json row = it;
        std::string kind = jstr(row, "kind").empty() ? kindDefault : jstr(row, "kind");
        const std::string name = !s(row, "title").empty() ? s(row, "title") : s(row, "name");
        std::string sub = !s(row, "artist").empty() ? s(row, "artist") : s(row, "subtitle");
        if (!s(row, "date").empty() && kind == "album")
            sub += (sub.empty() ? "" : " · ") + s(row, "date");
        rows.push_back(pItem(name, sub, [this, row, kind] {
            if (kind == "album" || kind == "show") {
                closePanels();
                openAlbum(jstr(row, "key"));
            } else if (kind == "artist" || kind == "composer") {
                closePanels();
                openArtist(jstr(row, "key"));
            } else if (kind == "work") {
                openWork(jstr(row, "key"));
            } else if (kind == "track") {
                playItem(row, "track", "now");
            } else if (kind == "playlist" || kind == "mix") {
                playItem(row, kind, "now");
            }
        }, [this, row, kind, context] { openRowMenu(row, kind, context); }));
    }
}

void App::addChips(std::vector<PRow> &rows, const std::string &label, const Json &items, const std::function<void(const Json &)> &open)
{
    if (!items.is_array() || items.empty())
        return;
    for (const auto &it : items) {
        const Json row = it;
        const std::string name = it.is_string() ? sanitize(it.get<std::string>()) : !s(it, "name").empty() ? s(it, "name") : s(it, "title");
        rows.push_back(pItem(label + ": " + name, "", [open, row] { open(row); }));
    }
}

// --- album ------------------------------------------------------------------------------------------------------------

void App::openAlbumInfo()
{
    pushPanel("Album info", [this](std::vector<PRow> &rows) {
        const Json &a = m_store.prop("album");
        if (jstr(a, "key") != m_albumKey)
            return;
        const std::string oid = jstr(a, "oid");
        rows.push_back(pHead(s(a, "title")));
        for (const auto &ar : jget(a, "artists")) {
            const std::string key = jstr(ar, "key");
            rows.push_back(pItem("Go to " + s(ar, "name"), "", [this, key] {
                closePanels();
                openArtist(key);
            }));
        }
        rows.push_back(pField("Length", jint(a, "lengthSeconds") ? formatTime(jdouble(a, "lengthSeconds")) : std::string(), nullptr));
        auto fact = [&](const char *label, const std::string &v) {
            if (!v.empty())
                rows.push_back(pField(label, v, nullptr));
        };
        fact("Type", s(a, "typeLine").empty() ? s(a, "typeName") : s(a, "typeLine"));
        fact("Format", s(a, "formatLong").empty() ? s(a, "formatName") : s(a, "formatLong"));
        if (jdouble(a, "loudnessRange") > 0) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.0f", jdouble(a, "loudnessRange"));
            fact("Dynamic range", std::string(buf) + " dB");
        }
        fact("Version", s(a, "version"));
        fact("Released", s(a, "releaseDate"));
        if (s(a, "originalReleaseDate") != s(a, "releaseDate"))
            fact("Originally released", s(a, "originalReleaseDate"));
        fact("Recorded", s(a, "recordingStartDate") + (s(a, "recordingEndDate").empty() ? "" : " - " + s(a, "recordingEndDate")));
        fact("Added", s(a, "added"));
        for (const auto &l : jget(a, "labels"))
            fact("Label", l.is_string() ? sanitize(l.get<std::string>()) : s(l, "name"));
        fact("Catalog number", s(a, "catalogNumber"));
        fact("Product code", s(a, "productCode"));
        fact("Country", s(a, "country"));
        if (jint(a, "imageCount"))
            rows.push_back(pText(std::to_string(jint(a, "imageCount")) + " Images (pictures open in the GUI frontends)", true));
        if (jget(a, "documents").is_array() && !jget(a, "documents").empty())
            rows.push_back(pText(std::to_string(jget(a, "documents").size()) + (jget(a, "documents").size() == 1 ? " PDF" : " PDFs") + " (they open in a viewer, not here)", true));
        if (!jbool(a, "identified")) {
            rows.push_back(pText("Unidentified", false));
            rows.back().err = true;
        }
        if (jbool(a, "isDuplicate"))
            rows.push_back(pText("Duplicate", true));
        rows.push_back(pHead("This album"));
        rows.push_back(pToggle("Favorite", jbool(a, "favorite"), [this, oid, on = jbool(a, "favorite")] {
            m_ipc.call("itemAction", Json{{"kind", "album"}, {"oid", oid}, {"action", on ? "unfavorite" : "favorite"}, {"args", Json::object()}});
        }));
        rows.push_back(pToggle("Listen Later", jbool(a, "listenLater"), [this, oid, on = jbool(a, "listenLater"), t = jstr(a, "title")] {
            if (on)
                m_ipc.call("removeListenLater", Json{{"kind", "album"}, {"oid", oid}, {"title", t}});
            else
                m_ipc.call("itemAction", Json{{"kind", "album"}, {"oid", oid}, {"action", "listenLater"}, {"args", Json::object()}});
        }));
        if (!jbool(a, "inLibrary") && jstr(a, "source") != "local")
            rows.push_back(pItem("Add to Library", "", [this, oid] { m_ipc.call("itemAction", Json{{"kind", "album"}, {"oid", oid}, {"action", "addLibrary"}, {"args", Json::object()}}); }));
        if (arcMode())
            addArcDownloadRow(rows, "album", oid.empty() ? m_albumKey : oid, jbool(a, "downloadable"));
        if (feature("metadataEdit"))
            rows.push_back(pToggle("Pick", jbool(a, "isPick"), [this, oid, on = jbool(a, "isPick")] { m_ipc.call("albumPick", Json{{"oid", oid}, {"on", !on}}); }));
        const int mine = int(base::jint64Or(a, "profileRating", -1));
        rows.push_back(pItem("Rating", mine >= 0 ? stars(mine) : "not rated", [this, oid] {
            std::vector<MenuItem> items;
            items.push_back({"Clear rating", 0, [this, oid] { m_ipc.call("albumRating", Json{{"oid", oid}, {"stars", 0}}); }});
            for (int h = 1; h <= 10; ++h)
                items.push_back({stars(h), 0, [this, oid, h] { m_ipc.call("albumRating", Json{{"oid", oid}, {"stars", h}}); }});
            openMenu("Rating", std::move(items));
        }));
        if (jint(a, "rating") > 0)
            rows.push_back(pField("Editorial rating", stars(int(jint(a, "rating"))), nullptr));
        if (feature("metadataEdit"))
            rows.push_back(pToggle("Hidden", jbool(a, "hidden"), [this, oid, on = jbool(a, "hidden")] { m_ipc.call("libHide", Json{{"kind", "album"}, {"oids", Json::array({oid})}, {"hide", !on}}); }));
        for (const auto &c : jget(a, "completeAlbum")) {
            const std::string svc = jstr(c, "service"), id = jstr(c, "id");
            rows.push_back(pItem(s(c, "text"), "", [this, svc, id] { m_ipc.call("openStreamingAlbum", Json{{"service", svc}, {"id", id}}); }));
        }
        rows.push_back(pHead("More"));
        rows.push_back(pItem("Credits", "", [this] { openAlbumCredits(); }));
        if (jget(a, "versions").is_array() && jget(a, "versions").size() > 1)
            rows.push_back(pItem("Other versions", std::to_string(jget(a, "versions").size()), [this] { openAlbumVersions(); }));
        addChips(rows, "Genre", jget(a, "genres"), [this](const Json &g) { openGenreByName(jstr(g, "name").empty() && g.is_string() ? g.get<std::string>() : jstr(g, "name")); });
        addChips(rows, "Tag", jget(a, "tags"), [this](const Json &t) { openTagByKey(jstr(t, "key"), jstr(t, "name")); });
        // Review (Roon's text; the source selector is one block per source).
        const Json &reviews = jget(a, "reviews");
        if (reviews.is_array() && !reviews.empty()) {
            rows.push_back(pHead("Review"));
            for (const auto &r : reviews) {
                const std::string src = (jstr(r, "source").empty() ? std::string("Roon") : s(r, "source")) + (jstr(r, "language").empty() ? "" : " " + s(r, "language"));
                rows.push_back(pText(src + (s(r, "author").empty() ? "" : ", " + s(r, "author")), true));
                addWrapped(rows, jstr(r, "text"));
                for (const auto &m : jget(r, "mentions")) {
                    const Json mm = m;
                    rows.push_back(pItem("Mentioned in this review: " + (s(m, "name").empty() ? s(m, "title") : s(m, "name")), "", [this, mm] {
                        closePanels();
                        if (jstr(mm, "kind") == "album")
                            openAlbum(jstr(mm, "key"));
                        else
                            openArtist(jstr(mm, "key"));
                    }));
                }
            }
        }
        addStrip(rows, "More from " + s(a, "artist"), jget(a, "moreFromArtist"), "album", "grid");
        addStrip(rows, "Similar artists", jget(a, "similarPerformers"), "artist", "grid");
        for (const auto &g : jget(a, "moreFromGenre"))
            addStrip(rows, "Explore " + s(g, "title") + " " + s(g, "subheader"), jget(g, "albums"), "album", "grid");
    }, "Enter: open   M: menu of the row   Esc: back");
}

void App::openAlbumCredits()
{
    pushPanel("Credits", [this](std::vector<PRow> &rows) {
        const Json &a = m_store.prop("album");
        std::string last;
        for (const auto &c : jget(a, "credited")) {
            const std::string sec = jstr(c, "section");
            if (sec != last && !sec.empty()) {
                rows.push_back(pHead(sanitize(sec)));
                last = sec;
            }
            const Json row = c;
            rows.push_back(pItem(s(c, "name"), s(c, "role") + (jint(c, "trackCount") ? "  (" + std::to_string(jint(c, "trackCount")) + (jint(c, "trackCount") == 1 ? " track)" : " tracks)") : std::string()), [this, row] {
                if (jstr(row, "role") == "Label")
                    openLabelBrowser(jstr(row, "name"));   // Roon: a Label credit goes to the album browser
                else if (jget(row, "tracks").is_array() && !jget(row, "tracks").empty())
                    openCreditListing(row);
                else {
                    closePanels();
                    openArtist(jstr(row, "key"));
                }
            }, [this, row] { openRowMenu(row, "artist", "credits"); }));
        }
        if (rows.empty())
            rows.push_back(pText("No credits.", true));
    });
}

void App::openAlbumVersions()
{
    pushPanel("Other versions of this album", [this](std::vector<PRow> &rows) {
        const Json &a = m_store.prop("album");
        for (const auto &v : jget(a, "versions")) {
            const Json row = v;
            const std::string oid = jstr(v, "oid");
            std::string sub = s(v, "tracksText") + (s(v, "formatText").empty() ? "" : " · " + s(v, "formatText"));
            if (jbool(v, "primary"))
                sub += " · Primary version";
            if (jbool(v, "current"))
                sub += " · Currently viewing";
            rows.push_back(pItem(s(v, "title") + (s(v, "version").empty() ? "" : " (" + s(v, "version") + ")"), sub, [this, row] {
                if (!jbool(row, "current")) {
                    closePanels();
                    openAlbum(jstr(row, "key"));
                }
            }, [this, row, oid] {
                std::vector<MenuItem> items;
                if (feature("metadataEdit") && jbool(row, "grouped") && !jbool(row, "primary"))
                    items.push_back({"Make primary", 0, [this, oid] { m_ipc.call("versionsMakePrimary", Json{{"oid", oid}}); }});
                if (feature("metadataEdit") && jbool(row, "grouped") && !jbool(row, "primary"))
                    items.push_back({"Remove from group", 0, [this, oid] { m_ipc.call("versionsRemove", Json{{"oid", oid}}); }});
                if (jbool(row, "canAddToLibrary"))
                    items.push_back({"Add to library", 0, [this, oid] { m_ipc.call("itemAction", Json{{"kind", "album"}, {"oid", oid}, {"action", "addLibrary"}, {"args", Json::object()}}); }});
                if (items.empty())
                    showMessage("No menu for this version.");
                else
                    openMenu("Version", std::move(items));
            }));
        }
        if (jget(a, "versions").size() <= 1)
            rows.push_back(pText("No other versions.", true));
    }, "Enter: open   M: version menu");
}

void App::openGenreByName(const std::string &name)
{
    if (name.empty())
        return;
    closePanels();
    m_browseTab = 3;
    go(View::Browse);
    m_drillModel = "library:genreAlbums";
    m_drillKind = "genre";
    m_drillKey = name;
    m_drillTitle = sanitize(name);
    m_browse = {};
    m_ipc.call("openGenre", Json{{"name", name}});
    m_ipc.call("genreAlbums", Json{{"name", name}});
}

void App::openPlaylistByOid(const std::string &oid, const std::string &title)
{
    if (oid.empty())
        return;
    closePanels();
    m_browseTab = 5;
    go(View::Browse);
    m_drillModel = "list:playlist";
    m_drillKind = "playlist";
    m_drillKey = oid;
    m_drillTitle = sanitize(title);
    m_browse = {};
    m_ipc.call("openPlaylist", Json{{"oid", oid}});
}

void App::openTagByKey(const std::string &key, const std::string &title)
{
    if (key.empty())
        return;
    closePanels();
    m_browseTab = 4;
    go(View::Browse);
    m_drillModel = "list:tagItems";
    m_drillKind = "tag";
    m_drillKey = key;
    m_drillTitle = sanitize(title);
    m_browse = {};
    m_ipc.call("openTag", Json{{"id", key}});
}

// --- artist ------------------------------------------------------------------------------------------------------------

void App::openArtistInfo()
{
    pushPanel("Artist info", [this](std::vector<PRow> &rows) {
        const Json &ar = m_store.prop("artist");
        if (jstr(ar, "key") != m_artistKey)
            return;
        rows.push_back(pHead(s(ar, "name") + (s(ar, "nativeName").empty() ? "" : "  " + s(ar, "nativeName"))));
        auto fact = [&](const char *label, const std::string &v) {
            if (!v.empty())
                rows.push_back(pField(label, v, nullptr));
        };
        fact("Also known as", s(ar, "aka"));
        fact("Born", s(ar, "born") + (s(ar, "born").empty() ? "" : s(ar, "agedText")));
        fact("Died", s(ar, "died") + (s(ar, "diedPlace").empty() ? "" : ", " + s(ar, "diedPlace")));
        fact("From", s(ar, "from"));
        fact("Country", s(ar, "country"));
        // Biography: Roon's text, one block per source (the source menu is the list of blocks).
        const Json &bios = jget(ar, "bioSources");
        if (bios.is_array() && !bios.empty()) {
            for (const auto &b : bios) {
                rows.push_back(pHead("Biography" + (s(b, "source").empty() ? std::string() : " · " + s(b, "source"))));
                addWrapped(rows, jstr(b, "text"));
            }
        } else if (!s(ar, "bio").empty()) {
            rows.push_back(pHead("Biography"));
            addWrapped(rows, jstr(ar, "bio"));
        }
        for (const auto &l : jget(ar, "links"))
            rows.push_back(pText("Around the web: " + sanitize(l.is_string() ? l.get<std::string>() : std::string()), true));
        rows.push_back(pHead("This artist"));
        rows.push_back(pToggle("Favorite", jbool(ar, "favorite"), [this, oid = jstr(ar, "oid"), on = jbool(ar, "favorite")] {
            m_ipc.call("itemAction", Json{{"kind", "artist"}, {"oid", oid}, {"action", on ? "unfavorite" : "favorite"}, {"args", Json::object()}});
        }));
        rows.push_back(pToggle("Listen Later", jbool(ar, "listenLater"), [this, oid = jstr(ar, "oid"), on = jbool(ar, "listenLater"), t = jstr(ar, "name")] {
            if (on)
                m_ipc.call("removeListenLater", Json{{"kind", "artist"}, {"oid", oid}, {"title", t}});
            else
                m_ipc.call("itemAction", Json{{"kind", "artist"}, {"oid", oid}, {"action", "listenLater"}, {"args", Json::object()}});
        }));
        if (feature("essentials") && (jbool(ar, "essentialsHidden") || jstr(m_store.prop("artistExtras"), "key") == jstr(ar, "key")))
            rows.push_back(pToggle("Show Essentials for this artist", !jbool(ar, "essentialsHidden"), [this, hidden = jbool(ar, "essentialsHidden")] { m_ipc.call("essentialsHide", Json{{"hidden", !hidden}}); }));
        addChips(rows, "Genre", jget(ar, "genres"), [this](const Json &g) { openGenreByName(g.is_string() ? g.get<std::string>() : jstr(g, "name")); });
        addChips(rows, "Tag", jget(ar, "tags"), [this](const Json &t) { openTagByKey(jstr(t, "key"), jstr(t, "name")); });
        for (const auto &r : jget(ar, "relatives"))
            addStrip(rows, jstr(r, "heading"), jget(r, "people"), "artist", "grid");
        for (const auto &r : jget(ar, "related"))
            addStrip(rows, jstr(r, "heading"), jget(r, "people"), "artist", "grid");
        addStrip(rows, "Members", jget(ar, "members"), "artist", "grid");
        addStrip(rows, "Member of", jget(ar, "memberOf"), "artist", "grid");
        const Json &heyday = jget(ar, "heyday");
        if (heyday.is_object())
            addStrip(rows, "In their prime " + s(heyday, "subtitle"), jget(heyday, "albums"), "album", "grid");
        const Json &also = jget(ar, "alsoFrom");
        if (also.is_object())
            addStrip(rows, s(also, "title"), jget(also, "people"), "artist", "grid");
        const Json &fc = jget(ar, "featuredCollaboration");
        if (fc.is_object())
            addStrip(rows, "Featured collaboration", jget(fc, "tracks"), "track", "search");
        const Json &cp = jget(ar, "coveredPerformer");
        if (cp.is_object())
            addStrip(rows, s(cp, "title"), jget(cp, "tracks"), "track", "search");
        addStrip(rows, "Top conductors", jget(ar, "topConductors"), "artist", "grid");
        addStrip(rows, "Top performers", jget(ar, "topPerformers"), "artist", "grid");
        addStrip(rows, "Latest", jget(ar, "latest"), "album", "grid");
        addStrip(rows, "Recommended", jget(ar, "recommended"), "album", "grid");
        addStrip(rows, "New releases", jget(ar, "newReleases"), "album", "grid");
        addStrip(rows, "Appears on", jget(ar, "appearsOn"), "album", "grid");
        addStrip(rows, "Similar artists", jget(ar, "similar"), "artist", "grid");
        const Json &shows = jget(ar, "nugsRecent");
        if (shows.is_object())
            addStrip(rows, s(shows, "title"), jget(shows, "latest"), "album", "grid");
        addStrip(rows, "Compositions", jget(ar, "works"), "work", "grid");
    }, "Enter: open   M: menu of the row   Esc: back");
}

// --- composition ---------------------------------------------------------------------------------------------------------

void App::openWork(const std::string &key)
{
    if (key.empty())
        return;
    m_ipc.call("openWork", Json{{"key", key}});
    auto how = [this](const std::string &h) {
        m_ipc.call("playWork", Json{{"how", h}});
        showMessage("Playing the composition", 2500);
    };
    pushPanel("Composition", [this](std::vector<PRow> &rows) {
        const Json &w = m_store.prop("work");
        if (jstr(w, "title").empty()) {
            const std::string status = jstr(w, "status");
            const std::string text = !s(w, "statusText").empty() ? s(w, "statusText") : !s(w, "error").empty() ? s(w, "error") : "Loading composition...";
            rows.push_back(pText(text, status.empty() || status == "InProgress"));
            rows.back().err = !status.empty() && status != "InProgress" && status != "Loaded";
            return;
        }
        rows.push_back(pHead(s(w, "title")));
        for (const auto &c : jget(w, "composers")) {
            const std::string k = jstr(c, "key");
            rows.push_back(pItem(s(c, "name"), s(w, "year"), [this, k] {
                closePanels();
                openArtist(k);
            }));
        }
        std::string facts;
        for (const char *f : {"period", "instrumentation", "form"})
            if (!s(w, f).empty())
                facts += (facts.empty() ? "" : ", ") + s(w, f);
        if (jint(w, "minutes") > 0)
            facts += (facts.empty() ? "" : ", ") + std::to_string(jint(w, "minutes")) + (jint(w, "minutes") == 1 ? " minute" : " minutes");
        if (!facts.empty())
            rows.push_back(pText(facts, true));
        if (jint(w, "recordings"))
            rows.push_back(pText(std::to_string(jint(w, "recordings")) + (jint(w, "recordings") == 1 ? " recording" : " recordings"), true));
        rows.push_back(pToggle("Favorite", jbool(w, "favorite"), [this, on = jbool(w, "favorite")] {
            m_ipc.call("itemAction", Json{{"kind", "work"}, {"oid", ""}, {"action", on ? "unfavorite" : "favorite"}, {"args", Json::object()}});
        }));
        rows.push_back(pItem("More...", "", [this, t = jstr(w, "title"), y = jstr(w, "year")] { openItemMenu("work", "", Json{{"title", t}, {"subtitle", y}, {"context", "workPage"}}); }));
        if (!s(w, "blurb").empty())
            addWrapped(rows, jstr(w, "blurb"));
        for (const auto &t : jget(w, "texts")) {
            rows.push_back(pHead("About this composition" + (s(t, "source").empty() ? std::string() : " · " + s(t, "source"))));
            addWrapped(rows, jstr(t, "text"));
        }
        for (const auto &p : jget(w, "parts"))
            rows.push_back(pText((s(p, "section").empty() ? "" : s(p, "section") + ": ") + s(p, "title"), true));
        for (const auto &t : jget(w, "tags"))
            rows.push_back(pItem("Tag: " + s(t, "name"), "", [this, k = jstr(t, "key"), n = jstr(t, "name")] { openTagByKey(k, n); }));
        addStrip(rows, "Top performers", jget(w, "topPerformers"), "artist", "grid");
        addStrip(rows, "Top conductors", jget(w, "topConductors"), "artist", "grid");
        addStrip(rows, "Top ensembles", jget(w, "topEnsembles"), "artist", "grid");
        const Json &more = jget(w, "moreForm");
        if (more.is_object())
            addStrip(rows, "More " + s(more, "title"), jget(more, "works"), "work", "grid");
        // The browser: View (recordings / albums), Sort by, Only complete recordings, Library, Favorites, Filter, Focus.
        const Json &view = jget(w, "view");
        const bool albums = jstr(view, "view") == "albums";
        rows.push_back(pHead(albums ? "All albums" : "All recordings"));
        rows.push_back(pField("View", albums ? "Albums" : "Recordings", [this, view] {
            auto set = [this, view](const char *v) {
                Json nv = view.is_object() ? view : Json::object();
                nv["view"] = v;
                nv.erase("ordering");
                nv.erase("ascending");
                m_ipc.call("workView", nv);
            };
            openMenu("View", {{"Albums", 0, [set] { set("albums"); }}, {"Recordings", 0, [set] { set("recordings"); }}});
        }));
        DetailBar bar;
        bar.sortKey = "ordering";
        if (albums)
            bar.sorts = {{"Date", "ReleaseDate", false}, {"Popularity", "Popularity", false}, {"Title", "Title", true}};
        else
            bar.sorts = {{"Recording date", "Date", false}, {"Release date", "ReleaseDate", false}, {"Popularity", "Popularity", false}, {"Album", "AlbumTitle", true}};
        if (!albums)
            bar.completeLabel = "Only complete recordings";
        bar.viewNow = [this] { return jget(m_store.prop("work"), "view"); };
        bar.colsNow = [this] { return jget(m_store.prop("work"), "focus"); };
        bar.countsNow = [this]() -> const Json & { return jget(m_store.prop("work"), "focusCounts"); };
        bar.send = [this](const Json &v) { m_ipc.call("workView", v); };
        bar.focusCols = bar.colsNow();
        detailBar(rows, view, bar);
        const Json &list = jget(w, albums ? "albums" : "rows");
        if (!list.is_array() || list.empty()) {
            rows.push_back(pText(jbool(w, "loading") ? "Loading…" : albums ? "Albums unavailable" : "Recordings unavailable", true));
        } else if (albums) {
            for (const auto &a : list) {
                const std::string key = jstr(a, "key");
                const Json row = a;
                rows.push_back(pItem(s(a, "title"), s(a, "year"), [this, key] {
                    closePanels();
                    openAlbum(key);
                }, [this, row] { openRowMenu(row, "album", "grid"); }));
            }
            if (jbool(w, "more"))
                rows.push_back(pItem("Load more albums", "", [this] { m_ipc.call("workMore"); }));
        } else {
            int idx = 0;
            for (const auto &r : list) {
                const Json row = r;
                const int index = int(base::jint64Or(r, "index", idx));
                ++idx;
                rows.push_back(pItem(s(r, "title").empty() ? s(r, "performers") : s(r, "title"), s(r, "dateText").empty() ? s(r, "date") : s(r, "dateText"), [this, index] {
                    m_ipc.call("playRecording", Json{{"index", index}, {"how", "now"}});
                }, [this, row] {
                    openItemMenu("performance", jstr(row, "performanceOid").empty() ? jstr(row, "oid") : jstr(row, "performanceOid"),
                                 Json{{"context", "workRecording"}, {"title", jstr(row, "title")}, {"albumKey", jstr(row, "albumKey")}, {"recordingIndex", jint(row, "index")}});
                }));
                auto names = [](const Json &l) {
                    std::string out;
                    if (l.is_array())
                        for (const auto &p : l)
                            out += (out.empty() ? "" : ", ") + sanitize(p.is_string() ? p.get<std::string>() : jstr(p, "name"));
                    return out;
                };
                std::string d;
                auto part = [&](const std::string &label, const std::string &v) {
                    if (!v.empty())
                        d += (d.empty() ? "" : " · ") + label + " " + v;
                };
                part("Performed by", !names(jget(r, "performedByPeople")).empty() ? names(jget(r, "performedByPeople")) : s(r, "performedBy").empty() ? s(r, "performers") : s(r, "performedBy"));
                part("Composed by", names(jget(r, "composedBy")));
                part("Conducted by", names(jget(r, "conductedBy")));
                part("Featuring", names(jget(r, "featuring")));
                part(s(r, "performedLabel"), s(r, "performedText"));
                part("Appears on", s(r, "appearsOn"));
                if (!d.empty())
                    addWrapped(rows, d, true, 2);
            }
            if (jbool(w, "more"))
                rows.push_back(pItem("Load more recordings", "", [this] { m_ipc.call("workMore"); }));
        }
    }, "Enter: play recording   P play  N next  Q queue  M menu   Esc: back", nullptr, [how](const InputEvent &e, Panel &) {
        if (e.key == 'P') how("now");
        else if (e.key == 'N') how("next");
        else if (e.key == 'Q') how("queue");
        else if (e.key == 'S') how("shuffle");
        else return false;
        return true;
    });
}

// --- mix -----------------------------------------------------------------------------------------------------------------

void App::openMix(const std::string &oid)
{
    if (oid.empty())
        return;
    m_ipc.call("openMix", Json{{"oid", oid}});
    pushPanel("Daily Mix", [this, oid](std::vector<PRow> &rows) {
        const Json &mx = m_store.prop("mix");
        if (jbool(mx, "loading") || mx.is_null() || jstr(mx, "oid") != oid) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        if (!s(mx, "error").empty()) {
            rows.push_back(pText(s(mx, "error")));
            rows.back().err = true;
            return;
        }
        rows.push_back(pHead(s(mx, "title")));
        rows.push_back(pText((s(mx, "counts").empty() ? std::to_string(jint(mx, "trackCount")) + " tracks" : s(mx, "counts")) + (jint(mx, "lengthSeconds") ? ", " + formatTime(jdouble(mx, "lengthSeconds")) : std::string()), true));
        for (const auto &t : jget(mx, "touchstones"))
            rows.push_back(pText("Music similar to " + (t.is_string() ? sanitize(t.get<std::string>()) : s(t, "name")), true));
        for (const char *h : {"now", "next", "queue", "shuffle"}) {
            const std::string how = h;
            rows.push_back(pItem(how == "now" ? "Play now" : how == "next" ? "Add next" : how == "queue" ? "Queue" : "Shuffle", "", [this, oid, how] {
                m_ipc.call("playHome", Json{{"kind", "mix"}, {"oid", oid}, {"how", how}});
                showMessage("Playing the mix", 2500);
            }));
        }
        rows.push_back(pItem("Save as playlist…", "", [this, oid, n = jstr(mx, "saveName")] {
            openPrompt("Save mix as playlist", n, [this, oid](const std::string &name) { m_ipc.call("saveMix", Json{{"oid", oid}, {"name", base::trimmed(name)}}); });
        }));
        if (!s(mx, "saveError").empty()) {
            rows.push_back(pText(s(mx, "saveError")));
            rows.back().err = true;
        }
        rows.push_back(pHead("Tracks"));
        if (const client2::Model *m = m_store.findModel("list:mixItems")) {
            m_store.ensureRows("list:mixItems", 0, 100);
            for (int i = 0; i < m->count(); ++i) {
                if (!m->hasRow(i))
                    continue;
                const Json row = m->row(i);
                rows.push_back(pItem(s(row, "title"), s(row, "artist") + (s(row, "trailing").empty() ? "" : " · " + s(row, "trailing")), [this, row] { playItem(row, "track", "now"); },
                                     [this, row] { openRowMenu(row, "track", "mix"); }));
            }
        }
    }, "Enter: play track   M: menu   Esc: back", [this] { m_ipc.call("mixClear"); });
}

// --- tag / playlist / genre header (the drill-down of the Browse view) -------------------------------------------------------

void App::openDrillInfo()
{
    const std::string kind = m_drillKind;
    if (kind == "playlist") {
        m_ipc.call("playlistExtras", Json{{"oid", m_drillKey}});
        if (jbool(m_store.prop("playlistInfo"), "smart") && feature("smartPlaylists"))
            m_ipc.call("smartPlaylistFocus", Json{{"oid", m_drillKey}});
    }
    pushPanel(m_drillTitle, [this, kind](std::vector<PRow> &rows) {
        if (kind == "tag") {
            const Json &ti = m_store.prop("tagInfo");
            rows.push_back(pHead(s(ti, "name").empty() ? m_drillTitle : s(ti, "name")));
            if (!s(ti, "countsText").empty())
                rows.push_back(pText(s(ti, "countsText"), true));
            if (!s(ti, "ownerName").empty() || jbool(ti, "shared"))
                rows.push_back(pField("Owner", jbool(ti, "shared") ? std::string("Shared") : s(ti, "ownerName"), nullptr));
            for (const char *what : {"albums", "tracks", "artists", "composers", "works"})
                rows.push_back(pItem(std::string("View all ") + (std::string(what) == "works" ? "compositions" : what) + " in this tag", "", [this, what, ti] {
                    closePanels();
                    m_libTab = std::string(what) == "albums" ? 0 : std::string(what) == "artists" ? 1 : std::string(what) == "tracks" ? 2 : std::string(what) == "composers" ? 3 : 4;
                    go(View::Library);
                    if (m_libTab == 0)
                        m_ipc.setProp("albumsView", Json{{"focus", Json::array({Json{{"column", "tags"}, {"id", jstr(ti, "oid")}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}});
                }));
            rows.push_back(pItem("Rename…", "", [this, ti] {
                openPrompt("Rename tag", jstr(ti, "name"), [this, ti](const std::string &n) { m_ipc.call("renameTag", Json{{"oid", jstr(ti, "oid")}, {"name", base::trimmed(n)}}); });
            }));
            rows.push_back(pItem("Delete tag", "", [this, ti] {
                confirm("Delete 1 tag: are you sure you want to delete the tag \"" + jstr(ti, "name") + "\"? (y/n)", [this, ti] {
                    m_ipc.call("deleteTag", Json{{"oid", jstr(ti, "oid")}});
                    closePanels();
                    m_drillModel.clear();
                });
            }));
        } else if (kind == "playlist") {
            const Json &pi = m_store.prop("playlistInfo");
            const Json &px = m_store.prop("playlistExtras");
            rows.push_back(pHead(s(pi, "title")));
            rows.push_back(pText(std::to_string(jint(pi, "count")) + " tracks" + (jint(pi, "length") ? ", " + formatTime(jdouble(pi, "length")) : std::string()), true));
            if (!s(px, "type").empty())
                rows.push_back(pField("Type", s(px, "type"), nullptr));
            if (jget(px, "folder").is_object())
                rows.push_back(pField("Folder", s(jget(px, "folder"), "name"), nullptr));
            if (!s(px, "readOnlyNote").empty())
                addWrapped(rows, jstr(px, "readOnlyNote"), true);
            if (!s(px, "description").empty())
                addWrapped(rows, jstr(px, "description"));
            if (!s(px, "curatedBy").empty())
                rows.push_back(pField("Curated by", s(px, "curatedBy"), nullptr));
            if (feature("smartPlaylists") && (jbool(pi, "smart") || s(px, "type") == "Smart")) {
                // DT-112: the focus as chips ("Not " for excluded ones), the sort in Roon's words, and "Edit Focus".
                const Json &sf = m_store.prop("smartPlaylistFocus");
                if (jstr(sf, "oid") != m_drillKey) {
                    rows.push_back(pText("Loading the Focus…", true));
                } else {
                    rows.push_back(pHead(jstr(sf, "kind") == "album" ? "ALBUM FOCUS" : "TRACK FOCUS"));
                    const Json &view = jget(sf, "view");
                    std::string chips;
                    auto chip = [&](const std::string &t) { chips += (chips.empty() ? "" : "  |  ") + t; };
                    if (jbool(view, "favorites"))
                        chip("Favorites");
                    for (const auto &f : jget(view, "focus"))
                        chip((jbool(f, "exclude") ? "Not " : "") + (s(f, "text").empty() ? s(f, "id") : s(f, "text")));
                    if (chips.empty() && jget(sf, "criteria").is_object())
                        for (const auto &[k, v] : jget(sf, "criteria").items()) {
                            (void)v;
                            chip(sanitize(k));
                        }
                    if (!chips.empty())
                        addWrapped(rows, chips);
                    const std::string page = jstr(sf, "page") == "tracks" || jstr(sf, "kind") != "album" ? "tracks" : "albums";
                    const Json &cur = jget(m_store.prop("sorts"), page);
                    std::string text = jstr(cur, "key");
                    for (const auto &o : jget(m_store.prop("sortOptionsAll"), page))
                        if (jstr(o, "key") == jstr(cur, "key"))
                            text = jstr(o, "text");
                    rows.push_back(pText("Sorted by " + base::toLowerAscii(sanitize(text)), true));
                    rows.push_back(pItem("Edit Focus", "", [this, page, name = jstr(sf, "name")] {
                        // loomd loads the criteria into the Albums / Tracks browser; F there has "Save Focus to the playlist".
                        m_ipc.call("smartPlaylistEdit", Json{{"oid", m_drillKey}});
                        m_smartEdit = SmartEdit{m_drillKey, name.empty() ? m_drillTitle : name, page};
                        closePanels();
                        m_drillModel.clear();
                        m_drillKind.clear();
                        m_libTab = page == "tracks" ? 2 : 0;
                        go(View::Library);
                        showMessage("Editing the Focus of " + m_smartEdit.name + ": F, then Save Focus to the playlist.", 8000);
                    }));
                }
            }
            if (jbool(px, "editorial")) {
                rows.push_back(pHead("Roon"));
                if (!s(px, "externalLink").empty())
                    rows.push_back(pItem("more info", s(px, "externalLink"), [this, url = jstr(px, "externalLink")] {
                        copyText(url);
                        showMessage("Link copied: " + url, 6000);
                    }));
                for (const auto &g : jget(px, "genres")) {
                    const std::string name = g.is_string() ? g.get<std::string>() : jstr(g, "name");
                    rows.push_back(pItem("Genre: " + sanitize(name), "", [this, name] {
                        closePanels();
                        openGenreByName(name);
                    }));
                }
            }
            if (jstr(pi, "status") == "Error" || jstr(pi, "status") == "Deleted") {
                rows.push_back(pText(s(pi, "statusText").empty() ? (jstr(pi, "status") == "Deleted" ? "This playlist has been deleted." : "The playlist could not be loaded.") : s(pi, "statusText")));
                rows.back().err = true;
            }
            if (jbool(px, "supportsImprover") && feature("playlistTools"))
                rows.push_back(pItem("Improve this playlist", "", [this] { m_ipc.call("loadPlaylistImprover", Json{{"oid", m_drillKey}}); openImprover(); }));
            if (arcMode())
                addArcDownloadRow(rows, "playlist", m_drillKey, jbool(pi, "downloadable"));
            if (jbool(pi, "editable") && !jbool(px, "readOnly"))
                rows.push_back(pItem("Rename…", "", [this, pi] {
                    openPrompt("Rename playlist", jstr(pi, "title"), [this](const std::string &n) { m_ipc.call("renamePlaylist", Json{{"oid", m_drillKey}, {"name", base::trimmed(n)}}); });
                }));
            rows.push_back(pToggle("Show only duplicates", jbool(pi, "onlyDuplicates"), [this, on = jbool(pi, "onlyDuplicates")] { m_ipc.call("openPlaylist", Json{{"oid", m_drillKey}, {"onlyDuplicates", !on}}); }));
        } else {
            const Json &g = m_store.prop("genre");
            rows.push_back(pHead(s(g, "name")));
            rows.push_back(pText(std::to_string(jint(g, "albumCount")) + " albums, " + std::to_string(jint(g, "artistCount")) + " artists", true));
            if (!s(g, "description").empty())
                addWrapped(rows, jstr(g, "description"));
            if (jbool(g, "missing")) {
                rows.push_back(pText("Genre not found"));
                rows.back().err = true;
            }
            addStrip(rows, "Top composers", jget(g, "topComposers").is_array() ? jget(g, "topComposers") : jget(g, "composers"), "artist", "grid");
            for (const auto &wf : jget(g, "worksByForm"))
                addStrip(rows, jstr(wf, "title").empty() ? std::string("Notable compositions") : jstr(wf, "title"), jget(wf, "works"), "work", "grid");
            addStrip(rows, "Notable compositions", jget(g, "compositions"), "work", "grid");
            // LB-80: the genre in your library: the Albums and Artists browsers with this genre as their Focus.
            rows.push_back(pItem("Albums in your library", "", [this, name = jstr(g, "name")] {
                m_ipc.setProp("albumsView", Json{{"focus", Json::array({Json{{"column", "genres"}, {"id", name}, {"text", name}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}});
                closePanels();
                m_drillModel.clear();
                m_libTab = 0;
                go(View::Library);
            }));
            rows.push_back(pItem("Artists in your library", "", [this, name = jstr(g, "name")] {
                m_ipc.call("browserView", Json{{"page", "artists"}, {"view", Json{{"focus", Json::array({Json{{"column", "genres"}, {"id", name}, {"text", name}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}}}});
                closePanels();
                m_drillModel.clear();
                m_libTab = 1;
                go(View::Library);
            }));
            // LB-81: New releases and recommendations, LB-83: stations.
            addStrip(rows, "New releases for fans of " + s(g, "name"), jget(g, "newReleases"), "album", "grid");
            addStrip(rows, "Recommended albums", jget(g, "recommended"), "album", "grid");
            addStrip(rows, "Recommended artists", jget(g, "recommendedArtists"), "artist", "grid");
            if (jget(g, "stations").is_array() && !jget(g, "stations").empty()) {
                rows.push_back(pHead("Popular stations"));
                for (const auto &st : jget(g, "stations")) {
                    const std::string key = jstr(st, "key");
                    rows.push_back(pItem(s(st, "title").empty() ? s(st, "name") : s(st, "title"), s(st, "subtitle"), [this, key] { closePanels(); openRadioStation(key); }));
                }
            }
            const Json &sg = m_store.prop("subgenreOrder");
            addStrip(rows, std::string("Subgenres (sorted by ") + (jstr(sg, "order") == "name" ? "name" : "albums") + ")", jget(g, "subgenres"), "genre", "grid");
        }
    }, "Esc: back");
}

// --- playlist folders (the Playlists tab: f) ------------------------------------------------------------------------------

void App::openPlaylistFolders()
{
    pushPanel("Playlist folders", [this](std::vector<PRow> &rows) {
        rows.push_back(pItem("New folder…", "", [this] {
            openPrompt("New folder", "", [this](const std::string &n) {
                if (!base::trimmed(n).empty())
                    m_ipc.call("createPlaylistFolder", Json{{"name", base::trimmed(n)}, {"parentId", ""}});
            });
        }));
        for (const auto &f : m_store.prop("playlistFolders")) {
            const Json folder = f;
            const std::string id = jstr(f, "id");
            std::string counts = std::to_string(jint(f, "count")) + (jint(f, "count") == 1 ? " playlist" : " playlists");
            if (jint(f, "subFolders"))
                counts += ", " + std::to_string(jint(f, "subFolders")) + " folders";
            rows.push_back(pItem(s(f, "name"), counts, [this, id, folder] {
                pushPanel(sanitize(jstr(folder, "name")), [this, id](std::vector<PRow> &rs) {
                    for (const auto &p : m_store.prop("playlistRows"))
                        if (jstr(p, "folderId") == id) {
                            const Json pl = p;
                            rs.push_back(pItem(s(p, "title"), s(p, "subtitle"), [this, pl] {
                                closePanels();
                                m_browseTab = 5;
                                go(View::Browse);
                                m_drillModel = "list:playlist";
                                m_drillKind = "playlist";
                                m_drillKey = jstr(pl, "oid");
                                m_drillTitle = sanitize(jstr(pl, "title"));
                                m_browse = {};
                                m_ipc.call("openPlaylist", Json{{"oid", m_drillKey}});
                            }, [this, pl] { openRowMenu(pl, "playlist", "grid"); }));
                        }
                    if (rs.empty())
                        rs.push_back(pText("Nothing in this folder.", true));
                });
            }, [this, id, folder] {
                if (!jbool(folder, "custom") && !jbool(folder, "isRoonFolder")) {
                    showMessage("This folder can't be changed.");
                    return;
                }
                std::vector<MenuItem> items;
                items.push_back({"Rename…", 0, [this, id, folder] {
                                     openPrompt("Folder name", jstr(folder, "name"), [this, id](const std::string &n) { m_ipc.call("renamePlaylistFolder", Json{{"folderId", id}, {"name", base::trimmed(n)}}); });
                                 }});
                items.push_back({"Move…", 0, [this, id] {
                                     std::vector<MenuItem> dest;
                                     dest.push_back({"Top level", 0, [this, id] { m_ipc.call("playlistFolderMove", Json{{"folder", id}, {"destination", ""}}); }});
                                     for (const auto &d : m_store.prop("playlistFolders"))
                                         if ((jbool(d, "custom") || jbool(d, "isRoonFolder")) && jstr(d, "id") != id) {
                                             const std::string did = jstr(d, "id");
                                             dest.push_back({sanitize(jstr(d, "name")), 0, [this, id, did] { m_ipc.call("playlistFolderMove", Json{{"folder", id}, {"destination", did}}); }});
                                         }
                                     openMenu("Move folder to", std::move(dest));
                                 }});
                items.push_back({"Delete…", 0, [this, id, n = jstr(folder, "name")] {
                                     confirm("Delete the folder " + n + "? (y/n)", [this, id] { m_ipc.call("deletePlaylistFolder", Json{{"folderId", id}}); });
                                 }});
                openMenu(sanitize(jstr(folder, "name")), std::move(items));
            }));
        }
    }, "Enter: open the folder   M: rename, move, delete   Esc: back");
}

// --- the folder browser (Library > d, and "Go to folder...") ------------------------------------------------------------------

void App::openFolders(const std::string &location, const std::string &path)
{
    auto at = std::make_shared<std::pair<std::string, std::string>>(location, path);   // where we are: location "" = the list of locations
    auto filter = std::make_shared<std::string>();
    auto open = [this, at, filter] {
        if (at->first.empty())
            m_ipc.call("loadList", Json{{"name", "folders"}});
        else
            m_ipc.call("openFolder", Json{{"location", at->first}, {"path", at->second}, {"filter", *filter}});
    };
    open();
    auto ps = std::make_shared<PSel>();
    ps->surface = "folder";
    ps->kind = "track";
    ps->context = "folder";
    pushPanel("Folders", [this, at, filter, open, ps](std::vector<PRow> &rows) {
        const std::string model = at->first.empty() ? "list:folders" : "library:folderItems";
        panelSelBar(rows, ps);
        const Json &fi = m_store.prop("folderInfo");
        if (!at->first.empty()) {
            rows.push_back(pHead(s(fi, "title").empty() ? sanitize(at->second.empty() ? at->first : at->second) : s(fi, "title")));
            std::string line = s(fi, "countText").empty() ? s(fi, "subtitle") : s(fi, "countText");
            if (!line.empty())
                rows.push_back(pText(line, true));
            rows.push_back(pItem(*filter, "", nullptr));
            rows.back().text = filter->empty() ? "Filter…" : "Filter: " + sanitize(*filter);
            rows.back().act = [this, filter, open] {
                openPrompt("Filter the folder", *filter, [filter, open](const std::string &t) {
                    *filter = base::trimmed(t);
                    open();
                });
            };
            {   // LB-115: Sort by (the folder view's column; picking the same one flips the direction)
                static const std::vector<std::pair<std::string, int>> cols = {{"Track number", 0}, {"Name", 1}, {"Length", 2}, {"Album artist", 3}, {"Artist", 4}, {"Composer", 5}, {"Album", 6}, {"Format", 7},
                                                                              {"Release date", 8}, {"Date added", 9}, {"Date modified", 10}, {"Size", 11}, {"Plays", 12}, {"Last played", 13}};
                const Json &fv = m_store.prop("folderView");
                const int cur = fv.is_object() && fv.contains("sort") ? jint(fv, "sort") : 1, dir = jint(fv, "direction");
                std::string name;
                for (const auto &c : cols)
                    if (c.second == cur)
                        name = c.first;
                rows.push_back(pField("Sort by", name + (dir == 2 ? "  ▼" : dir == 1 ? "  ▲" : ""), [this, cur, dir] {
                    std::vector<MenuItem> items;
                    for (const auto &c : cols) {
                        const int ord = c.second;
                        items.push_back({c.first + (ord == cur ? "  (again flips)" : ""), 0, [this, ord, cur, dir] {
                            m_ipc.setProp("folderView", Json{{"sort", ord}, {"direction", ord == cur ? (dir == 2 ? 1 : 2) : 0}});
                        }});
                    }
                    openMenu("Sort by", std::move(items));
                }));
            }
            rows.push_back(pItem("Up", "", [at, open] {
                const size_t cut = at->second.find_last_of("/\\");
                if (at->second.empty() || cut == std::string::npos) {
                    at->second.clear();
                    at->first.clear();
                } else {
                    at->second = at->second.substr(0, cut);
                }
                open();
            }));
            rows.push_back(pItem("Play this folder", "", [this] { m_ipc.call("playFolder", Json{{"how", "now"}}); showMessage("Playing the folder", 2500); }));
            rows.push_back(pToggle("Favorite", jbool(fi, "favorite"), [this, on = jbool(fi, "favorite")] { m_ipc.call("folderHeart", Json{{"state", on ? "none" : "favorite"}}); }));
        }
        const client2::Model *m = m_store.findModel(model);
        if (!m || !m->known) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        m_store.ensureRows(model, 0, std::min(m->count(), 400));
        for (int i = 0; i < m->count(); ++i) {
            if (!m->hasRow(i))
                continue;
            const Json row = m->row(i);
            const std::string kind = jstr(row, "kind");
            const std::string title = s(row, "title").empty() ? s(row, "name") : s(row, "title");
            if (kind == "folder" || at->first.empty()) {
                panelSelRow(rows, ps, pItem(title + "/", s(row, "subtitle"), [at, row, open] {
                    at->first = jstr(row, "location").empty() ? at->first : jstr(row, "location");
                    at->second = jstr(row, "path");
                    open();
                }), at->first.empty() ? std::string() : jstr(row, "oid"));
            } else if (kind == "skipped") {
                rows.push_back(pItem(title, s(row, "reasonText"), nullptr));
                rows.back().err = true;
            } else if (kind == "image" || kind == "document") {
                rows.push_back(pItem(title, kind + " (opens in a viewer)", nullptr));
            } else {
                panelSelRow(rows, ps, pItem(title, s(row, "subtitle").empty() ? s(row, "artist") : s(row, "subtitle"), [this, row] { playItem(row, "track", "now"); },
                                            [this, row] { openRowMenu(row, "track", "folder", Json{{"hidegotofolder", true}}); }), jstr(row, "oid"));
            }
        }
    }, "Enter: open or play   M: menu   v: select   Esc: back", [this, ps] {
        m_folderWait = false;
        if (!ps->marked.empty())
            m_ipc.call("selectionBarClear");
    }, [this, ps](const InputEvent &e, Panel &p) { return panelSelKey(e, p, ps); });
}

void App::openImprover()
{
    pushPanel("Playlist improver", [this](std::vector<PRow> &rows) {
        const Json &pi = m_store.prop("playlistImproverItems");
        if (jbool(pi, "loading") || !pi.is_object()) {
            rows.push_back(pText("Looking for improvements…", true));
            return;
        }
        auto chosen = std::make_shared<std::set<std::string>>();
        for (const auto &it : jget(pi, "items"))
            chosen->insert(jstr(it, "id"));
        rows.push_back(pItem("Save " + std::to_string(chosen->size()) + " improvements", "", [this, chosen] {
            Json ids = Json::array();
            for (const auto &i : *chosen)
                ids.push_back(i);
            m_ipc.call("commitImprovements", Json{{"oid", m_drillKey}, {"items", ids}});
            popPanel();
        }));
        for (const auto &it : jget(pi, "items"))
            rows.push_back(pText(s(it, "label") + ": " + s(it, "old") + " → " + s(it, "new")));
    }, "Enter: save   Esc: cancel");
}

} // namespace loom::tui
