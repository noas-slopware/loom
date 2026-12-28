// Focus: which rows of a library page are shown, by what they have in common. And which columns a list has.
#pragma once

#include "base/Json.h"

#include <string>
#include <vector>

namespace loom::macos9 {

class Table;
using base::Json;

// The view of a library page ("albums", "tracks" ...): {filter, favorites, focus, modes}. Also of the open artist's
// albums, recordings and compositions, and of the open composition's recordings.
inline constexpr const char *kDiscography = "artist/discography", *kRecordings = "artist/recordings", *kArtistWorks = "artist/works", *kWork = "work";
Json viewOf(const std::string &page);
void setView(const std::string &page, const Json &view);
void changeView(const std::string &page, const std::string &member, const Json &value);
std::string focusText(const Json &view);   // "Anime, not Live"; empty without a focus

void columnFilters(const std::string &page);   // of Tracks and Compositions: a text for each column
void focusDialog(const std::string &page);
void keepColumns(const std::string &page, Table *table);
void columnsDialog(const std::string &page, Table *table);
void playView(const std::string &page, const std::string &how);

} // namespace loom::macos9
