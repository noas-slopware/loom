// Now Playing's bio performers and the Essentials deck's cards (see LiveNpEssentials2.h). Sources, client 2.75 build 1728:
// queue.broo:216-221 (np_finalize), 374-430 (load_localized_perf_bios, update_artist_bio_index), 493-509 (initnowplaying),
// 2721-2744 (menu_performer_bio_selector), 4534 (the Bio page's dropdown); brooexposure_BROKERTrackLite
// .property_get_track_performers_summary; essentials_hero.broo:114-120 (menu_essentials_card), 494-514, essentials_sheet.broo;
// DropsDeck.method_toggle_listen_later, DropsDeckCard (Resolve, ToggleListenLater, property_*), Roon.Essentials
// DropsDeckRules / DropsCardLinks (decompiled into ~/.local/share/loom-re/server/decomp/Roon.Essentials).
#include "LiveNpEssentials2.h"
#include "LiveRows2.h"

#include "daemon2/Controller.h"
#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/EssentialsCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Session.h"

#include "base/IniSettings.h"
#include "base/Strings.h"

#include <algorithm>
#include <set>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jget;
using loom::base::jint;
using loom::base::jstr;

NpEssentialsState &NpEssentialsImpl::state(LiveSource2 &s)
{
    if (!s.m_npEssentials)
        s.m_npEssentials = std::make_shared<NpEssentialsState>();
    return *s.m_npEssentials;
}

bool NpEssentialsImpl::handle(LiveSource2 &s, const std::string &command, const Json &args)
{
    if (command == "nowPlayingBioIndex") {
        // menu_performer_bio_selector's tap: data.cb(index) -> update_artist_bio_index (np.bioindex), then the Bio page shows
        // that performer (nowPlayingArtist follows).
        NpEssentialsState &st = state(s);
        const std::vector<Json> people = bioPeople(st);
        if (!people.empty())
            st.bioKey = jstr(people[size_t(std::clamp(jint(args, "index"), 0, int(people.size()) - 1))], "key");
        publishBio(s);
        s.followZone();
        return true;
    }
    if (command == "essentialsDeckLoad") {
        loadDeck(s, jint(args, "focus"));
        return true;
    }
    if (command == "essentialsListenLater") {
        toggleListenLater(s, jint(args, "index"));
        return true;
    }
    if (command == "dropsCreateLoad" || command == "dropsCreateInstalled") {
        // Roon's dialog_drops_create (the artist page's "For you" nudge): the Core-hosted web page app://dropscreate and the
        // launch state it is handed (brooexposure_BROKERLibrary.method_drops_create_context; BrooEngine's
        // DropsCreateConnection). The page's own markInstalled / markNotInstalled land in dropsCreateInstalled {installed},
        // kept per profile as Roon keeps "drops_installed_<profile>" (SettingsInstallStore).
        if (!s.m_session || s.m_session->state() != Session::State::Ready)
            return true;
        const std::string iniKey = "drops/installed_" + loom::base::toHex(s.m_session->profileId());
        if (command == "dropsCreateInstalled")
            loom::base::IniSettings(s.m_state.settingsFile()).setValue(iniKey, loom::base::jbool(args, "installed"));
        const Json extras = s.m_roon.artistExtras();
        const Json forYou = jget(jget(extras, "essentials"), "forYou");
        const std::string base = s.m_roon.artBase();
        auto imageUrl = [&base](std::string url) {
            // BrokerImageUrls.ImageUrlFromBrokerUrl(url, 96): broker:// on the Core's base URL, the size placeholder filled.
            if (url.starts_with("broker://"))
                url = base.empty() ? std::string() : base + url.substr(9);   // BrokerImageUrlAlias.Splice
            return loom::base::replaceAll(url, "__ROON_IMAGE_SIZE__", "96");
        };
        Json tracks = Json::array();
        for (const Json &t : asArray(jget(forYou, "tracks")))
            tracks.push_back(Json{{"roonTrackId", jstr(t, "roonTrackId")}, {"title", jstr(t, "title")}, {"albumTitle", jstr(t, "album")},
                                  {"imageUrl", imageUrl(jstr(t, "image"))}, {"mediaTrackId", jstr(t, "mediaTrackId")}});
        const Json stored = loom::base::IniSettings(s.m_state.settingsFile()).value(iniKey);
        const bool installed = stored.is_boolean() ? stored.get<bool>() : stored.is_string() && stored.get<std::string>() == "true";
        Json st{{"headline", jstr(forYou, "headline")}, {"artistName", jstr(s.m_roon.artist(), "name")}, {"tracks", tracks},
                {"installed", installed}, {"isDark", loom::base::jbool(args, "dark")},
                {"isCompact", loom::base::jbool(args, "compact")}, {"hasTracks", !tracks.empty()}};
        s.m_roon.props().set("dropsCreate", Json{{"url", base.empty() ? std::string() : base + "/webui/dropscreate/v1/"},
                                                 {"integration", "dropscreate"}, {"contract", "1.0.0"}, {"hash", "ed9c0e2dbf009fe6"},
                                                 {"key", jstr(extras, "key")}, {"state", st}});
        return true;
    }
    if (command == "essentialsDeckClear") {
        NpEssentialsState &st = state(s);
        ++st.deckSeq;
        for (uint64_t o : std::exchange(st.deckHeld, {}))
            if (s.m_session)
                s.m_session->release(o);
        st.cards.clear();
        st.deckKey.clear();
        st.deckResolving = false;
        st.outcome = Json();
        st.deckWatch.disconnect();
        st.deckWatching = false;
        s.m_roon.props().set("essentialsDeck", Json::object());
        return true;
    }
    return false;
}

// ---- Now Playing: bio performers ------------------------------------------------------------------------------------

std::vector<uint64_t> NpEssentialsImpl::trackPerformersSummary(const ObjectGraph &g, const RoonObject &t, bool *complete)
{
    const RoonObject *album = g.object(t.ref("Album"));
    // Lists and objects that haven't arrived yet: the caller asks again at a later FLUSH.
    if (complete && ((t.ref("Album") && !album) || (album && album->ref("MainPerformers") && !g.object(album->ref("MainPerformers")))
                     || (t.ref("Credits") && !g.object(t.ref("Credits")))))
        *complete = false;
    bool classical = false;
    if (const RoonObject *gl = album ? g.object(album->ref("Genres")) : nullptr)
        for (const Value &v : gl->items)
            if (v.toString() == "Classical")
                classical = true;
    std::vector<uint64_t> all;
    if (album)
        for (const RoonObject *p : g.resolveItems(g.object(album->ref("MainPerformers"))))
            all.push_back(p->oid);
    const RoonObject *credits = g.object(t.ref("Credits"));
    // CreditType: Conductor 2, MainPerformer 3, Ensemble 5 (creditsOf, LiveSource2Core.cpp).
    if (credits)
        for (const Value &c : credits->items) {
            const int type = c.get("Type").toInt();
            if (type == 3 || (classical && type == 2))
                all.push_back(c.get("Performer").refOid());
        }
    const RoonObject *perf = g.object(t.ref("Performance"));
    const RoonObject *work = perf ? g.object(perf->ref("Work")) : nullptr;
    if (credits && work && work->field("IsWorkInteresting").toBool())
        for (const Value &c : credits->items)
            if (c.get("Type").toInt() == 5)
                all.push_back(c.get("Performer").refOid());
    bool anyOther = false;
    for (uint64_t o : all)
        if (const RoonObject *p = g.object(o); p && !p->field("IsVariousArtists").toBool())
            anyOther = true;
    std::vector<uint64_t> out;
    std::set<uint64_t> seen;
    for (uint64_t o : all) {
        const RoonObject *p = g.object(o);
        if (!o || (anyOther && p && p->field("IsVariousArtists").toBool()) || !seen.insert(o).second)
            continue;
        out.push_back(o);
    }
    return out;
}

std::string NpEssentialsImpl::bioArtistKey(LiveSource2 &s, uint64_t track, const std::string &fallback)
{
    NpEssentialsState &st = state(s);
    if (st.bioTrack != track || !st.bioComplete)
        startBio(s, track);
    const std::vector<Json> people = bioPeople(st);
    if (people.empty())
        return fallback;
    for (const Json &p : people)
        if (jstr(p, "key") == st.bioKey)
            return st.bioKey;
    return jstr(people.front(), "key");
}

// np.bioperformers: the candidates whose biography answered, in the candidates' order.
std::vector<loom::base::Json> NpEssentialsImpl::bioPeople(const NpEssentialsState &st)
{
    std::vector<Json> out;
    for (const Json &c : st.bioCandidates)
        if (st.bioWithText.contains(jstr(c, "oid")))
            out.push_back(c);
    return out;
}

// initnowplaying (queue.broo:493-509) and load_localized_perf_bios: called from followZone each time until every person of the
// track has arrived (a new track starts over); people already asked about are not asked again.
void NpEssentialsImpl::startBio(LiveSource2 &s, uint64_t track)
{
    NpEssentialsState &st = state(s);
    if (st.bioTrack != track) {
        ++st.bioSeq;
        for (uint64_t o : std::exchange(st.bioHeld, {}))
            s.m_session->release(o);
        st.bioTrack = track;
        st.bioKey.clear();
        st.bioAsked.clear();
        st.bioWithText.clear();
    }
    const int seq = st.bioSeq;
    const ObjectGraph &g = s.m_session->graph();
    const RoonObject *t = g.object(track);
    bool complete = t != nullptr;
    // The summary's people with is_composer_interesting or is_performer_interesting.
    std::vector<Json> candidates;
    if (t)
        for (uint64_t o : trackPerformersSummary(g, *t, &complete)) {
            const RoonObject *p = g.object(o);
            if (!p || p->str("Name").empty()) {
                complete = false;
                continue;
            }
            if (!(p->field("IsComposerInteresting").toBool() || p->field("IsPerformerInteresting").toBool()))
                continue;
            candidates.push_back(Json{{"key", p->field("PerformerId").isValid() ? std::to_string(p->field("PerformerId").toULongLong())
                                                                              : std::string()},
                                      {"oid", std::to_string(o)},
                                      {"name", performerName(*p)}});
        }
    st.bioComplete = complete;
    const bool changed = candidates != st.bioCandidates;
    st.bioCandidates = std::move(candidates);
    if (changed)
        publishBio(s);
    // Each person's detail (Library::GetPerformer) and biography in the user's editorial order (GetLocalizedEntityText
    // "biography", as the artist page asks); np.bioperformers keeps those with one.
    std::vector<std::string> sources;
    for (const std::string &src : s.m_roon.editorialSources())
        if (src.starts_with("Wikipedia:") || src.starts_with("Rovi-artists:"))
            sources.push_back(src);
    const auto alive = s.m_life.guard();
    LiveSource2 *self = &s;
    for (const Json &person : st.bioCandidates) {
        const std::string oidText = jstr(person, "oid");
        const uint64_t lite = loom::base::parseUInt64(oidText).value_or(0);
        const uint64_t id = loom::base::parseUInt64(jstr(person, "key")).value_or(0);
        if (!lite || !id || !st.bioAsked.insert(oidText).second)
            continue;
        s.m_session->call(s.m_session->serviceOid("Library"), "Library", "GetPerformer", {"PerformerBase", "ResultCallback<Performer>"},
                          Args().ref(lite).data(), [self, alive, seq, id, oidText, sources](const CallResult &r) {
            if (!alive || !self->m_session || state(*self).bioSeq != seq)
                return;
            LiveSource2 &s = *self;
            const Value v = r.success ? s.m_session->graph().decodeReturnValue(r.payload) : Value();
            if (!v.isRef())
                return;
            const uint64_t oid = v.refOid();
            s.m_session->retain(oid);
            state(s).bioHeld.push_back(oid);
            s.untilDone([self, alive, seq, id, oid, oidText, sources] {
                if (!alive || !self->m_session || state(*self).bioSeq != seq)
                    return true;
                LiveSource2 &s = *self;
                const RoonObject *p = s.m_session->graph().object(oid);
                const Bytes external = p ? p->field("ExternalPerformerId").toByteArray() : Bytes();
                if (external.empty())
                    return false;
                s.entityText(external, id, "biography", sources, [self, alive, seq, oidText](const Json &texts) {
                    if (!alive || !self->m_session || state(*self).bioSeq != seq || !texts.is_array() || texts.empty())
                        return;
                    NpEssentialsState &st = state(*self);
                    st.bioWithText.insert(oidText);
                    publishBio(*self);
                    // The Bio page follows np.bioperformers[np.bioindex]; with no choice made yet that is the first one, which
                    // an earlier person's late answer can change.
                    self->followZone();
                });
                return true;
            }, 10);
        }, 15000);
    }
}

// prop nowPlayingBio {trackOid, performers: [{key, oid, name}], index}: np.bioperformers and np.bioindex. The choice is kept by
// performer, so a late answer for an earlier person doesn't move it to someone else.
void NpEssentialsImpl::publishBio(LiveSource2 &s)
{
    NpEssentialsState &st = state(s);
    Json people = Json::array();
    int index = 0;
    for (const Json &p : bioPeople(st)) {
        if (jstr(p, "key") == st.bioKey)
            index = int(people.size());
        people.push_back(p);
    }
    s.m_roon.props().set("nowPlayingBio", Json{{"trackOid", st.bioTrack ? std::to_string(st.bioTrack) : std::string()},
                                               {"performers", people}, {"index", index}});
}

// ---- the Essentials deck --------------------------------------------------------------------------------------------

std::string NpEssentialsImpl::deckSubtitle(const std::string &album, std::optional<int> year)
{
    if (!album.empty() && year)
        return album + " · " + std::to_string(*year);
    if (!album.empty())
        return album;
    return year ? std::to_string(*year) : std::string();
}

int NpEssentialsImpl::nextToResolve(int focus, const std::vector<bool> &settled)
{
    const int n = int(settled.size());
    if (n == 0)
        return -1;
    focus = std::clamp(focus, 0, n - 1);
    for (int i = 0; i < n; ++i) {
        const int up = focus + i, down = focus - i;
        if (up < n && !settled[up])
            return up;
        if (i > 0 && down >= 0 && !settled[down])
            return down;
    }
    return -1;
}

// essentialsDeckLoad {focus}: the deck over the open artist's Essentials (artistExtras.essentials.items). Each card's track is
// looked up with Library::GetDropsTrack(RoonTrackId) one at a time, nearest the focused card first (DropsCardLinks
// .NextToResolve); the clips themselves play in the frontend.
void NpEssentialsImpl::loadDeck(LiveSource2 &s, int focus)
{
    if (!s.m_session || s.m_session->state() != Session::State::Ready)
        return;
    NpEssentialsState &st = state(s);
    const Json extras = s.m_roon.artistExtras();
    const std::string key = jstr(extras, "key");
    const Json items = asArray(jget(jget(extras, "essentials"), "items"));
    bool same = key == st.deckKey && items.size() == st.cards.size();
    for (size_t i = 0; same && i < items.size(); ++i)
        same = jstr(items[i], "roonTrackId") == jstr(st.cards[i].item, "roonTrackId");
    if (same) {
        // The same Drops, refetched (the clip URLs expire, artistExtras.essentials.expiresMs): keep the lookups, take the URLs.
        for (size_t i = 0; i < items.size(); ++i)
            st.cards[i].item = items[i];
    } else {
        ++st.deckSeq;
        for (uint64_t o : std::exchange(st.deckHeld, {}))
            s.m_session->release(o);
        st.cards.clear();
        for (const Json &it : items)
            st.cards.emplace_back().item = it;
        st.deckKey = key;
        st.deckResolving = false;
        st.outcome = Json();
    }
    st.deckFocus = focus;
    // The cards' tracks and albums change at the Core (a listen-later write, a library change): draw them again.
    if (!st.deckWatching) {
        st.deckWatching = true;
        LiveSource2 *self = &s;
        const auto alive = s.m_life.guard();
        st.deckWatch = s.m_session->graph().objectChanged.scoped([self, alive](uint64_t oid, const std::string &, bool) {
            if (!alive || !self->m_session)
                return;
            NpEssentialsState &st = state(*self);
            const ObjectGraph &g = self->m_session->graph();
            for (const NpEssentialsState::Card &c : st.cards) {
                const RoonObject *t = c.track ? g.object(c.track) : nullptr;
                if (c.track == oid || (t && t->ref("Album") == oid)) {
                    publishDeck(*self);
                    return;
                }
            }
        });
    }
    publishDeck(s);
    resolveNext(s);
}

void NpEssentialsImpl::resolveNext(LiveSource2 &s)
{
    NpEssentialsState &st = state(s);
    if (st.deckResolving)
        return;
    std::vector<bool> settled;
    for (const auto &c : st.cards)
        settled.push_back(c.settled);
    const int i = nextToResolve(st.deckFocus, settled);
    if (i < 0)
        return;
    NpEssentialsState::Card &card = st.cards[size_t(i)];
    const std::string roonTrackId = jstr(card.item, "roonTrackId");
    if (roonTrackId.empty()) {
        card.settled = true;
        card.failure = "no_track";
        publishDeck(s);
        resolveNext(s);
        return;
    }
    st.deckResolving = true;
    card.resolving = true;
    const int seq = st.deckSeq;
    const auto alive = s.m_life.guard();
    LiveSource2 *self = &s;
    const Call c = calls::getDropsTrack(roonTrackId);
    s.m_session->call(s.m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [self, alive, seq, i](const CallResult &r) {
        if (!alive || !self->m_session || state(*self).deckSeq != seq)
            return;
        LiveSource2 &s = *self;
        NpEssentialsState &st = state(s);
        st.deckResolving = false;
        if (size_t(i) >= st.cards.size())
            return;
        NpEssentialsState::Card &card = st.cards[size_t(i)];
        card.resolving = false;
        card.settled = true;
        const Value v = r.success ? s.m_session->graph().decodeReturnValue(r.payload) : Value();
        if (v.isRef()) {
            card.track = v.refOid();
            s.m_session->retain(card.track);
            st.deckHeld.push_back(card.track);
            // The TrackLite's Album (and its listen-later flag) can land at a later FLUSH.
            const uint64_t track = card.track;
            s.untilDone([self, alive, seq, track] {
                if (!alive || !self->m_session || state(*self).deckSeq != seq)
                    return true;
                publishDeck(*self);
                const RoonObject *t = self->m_session->graph().object(track);
                const RoonObject *al = t ? self->m_session->graph().object(t->ref("Album")) : nullptr;
                return t && (!t->ref("Album") || (al && al->field("AlbumId").toULongLong()));
            }, 10);
        } else {
            card.failure = r.success ? "no_track" : "lookup_failed";
        }
        publishDeck(s);
        resolveNext(s);
    }, 20000);
}

// prop essentialsDeck {key, focus, listenLaterSupported, cards: [...], outcome}: what each card of Roon's deck draws and does
// besides playing the clip (DropsDeckCard.property_*; menu_essentials_card).
void NpEssentialsImpl::publishDeck(LiveSource2 &s)
{
    NpEssentialsState &st = state(s);
    const ObjectGraph &g = s.m_session->graph();
    const Bytes profile = s.m_session->profileId();
    const RoonObject *lib = g.object(s.m_session->serviceOid("Library"));
    Json cards = Json::array();
    for (size_t i = 0; i < st.cards.size(); ++i) {
        const NpEssentialsState::Card &c = st.cards[i];
        const Json &it = c.item;
        const RoonObject *t = c.track ? g.object(c.track) : nullptr;
        const RoonObject *al = t ? g.object(t->ref("Album")) : nullptr;
        const bool albumKnown = t && t->ref("Album");
        const bool trackUsable = t && !c.trackRefused;
        // DropsCardLinks.ListenLaterTarget: the track while it is usable, else its album, else nothing.
        const std::string target = trackUsable ? "track" : albumKnown ? "album" : "none";
        const bool inLL = target == "track" ? profileFlag(t->field("IsListenLater"), profile)
                          : target == "album" && al ? profileFlag(al->field("IsListenLater"), profile)
                                                   : false;
        const std::string sharer = jstr(jget(it, "sharer"), "name");
        const Json year = jget(it, "year");
        const std::string albumKey = al && al->field("AlbumId").toULongLong() ? std::to_string(al->field("AlbumId").toULongLong()) : std::string();
        Json card{{"index", int(i)},
                  {"dropId", jstr(it, "dropId")},
                  {"roonTrackId", jstr(it, "roonTrackId")},
                  {"image", jstr(it, "image")},
                  {"clipUrl", jstr(it, "clipUrl")},
                  {"clipMs", jint(it, "clipLengthMs")},
                  {"trackTitle", jstr(it, "track")},
                  {"albumTitle", jstr(it, "album")},
                  {"subtitle", deckSubtitle(jstr(it, "album"), year.is_number() ? std::optional<int>(year.get<int>()) : std::nullopt)},
                  // DropsDeckRules.Sharer: null without a username; essentials_hero draws "Shared by: " + it (opens Drops info).
                  {"sharer", sharer.empty() ? Json() : Json(sharer)},
                  {"sharedBy", sharer.empty() ? std::string() : "Shared by: " + sharer},
                  {"resolving", c.resolving},
                  {"settled", c.settled},
                  {"failure", c.failure},
                  {"trackOid", t ? std::to_string(t->oid) : std::string()},
                  {"albumKey", albumKey},
                  {"albumKnown", albumKnown},
                  {"listenLaterReady", target != "none"},
                  {"listenLaterTarget", target},
                  {"inListenLater", inLL}};
        // menu_essentials_card (essentials_hero.broo:114-120): "Go to album" while album_known (data.open_album), then
        // "Contribute Essentials" (drops_show_info('contribute'): Roon's Drops info dialog).
        Json menu = Json::array();
        if (albumKnown)
            menu.push_back(Json{{"id", "goAlbum"}, {"label", "Go to album"},
                                {"open", Json{{"page", "album"}, {"key", albumKey}}}});
        menu.push_back(Json{{"id", "contributeEssentials"}, {"label", "Contribute Essentials"},
                            {"open", Json{{"dialog", "dropsInfo"}, {"mode", "contribute"}}}});
        card["menu"] = menu;
        cards.push_back(card);
    }
    s.m_roon.props().set("essentialsDeck", Json{{"key", st.deckKey},
                                                {"focus", st.deckFocus},
                                                {"listenLaterSupported", !lib || lib->field("SupportsListenLater").toBool()},
                                                {"cards", cards},
                                                {"outcome", st.outcome.is_null() ? Json::object() : st.outcome}});
}

// essentialsListenLater {index}: DropsDeckCard.ToggleListenLater. Adds when the target isn't in Listen Later, removes when it
// is; a track the Core refuses with NotFound while adding falls back to its album (DropsCardLinks.FallsBackToAlbum) and the
// card's target stays the album from then on. outcome {index, target: "track"|"album"|"none", change:
// "added"|"removed"|"none"} is Roon's done(target, change).
void NpEssentialsImpl::toggleListenLater(LiveSource2 &s, int index)
{
    if (!s.m_session || s.m_session->state() != Session::State::Ready)
        return;
    NpEssentialsState &st = state(s);
    auto tell = [&s, &st, index](const std::string &target, const std::string &change) {
        st.outcome = Json{{"index", index}, {"target", target}, {"change", change}};
        publishDeck(s);
    };
    if (index < 0 || size_t(index) >= st.cards.size()) {
        tell("none", "none");
        return;
    }
    NpEssentialsState::Card &card = st.cards[size_t(index)];
    const ObjectGraph &g = s.m_session->graph();
    const RoonObject *lib = g.object(s.m_session->serviceOid("Library"));
    const RoonObject *t = card.track ? g.object(card.track) : nullptr;
    const uint64_t album = t ? t->ref("Album") : 0;
    const bool trackUsable = t && !card.trackRefused;
    const std::string target = trackUsable ? "track" : album ? "album" : "none";
    const bool canWrite = target != "none" && (!lib || lib->field("SupportsListenLater").toBool());
    if (card.writing || !canWrite) {   // DropsListenLaterGuard.Tap: Refused while a write is pending, NoTarget otherwise
        tell("none", "none");
        return;
    }
    card.writing = true;
    const Bytes profile = s.m_session->profileId();
    const RoonObject *al = g.object(album);
    const bool adding = !(target == "track" ? profileFlag(t->field("IsListenLater"), profile)
                                            : al && profileFlag(al->field("IsListenLater"), profile));
    const int stateValue = adding ? 1 : 0;   // ListenLaterState Pending / None
    const int seq = st.deckSeq;
    const auto alive = s.m_life.guard();
    LiveSource2 *self = &s;
    const uint64_t libOid = s.m_session->serviceOid("Library");
    auto report = [self, alive, seq, index, adding](const std::string &target, bool ok) {
        if (!alive || !self->m_session || state(*self).deckSeq != seq || size_t(index) >= state(*self).cards.size())
            return;
        NpEssentialsState &st = state(*self);
        st.cards[size_t(index)].writing = false;
        st.outcome = Json{{"index", index}, {"target", ok ? target : "none"},
                          {"change", !ok ? "none" : adding ? "added" : "removed"}};
        publishDeck(*self);
    };
    const uint64_t trackOid = card.track;
    if (target == "track") {
        const Call c = calls::setListenLaterOne(profile, "TrackBase", trackOid, stateValue);
        s.m_session->call(libOid, c.service, c.method, c.types, c.args,
                          [self, alive, seq, index, adding, album, profile, stateValue, libOid, report](const CallResult &r) {
            if (!alive || !self->m_session || state(*self).deckSeq != seq)
                return;
            if (r.status == "NotFound" && album && adding) {
                if (size_t(index) < state(*self).cards.size())
                    state(*self).cards[size_t(index)].trackRefused = true;
                const Call a = calls::setListenLaterOne(profile, "AlbumBase", album, stateValue);
                self->m_session->call(libOid, a.service, a.method, a.types, a.args,
                                      [report](const CallResult &r2) { report("album", r2.success); }, 15000);
                return;
            }
            report("track", r.success);
        }, 15000);
    } else {
        const Call c = calls::setListenLaterOne(profile, "AlbumBase", album, stateValue);
        s.m_session->call(libOid, c.service, c.method, c.types, c.args, [report](const CallResult &r) { report("album", r.success); }, 15000);
    }
}

} // namespace loom::daemon2
