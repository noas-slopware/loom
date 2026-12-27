// What stands around the music: an artist's Essentials and concerts, the listening of a week, longer lists of what is
// played most, and pictures to share.
#pragma once

#include "base/Json.h"

#include <functional>
#include <string>

namespace loom::macos9 {

using base::Json;

// A short piece of sound from the web, on this Mac: Essentials aren't played by a zone.
class SoundClip {
public:
    static SoundClip &get();
    void play(const std::string &url, std::function<void(const std::string &problem)> stopped);
    void stop();
    const std::string &now() const { return m_url; }

private:
    void finish(const std::string &problem);
    std::string m_url;
    std::function<void(const std::string &)> m_stopped;
    uint64_t m_turn = 0;
};

void essentialsDialog(const std::string &artist, int at);
void listeningDialog(int first, int last);   // days of home.listening, oldest first
void mostPlayedDialog(const std::string &kind, const std::string &title);   // "artists", "albums", "genres"
void shareCard(const std::string &kind, const std::string &oid, const Json &about);   // about: {title, artist, album, date, genres}

} // namespace loom::macos9
