// Now Playing's details (Roon's pages beside the player) from the playing track's album, composition and artist pages: props
// nowPlayingFile, nowPlayingArtist and nowPlayingBio, and `review` and `composition` of nowPlayingInfo. Read only while a
// frontend shows them (nowPlayingDetails), as in loomd.
#pragma once

#include "AlbumPage.h"
#include "ArtistPage.h"
#include "LoomApi.h"
#include "Playback.h"

#include "arc/Library.h"

#include <map>
#include <string>

namespace arc::loomapi {

class NowPlaying {
public:
    NowPlaying(LoomApi &api, Library &library, const AlbumPage &albums, const ArtistPage &artists, Playback &playback);

private:
    // A page read for the playing track: again only when the id changes or the last try failed.
    struct Part {
        std::string id;
        Json page;   // null: not there (yet)
        uint64_t seq = 0;
    };
    void update();
    void read(Part &part, const std::string &kind, const char *idKey, const std::string &id);
    void publishFile();
    void publishDetails();
    Json bioCandidates() const;
    void publishBio();
    const Json &trackObject() const;

    LoomApi &m_api;
    Library &m_library;
    const AlbumPage &m_albums;
    const ArtistPage &m_artists;
    Playback &m_playback;
    bool m_on = false;
    std::string m_track, m_bioKey, m_reading;   // m_reading: the artist whose page is on its way
    uint64_t m_round = 0;                       // an artist read before a change of the browse settings is dropped
    Part m_album, m_work;
    std::map<std::string, Json> m_people;       // by artist id; without a `bio` Roon has none
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
