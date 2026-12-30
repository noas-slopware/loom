// Settings > Library (settings_library.broo): the pane rows, Import settings, Un-merge artists / compositions, Genre
// mappings with their editor, Skipped files, Library maintenance and the audio analysis / background work settings.
#include "settings.h"
#include "../spacing.h"
#include "../weblinks.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

namespace loom::gtk {
namespace sui {

namespace {

JsonObject *maint() { return st().propObj("libraryMaintenance"); }
JsonObject *analysis() { return jobj(maint(), "analysis"); }
JsonObject *importInfo() { return jobj(maint(), "import"); }
JsonObject *mappings() { return st().propObj("libraryMappings"); }

std::string hourText(gint64 seconds)
{
    const int h = int((seconds / 3600) % 24);
    return std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM");
}

// A filter entry over a group whose rows carry "filter-text".
GtkWidget *filterEntry(const char *placeholder, GtkWidget *group)
{
    GtkWidget *e = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(e), placeholder);
    gtk_widget_set_margin_bottom(e, sp::m);
    on(e, "search-changed", [e, group] {
        const std::string q = lower(gtk_editable_get_text(GTK_EDITABLE(e)));
        std::function<void(GtkWidget *)> walk = [&](GtkWidget *w) {
            if (const char *t = static_cast<const char *>(g_object_get_data(G_OBJECT(w), "filter-text"))) {
                gtk_widget_set_visible(w, q.empty() || lower(t).find(q) != std::string::npos);
                return;
            }
            for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
                walk(c);
        };
        walk(group);
    });
    return e;
}

void setFilterText(GtkWidget *row, const std::string &text) { g_object_set_data_full(G_OBJECT(row), "filter-text", g_strdup(text.c_str()), g_free); }

// ============================================================================================
// Import settings (component_import_settings)
// ============================================================================================
void importChange(const char *member, const Jv &v) { st().call("importSettingsSet", J{{"changes", J{{member, v}}}}); }

GtkWidget *importChoice(GtkWidget *g, const char *title, const char *member, const std::vector<Choice> &choices)
{
    const std::string m = member;
    GtkWidget *row = comboRow(g, title, nullptr, choices, [m] {
        JsonNode *n = jmember(importInfo(), m.c_str());
        if (n && json_node_get_value_type(n) == G_TYPE_BOOLEAN)
            return std::string(json_node_get_boolean(n) ? "local" : "metadata");
        return jstr(n);
    }, [m](const std::string &v) {
        JsonNode *n = jmember(importInfo(), m.c_str());
        if (n && json_node_get_value_type(n) == G_TYPE_BOOLEAN)
            importChange(m.c_str(), Jv(v == "local"));
        else
            importChange(m.c_str(), Jv(v));
    }, {"libraryMaintenance"});
    gtk_widget_set_name(row, ("import-" + m).c_str());
    return row;
}

GtkWidget *importSettingsPrefs()
{
    st().call("importSettingsLoad");
    GtkWidget *page = adw_preferences_page_new();
    group(page, nullptr,
          "Import settings enable you to exercise control over how Roon interprets your music files. After making changes to Import settings, Roon will re-evaluate "
          "the data from your files and then apply the updates your library. Depending on the size of your library and the performance of your Roon Server, this "
          "process may take some time.");
    auto flag = [](GtkWidget *g, const char *title, const char *member) {
        const std::string m = member;
        GtkWidget *row = switchRow(g, title, nullptr, [m] { return jbool(importInfo(), m.c_str()); }, [m](bool on) { importChange(m.c_str(), Jv(on)); }, {"libraryMaintenance"});
        gtk_widget_set_name(row, ("import-" + m).c_str());
    };
    GtkWidget *genre = group(page, "Genre settings", "These settings determine which genres will be displayed within Roon.");
    flag(genre, "Use genres from Roon's metadata database", "UseMetadataGenres");
    flag(genre, "Use genres extracted from file tags", "UseLocalGenres");

    const std::vector<Choice> two = {{"Prefer Roon metadata", "metadata"}, {"Prefer file", "local"}};
    const std::vector<Choice> three = {{"Prefer Roon metadata", "metadata"}, {"Prefer file", "local"}, {"Prefer best", "best"}};
    const std::vector<Choice> merge = {{"Prefer Roon metadata", "metadata"}, {"Prefer file", "local"}, {"Merge Roon and file", "merge"}};
    GtkWidget *albums = group(page, "Metadata preferences for albums");
    importChoice(albums, "Artwork", "AlbumPreferLocalMainImage", three);
    importChoice(albums, "Title", "AlbumPreferLocalTitle", two);
    importChoice(albums, "Album artist", "AlbumPreferLocalPerformedBy", two);
    importChoice(albums, "Composition/part grouping", "AlbumPreferLocalPerformanceGrouping", two);
    importChoice(albums, "Original release date", "AlbumPreferLocalOriginalReleaseDate", two);
    importChoice(albums, "Release date", "AlbumPreferLocalReleaseDate", two);
    importChoice(albums, "Labels", "AlbumPreferLocalLabels", two);
    importChoice(albums, "Country", "AlbumPreferLocalCountry", two);
    importChoice(albums, "Product code", "AlbumPreferLocalProductCode", two);
    importChoice(albums, "Catalog number", "AlbumPreferLocalCatalogNumber", two);
    GtkWidget *discs = group(page, "Metadata preferences for discs");
    GtkWidget *display = comboRow(discs, "Display disc metadata", nullptr, {{"Display", "display"}, {"Hide", "hide"}},
                                  [] { return std::string(jbool(importInfo(), "DisplayDiscMetadata", true) ? "display" : "hide"); },
                                  [](const std::string &v) { importChange("DisplayDiscMetadata", Jv(v == "display")); }, {"libraryMaintenance"});
    gtk_widget_set_name(display, "import-DisplayDiscMetadata");
    st().watch(display, "libraryMaintenance", [display] {   // a Core without it says nothing about it
        JsonNode *n = jmember(importInfo(), "DisplayDiscMetadata");
        gtk_widget_set_visible(display, n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_BOOLEAN);
    });
    importChoice(discs, "Disc artwork", "DiscPreferLocalImage", three);
    importChoice(discs, "Disc title", "DiscPreferLocalTitle", two);
    importChoice(discs, "Disc year", "DiscPreferLocalReleaseDate", two);
    GtkWidget *tracks = group(page, "Metadata preferences for tracks");
    importChoice(tracks, "Track's title", "TrackPreferLocalTitle", two);
    importChoice(tracks, "Lyrics", "TrackPreferLocalLyrics", two);
    importChoice(tracks, "Timecode lyrics", "TrackPreferLocalLRC", two);
    importChoice(tracks, "Track's Track number", "TrackPreferLocalTrackNumber", two);
    importChoice(tracks, "Track's Media number", "TrackPreferLocalMediaNumber", two);
    importChoice(tracks, "Track's Recording location", "TrackPreferLocalPerformanceLocation", two);
    importChoice(tracks, "Track's Recording start date", "TrackPreferLocalPerformanceStartDate", two);
    importChoice(tracks, "Track's Recording end date", "TrackPreferLocalPerformanceEndDate", two);
    importChoice(tracks, "Track's main performer credits", "TrackPreferLocalMainPerformerCredits", merge);
    importChoice(tracks, "Track's other performer credits", "TrackPreferLocalPerformerCredits", merge);
    importChoice(tracks, "Track's composer credits", "TrackPreferLocalComposerCredits", merge);
    importChoice(tracks, "Track's conductor credits", "TrackPreferLocalConductorCredits", merge);
    importChoice(tracks, "Track's ensemble credits", "TrackPreferLocalEnsembleCredits", merge);
    importChoice(tracks, "Track's production credits", "TrackPreferLocalProductionCredits", merge);

    GtkWidget *dates = group(page, "Track import dates", "Applies only to local media.");
    importChoice(dates, "Import date defaults to", "TrackImportDateBehavior",
                 {{"File creation time", "file_creation_time"}, {"File modification time", "file_modification_time"}, {"Roon import timestamp", "roon_import_time"}});
    flag(dates, "Use IMPORTDATE tag when present", "TrackImportDateUseImportDateTag");

    GtkWidget *rg = group(page, "ReplayGain tags",
                          "Roon performs Volume leveling with a target loudness of -14 LUFS, per the EBU R128 specification. When importing ReplayGain values, Roon will "
                          "adjust gain values based on REPLAYGAIN_REFERENCE_LOUDNESS or, if that is not present, an assumed reference loudness of -18 LUFS.");
    flag(rg, "Use REPLAYGAIN_* tags when present", "TrackUseReplayGainTags");
    flag(rg, "REPLAYGAIN_* tags override Roon's audio analysis", "TrackPreferReplayGainTags");

    GtkWidget *ver = group(page, "Album version settings",
                           "Album version information is used to represent distinguishing information about the album like \"Remastered\" or \"SACD\". These settings "
                           "determine how Roon populates this information automatically.");
    flag(ver, "Look for Album version in parentheses", "AlbumVersionSupportsParens");
    flag(ver, "Look for Album version in square brackets", "AlbumVersionSupportsBrackets");
    flag(ver, "Look for Album version in curly braces", "AlbumVersionSupportsBraces");
    flag(ver, "Look for Album version in angle brackets", "AlbumVersionSupportsAngles");
    flag(ver, "Extract Album version from album title", "AlbumVersionExtractFromAlbumTitleTag");
    flag(ver, "Extract Album version from file path", "AlbumVersionExtractFromPaths");
    flag(ver, "Extract Album version from VERSION tag", "AlbumVersionExtractFromVersionTag");

    GtkWidget *del = group(page, "File tag delimiters",
                           "These delimiters are used to split file tags that contain Multiple values. To use multiple delimiters, separate them with spaces.");
    for (const auto &[title, member] : {std::pair<const char *, const char *>{"Tag delimiters for genre tags", "GenreTagDelimiters"},
                                        {"Tag delimiters for artist/composer/label tags", "ArtistTagDelimiters"}}) {
        GtkWidget *row = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
        adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(row), TRUE);
        const std::string m = member;
        gtk_widget_set_name(row, ("import-" + m).c_str());
        auto quiet = std::make_shared<bool>(false);
        st().watch(row, "libraryMaintenance", [row, m, quiet] {
            *quiet = true;
            if (!gtk_widget_has_focus(row))
                gtk_editable_set_text(GTK_EDITABLE(row), jstr(importInfo(), m.c_str()).c_str());
            *quiet = false;
        });
        on(row, "apply", [row, m, quiet] {
            if (!*quiet)
                importChange(m.c_str(), Jv(std::string(gtk_editable_get_text(GTK_EDITABLE(row)))));
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(del), row);
    }
    return page;
}

// ============================================================================================
// Un-merge artists / compositions
// ============================================================================================
GtkWidget *unmergePrefs(bool works)
{
    st().call("libraryMappingsLoad", J{{"what", works ? "works" : "artists"}});
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *fg = group(page, nullptr);
    GtkWidget *g = group(page, nullptr);
    GtkWidget *fe = filterEntry(works ? "Filter compositions" : "Filter artists", g);
    gtk_widget_set_name(fe, "unmerge-filter");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(fg), fe);
    dynamicRows(g, {"libraryMappings"}, [works](std::vector<GtkWidget *> &rows) {
        JsonObject *m = mappings();
        JsonArray *list = jarr(m, works ? "works" : "artists");
        if (jbool(m, "loading") && !jlen(list)) {
            GtkWidget *r = actionRow("Loading");
            adw_action_row_add_prefix(ADW_ACTION_ROW(r), adw_spinner_new());
            rows.push_back(r);
            return;
        }
        if (!jlen(list)) {
            rows.push_back(actionRow(works ? "No merged compositions." : "No merged artists."));
            return;
        }
        for (guint i = 0; i < jlen(list); ++i) {
            JsonObject *src = jobj(jat(list, i), "source"), *dst = jobj(jat(list, i), "target");
            const std::string sn = jstr(src, works ? "title" : "name").empty() ? jstr(src, "name") : jstr(src, works ? "title" : "name");
            const std::string tn = jstr(dst, works ? "title" : "name").empty() ? jstr(dst, "name") : jstr(dst, works ? "title" : "name");
            GtkWidget *row = actionRow(sn + "  →  " + tn, "");
            setFilterText(row, sn + " " + tn);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(sn, jstr(src, "image"), 32));
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(tn, jstr(dst, "image"), 32));
            const std::string soid = jstr(src, "oid");
            GtkWidget *b = rowButton("Unmerge", [works, soid] { st().call("unmerge", J{{"kind", works ? "work" : "artist"}, {"sources", Jv::strings({soid})}}); }, {"flat"});
            gtk_widget_set_name(b, "unmerge-row");
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
            rows.push_back(row);
        }
    });
    return page;
}

// ============================================================================================
// Genre mappings
// ============================================================================================
void genreMappingHelp()
{
    AdwDialog *d = adw_alert_dialog_new("Genre mapping", nullptr);
    adw_alert_dialog_set_body_use_markup(ADW_ALERT_DIALOG(d), TRUE);
    adw_alert_dialog_set_body(ADW_ALERT_DIALOG(d),
                              "Genre mappings let you customize Roon's handling of the genre tags embedded in your files. This ensures everything is organized properly.\n\n"
                              "<b>These mappings only affect how your genres are displayed in Roon, and Your files are not modified.</b>\n\n"
                              "Note that to see mapped Genres in Roon, you will need to choose \"Show Genres From File tags\" in Import settings.");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "ok", "OK");
    presentOver(d);
}

// dialog_edit_genre_mapping: Hide, Set to default, the Roon genre tree, Save / Cancel.
void editGenreMapping(const std::string &fileGenre, bool edited)
{
    st().call("editPicker", J{{"kind", "genres"}, {"filter", ""}});
    struct Ctx {
        std::string fileGenre, chosen;
        AdwDialog *dlg;
        GtkWidget *summary, *save;
    };
    auto c = std::make_shared<Ctx>();
    c->fileGenre = fileGenre;
    c->dlg = adw_dialog_new();
    adw_dialog_set_title(c->dlg, fileGenre.c_str());
    adw_dialog_set_content_width(c->dlg, 460);
    adw_dialog_set_content_height(c->dlg, 600);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    onClick(cancel, [c] { adw_dialog_close(c->dlg); });
    c->save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(c->save, "suggested-action");
    gtk_widget_set_sensitive(c->save, FALSE);
    gtk_widget_set_name(c->save, "genremap-save");
    onClick(c->save, [c] {
        st().call("genreMappingSet", J{{"fileGenre", c->fileGenre}, {"genre", c->chosen}});
        adw_dialog_close(c->dlg);
    });
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), c->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *top = group(page, nullptr);
    GtkWidget *hide = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(hide), "Hide");
    gtk_widget_set_name(hide, "genremap-hide");
    on(hide, "activated", [c] {
        st().call("genreMappingHide", J{{"fileGenre", c->fileGenre}});
        adw_dialog_close(c->dlg);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(top), hide);
    if (edited) {
        GtkWidget *def = adw_button_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(def), "Set to default");
        gtk_widget_set_name(def, "genremap-default");
        on(def, "activated", [c] {
            st().call("genreMappingReset", J{{"fileGenre", c->fileGenre}, {"genre", ""}});
            adw_dialog_close(c->dlg);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(top), def);
    }
    c->summary = actionRow("Select genre above");
    gtk_widget_add_css_class(c->summary, "dim-label");
    GtkWidget *tree = group(page, nullptr);
    GtkWidget *fe = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(fe), "Filter Roon genres");
    gtk_widget_set_name(fe, "genremap-filter");
    on(fe, "search-changed", [fe] { st().call("editPicker", J{{"kind", "genres"}, {"filter", std::string(gtk_editable_get_text(GTK_EDITABLE(fe)))}}); });
    groupSuffix(tree, fe);
    dynamicRows(tree, {"editPicker"}, [c](std::vector<GtkWidget *> &rows) {
        JsonObject *p = st().propObj("editPicker");
        if (jstr(p, "kind") != "genres")
            return;
        JsonArray *items = jarr(p, "items");
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            const std::string name = jstr(it, "name");
            GtkWidget *row = actionRow(name.empty() ? "Genre" : name);
            gtk_widget_set_margin_start(row, int(jint(it, "level", 0)) * 18);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            gtk_widget_set_name(row, "genremap-genre");
            on(row, "activated", [c, name] {
                c->chosen = name;
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(c->summary), name.c_str());
                gtk_widget_remove_css_class(c->summary, "dim-label");
                gtk_widget_set_sensitive(c->save, TRUE);
            });
            rows.push_back(row);
        }
        if (jbool(p, "loading") && !jlen(items))
            rows.push_back(actionRow("Loading"));
    });
    GtkWidget *sel = group(page, nullptr);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(sel), c->summary);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(c->dlg, tv);
    on(c->dlg, "closed", [] { st().call("editPickerClear"); });
    presentOver(c->dlg);
}

GtkWidget *genreMappingsPrefs()
{
    st().call("libraryMappingsLoad", J{{"what", "genres"}});
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *fg = group(page, nullptr);
    GtkWidget *g = group(page, "Genres from your files");
    GtkWidget *help = iconButton("help-about-symbolic", "Genre mapping", {"flat", "circular"});
    gtk_widget_set_name(help, "genremap-help");
    onClick(help, [] { genreMappingHelp(); });
    groupSuffix(g, help);
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), "Genres in Roon");
    GtkWidget *fe = filterEntry("Filter genres", g);
    gtk_widget_set_name(fe, "genremap-filter-list");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(fg), fe);
    dynamicRows(g, {"libraryMappings"}, [](std::vector<GtkWidget *> &rows) {
        JsonObject *m = mappings();
        JsonArray *list = jarr(m, "genres");
        if (!jlen(list)) {
            rows.push_back(actionRow(jbool(m, "loading") ? "Loading" : "No genres in your files."));
            return;
        }
        for (guint i = 0; i < jlen(list); ++i) {
            JsonObject *it = jat(list, i);
            const std::string fileGenre = jstr(it, "fileGenre");
            const bool edited = jbool(it, "edited");
            GtkWidget *row = actionRow(fileGenre, "→ " + (jbool(it, "hidden") ? std::string("Hidden") : jstr(it, "genre")));
            setFilterText(row, fileGenre + " " + jstr(it, "genre"));
            if (edited)
                gtk_widget_add_css_class(row, "accent");
            GtkWidget *b = rowButton("Edit", [fileGenre, edited] { editGenreMapping(fileGenre, edited); }, {"flat"});
            gtk_widget_set_name(b, "genremap-edit");
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
            rows.push_back(row);
        }
    });
    return page;
}

// ============================================================================================
// Skipped files (component_skipped_files)
// ============================================================================================
std::string sizeText(double bytes)
{
    char buf[32];
    if (bytes < 1024)
        std::snprintf(buf, sizeof buf, "%.0f bytes", bytes);
    else if (bytes < 1024 * 1024)
        std::snprintf(buf, sizeof buf, "%.1f KB", bytes / 1024);
    else if (bytes < 1024.0 * 1024 * 1024)
        std::snprintf(buf, sizeof buf, "%.1f MB", bytes / 1024 / 1024);
    else
        std::snprintf(buf, sizeof buf, "%.1f GB", bytes / 1024 / 1024 / 1024);
    return buf;
}

GtkWidget *skippedPrefs()
{
    st().call("skippedFilesLoad");
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *intro = group(page, nullptr);
    GtkWidget *introText = label(
        "When you add a folder, Roon tries to import any supported audio or image file that it finds there. Files that Roon was unable to import are listed below, "
        "along with the reason for the failure. Note that this list does not include Unsupported file formats, or files that Roon wasn’t able to read due to the "
        "name of the file or the folder it’s stored in.", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(introText), TRUE);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(intro), introText);
    GtkWidget *g = group(page, nullptr);
    struct State {
        std::string sort = "Path", dir;   // dir: the filter from "Filter from same directory"
        bool asc = true;
        GtkWidget *entry = nullptr;
    };
    auto stt = std::make_shared<State>();
    GtkWidget *fe = filterEntry("Filter tracks", g);
    stt->entry = fe;
    gtk_widget_set_name(fe, "skipped-filter");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(intro), fe);
    // ⋮: Refresh list, and the sort column (Roon's sortable columns)
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
    addClasses(mb, {"flat", "circular"});
    gtk_widget_set_name(mb, "skipped-menu");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    auto refresh = std::make_shared<std::function<void()>>();
    auto entry = [&](const std::string &text, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_button_set_child(GTK_BUTTON(b), label(text));
        gtk_widget_set_name(b, ("skipped-" + lower(text)).c_str());
        onClick(b, [pop, fn] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            fn();
        });
        gtk_box_append(GTK_BOX(box), b);
    };
    entry("Refresh list", [] { st().call("skippedFilesLoad"); });
    // the page menu's "Export to Excel": the rows as the page shows them (after its filter and sort)
    entry("Export to Excel", [g] {
        std::vector<Jv> idx;
        std::function<void(GtkWidget *)> walk = [&](GtkWidget *w) {
            if (!gtk_widget_get_visible(w))
                return;
            if (const char *t = static_cast<const char *>(g_object_get_data(G_OBJECT(w), "skipped-index"))) {
                idx.emplace_back(Jv(gint64(std::atoll(t))));
                return;
            }
            for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
                walk(c);
        };
        walk(g);
        J a;
        a.set("indexes", Jv::array(idx));
        st().call("skippedFilesExport", a);
        app().toast("Saving");
    });
    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    for (const char *col : {"Reason", "Size", "Created", "Modified", "Path"}) {
        const std::string c = col;
        entry(c, [stt, c, refresh] {
            stt->asc = stt->sort == c ? !stt->asc : true;
            stt->sort = c;
            (*refresh)();
        });
    }
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    groupSuffix(g, mb);
    auto build = [g, stt](std::vector<GtkWidget *> &rows) {
        JsonObject *m = maint();
        JsonArray *list = jarr(m, "skipped");
        if (!list) {
            GtkWidget *r = actionRow("Loading");
            adw_action_row_add_prefix(ADW_ACTION_ROW(r), adw_spinner_new());
            rows.push_back(r);
            return;
        }
        std::vector<JsonObject *> v;
        std::map<JsonObject *, guint> origin;   // the row's index in `skipped`, for skippedFilesExport
        for (guint i = 0; i < jlen(list); ++i) {
            v.push_back(jat(list, i));
            origin[v.back()] = i;
        }
        std::stable_sort(v.begin(), v.end(), [stt](JsonObject *a, JsonObject *b) {
            bool lt;
            if (stt->sort == "Size")
                lt = jnum(a, "size") < jnum(b, "size");
            else if (stt->sort == "Created")
                lt = jnum(a, "createdMs") < jnum(b, "createdMs");
            else if (stt->sort == "Modified")
                lt = jnum(a, "modifiedMs") < jnum(b, "modifiedMs");
            else if (stt->sort == "Reason")
                lt = jstr(a, "reason") < jstr(b, "reason");
            else
                lt = jstr(a, "path") < jstr(b, "path");
            return stt->asc ? lt : !lt && jstr(a, "path") != jstr(b, "path");
        });
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), ("Sorted by " + stt->sort + (stt->asc ? ", ascending" : ", descending")).c_str());
        if (v.empty())
            rows.push_back(actionRow("No skipped files."));
        for (size_t i = 0; i < std::min<size_t>(v.size(), 500); ++i) {
            JsonObject *f = v[i];
            const std::string path = jstr(f, "path"), storage = jstr(f, "storage");
            GtkWidget *row = actionRow(path, jstr(f, "reason") + " · " + sizeText(jnum(f, "size")) + " · " + whenText(jnum(f, "modifiedMs")));
            adw_action_row_set_title_lines(ADW_ACTION_ROW(row), 2);
            setFilterText(row, path + " " + jstr(f, "reason"));
            g_object_set_data_full(G_OBJECT(row), "skipped-index", g_strdup(std::to_string(origin[f]).c_str()), g_free);
            // popup_skipped_path_location: "Storage location" and "Path to file", the path split into its parts
            GtkWidget *info = gtk_menu_button_new();
            gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(info), "folder-symbolic");
            addClasses(info, {"flat", "circular"});
            gtk_widget_set_valign(info, GTK_ALIGN_CENTER);
            gtk_widget_set_tooltip_text(info, "Path to file");
            gtk_widget_set_name(info, "skipped-path");
            GtkWidget *ip = gtk_popover_new();
            GtkWidget *ib = vbox(sp::xs);
            setMargins(ib, sp::m);
            gtk_box_append(GTK_BOX(ib), label("Storage location", {"heading"}));
            gtk_box_append(GTK_BOX(ib), label(storage));
            gtk_box_append(GTK_BOX(ib), label("Path to file", {"heading"}));
            std::string part;
            int depth = 0;
            for (size_t k = 0; k <= path.size(); ++k) {
                if (k == path.size() || path[k] == '/' || path[k] == '\\') {
                    if (!part.empty()) {
                        GtkWidget *l = label(part);
                        gtk_widget_set_margin_start(l, depth * 12);
                        gtk_box_append(GTK_BOX(ib), l);
                        ++depth;
                    }
                    part.clear();
                } else {
                    part += path[k];
                }
            }
            gtk_popover_set_child(GTK_POPOVER(ip), ib);
            gtk_menu_button_set_popover(GTK_MENU_BUTTON(info), ip);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), info);
            // menu_skipped_files_row_options: "Filter from same directory"
            const std::string dir = path.substr(0, path.find_last_of("/\\") == std::string::npos ? 0 : path.find_last_of("/\\"));
            GtkWidget *same = iconButton("edit-find-symbolic", "Filter from same directory", {"flat", "circular"});
            gtk_widget_set_valign(same, GTK_ALIGN_CENTER);
            gtk_widget_set_name(same, "skipped-same-dir");
            onClick(same, [stt, dir] { gtk_editable_set_text(GTK_EDITABLE(stt->entry), dir.c_str()); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), same);
            rows.push_back(row);
        }
    };
    dynamicRows(g, {"libraryMaintenance"}, build);
    *refresh = [] { st().call("skippedFilesLoad"); };
    return page;
}

// ============================================================================================
// Background audio analysis and background work
// ============================================================================================
// "Off", "Throttled", "Fast (1 core)" .. "Fast (N cores)": Roon's choices over speed + parallel.
std::vector<Choice> speedChoices(bool withScheduled)
{
    std::vector<Choice> c = {{"Off", "Off"}, {"Throttled", "Normal"}};
    JsonObject *a = analysis();
    const gint64 max = jbool(a, "parallelSupported") ? std::max<gint64>(1, jint(a, "parallelMax", 1)) : 1;
    for (gint64 n = 1; n <= max; ++n)
        c.push_back({n == 1 ? "Fast (1 core)" : "Fast (" + std::to_string(n) + " cores)", "Fast:" + std::to_string(n)});
    if (withScheduled)
        c.push_back({"Scheduled", "Scheduled"});
    return c;
}

void setSpeed(const std::string &v, const std::string &label)
{
    auto send = [v] {
        if (v.rfind("Fast:", 0) == 0)
            st().call("analysisSet", J{{"speed", "Fast"}, {"parallel", std::atoi(v.c_str() + 5)}});
        else
            st().call("analysisSet", J{{"speed", v}});
    };
    if (v == "Off")
        confirm("Background audio analysis",
                "Crossfading, volume leveling, and waveform displays depend on audio analysis. Disabling background analysis may cause them to stop working. Do you want to turn it off now?",
                "Yes", true, send);
    else if (v.rfind("Fast:", 0) == 0)
        confirm("Background audio analysis",
                "Fast audio analysis requires substantial resources and may cause your PC's fan to run. Do you want to turn it on now?" + (label.empty() ? "" : "\n\n" + label), "Yes", false,
                send);
    else
        send();
}

std::string currentSpeed()
{
    JsonObject *a = analysis();
    const std::string s = jstr(a, "speed");
    if (s == "Fast")
        return "Fast:" + std::to_string(std::max<gint64>(1, jint(a, "parallel", 1)));
    return s;
}

std::string scheduleLine()
{
    JsonObject *a = analysis();
    if (jbool(a, "scheduleDisabled"))
        return "Schedule disabled";
    const std::string s = jstr(a, "scheduleStartText"), e = jstr(a, "scheduleEndText");
    if (!s.empty() && !e.empty())
        return "Current schedule: " + s + "-" + e + ".";
    return "Current schedule: " + hourText(jint(a, "scheduleStart", 0)) + "-" + hourText(jint(a, "scheduleEnd", 0)) + ".";
}

// ST-139 / ST-142: the audio analysis progress ("<completed>/<total>" while working), "Paused until <hour>" outside the window,
// and Roon's stale-schedule warning.
std::string analysisState()
{
    JsonObject *a = analysis();
    std::string out;
    if (jbool(a, "working")) {
        out = "Analyzing: " + std::to_string(jint(a, "completedItems", 0)) + "/" + std::to_string(jint(a, "totalItems", 0));
        if (jstr(a, "speed") == "Scheduled" && !jbool(a, "withinWindow", true) && !jstr(a, "pausedUntilText").empty())
            out += "\n" + jstr(a, "pausedUntilText");
    }
    return out;
}

std::string staleLine()
{
    return jbool(analysis(), "stale") ? "Background work hasn't run in 7+ days! Consider adjusting your schedule." : "";
}

// dialog_background_work_schedule
void scheduleDialog()
{
    JsonObject *a = analysis();
    struct F {
        AdwDialog *dlg;
        GtkWidget *sh, *sap, *eh, *eap, *off, *warn, *save;
    };
    auto f = std::make_shared<F>();
    f->dlg = adw_dialog_new();
    adw_dialog_set_title(f->dlg, "Background Work");
    adw_dialog_set_content_width(f->dlg, 440);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    onClick(cancel, [f] { adw_dialog_close(f->dlg); });
    f->save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(f->save, "suggested-action");
    gtk_widget_set_name(f->save, "bg-save");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), f->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    group(page, nullptr, "Configure when your server can run background metadata updates and maintenance processes.");
    auto hourRows = [&](const char *title, gint64 seconds, GtkWidget **h, GtkWidget **ap, const char *name) {
        GtkWidget *g = group(page, title);
        const int hr = int((seconds / 3600) % 24);
        *h = adw_spin_row_new_with_range(1, 12, 1);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(*h), "Hour");
        adw_spin_row_set_value(ADW_SPIN_ROW(*h), hr % 12 == 0 ? 12 : hr % 12);
        gtk_widget_set_name(*h, (std::string(name) + "-hour").c_str());
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), *h);
        *ap = adw_combo_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(*ap), "AM / PM");
        const char *v[] = {"AM", "PM", nullptr};
        GtkStringList *sl = gtk_string_list_new(v);
        adw_combo_row_set_model(ADW_COMBO_ROW(*ap), G_LIST_MODEL(sl));
        g_object_unref(sl);
        adw_combo_row_set_selected(ADW_COMBO_ROW(*ap), hr >= 12 ? 1 : 0);
        gtk_widget_set_name(*ap, (std::string(name) + "-ampm").c_str());
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), *ap);
    };
    hourRows("Start time", jint(a, "scheduleStart", 0), &f->sh, &f->sap, "bg-start");
    hourRows("End time", jint(a, "scheduleEnd", 0), &f->eh, &f->eap, "bg-end");
    GtkWidget *g3 = group(page, nullptr);
    f->warn = actionRow("The window must be at least 4 hours long");
    gtk_widget_add_css_class(f->warn, "warning");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), f->warn);
    f->off = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(f->off), "Disable schedule (run continuously)");
    adw_switch_row_set_active(ADW_SWITCH_ROW(f->off), jbool(a, "scheduleDisabled"));
    gtk_widget_set_name(f->off, "bg-unscheduled");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), f->off);
    GtkWidget *reset = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(reset), "Reset to defaults");
    gtk_widget_set_name(reset, "bg-reset");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), reset);
    auto secondsOf = [](GtkWidget *h, GtkWidget *ap) {
        int hr = int(adw_spin_row_get_value(ADW_SPIN_ROW(h))) % 12;
        if (adw_combo_row_get_selected(ADW_COMBO_ROW(ap)) == 1)
            hr += 12;
        return gint64(hr) * 3600;
    };
    auto check = [f, secondsOf] {
        const gint64 s = secondsOf(f->sh, f->sap), e = secondsOf(f->eh, f->eap);
        const gint64 len = ((e - s) % 86400 + 86400) % 86400;
        const bool off = adw_switch_row_get_active(ADW_SWITCH_ROW(f->off));
        const bool ok = off || len >= 4 * 3600;
        gtk_widget_set_visible(f->warn, !ok);
        gtk_widget_set_sensitive(f->save, ok);
    };
    check();
    for (GtkWidget *w : {f->sh, f->eh})
        on(w, "notify::value", check);
    for (GtkWidget *w : {f->sap, f->eap})
        on(w, "notify::selected", check);
    on(f->off, "notify::active", check);
    on(reset, "activated", [f] {
        // Roon's defaults: 1 AM to 5 AM, scheduled
        adw_spin_row_set_value(ADW_SPIN_ROW(f->sh), 1);
        adw_combo_row_set_selected(ADW_COMBO_ROW(f->sap), 0);
        adw_spin_row_set_value(ADW_SPIN_ROW(f->eh), 5);
        adw_combo_row_set_selected(ADW_COMBO_ROW(f->eap), 0);
        adw_switch_row_set_active(ADW_SWITCH_ROW(f->off), FALSE);
    });
    onClick(f->save, [f, secondsOf] {
        st().call("analysisSet", J{{"scheduleStart", secondsOf(f->sh, f->sap)}, {"scheduleEnd", secondsOf(f->eh, f->eap)},
                                   {"scheduleDisabled", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(f->off)))}});
        adw_dialog_close(f->dlg);
    });
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(f->dlg, tv);
    presentOver(f->dlg);
}

// dialog_audio_analysis_mode: Scheduled (recommended) or Unscheduled with the speed.
void analysisModeDialog()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Background audio analysis");
    adw_dialog_set_content_width(d, 460);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    group(page, nullptr, "Music files in your library are analyzed to enable volume leveling, crossfade, and waveform displays.");
    GtkWidget *g1 = group(page, nullptr);
    GtkWidget *sched = gtk_check_button_new();
    GtkWidget *unsched = gtk_check_button_new();
    gtk_check_button_set_group(GTK_CHECK_BUTTON(unsched), GTK_CHECK_BUTTON(sched));
    const bool isSched = jstr(analysis(), "speed") == "Scheduled";
    gtk_check_button_set_active(GTK_CHECK_BUTTON(isSched ? sched : unsched), TRUE);
    GtkWidget *r1 = actionRow("Scheduled", "Recommended - Audio files will be analyzed according to your background work schedule.\n" + scheduleLine());
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(r1), 0);
    adw_action_row_add_prefix(ADW_ACTION_ROW(r1), sched);
    adw_action_row_set_activatable_widget(ADW_ACTION_ROW(r1), sched);
    GtkWidget *schedBtn = rowButton("Edit", [] { scheduleDialog(); }, {"flat"});
    adw_action_row_add_suffix(ADW_ACTION_ROW(r1), schedBtn);
    gtk_widget_set_name(sched, "analysis-mode-scheduled");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), r1);
    GtkWidget *r2 = actionRow("Unscheduled", "Analysis can happen at any time, including during playback.");
    adw_action_row_add_prefix(ADW_ACTION_ROW(r2), unsched);
    adw_action_row_set_activatable_widget(ADW_ACTION_ROW(r2), unsched);
    gtk_widget_set_name(unsched, "analysis-mode-unscheduled");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), r2);
    auto choice = std::make_shared<std::string>(isSched ? "Normal" : currentSpeed());
    auto choices = std::make_shared<std::vector<Choice>>(speedChoices(false));
    GtkWidget *speed = comboRow(g1, "Speed", nullptr, *choices, [choice] { return *choice; }, [choice](const std::string &v) { *choice = v; }, {});
    gtk_widget_set_name(speed, "analysis-mode-speed");
    g_object_bind_property(unsched, "active", speed, "sensitive", G_BINDING_SYNC_CREATE);
    GtkWidget *g2 = group(page, nullptr);
    GtkWidget *save = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(save), "Save");
    gtk_widget_add_css_class(save, "suggested-action");
    gtk_widget_set_name(save, "analysis-mode-save");
    on(save, "activated", [d, sched, choice, choices] {
        if (gtk_check_button_get_active(GTK_CHECK_BUTTON(sched))) {
            st().call("analysisSet", J{{"speed", "Scheduled"}});
        } else {
            std::string lbl;
            for (const Choice &c : *choices)
                if (c.value == *choice)
                    lbl = c.label;
            setSpeed(*choice, lbl);
        }
        adw_dialog_close(d);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), save);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    presentOver(d);
}

// The rows of a group that are made again only when what they show has changed: an answer about something else in the same prop leaves
// them, with their ticks and the keyboard focus, alone.
struct SigRows {
    std::string sig;
    std::vector<GtkWidget *> rows;
    void set(GtkWidget *g, std::vector<GtkWidget *> next)
    {
        for (GtkWidget *r : rows)
            adw_preferences_group_remove(ADW_PREFERENCES_GROUP(g), r);
        rows = std::move(next);
        for (GtkWidget *r : rows)
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), r);
    }
};

// What "Clean up library" can forget, a tick for each kind of file.
void cleanUpGroup(GtkWidget *page, AdwDialog *d)
{
    GtkWidget *g = group(page, nullptr);
    auto shown = std::make_shared<SigRows>();
    st().watch(g, "libraryMaintenance", [g, d, shown] {
        JsonArray *lines = jarr(jobj(maint(), "cleanUp"), "rows");
        std::string sig = lines ? "rows" : "loading";
        for (guint i = 0; i < jlen(lines); ++i)
            sig += J(jat(lines, i)).text();
        if (sig == shown->sig)
            return;
        shown->sig = sig;
        std::vector<GtkWidget *> rows;
        auto ticks = std::make_shared<std::map<std::string, GtkWidget *>>();
        gint64 files = 0;
        for (guint i = 0; i < jlen(lines); ++i)
            files += jint(jat(lines, i), "count", 0);
        for (guint i = 0; files > 0 && i < jlen(lines); ++i) {
            JsonObject *l = jat(lines, i);
            const std::string split = jstr(l, "split"), key = jstr(l, "key");
            const bool any = jint(l, "count", 0) > 0;
            GtkWidget *row = actionRow(jstr(l, "label"), split + (split.empty() ? "" : "\n") + jstr(l, "detail"));
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            adw_action_row_set_title_lines(ADW_ACTION_ROW(row), 0);
            gtk_widget_set_name(row, ("library-cleanup-" + key).c_str());
            GtkWidget *ck = gtk_check_button_new();
            gtk_check_button_set_active(GTK_CHECK_BUTTON(ck), any);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), ck);
            adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), ck);
            gtk_widget_set_sensitive(row, any);
            if (any)
                (*ticks)[key] = ck;
            rows.push_back(row);
        }
        if (!lines) {
            GtkWidget *r = actionRow("Loading");
            adw_action_row_add_prefix(ADW_ACTION_ROW(r), adw_spinner_new());
            rows.push_back(r);
        } else if (ticks->empty()) {
            rows.push_back(actionRow("Nothing to clean up."));
        } else {
            GtkWidget *clean = adw_button_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(clean), "Clean up library");
            gtk_widget_add_css_class(clean, "destructive-action");
            gtk_widget_set_name(clean, "library-cleanup");
            on(clean, "activated", [d, ticks] {
                J a;
                for (const auto &[k, ck] : *ticks)
                    a.set(k.c_str(), bool(gtk_check_button_get_active(GTK_CHECK_BUTTON(ck))));
                st().call("libraryCleanUp", a);
                adw_dialog_close(d);
            });
            rows.push_back(clean);
        }
        shown->set(g, std::move(rows));
    });
}

// The albums those files belong to, and the list as a spreadsheet.
void lostAlbumsGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Albums with deleted or unavailable files");
    gtk_widget_set_name(g, "library-lost-albums");
    GtkWidget *save = actionRow("Export this list");
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(save), 0);
    GtkWidget *excel = rowButton("Export to Excel", [] { st().call("maintenanceExport"); });
    gtk_widget_set_name(excel, "library-export");
    adw_action_row_add_suffix(ADW_ACTION_ROW(save), excel);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), save);
    st().watchMany(save, {"libraryMaintenance", "coreFeatures"}, [save, excel] {
        JsonObject *ex = jobj(maint(), "export");
        const std::string text = jstr(ex, "text");
        gtk_widget_set_visible(save, jbool(st().propObj("coreFeatures"), "maintenanceExport"));
        setSubtitle(save, text.empty() ? "An Excel file in your desktop folder." : text);
        gtk_widget_set_sensitive(excel, !jbool(ex, "busy"));
        if (jstr(ex, "state") == "failed")
            gtk_widget_add_css_class(save, "failed-row");
        else
            gtk_widget_remove_css_class(save, "failed-row");
    });

    auto shown = std::make_shared<SigRows>();
    auto limit = std::make_shared<guint>(5);
    auto fill = std::make_shared<std::function<void()>>();
    std::weak_ptr<std::function<void()>> again = fill;
    *fill = [g, shown, limit, again] {
        JsonArray *albums = jarr(jobj(maint(), "cleanUp"), "albums");
        const guint n = jlen(albums), upTo = std::min(n, *limit);
        const std::string note = jstr(jobj(maint(), "cleanUp"), "note");
        std::string sig = std::to_string(upTo) + "/" + std::to_string(n) + note;
        for (guint i = 0; i < upTo; ++i)
            sig += J(jat(albums, i)).text();
        if (sig == shown->sig)
            return;
        shown->sig = sig;
        gtk_widget_set_visible(g, n > 0);
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), note.empty() ? nullptr : esc(note).c_str());
        std::vector<GtkWidget *> rows;
        for (guint i = 0; i < upTo; ++i) {
            JsonObject *a = jat(albums, i);
            const std::string artist = jstr(a, "artist"), more = jstr(a, "more");
            std::string detail = jstr(a, "text"), tracks;
            JsonArray *names = jarr(a, "tracks");
            for (guint t = 0; t < jlen(names); ++t)
                tracks += (tracks.empty() ? "" : ", ") + jstrAt(names, t);
            if (!more.empty())
                tracks += (tracks.empty() ? "" : ", ") + more;
            if (!tracks.empty())
                detail += (detail.empty() ? "" : "\n") + tracks;
            GtkWidget *row = actionRow(jstr(a, "title") + (artist.empty() ? "" : " by " + artist), detail);
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            adw_action_row_set_title_lines(ADW_ACTION_ROW(row), 0);
            rows.push_back(row);
        }
        if (upTo < n) {
            GtkWidget *more = adw_button_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(more), ("Show " + std::to_string(std::min(100u, n - upTo)) + " more").c_str());
            gtk_widget_set_name(more, "library-lost-more");
            on(more, "activated", [g, shown, limit, again, upTo] {
                *limit = upTo + 100;
                auto fill = again.lock();
                if (!fill)
                    return;
                keepScroll(g, *fill);
                if (upTo < shown->rows.size())
                    gtk_widget_grab_focus(shown->rows[upTo]);   // the button is gone: go on at the first of the new rows
            });
            rows.push_back(more);
        }
        shown->set(g, std::move(rows));
    };
    st().watch(g, "libraryMaintenance", [fill] { (*fill)(); });
}

// dialog_library_maintenance
void maintenanceDialog()
{
    st().call("maintenanceLoad");
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Library maintenance");
    adw_dialog_set_content_width(d, 520);
    adw_dialog_set_content_height(d, 680);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    group(page, nullptr,
          "Roon stores information about every file that it has indexed. This enables files to be tracked even if they are moved around, temporarily unavailable, "
          "or if your storage configuration changes.\n\nOver time, it's possible for information about unavailable or deleted files to pile up in the database, "
          "impacting performance. In some cases, it also may be useful to instruct Roon to forget about files prior to re-importing them.");
    cleanUpGroup(page, d);
    lostAlbumsGroup(page);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    presentOver(d);
}

} // namespace

GtkWidget *libraryPrefs()
{
    st().call("libraryMappingsLoad");
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *rows = group(page, nullptr);
    GtkWidget *imp = navRow("Import settings", "Settings relating to how your music files are imported into Roon.", [] { pushSubpage(librarySubpage("import")); });
    GtkWidget *ua = navRow("Un-merge artists", "This allows you to un-merge artists previously merged via editing.", [] { pushSubpage(librarySubpage("unmergeArtists")); });
    GtkWidget *uw = navRow("Un-merge compositions", "This allows you to un-merge works previously merged via editing.", [] { pushSubpage(librarySubpage("unmergeWorks")); });
    GtkWidget *gm = navRow("Genre mappings", "Map genres embedded in your music files to genres within Roon.", [] { pushSubpage(librarySubpage("genreMappings")); });
    GtkWidget *sk = navRow("Skipped files", "See a list of files that Roon skipped while importing.", [] { pushSubpage(librarySubpage("skipped")); });
    GtkWidget *mt = navRow("Library maintenance", "Clean up stale data in your library database.", [] { maintenanceDialog(); });
    gtk_widget_set_name(ua, "library-unmerge-artists");
    gtk_widget_set_name(uw, "library-unmerge-works");
    gtk_widget_set_name(gm, "library-genre-mappings");
    gtk_widget_set_name(sk, "library-skipped");
    gtk_widget_set_name(mt, "library-maintenance");
    for (GtkWidget *r : {imp, ua, uw, gm, sk, mt}) {
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(r), 0);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(rows), r);
    }
    st().watchMany(rows, {"libraryMappings", "libraryMaintenance"}, [imp, ua, uw, gm, sk] {
        JsonObject *s = jobj(mappings(), "supported");
        if (s) {
            gtk_widget_set_visible(imp, jbool(s, "settings", true));
            gtk_widget_set_visible(ua, jbool(s, "performers", true));
            gtk_widget_set_visible(uw, jbool(s, "works", true));
            gtk_widget_set_visible(gm, jbool(s, "genres", true));
            gtk_widget_set_visible(sk, jbool(s, "skippedFiles", true));
        }
        const bool local = jbool(importInfo(), "UseLocalGenres", true);
        setSubtitle(gm, local ? "Map genres embedded in your music files to genres within Roon."
                              : "In order to use this feature, \"Use genres from file tags\" must be enabled in import settings.");
    });

    // Background audio analysis: the speed row, or with background work scheduling Roon's mode row
    GtkWidget *an = group(page, nullptr);
    GtkWidget *speed = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(speed), "Background audio analysis speed");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(speed),
                                "Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays.");
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(speed), 0);
    gtk_widget_set_name(speed, "analysis-speed");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(an), speed);
    auto speedValues = std::make_shared<std::vector<Choice>>();
    auto quiet = std::make_shared<bool>(false);
    on(speed, "notify::selected", [speed, speedValues, quiet] {
        const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(speed));
        if (*quiet || i >= speedValues->size() || (*speedValues)[i].value == currentSpeed())
            return;
        setSpeed((*speedValues)[i].value, (*speedValues)[i].label);
        // the combo follows the prop again (a No in the confirmation leaves it as it was)
        *quiet = true;
        for (guint k = 0; k < speedValues->size(); ++k)
            if ((*speedValues)[k].value == currentSpeed())
                adw_combo_row_set_selected(ADW_COMBO_ROW(speed), k);
        *quiet = false;
    });
    GtkWidget *mode = actionRow("Background Audio Analysis", "");
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(mode), 0);
    GtkWidget *modeBtn = rowButton("Change", [] { analysisModeDialog(); }, {"flat"});
    gtk_widget_set_name(modeBtn, "analysis-mode");
    adw_action_row_add_suffix(ADW_ACTION_ROW(mode), modeBtn);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(an), mode);
    const std::vector<Choice> od = {{"Off", "Off"}, {"Throttled", "Normal"}, {"Fast", "Fast"}};
    GtkWidget *onDemand = comboRow(an, "On-demand audio analysis speed", "When a music file that hasn't yet been analyzed is played, analysis is performed on-demand.", od,
        [] { return jstr(analysis(), "onDemand"); },
        [](const std::string &v) {
            if (v == jstr(analysis(), "onDemand"))
                return;
            if (v == "Off")
                confirm("On-demand audio analysis",
                        "Crossfade, volume leveling, and waveform displays depend on audio analysis. Turning off on-demand audio analysis may cause them to stop working. Do you want to turn it off now?",
                        "Yes", true, [] { st().call("analysisSet", J{{"onDemand", "Off"}}); });
            else
                st().call("analysisSet", J{{"onDemand", v}});
        }, {"libraryMaintenance"});
    gtk_widget_set_name(onDemand, "analysis-ondemand");
    GtkWidget *bg = actionRow("Background Work", "");
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(bg), 0);
    GtkWidget *bgBtn = rowButton("Edit", [] { scheduleDialog(); }, {"flat"});
    gtk_widget_set_name(bgBtn, "bg-edit");
    adw_action_row_add_suffix(ADW_ACTION_ROW(bg), bgBtn);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(an), bg);
    st().watch(an, "libraryMaintenance", [an, speed, speedValues, quiet, mode, onDemand, bg] {
        JsonObject *a = analysis();
        gtk_widget_set_visible(an, jbool(a, "supported", true));
        const bool scheduling = !jbool(a, "scheduleDisabled");
        gtk_widget_set_visible(speed, !scheduling);
        gtk_widget_set_visible(mode, scheduling);
        *speedValues = speedChoices(false);
        GtkStringList *sl = gtk_string_list_new(nullptr);
        guint sel = GTK_INVALID_LIST_POSITION;
        for (guint k = 0; k < speedValues->size(); ++k) {
            gtk_string_list_append(sl, (*speedValues)[k].label.c_str());
            if ((*speedValues)[k].value == currentSpeed())
                sel = k;
        }
        *quiet = true;
        adw_combo_row_set_model(ADW_COMBO_ROW(speed), G_LIST_MODEL(sl));
        adw_combo_row_set_selected(ADW_COMBO_ROW(speed), sel);
        *quiet = false;
        g_object_unref(sl);
        const std::string state = analysisState();
        setSubtitle(mode, "Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays.\n" +
                              std::string(jstr(a, "speed") == "Scheduled" ? "Scheduled" : "Unscheduled") + (state.empty() ? "" : "\n" + state));
        adw_action_row_set_subtitle(ADW_ACTION_ROW(speed), ("Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays." +
                                                            (state.empty() ? "" : "\n" + state)).c_str());
        gtk_widget_set_visible(onDemand, jbool(a, "onDemandSupported"));
        const std::string stale = staleLine();
        setSubtitle(bg, "Schedule library metadata updates and system maintenance\n" + scheduleLine() + (stale.empty() ? "" : "\n" + stale));
        if (stale.empty())
            gtk_widget_remove_css_class(bg, "warning");
        else
            gtk_widget_add_css_class(bg, "warning");
    });
    return page;
}

AdwNavigationPage *librarySubpage(const std::string &name)
{
    if (name == "import")
        return subpageOf("Import settings", importSettingsPrefs());
    if (name == "skipped")
        return subpageOf("Skipped files", skippedPrefs());
    if (name == "unmergeArtists")
        return subpageOf("Un-merge artists", unmergePrefs(false));
    if (name == "unmergeWorks")
        return subpageOf("Un-merge compositions", unmergePrefs(true));
    if (name == "genreMappings")
        return subpageOf("Edit genre mappings", genreMappingsPrefs());
    return nullptr;
}

} // namespace sui
} // namespace loom::gtk
