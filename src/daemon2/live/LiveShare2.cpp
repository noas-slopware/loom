// LiveSource2: export and share (backend batch 13 of docs/roon-parity.md): the Excel and Soundiiz exports
// (RootDesktop.method_dump_xls_* / method_dump_soundiiz_*: Library::DumpToExcel2 and Library::Dump*Soundiiz, the file
// written where Roon writes it) and the share cards (socialshare.broo dialog_share_album / _track / _artist:
// Sharing::NewImageShare, then ImageShare::Generate*Image; brooexposure_BROKERImageShare). The Imgur upload and saving the
// picture are the frontend's (it has the image URL); loomd tells the Core when the card was shared (NotifyShared).
// See docs/ipc-protocol.md "Export and share".
#include "LiveSource2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/CatalogCalls.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/MoreCalls.h"
#include "roon2/intern/Session.h"

#include "base/Paths.h"
#include "base/Strings.h"
#include "base/System.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;

namespace live {
// AppEnvironment.GetDesktopDirectory on Linux: XDG_DESKTOP_DIR from user-dirs.dirs, else ~/Desktop (declared in RowExtras2.h).
std::string desktopDirectory()
{
    const char *home = std::getenv("HOME");
    const std::string h = home ? home : "";
    const char *cfg = std::getenv("XDG_CONFIG_HOME");
    const std::string file = (cfg && *cfg ? std::string(cfg) : h + "/.config") + "/user-dirs.dirs";
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        line = loom::base::trimmed(line);
        if (!line.starts_with("XDG_DESKTOP_DIR="))
            continue;
        std::string v = line.substr(16);
        if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
            v = v.substr(1, v.size() - 2);
        if (v.starts_with("$HOME"))
            v = h + v.substr(5);
        if (!v.empty())
            return v;
    }
    return h + "/Desktop";
}
} // namespace live

namespace {

namespace fs = std::filesystem;

// DateTime.Now.Ticks: 100 ns units since 0001-01-01, local time.
int64_t nowTicks()
{
    const auto now = std::chrono::system_clock::now();
    const int64_t us = std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_r(&t, &local);
    return (us + int64_t(local.tm_gmtoff) * 1000000) * 10 + 621355968000000000LL;
}

std::string today()
{
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    localtime_r(&t, &local);
    return std::format("{:04}-{:02}-{:02}", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

// RootDesktop.makepathunique: "<name><ext>", then "<name> (2)<ext>", "<name> (3)<ext>", ...
std::string uniquePath(const std::string &dir, const std::string &name, const std::string &ext)
{
    std::string p = (fs::path(dir) / (name + ext)).string();
    for (int n = 2; fs::exists(p); ++n)
        p = (fs::path(dir) / (name + " (" + std::to_string(n) + ")" + ext)).string();
    return p;
}

// RootBase.fix_excel_extension: ".xml" -> ".xls".
std::string fixExcelExtension(const std::string &e) { return e == ".xml" ? std::string(".xls") : e; }

bool writeFile(const std::string &path, const std::string &bytes)
{
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), std::streamsize(bytes.size()));
    return out.good();
}

// The file a DumpToExcelResult holds: its bytes and extension.
struct Workbook {
    std::string data, ext;
};
Workbook workbookOf(const ObjectGraph &g, const Bytes &payload)
{
    const ValueMap res = g.decodeReturnValue(payload).toMap();
    const auto data = res.find("Data"), ext = res.find("FileExtension");
    return {data == res.end() ? std::string() : std::string(data->second.toByteArray()),
            ext == res.end() ? std::string() : ext->second.toString()};
}

// The first paragraph of a markdown review, its links reduced to their text: the album card's ReviewText for a
// non-Rovi source (the client takes MarkdownConverter's FirstDisplayChunk; this paragraph rule is inferred).
std::string firstChunk(const std::string &markdown)
{
    std::string text = loom::base::trimmed(markdown);
    if (const size_t p = text.find("\n\n"); p != std::string::npos)
        text = text.substr(0, p);
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '[') {
            const size_t close = text.find(']', i);
            if (close != std::string::npos && close + 1 < text.size() && text[close + 1] == '(') {
                const size_t paren = text.find(')', close);
                if (paren != std::string::npos) {
                    out += text.substr(i + 1, close - i - 1);
                    i = paren;
                    continue;
                }
            }
        }
        if (text[i] == '*' || text[i] == '_')
            continue;
        out += text[i];
    }
    return loom::base::trimmed(out);
}

std::vector<uint64_t> oidsOf(const Json &args)
{
    std::vector<uint64_t> out;
    for (const Json &v : asArray(jget(args, "oids")))
        if (const uint64_t o = loom::base::juint64(v))
            out.push_back(o);
    if (const uint64_t o = loom::base::juint64(args, "oid"))
        out.push_back(o);
    return out;
}

} // namespace

// MetadataLocalization.UpdateLanguagePreferences (as folderQuery has it): "en" when localized names are off, else the
// enabled name languages and ">" + the UI language.
std::vector<std::string> LiveSource2::languagePreferences() const
{
    const RoonObject *library = m_session ? m_session->graph().object(m_session->serviceOid("Library")) : nullptr;
    if (library && library->fields.contains("IsLocalizedNamesEnabled") && !library->field("IsLocalizedNamesEnabled").toBool())
        return {"en"};
    std::vector<std::string> l = m_roon.enabledNameLanguages();
    l.push_back(">en");
    return l;
}

// maintenanceExport {dir?}: the "Export to Excel" under Library maintenance's album list (Library::ExportMaintenanceAlbums).
// The Core makes the workbook; libraryMaintenance.export says how it went.
void LiveSource2::exportMaintenance(const std::string &dirIn)
{
    const std::string dir = dirIn.empty() ? desktopDirectory() : dirIn;
    const auto say = [this](const char *state, const std::string &text, const std::string &path = {}) {
        m_maintenance["export"] = Json{{"busy", std::string(state) == "busy"}, {"state", state}, {"text", text}, {"path", path}};
        publishLibraryMaintenance();
    };
    say("busy", "Exporting…");
    const auto life = m_life.guard();
    const Call c = calls::exportMaintenanceAlbums();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life, say, dir](const CallResult &r) {
        if (!life || !m_session)
            return;
        if (!r.success) {
            say("failed", r.status == "NotFound"        ? "There are no albums to export."
                        : r.status == "QuotaExceeded" ? "This list is too large to export to Excel."
                                                      : "The list could not be exported.");
            return;
        }
        const Workbook book = workbookOf(m_session->graph(), r.payload);
        const std::string path = uniquePath(dir, "LibraryMaintenance-" + std::to_string(nowTicks()), fixExcelExtension(book.ext));
        if (!book.data.empty() && writeFile(path, book.data))
            say("saved", "Saved to " + path, path);
        else
            say("failed", "The file could not be saved.");
    }, 120000);
}

// ---- Excel and Soundiiz ---------------------------------------------------------------------------------------------------

// spreadsheetExport {format: "excel" | "soundiiz", kind, oid | oids, dir?}: Roon's export cards "Excel" ("Save to desktop",
// dumpexcel) and "Soundiiz" (dumpsoundiiz). The file goes to `dir`, else the desktop, named as Roon names it.
void LiveSource2::exportSpreadsheet(const std::string &format, const std::string &kind, const std::vector<uint64_t> &oidsIn,
                                    const std::string &dirIn)
{
    const int seq = ++m_spreadsheetSeq;
    const std::string dir = dirIn.empty() ? desktopDirectory() : dirIn;
    const bool excel = format != "soundiiz";
    Json state{{"format", excel ? "excel" : "soundiiz"}, {"kind", kind}, {"loading", true}, {"count", int(oidsIn.size())}};
    m_roon.props().set("spreadsheetExport", state);
    const uint64_t library = m_session->serviceOid("Library");
    if (!library || oidsIn.empty())
        return;
    const auto life = m_life.guard();
    auto finish = [this, life, seq, state](const std::string &status, const std::string &path) mutable {
        if (!life || seq != m_spreadsheetSeq)
            return;
        state["loading"] = false;
        state["status"] = status;
        state["failed"] = path.empty();
        if (!path.empty())
            state["path"] = path;
        m_roon.props().set("spreadsheetExport", state);
    };
    // The objects the calls take: tracks of a menu item resolve like the other item calls (menuTarget).
    std::vector<uint64_t> oids;
    for (uint64_t o : oidsIn)
        oids.push_back(menuTarget(kind, o));
    const Json prefs = m_roon.prefs();
    const bool artistsLast = jstr(prefs, "artistSort") == "last";       // artists_sort_to == 'lastname'
    const bool composersLast = jstr(prefs, "composerSort") != "first";  // composers_sort_to != 'firstname'
    // One file from one Core answer: write it, report the path.
    auto write = [this, life, finish](const CallResult &r, std::function<std::string(const std::string &ext)> pathFor) mutable {
        if (!life || !m_session)
            return;
        if (!r.success) {
            finish(r.status, {});
            return;
        }
        const Workbook book = workbookOf(m_session->graph(), r.payload);
        const std::string path = pathFor(book.ext);
        const bool ok = writeFile(path, book.data);
        finish(ok ? "Success" : "UnexpectedError", ok ? path : std::string());
    };
    if (kind == "playlist") {
        // One file per playlist, named after it: Excel through GetItemsForPlayback + DumpToExcel2 (PreserveOrder), Soundiiz
        // through DumpPlaylistSoundiiz. Roon's playlist names keep the Core's FileExtension as it is (no .xml fix).
        for (uint64_t pl : oids) {
            const RoonObject *p = m_session->graph().object(pl);
            const std::string name = calls::exportCleanPath(p ? p->str("Name") : std::string());
            if (!excel) {
                const Call c = calls::dumpPlaylistSoundiiz(pl);
                m_session->call(library, c.service, c.method, c.types, c.args, [write, dir, name](const CallResult &r) mutable {
                    write(r, [dir, name](const std::string &ext) { return uniquePath(dir, name, ext); });
                }, 120000);
                continue;
            }
            const Call items = calls::playlistItemsForPlayback();
            m_session->call(pl, items.service, items.method, items.types, items.args,
                            [this, life, write, dir, name, library, artistsLast, finish](const CallResult &r) mutable {
                if (!life || !m_session)
                    return;
                if (!r.success) {
                    finish(r.status, {});
                    return;
                }
                const ObjectGraph &g = m_session->graph();
                std::vector<uint64_t> tracks;
                for (const Value &v : g.decodeListReturn(r.payload)) {
                    const RoonObject *item = v.isRef() ? g.object(v.refOid()) : nullptr;
                    const uint64_t t = item ? item->ref("Track") : v.get("Track").refOid();
                    if (t)
                        tracks.push_back(t);
                }
                const Call c = calls::dumpToExcel(m_session->remoting(), "Tracks", tracks, artistsLast, true, languagePreferences());
                m_session->call(library, c.service, c.method, c.types, c.args, [write, dir, name](const CallResult &r2) mutable {
                    write(r2, [dir, name](const std::string &ext) { return uniquePath(dir, name, ext); });
                }, 120000);
            }, 60000);
        }
        return;
    }
    std::string member = "Tracks", base = "TrackBase", prefix = "Tracks";
    bool byLast = artistsLast;
    if (kind == "album") {
        member = "Albums", base = "AlbumBase", prefix = "Albums";
    } else if (kind == "artist" || kind == "composer") {
        member = "Performers", base = "PerformerBase", prefix = "Performers";
        byLast = kind == "composer" ? composersLast : artistsLast;
    } else if (kind == "work") {
        member = "Works", base = "", prefix = "Works";
        byLast = composersLast;
    } else if (kind == "queue" || kind == "history") {
        // Queue rows and history plays: their tracks (Roon dumps a list of rows as tracks).
        const ObjectGraph &g = m_session->graph();
        std::vector<uint64_t> tracks;
        for (uint64_t o : oidsIn) {
            const RoonObject *t = kind == "queue" ? queueTrack(g, o) : nullptr;
            if (kind == "history")
                if (const RoonObject *play = g.object(o))
                    t = g.object(play->ref("Track"));
            if (t)
                tracks.push_back(t->oid);
        }
        oids = tracks;
    } else if (kind != "track") {
        finish("NotSupported", {});
        return;
    }
    if (excel) {
        const Call c = calls::dumpToExcel(m_session->remoting(), member, oids, byLast, false, languagePreferences());
        const std::string name = "Library" + prefix;
        m_session->call(library, c.service, c.method, c.types, c.args, [write, dir, name](const CallResult &r) mutable {
            write(r, [dir, name](const std::string &ext) {
                return (fs::path(dir) / std::format("{}-{}{}", name, nowTicks(), fixExcelExtension(ext))).string();
            });
        }, 120000);
        return;
    }
    if (base.empty()) {   // Roon has no Soundiiz export of compositions
        finish("NotSupported", {});
        return;
    }
    const Call c = calls::dumpSoundiiz(base, oids);
    const std::string name = std::format("{}ForSoundiiz-{}", prefix, today());
    m_session->call(library, c.service, c.method, c.types, c.args, [write, dir, name](const CallResult &r) mutable {
        write(r, [dir, name](const std::string &ext) { return uniquePath(dir, name, ext); });
    }, 120000);
}

// ---- share cards ------------------------------------------------------------------------------------------------------------

void LiveSource2::openShareCard(const std::string &kind, uint64_t oidIn)
{
    closeShareCard(false);
    const int seq = ++m_shareSeq;
    const ObjectGraph &g = m_session->graph();
    const uint64_t oid = menuTarget(kind, oidIn);
    const RoonObject *o = g.object(oid);
    // A nugs release is a show: "Share show" (the album card's show variant).
    const bool show = kind == "album" && o && (o->field("ContentSource").toInt() & 0x1000) != 0;
    m_shareCard = Json{{"kind", kind}, {"oid", std::to_string(oid)}, {"loading", true}, {"isShow", show},
                       {"title", kind == "track" ? "Share track" : kind == "artist" ? "Share artist" : show ? "Share show" : "Share album"},
                       {"fileName", std::format("RoonShareImage-{}.png", nowTicks())}};
    m_roon.props().set("shareCard", m_shareCard);
    const uint64_t sharing = m_session->serviceOid("Sharing");
    if (!sharing || !o)
        return;
    const Call c = calls::newImageShare(m_session->remoting());
    const auto life = m_life.guard();
    m_session->call(sharing, c.service, c.method, c.types, c.args, [this, life, seq](const CallResult &r) {
        if (!life || !m_session || seq != m_shareSeq)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        m_shareCard["loading"] = false;
        if (!v.isRef()) {
            m_shareCard["failed"] = true;
            m_shareCard["status"] = r.status;
            m_roon.props().set("shareCard", m_shareCard);
            return;
        }
        m_shareCardOid = v.refOid();
        m_session->retain(m_shareCardOid);
        m_shareCard["ready"] = true;
        m_roon.props().set("shareCard", m_shareCard);
    }, 15000);
}

// shareCardGenerate {artistName, albumTitle, trackTitle, date, location, rating, quote, author, credits: [{oid, role}],
// genres, review (album: add the review), lyrics (track: up to 8 lines), albums: [oid] and similar: [{oid, role}] and
// contents: [{header, content}] (artist)}: ImageShare::Generate*Image, then the picture is ImageShare.Image.
void LiveSource2::generateShareCard(const Json &args)
{
    if (!m_shareCardOid || !m_session->graph().object(m_shareCardOid))
        return;
    const int seq = m_shareSeq;
    const std::string kind = jstr(m_shareCard, "kind");
    const uint64_t oid = loom::base::juint64(m_shareCard, "oid");
    auto credits = [](const Json &list) {
        std::vector<calls::ShareCredit> out;
        for (const Json &c : asArray(list))
            if (const uint64_t p = loom::base::juint64(c, "oid"))
                out.push_back({p, jstr(c, "role")});
        return out;
    };
    const calls::ShareQuote quote{jstr(args, "quote"), jstr(args, "author")};
    const std::vector<std::string> genres = loom::base::jstringList(jget(args, "genres"));
    const auto life = m_life.guard();
    auto send = [this, life, seq](const Call &c) {
        if (!life || !m_session || seq != m_shareSeq || !m_shareCardOid)
            return;
        // The picture before this generate: the new one is a new Image (a new temp key), so wait for ImageShare.Image to
        // change instead of reading it once (a second generate would otherwise show the first picture).
        std::string before;
        if (const RoonObject *share = m_session->graph().object(m_shareCardOid))
            if (const RoonObject *im = m_session->graph().object(share->ref("Image")))
                before = std::to_string(im->oid) + "|" + im->str("Url");
        m_shareCard["generating"] = true;
        m_shareCard["generated"] = false;
        m_shareCard.erase("imageUrl");
        m_shareCard.erase("error");
        m_roon.props().set("shareCard", m_shareCard);
        m_session->call(m_shareCardOid, c.service, c.method, c.types, c.args, [this, life, seq, before](const CallResult &r) {
            if (!life || !m_session || seq != m_shareSeq)
                return;
            m_shareCard["generating"] = false;
            if (!r.success) {
                m_shareCard["error"] = r.status;   // "Failed to share image" in the dialog
                m_roon.props().set("shareCard", m_shareCard);
                return;
            }
            // ImageShare.Image: a temp image (broker:///tempimage/<key><ext>), served at http://<core>:<port>/tempimage/<key><ext>
            // (RemoteBrokerV2.GetTempImageUrl).
            untilComplete([this, life, seq, before] {
                if (!life || !m_session || seq != m_shareSeq)
                    return true;
                const ObjectGraph &g = m_session->graph();
                const RoonObject *share = g.object(m_shareCardOid);
                const RoonObject *im = share ? g.object(share->ref("Image")) : nullptr;
                if (!im || !im->loaded || std::to_string(im->oid) + "|" + im->str("Url") == before)
                    return false;   // not (yet) the new picture
                const std::string url = im->str("Url");
                static const std::string temp = "broker:///tempimage/";
                if (url.starts_with(temp))
                    m_shareCard["imageUrl"] = m_roon.artBase() + "/tempimage/" + url.substr(temp.size());
                else if (const std::string key = imageOfRef(g, share->field("Image")); !key.empty())
                    m_shareCard["imageUrl"] = key.starts_with("http") ? key : m_roon.artUrl(key);
                m_shareCard["generated"] = true;
                m_roon.props().set("shareCard", m_shareCard);
                return true;
            }, 20);
        }, 60000);
    };
    if (kind == "track") {
        calls::TrackShare p;
        p.track = oid;
        p.artistName = jstr(args, "artistName");
        p.albumTitle = jstr(args, "albumTitle");
        p.trackTitle = jstr(args, "trackTitle");
        p.date = jstr(args, "date");
        p.location = jstr(args, "location");
        p.quote = quote;
        p.credits = credits(jget(args, "credits"));
        p.lyrics = loom::base::jstringList(jget(args, "lyrics"));
        if (p.lyrics.size() > 8)
            p.lyrics.resize(8);   // "Choose up to 8 lyrics"
        p.languages = languagePreferences();
        send(calls::generateTrackImage(m_session->remoting(), p));
    } else if (kind == "artist") {
        calls::ArtistShare p;
        p.artist = oid;
        p.artistName = jstr(args, "artistName");
        p.quote = quote;
        for (const Json &a : asArray(jget(args, "albums")))
            if (const uint64_t o = loom::base::juint64(a.is_object() ? jget(a, "oid") : a))
                p.albums.push_back(o);
        p.similar = credits(jget(args, "similar"));
        p.genres = genres;
        for (const Json &c : asArray(jget(args, "contents")))
            p.contents.push_back({jstr(c, "header"), jstr(c, "content")});
        p.languages = languagePreferences();
        send(calls::generateArtistImage(m_session->remoting(), p));
    } else {
        calls::AlbumShare p;
        p.album = oid;
        p.artistName = jstr(args, "artistName");
        p.albumTitle = jstr(args, "albumTitle");
        p.date = jstr(args, "date");
        p.location = jstr(args, "location");
        if (jhas(args, "rating") && !jget(args, "rating").is_null())
            p.rating = jint(args, "rating");
        p.quote = quote;
        p.credits = credits(jget(args, "credits"));
        p.genres = genres;
        p.languages = languagePreferences();
        if (!jbool(args, "review")) {
            send(calls::generateAlbumImage(m_session->remoting(), p));
            return;
        }
        // "Share Album review": the review the album page shows (Rovi text as it is, other sources their first chunk).
        resolveAlbum(oid, [this, life, p, send](uint64_t album) mutable {
            const RoonObject *a = life && m_session ? m_session->graph().object(album) : nullptr;
            if (!a || !albumReview(*a, [this, life, p, send](const Json &texts) mutable {
                    if (!life)
                        return;
                    const Json first = texts.is_array() && !texts.empty() ? texts[0] : Json::object();
                    const std::string text = jstr(first, "text");
                    p.reviewText = jstr(first, "source") == "TiVo" ? text : firstChunk(text);
                    send(calls::generateAlbumImage(m_session->remoting(), p));
                })) {
                send(calls::generateAlbumImage(m_session->remoting(), p));
            }
        });
    }
}

void LiveSource2::closeShareCard(bool shared)
{
    if (m_session && m_shareCardOid && m_session->graph().object(m_shareCardOid)) {
        if (shared) {
            const Call c = calls::imageShareNotifyShared(profileObjectOid());
            m_session->callNoReply(m_shareCardOid, c.service, c.method, c.types, c.args);
        }
        const Call d = calls::imageShareDestroy();
        m_session->callNoReply(m_shareCardOid, d.service, d.method, d.types, d.args);
        m_session->release(m_shareCardOid);
    }
    m_shareCardOid = 0;
    ++m_shareSeq;
    m_shareCard = Json::object();
    m_roon.props().set("shareCard", m_shareCard);
}

bool LiveSource2::handleShareCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{"spreadsheetExport", "shareCardOpen", "shareCardGenerate", "shareCardLyrics",
                                            "shareCardShared", "shareCardClose"};
    if (!mine.contains(command))
        return false;
    if (command == "shareCardClose") {
        closeShareCard(false);
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    if (command == "spreadsheetExport") {
        exportSpreadsheet(jstr(args, "format"), jstr(args, "kind"), oidsOf(args), jstr(args, "dir"));
    } else if (command == "shareCardOpen") {
        openShareCard(jstr(args, "kind"), loom::base::juint64(args, "oid"));
    } else if (command == "shareCardGenerate") {
        generateShareCard(args);
    } else if (command == "shareCardShared") {
        // The picture was saved or uploaded (method_save / method_share_to_imgur call NotifyShared); the card stays open.
        if (m_shareCardOid && m_session->graph().object(m_shareCardOid)) {
            const Call c = calls::imageShareNotifyShared(profileObjectOid());
            m_session->callNoReply(m_shareCardOid, c.service, c.method, c.types, c.args);
            m_shareCard["shared"] = true;
            m_roon.props().set("shareCard", m_shareCard);
        }
    } else if (command == "shareCardLyrics") {
        // dialog_share_track_lyrics ("Choose up to 8 lyrics"): the track's lyric lines (Track get_lyrics -> Library::GetLyrics).
        const uint64_t track = loom::base::juint64(m_shareCard, "oid");
        if (jstr(m_shareCard, "kind") != "track" || !track)
            return true;
        const int seq = m_shareSeq;
        const auto life = m_life.guard();
        m_session->call(m_session->serviceOid("Library"), "Library", "GetLyrics", {"TrackBase", "ResultCallback<Lyrics>"},
                        Args().ref(track).data(), [this, life, seq](const CallResult &r) {
            if (!life || !m_session || seq != m_shareSeq)
                return;
            const ValueMap m = r.success ? m_session->graph().decodeReturnValue(r.payload).toMap() : ValueMap();
            const auto textIt = m.find("Text");
            const auto lrcIt = m.find("LRC");
            std::string text = textIt == m.end() ? std::string() : textIt->second.toString();
            Json lines = Json::array();
            if (loom::base::trimmed(text).empty() && lrcIt != m.end()) {
                // Only timed lyrics: the LRC lines without their [mm:ss.xx] tags.
                for (std::string l : loom::base::split(lrcIt->second.toString(), '\n', true)) {
                    while (l.starts_with('[') && l.find(']') != std::string::npos)
                        l = l.substr(l.find(']') + 1);
                    if (!loom::base::trimmed(l).empty())
                        lines.push_back(loom::base::trimmed(l));
                }
            } else {
                for (const std::string &l : loom::base::split(text, '\n', true))
                    if (!loom::base::trimmed(l).empty())
                        lines.push_back(loom::base::trimmed(l));
            }
            m_shareCard["lyricsLines"] = lines;
            m_shareCard["lyricsStatus"] = r.success ? std::string("Success") : r.status;   // NotFound: "No lyrics selected" stays
            m_roon.props().set("shareCard", m_shareCard);
        }, 15000);
    }
    return true;
}

} // namespace loom::daemon2
