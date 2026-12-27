// The small pictures of the source list and of lists: 16 by 16, drawn for this.
#pragma once

#include "Ui.h"

namespace loom::macos9 {

enum class Icon { Home, Genre, Service, Radio, Clock, Tag, History, Album, Artist, Track, Composer, Work, MyRadio, Folder, Playlist, SmartPlaylist };

void drawIcon(Icon icon, int left, int top);

} // namespace loom::macos9
