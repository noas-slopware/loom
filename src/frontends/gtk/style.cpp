#include "style.h"

#include "spacing.h"

#include <gtk/gtk.h>

#include <cstdlib>

namespace loom::gtk {

namespace {
constexpr const char *kCss = R"css(
/* covers */
.cover { border-radius: 8px; background-color: alpha(currentColor, 0.07); }
.cover.small { border-radius: 6px; }
.cover.tiny { border-radius: 4px; }
.cover.large { border-radius: 12px; box-shadow: 0 2px 6px alpha(black, 0.10), 0 6px 18px alpha(black, 0.10); }
.cover.round { border-radius: 9999px; }
.album-cell .cover { box-shadow: 0 1px 3px alpha(black, 0.10); }

/* keyboard: widgets that act on Enter show where the focus is (the keyboard only) */
.kb-activatable:focus-visible { outline: 2px solid @accent_color; outline-offset: -2px; border-radius: 8px; }
gridview.cell-grid > child:focus-visible { outline: 2px solid @accent_color; outline-offset: -2px; }

button.kb-proxy { border-radius: 12px; }

/* cells */
.album-cell { padding: 0; }
.album-cell checkbutton.selection-mode check { box-shadow: 0 0 0 1px alpha(black, 0.30), 0 1px 4px alpha(black, 0.35); }
.album-cell .cell-title { font-weight: 600; }
.album-cell.round { margin: 0; }
.album-cell .cell-play { opacity: 0; transition: opacity 150ms ease-out; }
.album-cell:hover .cell-play, .album-cell .cell-play:focus-visible { opacity: 1; }
.cell-badge { background-color: alpha(black, 0.58); color: white; border-radius: 9999px; padding: 0 8px; font-size: 0.72em;
              font-weight: 700; min-height: 22px; letter-spacing: 0.02em; }
image.cell-badge { padding: 0; min-width: 22px; -gtk-icon-size: 12px; }
gridview.cell-grid { background: none; }
gridview.cell-grid > child { border-radius: 12px; }
gridview.cell-grid > child:hover, gridview.cell-grid > child:focus-within { background: none; }

/* links read as text until hovered */

/* phone: touch targets of at least 44 px in the rows */
.narrow .result-row button.image-button, .narrow .track-row button.image-button, .narrow .queue-row button.image-button,
.narrow .data-table button.image-button { min-width: 44px; min-height: 44px; }

/* track rows */
.track-row .track-play { color: @accent_color; }
.track-row.track-hidden .track-title { opacity: 0.5; }
.star-rating { color: @accent_bg_color; }
.star-rating.editorial-stars { color: alpha(currentColor, 0.5); }   /* an album's editorial rating: grey, as in Roon's cell */
.np-wave { color: @accent_bg_color; }
.genre-edit-chip { background: alpha(currentColor, 0.10); border-radius: 999px; padding: 0 2px 0 12px; }
.track-row.now-playing .track-title { color: @accent_color; font-weight: 600; }
.now-playing-bars { color: @accent_color; }
.cover-playing { background-color: alpha(black, 0.45); border-radius: 6px; }
.now-playing-bars.on-cover { color: white; }
button.small-heart { min-width: 28px; min-height: 28px; padding: 0; }
button.heart.heart-on { color: @accent_color; }
button.pill-small { padding: 2px 10px; min-height: 24px; border-radius: 9999px; }
.disc-header { margin-top: $m; }
button.meta-link { padding-left: 0; padding-right: 10px; }

/* editorial */
.editorial .editorial-body { font-size: 1.02em; line-height: 1.35; }

/* shelves */

.shelf-scroller > viewport > box { padding: 0; }
.shelf-empty { padding: $l $m; border-radius: 12px; background-color: alpha(currentColor, 0.05); }

/* Continue Listening */
.continue-card { border-radius: 8px; background-color: mix(@window_bg_color, @accent_bg_color, 0.14); }
.continue-tile:hover .continue-card { background-color: mix(@window_bg_color, @accent_bg_color, 0.20); }
.continue-face { padding: 2px; border-radius: 9999px; background-color: mix(@window_bg_color, @accent_bg_color, 0.14); }
.continue-tile:hover .continue-face { background-color: mix(@window_bg_color, @accent_bg_color, 0.20); }
.continue-ring { color: @accent_bg_color; }
.continue-tile .cell-title { font-weight: 600; }

/* the first page of a PDF */
.document-page { outline: 1px solid alpha(currentColor, 0.18); }

/* a row whose second line says what went wrong */
.failed-row .subtitle { color: @error_color; opacity: 1; }

/* pages */
.page-body { margin: $gutter; }
.narrow .page-body { margin: $gutter_narrow; }
.hero-title { font-size: 2em; font-weight: 800; }
.chip-genre { padding: $xs $m; min-height: 26px; border-radius: 9999px; }
.stat-tile { padding: $card $l; }
.stat-tile .stat-value { font-size: 1.6em; font-weight: 700; }
.daily-picks { padding: $xl; background-color: alpha(@accent_bg_color, 0.10); border-radius: 16px; }
.mix-card { border-radius: 12px; }
.mix-scrim { background: linear-gradient(to bottom, alpha(black, 0) 30%, alpha(black, 0.72)); border-radius: 12px; }
.mix-card label { color: white; }
.release-card { padding: $card; }
.scroll-top { margin: $l; }
.genre-info { border-radius: 12px; padding: $m $l; }

/* mini player */
.mini-player { background-color: @window_bg_color; }
progressbar.mini-progress > trough { min-height: 3px; border-radius: 0; background-color: alpha(currentColor, 0.08); }
progressbar.mini-progress > trough > progress { min-height: 3px; border-radius: 0; background-color: @accent_bg_color; }
button.play-button { min-width: 40px; min-height: 40px; background-color: alpha(currentColor, 0.10); }

/* now playing */
/* the Now Playing sheet (its backdrop overlay); a track row that is now playing has the same class name and keeps its list's background */
.now-playing:not(.track-row) { background-color: @window_bg_color; }
.np-backdrop { opacity: 0.32; }   /* blurred once per cover (Backdrop.h), never by a filter here: that runs on every frame */
.np-backdrop.np-bg-text { opacity: 0.14; }
.np-backdrop.np-bg-clean { opacity: 0; }
.np-title { font-size: 1.6em; }
.np-album { font-size: 1.1em; }
button.np-play { min-width: 56px; min-height: 56px; -gtk-icon-size: 24px; }
.format-chip { background-color: alpha(@accent_bg_color, 0.14); color: @accent_color;
               border-radius: 9999px; padding: 2px 10px; font-size: 0.85em; font-weight: 600; }
scale.np-seek { padding-left: 0; padding-right: 0; }
.np-details listview.queue-list { background: none; }
.queue-row.played { opacity: 0.6; }
.queue-row.selected { background-color: alpha(@accent_bg_color, 0.22); border-radius: 10px; }
.queue-group { opacity: 0.8; }
button.queue-clear { color: @accent_color; padding: 2px 8px; min-height: 24px; font-weight: normal; }
button.thumb:checked { color: @accent_color; }
.radio-panel { padding: $m; }
.queue-row.current .queue-title { color: @accent_color; font-weight: 700; }
.queue-row:drop(active) { box-shadow: inset 0 2px @accent_bg_color; }
.lyrics, .lyrics > row:not(:hover) { background: none; }
.lyrics > row { border-radius: 10px; padding: $s $m; }
.lyric-line { font-size: 1.45em; font-weight: 700; transition: opacity 300ms ease-out; }
.lyric-row.d0 .lyric-line { opacity: 1; }
.lyric-row.d1 .lyric-line { opacity: 0.55; }
.lyric-row.d2 .lyric-line { opacity: 0.38; }
.lyric-row.d3 .lyric-line { opacity: 0.26; }
.lyrics-plain { font-size: 1.15em; }
.quality-chip { border-radius: 9999px; padding: $xs $m; background-color: alpha(currentColor, 0.1); font-weight: 600; }
.quality-chip.lossless, .signal-dot.lossless { color: @accent_color; }
.signal-dot.enhanced { color: var(--purple-3, #9141ac); }

/* signal path */
button.signal-dot-button { min-width: 36px; min-height: 36px; padding: 0; }
button.signal-pill { min-width: 0; padding: 0 $m; border-radius: 0; }
button.signal-pill.bare { padding: 0 12px; }
button.signal-pill.signal-pill-solo { border-radius: 9999px; min-height: 24px; padding: 0 10px 0 8px; background: none; box-shadow: none; }
button.signal-pill.signal-pill-solo:hover { background-color: alpha(currentColor, 0.08); }
button.signal-pill .signal-pill-label { font-weight: 500; }
.mini-tools > button { min-height: 36px; }
.mini-transport button.circular { min-width: 40px; min-height: 40px; padding: 0; }
button.signal-dot-button.static:hover, button.signal-dot-button.static:active { background: none; }
button.stage-row { padding: 6px 8px; min-height: 34px; border-radius: 8px; }
.stage-title { font-weight: 500; }
.stage-learn { padding: 2px 8px 8px 8px; }
button.ep-head { padding: 2px 6px; }

/* menus */
.item-menu-box button.menu-entry { padding: 6px 10px; font-weight: normal; }
.item-menu-box button.quick-action { padding: 8px 4px; min-height: 44px; }
.item-menu-box button.quick-action.selected { background-color: alpha(@accent_bg_color, 0.18); color: @accent_color; }
.item-menu-box button.quick-action:disabled { opacity: 0.4; }
.narrow .item-menu-box button.menu-entry { min-height: 44px; }

/* album gallery */
button.gallery-thumb { padding: 3px; border-radius: 10px; }
button.gallery-thumb.selected { background-color: alpha(@accent_bg_color, 0.25); }
popover.menu button.sort-row { font-weight: normal; }
/* group B: the sleep badge, the comfort limit and muted sliders, the image viewer, the signal path bubble */
.sleep-badge { box-shadow: inset 0 -2px 0 0 @accent_color; }
scale.muted trough highlight { background-color: alpha(currentColor, 0.35); }
scale.comfort-limit trough { background-image: linear-gradient(to right, alpha(@accent_color, 0.15), alpha(@error_color, 0.25)); }
.image-viewer { background-color: black; color: white; }
.sp-bubble { font-size: 0.75em; letter-spacing: 0.04em; opacity: 0.75; }
.chip-tag { background-color: alpha(@accent_bg_color, 0.15); border-radius: 999px; padding: 2px 12px; min-height: 26px; }
.share-highlight { background-color: alpha(@accent_bg_color, 0.18); box-shadow: inset 3px 0 @accent_bg_color; }
.chip-label { background-color: alpha(currentColor, 0.08); border-radius: 999px; padding: 2px 10px; }
)css";

// LOOM_MEASURE_SKIN=1 (a developer switch for tools/gtk-measure.py): every widget box is painted in a flat colour, so a screenshot
// shows the real allocated boxes (text lines included) and the script can read edges and gaps off it exactly. Labels magenta,
// icons cyan, pictures and covers yellow, buttons green, inputs orange, separators blue; the children of a page body get a red
// frame (3 px out) and theirs a purple one (against the box), so the sections of a page are found exactly.
constexpr const char *kMeasureCss = R"css(
label { background-color: #ff00ff; }
.dim-label, .dimmed { opacity: 1; }   /* libadwaita dims by opacity, which would dim a block's frame with it (Orchis dims by colour) */
image { background-color: #00ffff; }
picture, .cover { background-color: #ffff00; }
picture { opacity: 0; }
.cover image { background-color: #ffff00; color: transparent; opacity: 1; }   /* a cover still showing its placeholder icon is a cover: one flat box (a theme dims the icon, which mixed it with the cover's colour) */
avatar:not(#loom-skin) { background-color: #ffff00; background-image: none; }   /* a round photo is a cover too: its circle's box is read like a cover's (above avatar.colorN) */
avatar:not(#loom-skin) label, avatar:not(#loom-skin) image { background-color: transparent; color: transparent; opacity: 0; }   /* its initials and photo fill the whole circle's box */
button, menubutton { background-color: #00ff00; background-image: none; }
.page-body button, .page-body menubutton, gridview button, flowbox button, listview button { background-color: #00c8a0; }   /* buttons of a page differ from the player bar's, so a page's tile that meets the bar is not taken for it */
entry, spinbutton, dropdown, switch, scale, levelbar, progressbar { background-color: #ff8000; background-image: none; }
/* the player bar's progress line is its top edge, which the meter finds the bar by: one flat colour, trough and progress included */
progressbar, progressbar > trough, progressbar > trough > progress { background-color: #ff8000; background-image: none; opacity: 1; box-shadow: none; border-color: #ff8000; }
separator { background-color: #0000ff; }
switch { background-clip: border-box; }   /* a theme that draws a widget inside a transparent border (Orchis' switch: 5 px) still shows its whole box */
drawingarea, .np-wave { background-color: #ffc0ff; }   /* a drawn widget (the waveform) has its box measured, not the ink it happens to draw */
columnview row { background-color: #d8ffd8; }
headerbar { background-color: #c8c8ff; background-image: none; box-shadow: none; }
button.scroll-top { opacity: 0; }
scrolledwindow > undershoot { background: none; box-shadow: none; }   /* a list's scroll fade at its edges: no block of the layout */   /* "Back to top" floats over the page once it scrolls: no block of the layout */
.page-body > * { outline: 1px solid #ff0000; outline-offset: 3px; }
.page-body > * > * { outline: 1px solid #a000ff; outline-offset: 0; }
)css";

// What Loom lays out itself and a theme must not move. A theme's gtk.css (Orchis installs as the user's own) is read at the user priority,
// above the application's, so the few rules of it that change a box Loom sizes are answered here at the same priority, after it.
constexpr const char *kLayoutCss = R"css(
flowboxchild { padding: 0; }
/* a focus proxy has no box of its own: a theme's button padding on top of min-height 0 gave its icon a negative height (GtkImage "height -12" under Orchis) */
button.kb-proxy { min-width: 0; min-height: 0; padding: 0; }
/* a shelf's arrows are laid out in a header that is still being sized on the first pass: with a theme's own padding on a circular button that pass allocates the icon a negative height (GtkImage "height -12" under Orchis), with none it cannot */
.shelf button.circular { padding: 0; min-width: 34px; min-height: 34px; }
gridview.cell-grid { padding: $gridinset_top $gridinset $gridinset $gridinset; }
.narrow gridview.cell-grid { padding: $gridinset_top $gridinset_narrow $gridinset_narrow $gridinset_narrow; }
gridview.cell-grid > child { padding: $cellhalf; }
/* a sidebar section's title starts where its rows' icons do (a row: 6 margin + 14 padding + the icon's own 3; the title: 6 box margin + this) */
sidebar .navigation-sidebar > .header > box > .heading { margin-left: 17px; }
/* a cell's title that is a link (a station's name opens its page) reads as the title until hovered (a theme colours links: here, above it) */
.album-cell .cell-title > link { color: inherit; text-decoration: none; }
.album-cell .cell-title > link:hover { text-decoration: underline; }
/* A page's toolbar row under its header bar keeps its own 6 px above and below (the page's grid then starts 18 under it, as under any
   theme): libadwaita's stacked top bars ("collapse-spacing") add 3 px under the last bar for bars of its own that pad 3 there. */
toolbarview > .top-bar .collapse-spacing { padding-bottom: 0; }
/* the player bar's button (the bottom sheet's bar): no padding or border of a theme's buttons, so its row's margins are the gutter */
bottom-sheet > sheet > stack > button { padding: 0; border: none; margin: 0; }
.page-block { margin-left: $gutter; margin-right: $gutter; }
.narrow .page-block { margin-left: $gutter_narrow; margin-right: $gutter_narrow; }
/* a phone's two-line table rows: the list spans the window, each row's highlight 6 in from its edges and its content 6 further, on the
   12 px gutter (a sidebar's own row padding left the content at 33) */
.narrow listview.narrow-table.page-block { margin-left: 0; margin-right: 0; }
listview.narrow-table > row { margin: 0 $s; padding: 0; }
/* a table's rows start where the table does and follow each other with their separator only, as under libadwaita (Orchis pads a column
   view's list 3 px and spaces its rows 3 px: the first row sat 3 px off the scale under a phone's filter, the rows 3 px further apart) */
columnview.data-table > listview { padding: 0; border-spacing: 0; }
/* the queue: a row is its box (6 px in from the column, its highlight reaching to the column), headings and the skipped group on the same
   6 px edge as the queue's header line and the Roon Radio card (a theme's list row padding pushed rows 9 px further in) */
listview.queue-list > row { padding: 0; margin: 0; }
.queue-row { padding: 0 $s; }
/* the lyrics sit on the Now Playing backdrop (a theme's own list background drew a white box behind them) */
list.lyrics, list.lyrics > row:not(:hover) { background: none; }
)css";

void loadLayoutOverrides()
{
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, sp::expand(kLayoutCss).c_str());
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_object_unref(css);
}

// A shadow or a ring a theme draws around a card or a list is no part of its box: the meter reads boxes, so they are taken away.
constexpr const char *kMeasureNoShadowCss = R"css(
* { box-shadow: none; }
)css";

// LOOM_MEASURE_SKIN=2 (stock libadwaita): its cards and boxed lists are filled, so their boxes show.
constexpr const char *kMeasureFlatCss = R"css(
.card, list.boxed-list, .boxed-list { background-color: #e0e0f0; }
)css";

void loadMeasureSkin()
{
    const char *on = std::getenv("LOOM_MEASURE_SKIN");
    if (!on || !*on)
        return;
    GtkCssProvider *css = gtk_css_provider_new();
    const std::string sheet = std::string(kMeasureCss) + kMeasureNoShadowCss + (on[0] == '2' ? kMeasureFlatCss : "");
    gtk_css_provider_load_from_string(css, sheet.c_str());
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_object_unref(css);
}
} // namespace

void loadStyle()
{
    GtkCssProvider *css = gtk_css_provider_new();
    g_signal_connect(css, "parsing-error", G_CALLBACK(+[](GtkCssProvider *, GtkCssSection *section, GError *error, gpointer) {
        gchar *where = gtk_css_section_to_string(section);
        g_warning("loom-gtk CSS: %s: %s", where, error->message);
        g_free(where);
    }), nullptr);
    gtk_css_provider_load_from_string(css, sp::expand(kCss).c_str());
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
    loadCompatStyle();
    loadLayoutOverrides();
    loadMeasureSkin();
    gtk_icon_theme_add_resource_path(gtk_icon_theme_get_for_display(gdk_display_get_default()), "/codes/noa/LoomGtk/icons");
}

} // namespace loom::gtk
