// Roon's image share cards (socialshare.broo dialog_share_album / dialog_share_track / dialog_share_artist, ED-144 .. ED-149)
// and the share error dialog (dialog_share_error, ED-143), over the `shareCard` prop.
//
// Declared in wizards.h (namespace loom::gtk):
//     void openShareCard(const std::string &kind, const std::string &oid);   // kind: "album" | "track" | "artist"
//     void showShareError(const std::string &error);                         // NotAvailableNoServices | NotAvailablRegion
//
// Calls: shareCardOpen {kind, oid} (on open), shareCardLyrics (when the lyrics picker opens), shareCardGenerate {...} ("Next",
// "Retry"), shareCardShared ("Save image to desktop"), shareCardClose (when the dialog closes).
// What a card shows comes from the album, artist and profiles props the page already has. The Imgur upload is left out: it is a
// third-party service.
#include "app.h"
#include "spacing.h"
#include "sandbox.h"
#include "socialshare.h"
#include "store.h"
#include "widgets.h"
#include "wizards.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

GtkWidget *named(GtkWidget *w, const std::string &name)
{
    gtk_widget_set_name(w, name.c_str());
    return w;
}

GtkWidget *wrapText(const std::string &t, std::initializer_list<const char *> cls = {})
{
    GtkWidget *l = label(t, cls);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    return l;
}

// A person, album or related artist the card can list.
struct Cand {
    std::string oid, title, sub, image, role;
};

struct Card;

// A list of picked items ("Share credits", "Share albums", "Share related artists"): a switch, the picked rows with "Remove",
// and "Add" (a filter list of the rest).
struct Section {
    Card *card = nullptr;
    std::string key, switchTitle;   // key: credits | albums | related
    bool albumsList = false;        // covers instead of avatars
    std::vector<Cand> cands, chosen;
    GtkWidget *group = nullptr, *toggle = nullptr;
    std::vector<GtkWidget *> rows;
};

struct Fact {
    std::string header, content;
    GtkWidget *toggle = nullptr;
};

struct Card {
    std::string kind, oid;
    AdwDialog *dlg = nullptr;
    AdwNavigationView *nav = nullptr;
    GtkWidget *titleWidget = nullptr, *next = nullptr, *comment = nullptr, *name = nullptr, *profileRow = nullptr;
    // data
    ShareFacts about;   // for the text of a post
    std::string artistName, albumTitle, trackTitle, date, location, title;
    bool isShow = false, hasReview = false;
    double editorial = -1, mine = -1;
    std::vector<std::string> genres, profileNames;
    std::vector<int> ratingChoices;   // 0 none, 1 editorial, 2 yours (the combo's rows)
    std::vector<Fact> facts;
    Section credits, albums, related;
    std::vector<std::string> lyrics;
    // toggles
    GtkWidget *tArtist = nullptr, *tTitle = nullptr, *tTrack = nullptr, *tGenres = nullptr, *tLocation = nullptr, *tDate = nullptr,
              *tReview = nullptr, *rating = nullptr, *lyricsRow = nullptr, *lyricsSub = nullptr;
    // page 2
    GtkWidget *stack = nullptr, *picture = nullptr, *errorPage = nullptr;
    GdkTexture *tex = nullptr;
    std::string staleUrl, staleError, loadedUrl;
    bool awaiting = false, sawGenerating = false, generatedOnce = false, shared = false, force = false, lyricsAsked = false;
};

std::string joinNames(JsonArray *people)
{
    std::string s;
    for (guint i = 0; i < jlen(people); i++) {
        const std::string n = jstr(jat(people, i), "name");
        if (n.empty())
            continue;
        s += (s.empty() ? "" : ", ") + n;
    }
    return s;
}

void addPeople(std::vector<Cand> &out, JsonArray *people, const std::string &role)
{
    for (guint i = 0; i < jlen(people); i++) {
        JsonObject *p = jat(people, i);
        const std::string oid = jstr(p, "oid");
        if (oid.empty())
            continue;
        const std::string r = role.empty() ? jstr(p, "role") : role;
        bool dup = false;
        for (const Cand &c : out)
            dup = dup || (c.oid == oid && c.role == r);
        if (dup)
            continue;
        std::string name = jstr(p, "name");
        if (name.empty())
            name = jstr(p, "title");
        out.push_back({oid, name, r, jstr(p, "image"), r});
    }
}

// ---- the pickers --------------------------------------------------------------------------------------------------------

void rebuild(Section *s);

// "Add": a list of what is not on the card yet, with Roon's "Filter".
void openPicker(Section *s)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Add");
    adw_dialog_set_content_width(d, 440);
    adw_dialog_set_content_height(d, 560);
    GtkWidget *view = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(view), adw_header_bar_new());
    GtkWidget *col = vbox(sp::m);
    setMargins(col, sp::s, sp::m, sp::m, sp::m);
    GtkWidget *filter = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(filter), "Filter");
    named(filter, "share-picker-filter");
    gtk_box_append(GTK_BOX(col), filter);
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    addClasses(list, {"boxed-list"});
    named(list, "share-picker-list");
    auto rows = std::make_shared<std::vector<std::pair<GtkWidget *, std::string>>>();
    for (const Cand &c : s->cands) {
        bool taken = false;
        for (const Cand &o : s->chosen)
            taken = taken || (o.oid == c.oid && o.role == c.role);
        if (taken)
            continue;
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), c.title.c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), c.sub.c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), s->albumsList ? cover(c.image, 40) : avatar(c.title, c.image, 36));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        named(row, "share-pick-" + s->key + "-" + c.oid + (c.role.empty() ? "" : "-" + c.role));
        on(row, "activated", [s, c, d] {
            s->chosen.push_back(c);
            if (s->toggle)
                adw_switch_row_set_active(ADW_SWITCH_ROW(s->toggle), TRUE);
            rebuild(s);
            adw_dialog_close(d);
        });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
        rows->push_back({row, lower(c.title + " " + c.sub)});
    }
    if (rows->empty())
        gtk_box_append(GTK_BOX(col), wrapText("Nothing left to add.", {"dim-label"}));
    on(filter, "search-changed", [filter, rows] {
        const std::string q = lower(gtk_editable_get_text(GTK_EDITABLE(filter)));
        for (auto &r : *rows)
            gtk_widget_set_visible(r.first, q.empty() || r.second.find(q) != std::string::npos);
    });
    gtk_box_append(GTK_BOX(col), list);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), col);
    gtk_widget_set_vexpand(sw, TRUE);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(view), sw);
    adw_dialog_set_child(d, view);
    adw_dialog_set_focus(d, filter);
    adw_dialog_present(d, GTK_WIDGET(s->card->dlg));
}

void rebuild(Section *s)
{
    for (GtkWidget *r : s->rows)
        adw_preferences_group_remove(ADW_PREFERENCES_GROUP(s->group), r);
    s->rows.clear();
    for (size_t i = 0; i < s->chosen.size(); i++) {
        const Cand c = s->chosen[i];
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), c.title.c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), c.sub.c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), s->albumsList ? cover(c.image, 40) : avatar(c.title, c.image, 36));
        GtkWidget *rm = iconButton("list-remove-symbolic", "Remove", {"flat", "circular"});
        gtk_widget_set_valign(rm, GTK_ALIGN_CENTER);
        named(rm, "share-" + s->key + "-remove-" + std::to_string(i));
        onClick(rm, [s, i] {
            if (i < s->chosen.size())
                s->chosen.erase(s->chosen.begin() + long(i));
            rebuild(s);
        });
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), rm);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(s->group), row);
        s->rows.push_back(row);
    }
    GtkWidget *add = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(add), "Add");
    adw_button_row_set_start_icon_name(ADW_BUTTON_ROW(add), "list-add-symbolic");
    named(add, "share-" + s->key + "-add");
    gtk_widget_set_sensitive(add, s->chosen.size() < s->cands.size());
    on(add, "activated", [s] { openPicker(s); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(s->group), add);
    s->rows.push_back(add);
}

GtkWidget *buildSection(Card *c, Section *s, const std::string &key, const std::string &switchTitle, bool albums)
{
    s->card = c;
    s->key = key;
    s->switchTitle = switchTitle;
    s->albumsList = albums;
    s->group = adw_preferences_group_new();
    s->toggle = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(s->toggle), switchTitle.c_str());
    adw_switch_row_set_active(ADW_SWITCH_ROW(s->toggle), !s->chosen.empty());
    named(s->toggle, "share-" + key + "-toggle");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(s->group), s->toggle);
    rebuild(s);
    return s->group;
}

GtkWidget *toggleRow(GtkWidget *group, const std::string &title, const std::string &name, bool on)
{
    GtkWidget *r = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), title.c_str());
    adw_switch_row_set_active(ADW_SWITCH_ROW(r), on);
    named(r, name);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), r);
    return r;
}

bool isOn(GtkWidget *toggle) { return toggle && adw_switch_row_get_active(ADW_SWITCH_ROW(toggle)); }

// ---- the lyrics line picker (ED-147) ---------------------------------------------------------------------------------

struct Lyrics {
    Card *card = nullptr;
    AdwDialog *dlg = nullptr;
    GtkWidget *stack = nullptr, *list = nullptr, *go = nullptr;
    std::vector<std::string> lines;
    std::vector<GtkWidget *> numbers;
    std::vector<int> picked;   // line indexes in the order they were tapped
    std::string sig;
};

void lyricsMarks(Lyrics *l)
{
    for (size_t i = 0; i < l->numbers.size(); i++) {
        int pos = -1;
        for (size_t k = 0; k < l->picked.size(); k++)
            if (l->picked[k] == int(i))
                pos = int(k);
        gtk_label_set_text(GTK_LABEL(l->numbers[i]), pos < 0 ? "" : std::to_string(pos + 1).c_str());
        gtk_widget_set_visible(l->numbers[i], pos >= 0);
    }
}

void lyricsRender(Lyrics *l)
{
    JsonObject *p = S().propObj("shareCard");
    if (!p || jstr(p, "oid") != l->card->oid || jstr(p, "lyricsStatus").empty()) {
        gtk_stack_set_visible_child_name(GTK_STACK(l->stack), "loading");
        return;
    }
    JsonArray *arr = jarr(p, "lyricsLines");
    std::string sig;
    for (guint i = 0; i < jlen(arr); i++)
        sig += jstrAt(arr, i) + "\n";
    if (sig != l->sig) {
        l->sig = sig;
        l->lines.clear();
        l->numbers.clear();
        l->picked.clear();
        clearChildren(l->list);
        for (guint i = 0; i < jlen(arr); i++) {
            l->lines.push_back(jstrAt(arr, i));
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), l->lines.back().c_str());
            adw_preferences_row_set_title_selectable(ADW_PREFERENCES_ROW(row), FALSE);
            GtkWidget *num = label("", {"accent", "numeric", "heading"});
            gtk_widget_set_visible(num, FALSE);
            gtk_widget_set_size_request(num, 20, -1);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), num);
            l->numbers.push_back(num);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            named(row, "share-lyric-" + std::to_string(i));
            const int idx = int(i);
            on(row, "activated", [l, idx] {
                for (size_t k = 0; k < l->picked.size(); k++)
                    if (l->picked[k] == idx) {
                        l->picked.erase(l->picked.begin() + long(k));
                        lyricsMarks(l);
                        return;
                    }
                if (l->picked.size() >= 8) {
                    app().toast("Choose up to 8 lyrics");
                    return;
                }
                l->picked.push_back(idx);
                lyricsMarks(l);
            });
            gtk_list_box_append(GTK_LIST_BOX(l->list), row);
        }
        // Keep an earlier choice when its lines are still here.
        for (const std::string &t : l->card->lyrics)
            for (size_t i = 0; i < l->lines.size(); i++)
                if (l->lines[i] == t && l->picked.size() < 8) {
                    l->picked.push_back(int(i));
                    break;
                }
        lyricsMarks(l);
    }
    gtk_stack_set_visible_child_name(GTK_STACK(l->stack), l->lines.empty() ? "empty" : "list");
}

void lyricsSummary(Card *c)
{
    if (!c->lyricsSub)
        return;
    const std::string t = c->lyrics.empty() ? "No lyrics selected"
                                            : std::to_string(c->lyrics.size()) + (c->lyrics.size() == 1 ? " lyric selected" : " lyrics selected");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(c->lyricsRow), t.c_str());
}

void openLyrics(Card *c)
{
    if (!c->lyricsAsked) {
        c->lyricsAsked = true;
        S().call("shareCardLyrics");
    }
    auto *l = new Lyrics();
    l->card = c;
    AdwDialog *d = adw_dialog_new();
    l->dlg = d;
    adw_dialog_set_title(d, "Choose up to 8 lyrics");
    adw_dialog_set_content_width(d, 480);
    adw_dialog_set_content_height(d, 600);
    g_object_set_data_full(G_OBJECT(d), "lyrics", l, +[](gpointer p) { delete static_cast<Lyrics *>(p); });
    GtkWidget *view = adw_toolbar_view_new();
    GtkWidget *header = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(header), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    named(cancel, "share-lyrics-cancel");
    onClick(cancel, [d] { adw_dialog_close(d); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), cancel);
    l->go = gtk_button_new_with_label("Continue");
    named(l->go, "share-lyrics-continue");
    addClasses(l->go, {"suggested-action"});
    onClick(l->go, [l, c, d] {
        c->lyrics.clear();
        for (int i : l->picked)
            c->lyrics.push_back(l->lines[size_t(i)]);
        lyricsSummary(c);
        adw_dialog_close(d);
    });
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), l->go);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(view), header);

    l->stack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(l->stack), spinnerPage(), "loading");
    GtkWidget *empty = adw_status_page_new();
    adw_status_page_set_icon_name(ADW_STATUS_PAGE(empty), "format-justify-left-symbolic");
    adw_status_page_set_title(ADW_STATUS_PAGE(empty), "No lyrics found");
    gtk_stack_add_named(GTK_STACK(l->stack), empty, "empty");
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    l->list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(l->list), GTK_SELECTION_NONE);
    addClasses(l->list, {"boxed-list"});
    named(l->list, "share-lyrics-list");
    GtkWidget *col = vbox(0);
    setMargins(col, sp::s, sp::m, sp::m, sp::m);
    gtk_box_append(GTK_BOX(col), l->list);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), col);
    gtk_stack_add_named(GTK_STACK(l->stack), sw, "list");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(view), l->stack);
    adw_dialog_set_child(d, view);
    S().watch(d, "shareCard", [l] { lyricsRender(l); });
    adw_dialog_present(d, GTK_WIDGET(c->dlg));
}

// ---- generate / preview / save -------------------------------------------------------------------------------------------

J buildArgs(Card *c)
{
    J a;
    const std::string quote = gtk_editable_get_text(GTK_EDITABLE(c->comment));
    a.set("quote", quote);
    a.set("author", std::string(gtk_editable_get_text(GTK_EDITABLE(c->name))));
    a.set("artistName", isOn(c->tArtist) ? c->artistName : std::string());
    auto people = [](const Section &s) {
        std::vector<Jv> v;
        for (const Cand &p : s.chosen)
            v.push_back(Jv(J{{"oid", p.oid}, {"role", p.role}}));
        return Jv::array(v);
    };
    auto genres = [&] { return Jv::strings(isOn(c->tGenres) ? c->genres : std::vector<std::string>()); };
    if (c->kind == "album") {
        a.set("albumTitle", isOn(c->tTitle) ? c->albumTitle : std::string());
        a.set("date", isOn(c->tDate) ? c->date : std::string());
        a.set("location", isOn(c->tLocation) ? c->location : std::string());
        a.set("genres", genres());
        a.set("review", isOn(c->tReview));
        a.set("credits", isOn(c->credits.toggle) ? people(c->credits) : Jv::array({}));
        const guint sel = c->rating ? adw_combo_row_get_selected(ADW_COMBO_ROW(c->rating)) : 0;
        const int choice = sel < c->ratingChoices.size() ? c->ratingChoices[sel] : 0;
        if (choice == 1 && c->editorial >= 0)
            a.set("rating", int(c->editorial));
        else if (choice == 2 && c->mine >= 0)
            a.set("rating", int(c->mine));
    } else if (c->kind == "track") {
        a.set("albumTitle", isOn(c->tTitle) ? c->albumTitle : std::string());
        a.set("trackTitle", isOn(c->tTrack) ? c->trackTitle : std::string());
        a.set("date", isOn(c->tDate) ? c->date : std::string());
        a.set("location", isOn(c->tLocation) ? c->location : std::string());
        a.set("credits", isOn(c->credits.toggle) ? people(c->credits) : Jv::array({}));
        a.set("lyrics", Jv::strings(c->lyrics));
    } else {
        a.set("genres", genres());
        std::vector<Jv> albums, contents;
        if (isOn(c->albums.toggle))
            for (const Cand &p : c->albums.chosen)
                albums.push_back(Jv(p.oid));
        for (const Fact &f : c->facts)
            if (isOn(f.toggle))
                contents.push_back(Jv(J{{"header", f.header}, {"content", f.content}}));
        a.set("albums", Jv::array(albums));
        a.set("similar", isOn(c->related.toggle) ? people(c->related) : Jv::array({}));
        a.set("contents", Jv::array(contents));
    }
    return a;
}

void showWait(Card *c) { gtk_stack_set_visible_child_name(GTK_STACK(c->stack), "wait"); }

void sendGenerate(Card *c)
{
    JsonObject *p = S().propObj("shareCard");
    c->staleUrl = jstr(p, "imageUrl");
    c->staleError = jstr(p, "error");
    c->awaiting = true;
    c->sawGenerating = false;
    c->loadedUrl.clear();
    showWait(c);
    S().call("shareCardGenerate", buildArgs(c));
}

void showError(Card *c) { gtk_stack_set_visible_child_name(GTK_STACK(c->stack), "error"); }

void renderCard(Card *c)
{
    JsonObject *p = S().propObj("shareCard");
    const bool match = p && jstr(p, "kind") == c->kind && jstr(p, "oid") == c->oid;
    if (match && !jstr(p, "title").empty() && jstr(p, "title") != c->title) {
        c->title = jstr(p, "title");
        adw_window_title_set_title(ADW_WINDOW_TITLE(c->titleWidget), c->title.c_str());
        adw_dialog_set_title(c->dlg, c->title.c_str());
    }
    gtk_widget_set_sensitive(c->next, match && jbool(p, "ready") && !c->awaiting);
    if (!match || !c->awaiting)
        return;
    if (jbool(p, "generating"))
        c->sawGenerating = true;
    const std::string err = jstr(p, "error");
    const std::string url = jstr(p, "imageUrl");
    if (!jbool(p, "generating") && !err.empty() && (c->sawGenerating || err != c->staleError)) {
        c->awaiting = false;
        showError(c);
        gtk_widget_set_sensitive(c->next, TRUE);
        return;
    }
    if (jbool(p, "generated") && !url.empty() && url != c->staleUrl && url != c->loadedUrl) {
        c->loadedUrl = url;
        app().art.load(url, 0, "", G_OBJECT(c->dlg), [c, url](GdkTexture *tex) {
            if (url != c->loadedUrl)
                return;   // a newer picture was asked for
            c->awaiting = false;
            gtk_widget_set_sensitive(c->next, TRUE);
            if (!tex) {
                showError(c);
                return;
            }
            if (c->tex)
                g_object_unref(c->tex);
            c->tex = GDK_TEXTURE(g_object_ref(tex));
            gtk_picture_set_paintable(GTK_PICTURE(c->picture), GDK_PAINTABLE(tex));
            c->generatedOnce = true;
            gtk_stack_set_visible_child_name(GTK_STACK(c->stack), "ready");
        });
    }
}

void saveImage(Card *c)
{
    if (!c->tex)
        return;
    JsonObject *p = S().propObj("shareCard");
    std::string file = jstr(p, "fileName");
    if (file.empty())
        file = "RoonShareImage.png";
    gchar *base = g_path_get_basename(file.c_str());
    const char *dir = g_get_user_special_dir(G_USER_DIRECTORY_DESKTOP);
    if (!dir)
        dir = g_get_home_dir();
    gchar *path = g_build_filename(dir, base, nullptr);
    bool ok = true;
    if (sandboxed())
        g_printerr("sandbox: not saving the share image to %s\n", path);
    else
        ok = gdk_texture_save_to_png(c->tex, path);
    if (ok) {
        c->shared = true;
        S().call("shareCardShared");
        app().toast(sandboxed() ? "Image saved to desktop" : std::string("Image saved to ") + path);
    } else {
        app().toast("Failed to save the image");
    }
    g_free(path);
    g_free(base);
}

// "Confirm": leaving a made picture that was not shared.
void leave(Card *c)
{
    if (c->force || !c->generatedOnce || c->shared) {
        c->force = true;
        adw_dialog_set_can_close(c->dlg, TRUE);
        adw_dialog_close(c->dlg);
        return;
    }
    AdwDialog *d = adw_alert_dialog_new("Confirm", "Are you sure you want to leave without sharing your image?");
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "leave", "Confirm", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "leave", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "cancel");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
        auto *card = static_cast<Card *>(ud);
        if (g_strcmp0(resp, "leave") != 0)
            return;
        card->force = true;
        adw_dialog_set_can_close(card->dlg, TRUE);
        adw_dialog_close(card->dlg);
    }), c);
    adw_dialog_present(d, GTK_WIDGET(c->dlg));
}

// ---- the data a card starts from ---------------------------------------------------------------------------------------------

void gather(Card *c)
{
    JsonObject *al = S().propObj("album");
    JsonObject *ar = S().propObj("artist");
    JsonObject *info = S().propObj("nowPlayingInfo");
    JsonObject *file = S().propObj("nowPlayingFile");
    const bool albumMatch = al && jstr(al, "oid") == c->oid;
    if (c->kind == "artist") {
        c->artistName = jstr(ar, "name");
        for (guint i = 0; i < jlen(jarr(ar, "genres")); i++)
            c->genres.push_back(jstrAt(jarr(ar, "genres"), i));
        const std::string born = jstr(ar, "born"), died = jstr(ar, "died"), aka = jstr(ar, "aka");
        if (!born.empty())
            c->facts.push_back({jbool(ar, "isGroup") ? "Formed" : "Born", born});
        if (!died.empty())
            c->facts.push_back({"Died", died});
        if (!aka.empty())
            c->facts.push_back({"Also known as", aka});
        JsonArray *groups = jarr(ar, "discography");
        for (guint g = 0; g < jlen(groups); g++) {
            JsonArray *list = jarr(jat(groups, g), "albums");
            for (guint i = 0; i < jlen(list); i++) {
                JsonObject *a = jat(list, i);
                const std::string oid = jstr(a, "oid");
                bool dup = oid.empty();
                for (const Cand &x : c->albums.cands)
                    dup = dup || x.oid == oid;
                if (dup)
                    continue;
                c->albums.cands.push_back({oid, jstr(a, "title"), jstr(a, "date"), jstr(a, "image"), ""});
            }
        }
        addPeople(c->related.cands, jarr(ar, "similar"), "");
        addPeople(c->related.cands, jarr(ar, "members"), "");
        JsonArray *rel = jarr(ar, "relatives");
        for (guint i = 0; i < jlen(rel); i++)
            addPeople(c->related.cands, jarr(jat(rel, i), "people"), jstr(jat(rel, i), "field"));
        for (Cand &r : c->related.cands)
            if (r.role.empty())
                r.sub = jstr(ar, "name").empty() ? "" : "Similar";
        const size_t n = std::min<size_t>(c->albums.cands.size(), 4), m = std::min<size_t>(c->related.cands.size(), 4);
        c->albums.chosen.assign(c->albums.cands.begin(), c->albums.cands.begin() + long(n));
        c->related.chosen.assign(c->related.cands.begin(), c->related.cands.begin() + long(m));
        return;
    }
    if (al && (albumMatch || c->kind == "track")) {
        c->albumTitle = jstr(al, "title");
        c->artistName = jstr(al, "artist");
        c->date = jstr(al, "date");
        c->isShow = jbool(al, "isShow");
        c->location = jstr(al, "location");
        if (c->location.empty() && file && jstr(file, "albumKey") == jstr(al, "key"))
            c->location = jstr(file, "showLocation");
    }
    if (c->kind == "album") {
        if (albumMatch) {
            JsonArray *g = jarr(al, "genres");
            for (guint i = 0; i < jlen(g); i++)
                c->genres.push_back(jstrAt(g, i));
            c->hasReview = jarr(al, "reviews") && jlen(jarr(al, "reviews")) > 0;
            c->editorial = jnum(al, "rating", -1);
            c->mine = jnum(al, "profileRating", -1);
            addPeople(c->credits.cands, jarr(al, "credited"), "");
        }
    } else {
        JsonObject *t = nullptr;
        JsonArray *tracks = jarr(al, "tracks");
        for (guint i = 0; i < jlen(tracks) && !t; i++)
            if (jstr(jat(tracks, i), "oid") == c->oid)
                t = jat(tracks, i);
        if (!t && info && jstr(info, "oid") == c->oid)
            t = info;
        if (t) {
            c->trackTitle = jstr(t, "title");
            if (c->trackTitle.empty())
                c->trackTitle = jstr(t, "partName");
            const std::string by = joinNames(jarr(t, "performedBy"));
            if (!by.empty())
                c->artistName = by;
            if (c->albumTitle.empty())
                c->albumTitle = jstr(t, "albumTitle");
            const std::string pd = jstr(t, "performanceDate");
            if (!pd.empty())
                c->date = pd;
            static const std::pair<const char *, const char *> roles[] = {
                {"mainPerformers", "Performer"}, {"composedBy", "Composer"},   {"lyricsBy", "Lyricist"},
                {"arrangedBy", "Arranger"},      {"conductedBy", "Conductor"}, {"librettistsBy", "Librettist"}};
            for (auto &r : roles)
                addPeople(c->credits.cands, jarr(t, r.first), r.second);
        }
    }
    const size_t n = std::min<size_t>(c->credits.cands.size(), 5);
    c->credits.chosen.assign(c->credits.cands.begin(), c->credits.cands.begin() + long(n));
}

// ---- page 1 ------------------------------------------------------------------------------------------------------------------

GtkWidget *buildContent(Card *c)
{
    GtkWidget *page = adw_preferences_page_new();
    auto add = [page](GtkWidget *g) { adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g)); };

    GtkWidget *gc = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(gc), "Comment");
    c->comment = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(c->comment),
                                  c->kind == "artist" ? "Say something about this artist!"
                                  : c->kind == "track" ? "Say something about this track!"
                                  : c->isShow          ? "Say something about this show!"
                                                       : "Say something about this album!");
    named(c->comment, "share-comment");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(gc), c->comment);
    add(gc);

    GtkWidget *gn = adw_preferences_group_new();
    c->name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(c->name), "Your name");
    named(c->name, "share-name");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(gn), c->name);
    JsonArray *profiles = S().propArr("profiles");
    std::vector<std::string> names;
    guint cur = 0;
    for (guint i = 0; i < jlen(profiles); i++) {
        names.push_back(jstr(jat(profiles, i), "name"));
        if (jstr(jat(profiles, i), "id") == S().propStr("profileId"))
            cur = i;
    }
    if (!names.empty())
        gtk_editable_set_text(GTK_EDITABLE(c->name), names[cur].c_str());
    if (names.size() > 1) {
        c->profileRow = adw_combo_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(c->profileRow), "Profile");
        GtkStringList *sl = gtk_string_list_new(nullptr);
        for (const std::string &n : names)
            gtk_string_list_append(sl, n.c_str());
        adw_combo_row_set_model(ADW_COMBO_ROW(c->profileRow), G_LIST_MODEL(sl));
        g_object_unref(sl);
        adw_combo_row_set_selected(ADW_COMBO_ROW(c->profileRow), cur);
        named(c->profileRow, "share-profile");
        c->profileNames = names;
        on(c->profileRow, "notify::selected", [c] {
            const guint s = adw_combo_row_get_selected(ADW_COMBO_ROW(c->profileRow));
            if (s < c->profileNames.size())
                gtk_editable_set_text(GTK_EDITABLE(c->name), c->profileNames[s].c_str());
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(gn), c->profileRow);
    }
    add(gn);

    GtkWidget *gt = adw_preferences_group_new();
    const bool hasName = !c->artistName.empty();
    if (c->kind == "album") {
        // "Share rating" (share_rating_popup): the choices that exist for this album.
        c->rating = adw_combo_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(c->rating), "Share rating");
        GtkStringList *sl = gtk_string_list_new(nullptr);
        gtk_string_list_append(sl, "Do not show rating");
        c->ratingChoices.push_back(0);
        if (c->editorial >= 0) {
            gtk_string_list_append(sl, "Editorial rating");
            c->ratingChoices.push_back(1);
        }
        if (c->mine >= 0) {
            gtk_string_list_append(sl, "Your rating");
            c->ratingChoices.push_back(2);
        }
        adw_combo_row_set_model(ADW_COMBO_ROW(c->rating), G_LIST_MODEL(sl));
        g_object_unref(sl);
        named(c->rating, "share-rating");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(gt), c->rating);
        if (!c->genres.empty())
            c->tGenres = toggleRow(gt, "Share genres", "share-genres", true);
        c->tArtist = toggleRow(gt, "Share artist", "share-artist", hasName);
        c->tTitle = toggleRow(gt, c->isShow ? "Share venue" : "Share album title", "share-title", true);
        if (c->isShow) {
            c->tLocation = toggleRow(gt, "Share location", "share-location", !c->location.empty());
            c->tDate = toggleRow(gt, "Share date", "share-date", !c->date.empty());
        }
        if (c->hasReview)
            c->tReview = toggleRow(gt, "Share Album review", "share-review", false);
    } else if (c->kind == "track") {
        c->tArtist = toggleRow(gt, "Share artist", "share-artist", hasName);
        c->tTitle = toggleRow(gt, c->isShow ? "Share venue" : "Share album", "share-title", true);
        c->tTrack = toggleRow(gt, "Share track", "share-track", true);
        c->tDate = toggleRow(gt, "Share date", "share-date", !c->date.empty());
        if (c->isShow)
            c->tLocation = toggleRow(gt, "Share location", "share-location", !c->location.empty());
    } else {
        c->tArtist = toggleRow(gt, "Share artist", "share-artist", hasName);
        for (size_t i = 0; i < c->facts.size(); i++)
            c->facts[i].toggle = toggleRow(gt, "Share " + c->facts[i].header, "share-fact-" + std::to_string(i), true);
        if (!c->genres.empty())
            c->tGenres = toggleRow(gt, "Share genres", "share-genres", true);
    }
    add(gt);

    if (c->kind != "artist")
        add(buildSection(c, &c->credits, "credits", "Share credits", false));
    else {
        add(buildSection(c, &c->albums, "albums", "Share albums", true));
        add(buildSection(c, &c->related, "related", "Share related artists", false));
    }

    if (c->kind == "track") {
        GtkWidget *gl = adw_preferences_group_new();
        c->lyricsRow = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(c->lyricsRow), "Share lyrics");
        c->lyricsSub = c->lyricsRow;
        GtkWidget *choose = gtk_button_new_with_label("Choose lyrics");
        named(choose, "share-lyrics-choose");
        gtk_widget_set_valign(choose, GTK_ALIGN_CENTER);
        onClick(choose, [c] { openLyrics(c); });
        adw_action_row_add_suffix(ADW_ACTION_ROW(c->lyricsRow), choose);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(c->lyricsRow), FALSE);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(gl), c->lyricsRow);
        lyricsSummary(c);
        add(gl);
    }
    return page;
}

// ---- page 2 ------------------------------------------------------------------------------------------------------------------

GtkWidget *buildPreview(Card *c)
{
    c->stack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(c->stack), spinnerPage(), "wait");

    GtkWidget *err = adw_status_page_new();
    adw_status_page_set_icon_name(ADW_STATUS_PAGE(err), "dialog-error-symbolic");
    adw_status_page_set_title(ADW_STATUS_PAGE(err), "Failed to share image");
    GtkWidget *retry = gtk_button_new_with_label("Retry");
    named(retry, "share-retry");
    addClasses(retry, {"pill", "suggested-action"});
    gtk_widget_set_halign(retry, GTK_ALIGN_CENTER);
    onClick(retry, [c] { sendGenerate(c); });
    adw_status_page_set_child(ADW_STATUS_PAGE(err), retry);
    gtk_stack_add_named(GTK_STACK(c->stack), err, "error");

    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 560);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), 360);
    GtkWidget *col = vbox(sp::l);
    setMargins(col, sp::m, sp::l, sp::l, sp::l);
    adw_clamp_set_child(ADW_CLAMP(clamp), col);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), clamp);

    c->picture = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(c->picture), GTK_CONTENT_FIT_CONTAIN);
    gtk_picture_set_can_shrink(GTK_PICTURE(c->picture), TRUE);
    gtk_widget_set_size_request(c->picture, -1, 300);
    addClasses(c->picture, {"card"});
    named(c->picture, "share-preview");
    gtk_accessible_update_property(GTK_ACCESSIBLE(c->picture), GTK_ACCESSIBLE_PROPERTY_LABEL, "Preview image", -1);
    gtk_box_append(GTK_BOX(col), c->picture);

    gtk_box_append(GTK_BOX(col), wrapText("How to share on social media:", {"heading"}));
    GtkWidget *g = adw_preferences_group_new();
    auto step = [&](const char *n, const char *text, GtkWidget *action) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), text);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), label(n, {"dim-label", "numeric"}));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
        if (action) {
            gtk_widget_set_valign(action, GTK_ALIGN_CENTER);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), action);
        }
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    };
    GtkWidget *save = gtk_button_new_with_label("Save");
    named(save, "share-save");
    addClasses(save, {"suggested-action"});
    gtk_accessible_update_property(GTK_ACCESSIBLE(save), GTK_ACCESSIBLE_PROPERTY_LABEL, "Save image to desktop", -1);
    onClick(save, [c] { saveImage(c); });
    step("1.", "Save image to desktop", save);
    GtkWidget *sites = hbox(sp::s);
    gtk_widget_set_valign(sites, GTK_ALIGN_CENTER);
    setMargins(sites, sp::s, 0, sp::s, 0);
    for (const SocialService &s : socialServices()) {
        const std::string id = s.id;
        gtk_box_append(GTK_BOX(sites), socialButton(s, "sharecard", [c, id] {
            if (sharePicture(id, c->tex, c->about.line()))
                c->shared = true;   // "leave without sharing?" is not asked any more
        }));
    }
    {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "or any other site");
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), sites);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), label("2.", {"dim-label", "numeric"}));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    step("3.", "Share image", nullptr);
    gtk_box_append(GTK_BOX(col), g);
    gtk_stack_add_named(GTK_STACK(c->stack), sw, "ready");
    gtk_stack_set_visible_child_name(GTK_STACK(c->stack), "wait");
    return c->stack;
}

GtkWidget *headerFor(Card *c, bool first)
{
    GtkWidget *header = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_show_back_button(ADW_HEADER_BAR(header), FALSE);
    if (first) {
        c->titleWidget = adw_window_title_new(c->title.c_str(), "");
        adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), c->titleWidget);
        GtkWidget *cancel = gtk_button_new_with_label("Cancel");
        named(cancel, "share-cancel");
        onClick(cancel, [c] { leave(c); });
        adw_header_bar_pack_start(ADW_HEADER_BAR(header), cancel);
        c->next = gtk_button_new_with_label("Next");
        named(c->next, "share-next");
        addClasses(c->next, {"suggested-action"});
        gtk_widget_set_sensitive(c->next, FALSE);
        onClick(c->next, [c] {
            sendGenerate(c);
            adw_navigation_view_push_by_tag(c->nav, "preview");
        });
        adw_header_bar_pack_end(ADW_HEADER_BAR(header), c->next);
    } else {
        adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), adw_window_title_new("Preview image", ""));
        GtkWidget *back = gtk_button_new_with_label("Back");
        named(back, "share-back");
        onClick(back, [c] { adw_navigation_view_pop(c->nav); });
        adw_header_bar_pack_start(ADW_HEADER_BAR(header), back);
        GtkWidget *done = gtk_button_new_with_label("Done");
        named(done, "share-done");
        addClasses(done, {"suggested-action"});
        onClick(done, [c] { leave(c); });
        adw_header_bar_pack_end(ADW_HEADER_BAR(header), done);
    }
    return header;
}

} // namespace

void openShareCard(const std::string &kind, const std::string &oid, const J &hint)
{
    if (oid.empty() || (kind != "album" && kind != "track" && kind != "artist"))
        return;
    auto *c = new Card();
    c->kind = kind;
    c->oid = oid;
    c->about = shareFacts(kind, oid, hint);
    gather(c);
    c->title = kind == "artist" ? "Share artist" : kind == "track" ? "Share track" : c->isShow ? "Share show" : "Share album";

    AdwDialog *d = adw_dialog_new();
    c->dlg = d;
    adw_dialog_set_title(d, c->title.c_str());
    adw_dialog_set_content_width(d, 520);
    adw_dialog_set_content_height(d, 700);
    adw_dialog_set_can_close(d, FALSE);   // a close attempt goes through leave()
    g_object_set_data_full(G_OBJECT(d), "sharecard", c, +[](gpointer p) {
        auto *card = static_cast<Card *>(p);
        if (card->tex)
            g_object_unref(card->tex);
        delete card;
    });

    c->nav = ADW_NAVIGATION_VIEW(adw_navigation_view_new());
    GtkWidget *v1 = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(v1), headerFor(c, true));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(v1), buildContent(c));
    AdwNavigationPage *p1 = adw_navigation_page_new(v1, c->title.c_str());
    adw_navigation_page_set_tag(p1, "content");
    adw_navigation_view_add(c->nav, p1);

    GtkWidget *v2 = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(v2), headerFor(c, false));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(v2), buildPreview(c));
    AdwNavigationPage *p2 = adw_navigation_page_new(v2, "Preview image");
    adw_navigation_page_set_tag(p2, "preview");
    adw_navigation_view_add(c->nav, p2);

    adw_dialog_set_child(d, withDialogToasts(d, GTK_WIDGET(c->nav)));
    on(c->comment, "entry-activated", [c] {
        if (gtk_widget_get_sensitive(c->next))
            gtk_widget_activate(c->next);
    });
    on(d, "close-attempt", [c] { leave(c); });
    on(d, "closed", [] { S().call("shareCardClose"); });
    S().watch(d, "shareCard", [c] { renderCard(c); });

    app().present(d);
    S().call("shareCardOpen", J{{"kind", kind}, {"oid", oid}});
}

// dialog_share_error (ED-143): the state is the error name `shareLinkOpen.error` carries.
void showShareError(const std::string &error)
{
    std::string head, body;
    if (error == "NotAvailableNoServices") {
        head = "Can't Access this Content";
        body = "You don't have access to this content with your current library/streaming services";
    } else if (error == "NotAvailablRegion") {   // Roon's spelling
        head = "Not available in your region";
    } else {
        return;
    }
    AdwDialog *d = adw_alert_dialog_new(head.c_str(), body.empty() ? nullptr : body.c_str());
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "ok", "OK");
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "ok");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "ok");
    gtk_widget_set_name(GTK_WIDGET(d), "share-error");
    app().present(d);
}

} // namespace loom::gtk
