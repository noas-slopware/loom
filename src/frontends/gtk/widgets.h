// Reusable pieces every page builds from: covers, avatars, links, album cells, shelves, track
// rows, the play split button, the sort button, empty states, editorial cards.
#pragma once

#include "app.h"
#include "json.h"

#include <adwaita.h>
#include <gtk/gtk.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace loom::gtk {

// --- signals ---------------------------------------------------------------------------------
// Connects any void signal to fn (the signal's own arguments are not passed). Lives as long as
// the object.
gulong on(gpointer object, const char *signal, std::function<void()> fn);
// "clicked" on a button.
inline gulong onClick(GtkWidget *button, std::function<void()> fn) { return on(button, "clicked", std::move(fn)); }
// Runs fn once the widget is gone (to drop timers etc.).
void onDestroy(GtkWidget *w, std::function<void()> fn);
// A popover made for one opening: hangs it on `anchor` and drops it once it has closed, or with the anchor if that goes first.
void attachOnce(GtkWidget *pop, GtkWidget *anchor);
// A press/release on any widget (not a button): left click activates.
// A click, and Enter or Space once the widget has the keyboard focus (it is a Tab stop).
void onActivate(GtkWidget *w, std::function<void()> fn);
// A Tab stop over an overlay for a target that is activated with onActivate but cannot take focus itself (an AdwClamp, an AspectFrame).
void addKeyboardStop(GtkWidget *overlay, GtkWidget *target);
// The accessible name of that Tab stop (what a screen reader says for the card or tile); call it whenever the cell is bound to a new row.
void setKeyboardStopName(GtkWidget *target, const std::string &name);
// What a cell of that kind opens (Enter on a grid cell).
void openRowDefault(JsonObject *row, const std::string &kind);
// Secondary click, and a long press on a touch screen: fn(x, y) with the point in the widget's own
// coordinates. The gesture claims the sequence, so the left-click handlers never see it.
void onContextMenu(GtkWidget *w, std::function<void(double, double)> fn);

// --- small helpers ---------------------------------------------------------------------------
GtkWidget *label(const std::string &text, std::initializer_list<const char *> classes = {}, float xalign = 0.0f);
GtkWidget *markupLabel(const std::string &markup, std::initializer_list<const char *> classes = {}, float xalign = 0.0f);
void addClasses(GtkWidget *w, std::initializer_list<const char *> classes);
GtkWidget *hbox(int spacing = 6);
GtkWidget *vbox(int spacing = 6);
// Boxes that Tab can stop on (for widgets that onActivate makes keyboard-activatable): a plain GtkBox is skipped by Tab.
GtkWidget *hboxFocus(int spacing);
GtkWidget *vboxFocus(int spacing);
// A focusable box around `child` (for a widget that is not a box itself).
GtkWidget *focusWrap(GtkWidget *child);
GtkWidget *spacer();
// The header suffix of an AdwPreferencesGroup (a button or menu beside the title / description), kept 16 px away from the text.
void groupSuffix(GtkWidget *group, GtkWidget *suffix);
void clearChildren(GtkWidget *container);   // GtkBox, GtkFlowBox, GtkListBox, AdwWrapBox
// Roon's tooltip_with_keys: "Name (Ctrl+K)" / "Name (Space)" becomes the text plus key caps.
void setKeyTip(GtkWidget *w, const std::string &text);
GtkWidget *iconButton(const char *icon, const char *tooltip, std::initializer_list<const char *> classes = {"flat"});
// A header bar button (toggle or plain) with an icon and a label that drops to the icon alone while the window is narrow
// (the header must stay inside a phone's width).
GtkWidget *headerButton(const char *icon, const char *label, const char *tooltip, bool toggle);
// fn() whenever the window's narrow layout (the collapsed sidebar, max-width 600sp) turns on or off; dropped with owner.
void onCollapsedChanged(GtkWidget *owner, std::function<void()> fn);
bool windowCollapsed();
// Appends to a GtkFlowBox without making the wrapper a second Tab stop around a child that is already focusable.
void flowAppend(GtkWidget *flowBox, GtkWidget *child);
// GNOME HIG: a popover becomes an adaptive dialog (a bottom sheet at phone widths). While the window is narrow, showing `popover`
// presents its content in an AdwDialog titled `title` instead; the content's own popdown calls close the dialog.
void adaptivePopover(GtkWidget *popover, const std::string &title);
// A presented dialog of a fixed width takes the height its content needs now (a line came or went). On its own it keeps the height it opened
// with, and on a phone that is the height for the desktop's width.
void dialogFitHeight(AdwDialog *dialog);
void setMargins(GtkWidget *w, int top, int end, int bottom, int start);
void setMargins(GtkWidget *w, int all);
// The page gutter on both sides (24 px, 12 on a phone, following the window), `top` and `bottom` above and below: for a block that sits in the page
// without the page body's own margin (a toolbar row, a hero).
void gutterMargins(GtkWidget *w, int top, int bottom);

// --- covers & people -------------------------------------------------------------------------
enum class CoverShape { Square, Round };
// A rounded cover of `size` px (-1 = fill the width, square). Placeholder icon while loading.
GtkWidget *cover(const std::string &key, int size, CoverShape shape = CoverShape::Square,
                 const char *placeholderIcon = "media-optical-cd-audio-symbolic", const char *sizeClass = nullptr);
void coverSetKey(GtkWidget *cover, const std::string &key, const std::string &aspect = "1by1");
// Roon's artist initials (DMS Ui.initials, ported from Roon's client).
std::string initials(const std::string &name);
// AdwAvatar with the image and Roon's initials.
GtkWidget *avatar(const std::string &name, const std::string &imageKey, int size);
void avatarSet(GtkWidget *avatar, const std::string &name, const std::string &imageKey);

// `child` as wide as it is given and as tall as it is wide (taller when the child needs it).
GtkWidget *squareBox(GtkWidget *child);

// --- links -----------------------------------------------------------------------------------
std::string href(const std::string &kind, const std::string &key);   // loom://<kind>/<key>
// "Label A, B" with each person a link: people [{key, name}] (keyless parts are verbatim joiners).
std::string peopleMarkup(JsonArray *people, const std::string &label = {}, const std::string &kind = "artist");
// A label whose <a href> links go through App::activateLink. Links show like text until hovered.
GtkWidget *linkLabel(const std::string &markup, std::initializer_list<const char *> classes = {}, float xalign = 0.0f);
void linkLabelSet(GtkWidget *label, const std::string &markup);
// Right-click / long-press on a name in a link label of people opens that person's menu; call again when the people change.
void linkLabelPeopleMenu(GtkWidget *label, JsonArray *people);
// One credit line ("Composed by A, B") or nullptr when people is empty.
GtkWidget *creditLine(JsonArray *people, const std::string &label, const std::string &kind = "artist", bool singleLine = false);

// --- now playing marker ----------------------------------------------------------------------
// Three accent bars that bounce while the zone plays (no animation runs otherwise).
GtkWidget *nowPlayingBars();
// Whether trackKey is what plays now (nowPlayingInfo.trackKey).
bool isNowPlaying(const std::string &trackKey);

class Selection;

// --- album cell ------------------------------------------------------------------------------
struct CellOptions {
    bool round = false;           // artists: round photo + initials, centred text
    int size = 168;               // cover size
    bool playable = false;        // a Play button on hover
    std::string kind = "album";   // what the row is: album, artist, playlist, track, ...
    Selection *select = nullptr;  // multi-select: the cell gets a check (shown in select mode) and a click toggles it there
    std::string selectRole = {};       // the row's field that names the item in the selection (oid)
    std::function<void(JsonObject *)> open = {};   // replaces the default click (open the item); empty: the default
    std::function<void(JsonObject *)> titleOpen = {};   // the title is a link that does this (a station tile: a click plays, the name opens its page)
    const char *placeholder = nullptr;   // the empty cover's icon (default: a disc)
};
// A grid cell with update(): GridView factories reuse one per slot.
class AlbumCell {
public:
    explicit AlbumCell(const CellOptions &opts);
    ~AlbumCell();
    AlbumCell(const AlbumCell &) = delete;
    AlbumCell &operator=(const AlbumCell &) = delete;
    GtkWidget *widget() const { return m_root; }
    void set(JsonObject *row);
    void setLines(const std::string &sub, const std::string &detail);
    void setWidth(int w);
    void setTitleLines(int n);   // 2 in a grid, 1 on a shelf
    void keepTitleRoom(bool on);   // a grid view's cell: room for a two-line title even under a short one (see the constructor)
    GtkWidget *titleLabel() const { return m_title; }
    void setTitleTop(int px);   // the gap above the title (a line put between the cover and the title takes the cover's gap)
    int baseSize() const { return m_opts.size; }
    bool round() const { return m_opts.round; }   // a shelf's cells share its width out so the last visible one ends on the gutter
    std::function<void(JsonObject *)> onOpen;   // default: open album / artist / playlist by kind
    std::function<void(JsonObject *)> onPlay;   // default: playAlbum now
    static AlbumCell *from(GtkWidget *w);

private:
    CellOptions m_opts;
    GtkWidget *m_root, *m_cover, *m_title, *m_sub, *m_detail, *m_stars, *m_play, *m_badges, *m_check = nullptr;
    GtkWidget *m_text, *m_ghostTitle, *m_ghostSub, *m_ghostDetail, *m_ghostStars;   // the text and the lines it keeps room for (see the constructor)
    JsonObject *m_row = nullptr;
    bool m_linkFired = false;   // the title's link took this click
};
// A one-off cell for shelves and flow boxes.
GtkWidget *albumCell(JsonObject *row, const CellOptions &opts = {});

// --- shelf -----------------------------------------------------------------------------------
// "Title  ‹ ›  More" + a horizontal row of cells. The arrows page through it and hide when
// everything fits.
struct Shelf {
    GtkWidget *root = nullptr;
    GtkWidget *row = nullptr;      // GtkBox of items
    GtkWidget *header = nullptr;   // add extra widgets (toggle groups) after the title
    GtkWidget *more = nullptr;
    void add(GtkWidget *item) const;   // a cell added here is a shelf's: its title keeps one line (a grid's wraps to two)
    void clear() const { clearChildren(row); }
};
Shelf shelf(const std::string &title, std::function<void()> onMore = {});
// A shelf of album/artist cells from a JSON array (hidden when empty).
GtkWidget *rowsShelf(const std::string &title, JsonArray *rows, const CellOptions &opts = {}, std::function<void()> onMore = {});

// --- section header --------------------------------------------------------------------------
GtkWidget *sectionHeader(const std::string &title, GtkWidget *end = nullptr);

// --- hearts ----------------------------------------------------------------------------------
// A heart toggle (circular). Shows `on`; a click asks for the other state through toggle(newOn)
// and waits for the props diff to change it.
GtkWidget *heartButton(bool on, std::function<void(bool)> toggle, bool small = false);
void heartSet(GtkWidget *heart, bool on);

// --- track row -------------------------------------------------------------------------------
struct TrackRowOptions {
    std::string context;           // ⋯ menu context: album, playlist, tracks, ...
    bool showCover = false;        // a 40 px cover instead of the play column
    std::string number;            // "1 - 3" when track numbers are on
    std::vector<std::pair<std::string, JsonArray *>> credits;   // [label, people]
    std::vector<std::pair<std::string, std::pair<JsonArray *, std::string>>> links;   // [label, (items, kind)]
    std::string subtitle;          // plain line under the title (when no credit lines)
    std::string formatLine;
    std::string placeLine;         // DT-23: where and when it was performed, and the bitrate of a lossy track
    bool showPlays = false;
    bool showRecordings = false;
    bool showHeart = true;
    bool marks = false;               // Roon's credited-on listing: the "Track pick" star, " Live" after the title, a lyrics icon
    bool creditsMenu = false;         // DT-43: a Credits button (Composers / Conductors / Performers / Ensembles) when many people are credited
    Selection *select = nullptr;      // multi-select: a check in front of the row (select mode) and a click toggles it there; the id is the track's oid
    std::function<void()> activate;   // the row's click (play)
    J menuHint;                       // extra hint fields for the ⋯ menu
};
GtkWidget *trackRow(JsonObject *track, const TrackRowOptions &opts);
// Roon's menu_track_credits: a popover with the track's Composers, Conductors, Performers and Ensembles; a name goes to the artist.
GtkWidget *trackCreditsButton(JsonObject *track);

// --- play split ------------------------------------------------------------------------------
// AdwSplitButton "Play now" with Roon's menu for that kind:
// album: Shuffle, Add next, Queue, Start radio; artist: Start radio; work: Add next, Queue;
// genre: Shuffle, Start radio; playlist: Shuffle, Add next, Queue; albums (view): as album.
GtkWidget *playSplit(const std::string &kind, std::function<void(const std::string &how)> play);

// --- sort ------------------------------------------------------------------------------------
// Roon's sort dropdown for a page (sortOptionsAll + sorts); the dice re-shuffles Random.
GtkWidget *sortButton(const std::string &page);
std::vector<std::pair<std::string, std::string>> sortOptionsFor(const std::string &page, std::vector<bool> *dirs = nullptr);

// --- states ----------------------------------------------------------------------------------
GtkWidget *statusPage(const char *icon, const std::string &title, const std::string &description = {},
                      const std::string &buttonLabel = {}, std::function<void()> onButton = {});
GtkWidget *spinnerPage();
// Swap the visible child of a GtkStack keyed "content" | "empty" | "loading".
GtkWidget *stateStack(GtkWidget *content, GtkWidget *empty, GtkWidget *loading = nullptr);
void stateSet(GtkWidget *stack, const char *name);


// --- editorial -------------------------------------------------------------------------------
// Roon's editorial markdown -> Pango markup (links: bare PerformerIds go to the artist page).
std::string markdownToPango(const std::string &md);
// Review/bio card: first source clamped with Read more, other sources as toggles when open,
// facts beside it (label, value).
GtkWidget *editorialCard(JsonArray *texts, const std::vector<std::pair<std::string, std::string>> &facts = {}, bool narrow = false);

// --- star rating -----------------------------------------------------------------------------
// Roon's profile rating: five stars in half steps, value 0..10 (0 or less = none). A click on the
// star half under the pointer rates (rate(1..10)); a click on the current value asks for 0 (clear).
// Drawn in the theme's accent colour (dim when empty), so light and dark follow the style.
GtkWidget *starRating(int value, std::function<void(int)> rate, int starSize = 22);
void starRatingSet(GtkWidget *stars, int value);

// --- scripted steps ----------------------------------------------------------------------------
// A widget a --steps script cannot click (drawn, gesture-only) registers what "act:<name>=<arg>" does.
void setStepAction(GtkWidget *w, std::function<void(const std::string &)> fn);
bool runStepAction(GtkWidget *w, const std::string &arg);

// --- scrolling -------------------------------------------------------------------------------
void scrollTo(GtkAdjustment *adj, GtkWidget *owner, double value, guint durationMs = 300);
GtkWidget *hscroller(GtkWidget *child);
// A grid view in its scrolled window, held by a widget that keeps the grid's max-columns at what its width holds (GtkGridView
// keeps max-columns x 30 rows of cells alive). The grid's max-columns when it comes in is the most it may have.
GtkWidget *gridScroller(GtkWidget *grid);
GtkScrolledWindow *gridScrollerWindow(GtkWidget *gridScroller);

} // namespace loom::gtk
