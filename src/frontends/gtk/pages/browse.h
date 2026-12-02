// Pieces the artist, work and genre pages share: banner heroes, slots that rebuild only the
// sections whose data changed, work and release cards, genre tiles, the Roon-style options menu
// (VIEW / SORT BY / toggles), a debounced filter entry and synced toggle buttons.
#pragma once

#include "pages.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace loom::gtk {
class Selection;

void browseStyle();   // installs the CSS below once
void pageNaturalHeight(const Page &p);   // banner pages: natural, not minimum, height in the scroller

// --- slots -----------------------------------------------------------------------------------
// A page section that is rebuilt only when its signature changes. build() returns the section's
// widget or nullptr (the slot hides while empty).
class Slots {
public:
    explicit Slots(GtkWidget *parent) : m_parent(parent) {}
    GtkWidget *add(std::function<std::string()> sig, std::function<GtkWidget *()> build);
    void refresh(bool force = false);

private:
    struct Slot {
        GtkWidget *box;
        std::string sig;
        std::function<std::string()> sigFn;
        std::function<GtkWidget *()> build;
        bool built = false;
    };
    GtkWidget *m_parent;
    std::vector<std::unique_ptr<Slot>> m_slots;
};
// The members of obj named in fields, serialised: a cheap change signature.
std::string sigOf(JsonObject *obj, std::initializer_list<const char *> fields);

// --- heroes ----------------------------------------------------------------------------------
struct HeroSpec {
    std::string eyebrowMarkup;   // "Subgenre of <a href>…</a>" (links go through activateLink)
    std::string name;
    std::string native;          // second name line
    std::string meta;            // counts, where from
    std::string banner;          // 16:7 image key; empty = a plain card
    std::string avatarName, avatarImage;   // the round portrait on a plain card (avatarName empty = none)
    // Builds the button row; onImage is true when it sits on the photo (osd buttons).
    std::function<GtkWidget *(bool onImage)> buttons;
};
GtkWidget *heroBanner(const HeroSpec &spec, bool narrow);

// --- cards -----------------------------------------------------------------------------------
// A composition as a card: title, form (detailed), "Composed 1741", the blurb (detailed).
GtkWidget *workCard(JsonObject *work, bool detailed, int width = -1);
// A release card: artist, title, date, source badge, review excerpt, cover on the right.
GtkWidget *releaseCard(JsonObject *album);
// Cover-less "work" shelf: title + work cards.
GtkWidget *worksShelf(const std::string &title, JsonArray *works, std::function<void()> onMore = {});
// Round portraits shelf (artists, composers, performers): subtitle shown when the row has one.
GtkWidget *peopleShelf(const std::string &title, JsonArray *rows, std::function<void()> onMore = {});
GtkWidget *releasesShelf(const std::string &title, JsonArray *rows);
// Albums shelf with cells that play on hover.
GtkWidget *albumsShelf(const std::string &title, JsonArray *rows, std::function<void()> onMore = {});
// A flow of album cells (grids inside pages): n cells per row by width.
GtkWidget *albumFlow(const std::vector<JsonObject *> &rows, int size = 168);
// Puts `widget` after the title of a shelf's header (tabs).
void shelfHeaderInsert(const Shelf &s, GtkWidget *widget);

// --- genre tiles -----------------------------------------------------------------------------
// A tile (16:7 photo, name and count over a scrim). `update` rebinds it; GridView factories reuse one.
GtkWidget *genreTile();
void genreTileSet(GtkWidget *tile, const std::string &name, const std::string &image, const std::string &sub);
// A mosaic of tiles filling the width (16:7, columns of at least 220 px); open(name) on click.
struct TileGrid {
    GtkWidget *widget = nullptr;
    // rows: {name, image, count text}
    void set(const std::vector<std::array<std::string, 3>> &rows) const;
};
TileGrid tileGrid(std::function<void(const std::string &)> open);
// The same over a Store row model (the Genres page).
GtkWidget *genreModelGrid(const std::string &modelId);
// The selection (surface genres) of that grid, owned by it; the page attaches the toggle and the bar with attachSelection.
Selection *genreGridSelection(GtkWidget *grid);

// --- controls --------------------------------------------------------------------------------
struct OptionItem {
    std::string text, value;
    bool selected = false;
    int dir = -1;   // -1: none, 0: descending, 1: ascending (shown on the selected item)
};
struct OptionSection {
    std::string id, title;
    std::vector<OptionItem> items;
};
struct OptionToggle {
    std::string text, value;
    bool checked = false;
};
// Roon's OptionMenu: a menu button whose popover has VIEW / SORT BY style sections and toggles.
struct OptionsButton {
    GtkWidget *widget = nullptr;
    void set(const std::string &label, const std::vector<OptionSection> &sections, const std::vector<OptionToggle> &toggles = {}) const;
    std::function<void(const std::string &section, const std::string &value)> onChosen;
    std::function<void(const std::string &value)> onToggled;
};
OptionsButton *optionsButton(const std::string &tooltip);

// A search entry that reports changes after a pause; setText never reports.
GtkWidget *filterEntry(const std::string &placeholder, std::function<void(const std::string &)> changed);
void filterEntrySet(GtkWidget *entry, const std::string &text);
// A toggle button (icon + optional label); `toggled` reports user clicks only.
GtkWidget *toggleButton(const char *icon, const std::string &label, const std::string &tooltip, std::function<void(bool)> toggled);
void toggleButtonSet(GtkWidget *button, bool on);
// "Albums | Recordings" style segmented control; picked(value) on user changes.
GtkWidget *segmented(const std::vector<std::pair<std::string, std::string>> &options, const std::string &current, std::function<void(const std::string &)> picked);
void segmentedSet(GtkWidget *group, const std::string &current);

// The Core takes a browser's whole view map: `view` with the delta's members replaced (a value) or
// dropped (std::nullopt).
using ViewDelta = std::vector<std::pair<std::string, std::optional<Jv>>>;
J mergedView(JsonObject *view, const ViewDelta &delta);
// "sonata" -> "sonatas", "symphony" -> "symphonies" (lower case).
std::string pluralForm(std::string form);

// The artist page's Essentials strip ("Discover the Essentials", clips played here with GtkMediaFile) and Upcoming Concerts;
// nullptr when there is nothing to show. They read the artistExtras prop of that artist.
GtkWidget *artistEssentials(const std::string &artistKey);
GtkWidget *artistConcerts(const std::string &artistKey);

// Roon's genre editor (genre ⋯ > Edit…) as a dialog.
// The genre editor; oid = the genre object (loadGenreEdit {oid}), "" = by name.
void openGenreEditor(const std::string &name, const std::string &oid = {});

// Calls fn when the page's scroller gets within `px` of its end.
void onNearEnd(GtkWidget *scroller, GtkWidget *owner, double px, std::function<void()> fn);

} // namespace loom::gtk
