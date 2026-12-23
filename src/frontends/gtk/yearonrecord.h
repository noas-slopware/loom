// Year On Record, Roon's yearly recap, as Loom's own story over the whole window (docs/ipc-protocol.md "Year On Record").
//   yearonrecord.cpp        the story: opening and closing, progress, keys, states, the closing list of cards
//   yearonrecord_pages.cpp  one builder per page kind
//   yearonrecord_sound.cpp  the control of the music behind it
//   yearonrecord_card.cpp   the colours a page takes from its cover, the drawn calendars and bars, the share card and its dialog
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace loom::gtk {

GtkWidget *yearOnRecordHost(GtkWidget *shell);   // holds the shell and, while open, the story in its place
GtkWidget *yearOnRecordButton();                 // the gift in the top bar (hidden on a phone: the main menu has the entry there)
void installYearOnRecord();                      // the "year-on-record" app action and the screenshot hooks
void openYearOnRecord();
void closeYearOnRecord();

namespace yor {

// ---- colour ----
struct Rgb {
    double r = 0, g = 0, b = 0;
    std::string hex() const;
};
struct Palette {
    Rgb bg, glow, ink, dim, accent, onAccent, soft;   // soft: an unlit day, an empty track
};
Palette palette(const Rgb &seed, bool dark);
// The colour a cover is remembered by; false when it is all greys.
bool seedOf(GdkTexture *t, Rgb *out);

// ---- texts ----
std::string plain(JsonArray *rich);
// Pango markup of a rich text; its figures, titles and names in `accent`.
std::string markup(JsonArray *rich, const Rgb &accent);
// The interface font's family (a sans font; Pango falls back to the system's CJK sans).
std::string family();
// The biggest size in pixels, from maxPx down to minPx, at which the text needs at most `lines` lines of `width` without breaking a word.
double fitPx(PangoContext *ctx, const std::string &text, double width, int lines, double maxPx, double minPx, int weight);

// ---- pictures of a page, in its order ----
std::vector<std::string> pictures(JsonObject *page);

// ---- a mosaic: squares of one and of 2x2 cells ----
struct Mosaic {
    int cols = 1, rows = 1;
    struct Cell {
        int col, row, span;
    };
    std::vector<Cell> cells;   // in the albums' order, the big ones first
};
Mosaic mosaic(size_t covers, bool wide);

// ---- drawn figures (the pages and the card share them) ----
struct Figure {
    virtual ~Figure() = default;
    virtual double height(double w) const = 0;
    virtual void draw(cairo_t *cr, double w, const Palette &p) const = 0;
};
std::unique_ptr<Figure> yearCalendar(JsonObject *cal, bool strip, double scale = 1);   // strip: weeks as columns; else twelve small months
std::unique_ptr<Figure> monthCalendar(JsonObject *cal, double scale = 1);
std::unique_ptr<Figure> soundBars(JsonObject *page, double scale = 1);
std::unique_ptr<Figure> shareBar(const std::vector<int> &shares, double scale = 1);

// ---- the share card ----
// Draws a page's card at its exact size; pics are the pictures that arrived (a missing one gets the cover fallback).
GdkTexture *drawCard(JsonObject *page, int year, const Palette &p, const std::map<std::string, GdkTexture *> &pics, int width, int height);
void openCard(JsonObject *page, int year, const Palette &p);

} // namespace yor
} // namespace loom::gtk
