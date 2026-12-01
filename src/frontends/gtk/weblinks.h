// Links to Roon's web pages and the clipboard, for Settings, MUSE and the editors. Every link goes through
// App::openUri, which a test run (sandbox.h) only logs.
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <initializer_list>
#include <string>

namespace loom::gtk {

// `text` with the given words linked: links [{text, url}] (MUSE's descriptionLinks). Pango markup.
std::string linkifyText(const std::string &text, JsonArray *links);
// "<before><a>link</a><after>" in one call (escaped).
std::string linkMarkup(const std::string &before, const std::string &linkText, const std::string &url, const std::string &after = {});
// A wrapping label whose <a href> links open in the browser (looks like a GNOME link).
GtkWidget *webLabel(const std::string &markup, std::initializer_list<const char *> classes = {}, float xalign = 0.0f);
// A flat link button ("Learn more", "Help").
GtkWidget *webButton(const std::string &text, const std::string &url);
// Copies text; the toast says Roon's "Copied to clipboard".
void copyText(const std::string &text);

} // namespace loom::gtk
