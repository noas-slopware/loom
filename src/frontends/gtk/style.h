// The app's stylesheet (on top of Adwaita) and its bundled symbolic icons.
#pragma once

namespace loom::gtk {

void loadStyle();
// The structural rules libadwaita would have supplied, for themes that replace its stylesheet (style_compat.cpp).
void loadCompatStyle();

} // namespace loom::gtk
