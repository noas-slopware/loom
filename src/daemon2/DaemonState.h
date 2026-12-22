// The narrow interface between loomd's services and its Roon source.
//
// DaemonState is what the IPC server, MPRIS, the RAAT endpoint and the extension link share:
// props (PropStore), models (ModelStore), the playback clock, the last lyrics, one-off events
// (message, playlistDeleted, folderResolved) and the command bus (RoonController's
// commandRequested, which LiveSource, PublicLink, MPRIS and RAAT listen to). The few bits of
// RoonController logic these services need live here, ported line for line: the current zone
// (setZones / setCurrentZoneId with the chosen-zone rule and ui/zone), nowPlaying(),
// currentZone(), artUrl(), the transport commands and the position clock.
//
// DaemonCommands is the rest of RoonController that DaemonServer calls by name: settings, sorts
// and views with their persistence rules. Phase 2b's port of the controller implements it.
//
// DaemonSource is the Roon side (phase 2b: LiveSource + the controller logic + PublicLink2).
#pragma once

#include "Models.h"
#include "PropStore.h"

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace loom::daemon2 {

class DaemonCommands {
public:
    virtual ~DaemonCommands() = default;
    // RoonController::chooseSort (sorts prop, ui/sort/<page>, reruns the page's query).
    virtual void chooseSort(const std::string &page, const std::string &key) = 0;
    // setTagsView: ui/tagsSort, ui/tagsShared, profile and filter, then loadList("tags", ...).
    virtual void setTagsView(const Json &view) = 0;
    // setFolderView: ui/folderColumns, ui/folderSort, ui/folderDirection, then the folder rows.
    virtual void setFolderView(const Json &view) = 0;
    // refreshShelves: every shelf model is stale (re-fetched on next use).
    virtual void refreshShelves() = 0;
    // setPref: prefs/<key>, the prefs prop, then commandRequested("prefsChanged", {key}).
    virtual void setPref(const std::string &key, const Json &value) = 0;
    // applySetting: the setSetting whitelist (typed, validated, persisted); false = rejected.
    virtual bool applySetting(const std::string &key, const Json &value) = 0;
    // setAutoApproveExtensions: extensions/autoApprove, prefs, commandRequested("autoApproveChanged").
    virtual void setAutoApproveExtensions(bool on) = 0;
    // setManualCoreHost: core/manualHost (trimmed; removed when empty).
    virtual void setManualCoreHost(const std::string &host) = 0;
};

class DaemonState {
public:
    // settingsFile: Loom.conf (QSettings()); tests pass their own.
    explicit DaemonState(std::string settingsFile = {}, loom::base::Loop &loop = loom::base::Loop::instance());
    ~DaemonState();
    DaemonState(const DaemonState &) = delete;
    DaemonState &operator=(const DaemonState &) = delete;

    loom::base::Loop &loop() const { return m_loop; }
    const std::string &settingsFile() const { return m_settingsFile; }

    PropStore props;
    ModelStore models;
    // QCoreApplication::applicationVersion (LOOM_VERSION): hello's version, the extension's display_version.
    std::string applicationVersion;

    // ---- zones ---------------------------------------------------------------------------------
    // RoonController::setZones: the zone the user picked wins whenever it is listed; while it is
    // gone, another one shows and the choice is kept. Always emits zonesChanged, currentZoneChanged
    // and nowPlayingChanged (as Qt did), the props only when they change.
    void setZones(const Json &zones);
    // Remembered in ui/zone.
    void setCurrentZoneId(const std::string &id);
    std::string currentZoneId() const;
    const std::string &chosenZoneId() const { return m_chosenZoneId; }   // the user's pick, also while another zone shows for it
    Json currentZone() const;   // the zone map, {} when not listed
    Json nowPlaying() const;    // currentZone().nowPlaying, {} when none
    // What the internal link adds to each zone and output of the public list (LiveTransport2.cpp), run on every
    // setZones; redecorateZones() runs it again on the last public list (the internal objects changed) and sets the prop.
    std::function<void(Json &zones)> zoneDecorator;
    void redecorateZones();

    // ---- connection ------------------------------------------------------------------------------
    // "connected" | "connecting" | "pairing" | "searching" | "offline" (props publicLink / internalLink).
    void setPublicLink(const std::string &state);
    void setInternalLink(const std::string &state);
    void setCoreName(const std::string &name);
    void setArtBase(const std::string &base);
    std::string artBase() const;
    // RoonController::artUrl: streaming URLs as they are, "api:" keys from the extension API's
    // image server, internal keys from /image/<key>[.<aspect>_<size>].jpg; "" without an art base.
    std::string artUrl(const std::string &key, int size = 0, const std::string &aspect = "1by1") const;

    // ---- playback clock ----------------------------------------------------------------------------
    // The current zone's position: anchored at each update, running while playing, positionChanged
    // once a second while playing (RoonController::setPlayback / m_posTick).
    void setPlayback(double seconds, bool playing, bool exactTick = false);
    double position() const;
    bool playing() const { return m_playing; }

    // ---- transport (commands on the bus, like RoonController's) ------------------------------------
    void playPause() { command("playpause", Json::object()); }
    void next() { command("next", Json::object()); }
    void previous() { command("previous", Json::object()); }
    void stop() { command("stop", Json::object()); }
    void seekMs(int64_t ms);
    void setVolume(const std::string &outputId, int value);
    void setLoop(const std::string &mode);
    void setShuffle(bool on);

    // ---- lyrics -----------------------------------------------------------------------------------
    void setLyricsData(const std::string &lrc, const std::string &plain, const std::string &source);
    void clearLyricsData() { setLyricsData({}, {}, {}); }
    const std::string &lastLyricsLrc() const { return m_lyricsLrc; }
    const std::string &lastLyricsPlain() const { return m_lyricsPlain; }
    const std::string &lastLyricsSource() const { return m_lyricsSource; }

    // ---- views the daemon's queries read (RoonController's inline setters) ----------------------------
    // albumsView prop, then commandRequested("albumsView", view).
    void setAlbumsView(const Json &view);
    // browserViews[page] = view, then commandRequested("browserView", {page, view}).
    void setBrowserView(const std::string &page, const Json &view);
    void setTrackSheet(const Json &sheet) { props.set("trackSheet", sheet); }
    void setDeletePreview(const Json &preview) { props.set("deletePreview", preview); }

    // ---- services' status props -------------------------------------------------------------------
    void setMprisStatus(const Json &m) { props.set("mprisStatus", m); }
    void setRaatEndpoint(const Json &m) { props.set("raatEndpoint", m); }

    // ---- events -----------------------------------------------------------------------------------
    void notify(const std::string &text) { message.emit(text); }
    void emitPlaylistDeleted(const std::string &oid) { playlistDeleted.emit(oid); }
    void emitFolderResolved(const std::string &location, const std::string &path) { folderResolved.emit(location, path); }
    // An `open` request from the daemon itself (a translated share link): DaemonServer2 handles it like a client's `open`.
    void requestOpen(const Json &req) { openRequested.emit(req); }

    // The command bus (RoonController::commandRequested).
    void command(const std::string &name, const Json &args) { commandRequested.emit(name, args); }

    loom::base::Signal<const std::string &, const Json &> commandRequested;
    loom::base::Signal<> zonesChanged;
    loom::base::Signal<> currentZoneChanged;
    loom::base::Signal<> nowPlayingChanged;
    loom::base::Signal<> positionChanged;
    loom::base::Signal<double, bool, bool> playbackUpdated;   // seconds, playing, exactTick
    loom::base::Signal<const std::string &, const std::string &, const std::string &> lyricsDataChanged;
    loom::base::Signal<const std::string &> message;
    loom::base::Signal<const std::string &> playlistDeleted;
    loom::base::Signal<const std::string &, const std::string &> folderResolved;
    loom::base::Signal<const Json &> openRequested;

private:
    loom::base::Loop &m_loop;
    std::string m_settingsFile;
    std::string m_chosenZoneId;
    Json m_publicZones = Json::array();   // setZones' list before zoneDecorator
    double m_posAnchor = 0;
    bool m_playing = false;
    int64_t m_posClockMs = -1;
    loom::base::Timer m_posTick;
    std::string m_lyricsLrc, m_lyricsPlain, m_lyricsSource;
    loom::base::Lifetime m_life;
};

// The Roon side, plugged in by main (phase 2b: LiveSource and the controller port).
class DaemonSource {
public:
    virtual ~DaemonSource() = default;
    virtual DaemonCommands &commands() = 0;
    virtual void start() = 0;
    virtual void shutdown() = 0;
};

} // namespace loom::daemon2
