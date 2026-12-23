// ARC's MUSE: this profile's presets, the output it plays to, a page per block, the presets' own page and the headphone picker.
// Everything runs in arcd on this device; presets sync with the Roon account.
#include "../arc.h"
#include "../muse.h"
#include "../spacing.h"
#include "pages.h"
#include "settings.h"

#include <algorithm>
#include <cmath>
#include <array>
#include <deque>
#include <memory>

namespace loom::gtk {

namespace {
Store &S() { return app().store; }
namespace words = arcwords;
constexpr int kWidth = 720;

// What was sent and hasn't come back: arcd repeats every change in the prop, so a control only follows values that aren't its own.
struct Echo {
    std::deque<std::string> sent;
    std::string last;
    void push(const std::string &v) { sent.push_back(v); }
    // true: the value is news from outside.
    bool news(const std::string &v)
    {
        if (v == last)
            return false;
        last = v;
        const auto it = std::find(sent.begin(), sent.end(), v);
        if (it == sent.end()) {
            sent.clear();
            return true;
        }
        sent.erase(sent.begin(), it + 1);
        return false;
    }
};

void set(const std::string &key, const J &values, LoomIpcClient::ReplyCallback done = {})
{
    J block;
    block.set(key.c_str(), values);
    arc::request("setDspSettings", J{{"settings", block}}, [done](bool ok, JsonNode *v) {
        if (!ok)
            app().toast(jstr(v));
        if (done)
            done(ok, v);
    });
}

std::string num(double v)
{
    char b[32];
    g_snprintf(b, sizeof b, "%.3f", v);
    return b;
}

// A number row of a block: get reads the settings, values makes the change to send.
GtkWidget *numberRow(GtkWidget *group, const std::string &key, const char *title, double lo, double hi, double step, int digits, std::function<double()> get,
                     std::function<J(double)> values, const char *subtitle = "")
{
    struct State {
        Echo echo;
        bool own = false;
    };
    auto st = std::make_shared<State>();
    GtkWidget *row = muse::spinRow(("arc-" + key + "-" + title).c_str(), title, subtitle, lo, hi, step, digits, get(), [st, key, values](double v) {
        if (st->own)
            return;
        st->echo.push(num(v));
        set(key, values(v));
    });
    st->echo.last = num(get());
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), row);
    S().watch(row, "arc:muse", [row, st, get] {
        if (!st->echo.news(num(get())))
            return;
        st->own = true;
        adw_spin_row_set_value(ADW_SPIN_ROW(row), get());
        st->own = false;
    });
    return row;
}

GtkWidget *flag(GtkWidget *group, const std::string &key, const char *name, const char *title, const char *subtitle, bool def = false)
{
    const std::string n = name;
    return sui::switchRow(group, title, subtitle, [key, n, def] { return jbool(arc::muse(key.c_str()), n.c_str(), def); },
                          [key, n](bool v) {
                              J values;
                              values.set(n.c_str(), v);
                              set(key, values);
                          }, {"arc:muse"});
}

GtkWidget *choice(GtkWidget *group, const std::string &key, const char *name, const char *title, const words::Words &list, const char *def)
{
    const std::string n = name, d = def;
    return arc::wordRow(group, title, nullptr, list,
                        [key, n, d] {
                            const std::string v = jstr(arc::muse(key.c_str()), n.c_str());
                            return v.empty() ? d : v;
                        },
                        [key, n](const std::string &v) {
                            J values;
                            values.set(n.c_str(), v);
                            set(key, values);
                        }, {"arc:muse"});
}

GtkWidget *rateRow(GtkWidget *group, const char *title, std::initializer_list<int> rates, std::function<int()> get, std::function<void(int)> set)
{
    std::vector<sui::Choice> c;
    for (int r : rates)
        c.push_back({words::sampleRate(r), std::to_string(r)});
    return sui::comboRow(group, title, nullptr, c, [get] { return std::to_string(get()); }, [set](const std::string &v) { set(std::atoi(v.c_str())); }, {"arc:muse"});
}

std::string blockText(const words::Block &b)
{
    JsonObject *s = arc::muse(b.key);
    const std::string id = b.id;
    if (id == "eq") {
        JsonArray *bands = jarr(s, "bands");
        int n = 0;
        for (guint i = 0; i < jlen(bands); ++i)
            n += jbool(jat(bands, i), "is_enabled", true);
        return std::to_string(n) + (n == 1 ? " band" : " bands");
    }
    if (id == "hpeq") {
        const std::string name = jstr(jobj(jobj(s, "product"), "data"), "name");
        return name.empty() ? "Select your headphones" : name;
    }
    if (id == "crossfeed")
        return std::to_string(std::lround(jnum(s, "frequency", 700))) + " Hz · " + words::db(jnum(s, "feed_level_db", 6));
    if (id == "leveling")
        return words::text(words::kLeveling, jstr(s, "mode").empty() ? "auto" : jstr(s, "mode"));
    if (id == "balance") {
        JsonArray *g = jarr(s, "channel_gain_db");
        auto at = [g](guint i) { return i < jlen(g) ? json_array_get_double_element(g, i) : 0.0; };
        return "Left " + words::db(at(0)) + " · Right " + words::db(at(1)) + (jbool(s, "mono_mode") ? " · Mono" : "");
    }
    if (id == "src")
        return words::text(words::kSrcModes, jstr(s, "mode"));
    if (id == "dsd")
        return words::text(words::kDsdFilters, jstr(s, "dsd_to_pcm_filter"));
    return words::text(words::kHeadroom, jstr(s, "mode"));
}

void askNewPreset()
{
    muse::nameDialog("New preset", "Name", "", "Create", "Enter a name.", [](const std::string &name) { arc::call("newDspPreset", J{{"name", name}}); });
}

// The output's own settings: its highest rate and how DSD reaches it.
void deviceDialog()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Device settings");
    adw_dialog_set_content_width(d, 480);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *g = muse::group();
    setMargins(g, sp::m);
    auto dev = [] { return jobj(arc::obj("muse"), "device"); };
    rateRow(g, "Max PCM sample rate", {44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000, 705600, 768000},
            [dev] { return int(jnum(dev(), "max_pcm_sample_rate", 192000)); }, [](int v) { arc::call("setDeviceSettings", J{{"max_pcm_sample_rate", v}}); });
    JsonObject *o = arc::obj("outputs");
    JsonArray *rows = jarr(o, "rows");
    bool card = false;
    for (guint i = 0; i < jlen(rows); ++i)
        card = card || (jstr(jat(rows, i), "id") == jstr(o, "id") && jstr(jat(rows, i), "kind") == "alsa");
    words::Words dsd = words::kDsdStrategy;
    if (!card)
        dsd.pop_back();   // DoP needs the sound card itself
    arc::wordRow(g, "DSD playback strategy", card ? nullptr : "DSD over PCM needs a sound card picked under Outputs.", dsd,
                 [dev, card] { return card && jstr(dev(), "dsd_playback_strategy") == "dop" ? std::string("dop") : std::string("convert_to_pcm"); },
                 [](const std::string &v) { arc::call("setDeviceSettings", J{{"dsd_playback_strategy", v}}); }, {"arc:muse"});
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), g);
    adw_dialog_set_child(d, tv);
    adw_dialog_present(d, GTK_WIDGET(app().win));
}

// ============================================================================================
// headphones (OPRA)
// ============================================================================================
struct Opra {
    AdwDialog *dialog;
    AdwNavigationView *nav;
};

GtkWidget *remotePicture(const std::string &url, int w, int h)
{
    GtkWidget *stack = gtk_overlay_new();
    gtk_widget_set_size_request(stack, w, h);
    gtk_widget_set_valign(stack, GTK_ALIGN_CENTER);
    GtkWidget *icon = gtk_image_new_from_icon_name("audio-headphones-symbolic");
    gtk_widget_add_css_class(icon, "dim-label");
    gtk_overlay_set_child(GTK_OVERLAY(stack), icon);
    if (!url.empty())
        app().art.load(url, 0, "", G_OBJECT(stack), [stack, w, h](GdkTexture *t) {
            if (!t)
                return;
            GtkWidget *p = gtk_picture_new_for_paintable(GDK_PAINTABLE(t));
            gtk_picture_set_content_fit(GTK_PICTURE(p), GTK_CONTENT_FIT_CONTAIN);
            gtk_picture_set_can_shrink(GTK_PICTURE(p), TRUE);
            gtk_widget_set_size_request(p, w, h);
            gtk_overlay_set_child(GTK_OVERLAY(stack), p);
        });
    return stack;
}

struct OpraPage {
    GtkWidget *page, *body, *results;
};

OpraPage opraPage(const std::string &title)
{
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *body = vbox(sp::m), *results = vbox(sp::m);
    setMargins(body, sp::m);
    gtk_box_append(GTK_BOX(body), results);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), body);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    return {GTK_WIDGET(adw_navigation_page_new(tv, title.c_str())), body, results};
}

// Asks arcd's directory; only the answer to the newest question is drawn.
void opraLoad(GtkWidget *results, const J &args, std::function<void(JsonObject *)> draw)
{
    const int mine = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(results), "asked")) + 1;
    g_object_set_data(G_OBJECT(results), "asked", GINT_TO_POINTER(mine));
    clearChildren(results);
    GtkWidget *spin = adw_spinner_new();
    gtk_widget_set_size_request(spin, 32, 32);
    setMargins(spin, sp::xl);
    gtk_box_append(GTK_BOX(results), spin);
    arc::requestFor(results, "opra", args, [results, mine, draw](bool ok, JsonNode *v) {
        if (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(results), "asked")) != mine)
            return;
        clearChildren(results);
        if (ok)
            draw(jobj(v));
        else {
            GtkWidget *l = label(jstr(v), {"error"});
            gtk_label_set_wrap(GTK_LABEL(l), TRUE);
            gtk_box_append(GTK_BOX(results), l);
        }
    });
}

void opraNone(GtkWidget *results, const char *text)
{
    GtkWidget *l = label(text, {"dim-label"}, 0.5f);
    setMargins(l, sp::xl);
    gtk_box_append(GTK_BOX(results), l);
}

void openProduct(Opra o, const std::string &id, const std::string &name)
{
    OpraPage p = opraPage(name);
    adw_navigation_view_push(o.nav, ADW_NAVIGATION_PAGE(p.page));
    opraLoad(p.results, J{{"op", "eqs"}, {"productId", id}}, [o, results = p.results](JsonObject *r) {
        JsonArray *eqs = jarr(r, "eqs");
        if (!jlen(eqs)) {
            opraNone(results, "No presets for these headphones.");
            return;
        }
        GtkWidget *g = muse::group();
        for (guint i = 0; i < jlen(eqs); ++i) {
            const std::string eq = jstr(jat(eqs, i), "id");
            GtkWidget *row = sui::actionRow("Preset by " + jstr(jat(eqs, i), "author"), jstr(jat(eqs, i), "details"));
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            on(row, "activated", [o, results, eq] {
                arc::requestFor(results, "selectHeadphoneEq", J{{"eqId", eq}}, [o](bool ok, JsonNode *v) {
                    if (ok)
                        adw_dialog_close(o.dialog);
                    else
                        app().toast(jstr(v));
                });
            });
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        }
        gtk_box_append(GTK_BOX(results), g);
    });
}

void addProducts(Opra o, GtkWidget *results, JsonArray *products, bool withVendor)
{
    if (!jlen(products))
        return;
    GtkWidget *g = muse::group(withVendor ? "Headphones" : nullptr);
    for (guint i = 0; i < jlen(products); ++i) {
        JsonObject *p = jat(products, i);
        const std::string id = jstr(p, "id"), name = jstr(p, "name"), vendor = withVendor ? jstr(p, "vendor") : "", kind = jstr(p, "subtype");
        GtkWidget *row = sui::navRow(vendor.empty() ? name : vendor + " " + name,
                                     kind == "over_the_ear" ? "Over-ear" : kind == "on_ear" ? "On-ear" : kind == "in_ear" ? "In-ear" : kind == "earbuds" ? "Earbuds" : "",
                                     [o, id, name] { openProduct(o, id, name); });
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), remotePicture(jstr(p, "image"), 48, 32));
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    gtk_box_append(GTK_BOX(results), g);
}

void openVendor(Opra o, const std::string &id, const std::string &name)
{
    OpraPage p = opraPage(name);
    adw_navigation_view_push(o.nav, ADW_NAVIGATION_PAGE(p.page));
    opraLoad(p.results, J{{"op", "products"}, {"vendorId", id}}, [o, results = p.results](JsonObject *r) {
        addProducts(o, results, jarr(r, "products"), false);
        if (!jlen(jarr(r, "products")))
            opraNone(results, "No headphones found.");
    });
}

void pickHeadphones()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Select your headphones");
    adw_dialog_set_content_width(d, 560);
    adw_dialog_set_content_height(d, 640);
    Opra o{d, ADW_NAVIGATION_VIEW(adw_navigation_view_new())};
    OpraPage p = opraPage("Select your headphones");
    GtkWidget *search = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(search), "Model or manufacturer");
    gtk_search_entry_set_search_delay(GTK_SEARCH_ENTRY(search), 300);
    gtk_box_prepend(GTK_BOX(p.body), search);
    auto find = [o, search, results = p.results] {
        std::string q = gtk_editable_get_text(GTK_EDITABLE(search));
        q.erase(0, std::min(q.find_first_not_of(' '), q.size()));
        opraLoad(results, q.empty() ? J{{"op", "vendors"}} : J{{"op", "search"}, {"q", q}}, [o, results, q](JsonObject *r) {
            JsonArray *vendors = jarr(r, "vendors");
            if (jlen(vendors)) {
                GtkWidget *g = muse::group(q.empty() ? nullptr : "Manufacturers");
                for (guint i = 0; i < jlen(vendors); ++i) {
                    JsonObject *v = jat(vendors, i);
                    const std::string id = jstr(v, "id"), name = jstr(v, "name");
                    GtkWidget *row = sui::navRow(name, "", [o, id, name] { openVendor(o, id, name); });
                    adw_action_row_add_prefix(ADW_ACTION_ROW(row), remotePicture(jstr(v, "logo"), 72, 32));
                    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
                }
                gtk_box_append(GTK_BOX(results), g);
            }
            addProducts(o, results, jarr(r, "products"), true);
            if (!q.empty() && !jlen(vendors) && !jlen(jarr(r, "products")))
                opraNone(results, "No headphones found.");
        });
    };
    on(search, "search-changed", find);
    adw_navigation_view_add(o.nav, ADW_NAVIGATION_PAGE(p.page));
    adw_dialog_set_child(d, GTK_WIDGET(o.nav));
    adw_dialog_present(d, GTK_WIDGET(app().win));
    find();
}

// ============================================================================================
// the equalizer: ARC's bands in the form Loom's editor draws and edits, and back
// ============================================================================================
JsonNode *toEditor(JsonObject *eq)
{
    std::vector<Jv> out;
    JsonArray *bands = jarr(eq, "bands");
    for (guint i = 0; i < jlen(bands); ++i) {
        JsonObject *b = jat(bands, i);
        const std::string type = jstr(b, "type");
        out.push_back(J{{"type", type.empty() || type == "peak_dip" ? std::string("equalize_frequency") : type}, {"frequency", jnum(b, "frequency", 1000)},
                        {"gainDb", jnum(b, "gain_db")}, {"q", jnum(b, "q", 1)}, {"order", std::max(1, int(std::lround(jnum(b, "slope", 6) / 6)))},
                        {"enabled", jbool(b, "is_enabled", true)}});
    }
    return J{{"gainDb", jnum(eq, "gain_db")}, {"bands", Jv::array(out)}}.node();
}

J fromEditor(JsonNode *spec)
{
    std::vector<Jv> out;
    JsonArray *bands = jarr(jobj(spec), "bands");
    for (guint i = 0; i < jlen(bands); ++i) {
        JsonObject *b = jat(bands, i);
        const std::string type = jstr(b, "type");
        out.push_back(J{{"type", type == "equalize_frequency" ? std::string("peak_dip") : type}, {"is_enabled", jbool(b, "enabled", true)},
                        {"frequency", int(std::lround(jnum(b, "frequency", 1000)))}, {"gain_db", jnum(b, "gainDb")}, {"q", jnum(b, "q", 1)},
                        {"slope", int(std::lround(jnum(b, "order", 1))) * 6}});
    }
    return J{{"gain_db", jnum(jobj(spec), "gainDb")}, {"bands", Jv::array(out)}};
}

// The same text for the same sound, whatever the numbers look like in JSON.
std::string eqText(JsonObject *eq)
{
    std::string t = num(jnum(eq, "gain_db"));
    JsonArray *bands = jarr(eq, "bands");
    for (guint i = 0; i < jlen(bands); ++i) {
        JsonObject *b = jat(bands, i);
        const std::string type = jstr(b, "type");
        t += "|" + (type.empty() ? std::string("peak_dip") : type) + (jbool(b, "is_enabled", true) ? " on " : " off ") + num(jnum(b, "frequency", 1000)) + " " + num(jnum(b, "gain_db")) + " "
             + num(jnum(b, "q", 1)) + " " + num(jnum(b, "slope", 6));
    }
    return t;
}

void equalizer(GtkWidget *body)
{
    GtkWidget *holder = vbox(0);
    gtk_box_append(GTK_BOX(body), holder);
    auto echo = std::make_shared<Echo>();
    auto build = [holder, echo] {
        clearChildren(holder);
        JsonNode *spec = toEditor(arc::muse("parametric_eq"));
        gtk_box_append(GTK_BOX(holder), muse::eqEditorOwn(spec, 24, [echo](JsonNode *now) {
            const J eq = fromEditor(now);
            echo->push(eqText(eq.obj()));
            set("parametric_eq", eq);
        }));
        json_node_unref(spec);
    };
    S().watch(holder, "arc:muse", [echo, build] {
        if (echo->news(eqText(arc::muse("parametric_eq"))) && !muse::dragging())
            build();
    });

    GtkWidget *all = muse::group();
    GtkWidget *reset = sui::actionRow("Reset", "Every band back to 0 dB.");
    adw_action_row_add_suffix(ADW_ACTION_ROW(reset), sui::rowButton("Reset", [] {
        std::vector<Jv> bands;
        for (const auto &[type, hz] : {std::pair{"low_shelf", 100}, std::pair{"peak_dip", 200}, std::pair{"peak_dip", 1000}, std::pair{"peak_dip", 2000}, std::pair{"high_shelf", 6000}})
            bands.push_back(J{{"type", type}, {"is_enabled", true}, {"frequency", hz}, {"gain_db", 0}, {"q", 1}, {"slope", 6}});
        set("parametric_eq", J{{"gain_db", 0}, {"bands", Jv::array(bands)}});
    }));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(all), reset);
    gtk_box_append(GTK_BOX(body), all);

    GtkWidget *saved = muse::group("Saved EQs");
    GtkWidget *save = iconButton("document-save-as-symbolic", "Save this EQ");
    onClick(save, [] { muse::nameDialog("Save this EQ", "Name", "", "Save", "Enter a name.", [](const std::string &n) { arc::call("saveEqPreset", J{{"name", n}}); }); });
    groupSuffix(saved, save);
    sui::dynamicRows(saved, {"arc:muse"}, [](std::vector<GtkWidget *> &rows) {
        JsonArray *ps = jarr(arc::obj("muse"), "eqPresets");
        const std::string used = jstr(jobj(arc::obj("muse"), "preset"), "equalizerPreset");
        for (guint i = 0; i < jlen(ps); ++i) {
            const std::string id = jstr(jat(ps, i), "equalizerPresetId"), name = jstr(jat(ps, i), "name");
            GtkWidget *row = sui::actionRow(name);
            if (id == used)
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), sui::checkMark());
            GtkWidget *del = iconButton("user-trash-symbolic", ("Delete " + name).c_str());
            gtk_widget_set_valign(del, GTK_ALIGN_CENTER);
            onClick(del, [id, name] {
                sui::confirm("Delete EQ?", "“" + name + "” is removed from your account.", "Delete", true, [id] { arc::call("deleteEqPreset", J{{"equalizerPresetId", id}}); });
            });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), del);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            on(row, "activated", [id] { arc::call("applyEqPreset", J{{"equalizerPresetId", id}}); });
            rows.push_back(row);
        }
        if (rows.empty())
            rows.push_back(sui::actionRow("No saved EQs", "Save this one to use it in other presets."));
    });
    gtk_box_append(GTK_BOX(body), saved);
}

void headphones(GtkWidget *body)
{
    GtkWidget *curve = vbox(0);
    gtk_box_append(GTK_BOX(body), curve);
    GtkWidget *g = muse::group();
    GtkWidget *row = sui::navRow("", "", pickHeadphones);
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("audio-headphones-symbolic"));
    GtkWidget *remove = sui::rowButton("Remove", [] { arc::call("clearHeadphoneEq"); });
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), remove);
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    gtk_box_append(GTK_BOX(body), g);
    auto shown = std::make_shared<std::string>("?");
    S().watch(row, "arc:muse", [curve, row, remove, shown] {
        JsonObject *s = arc::muse("headphone_eq"), *line = jobj(s, "equalizer"), *data = jobj(line, "data");
        const std::string now = jsonText(jmember(s, "equalizer"));
        if (now == *shown)
            return;
        *shown = now;
        JsonObject *params = data && jobj(data, "parameters") ? jobj(data, "parameters") : jobj(line, "parameters");
        clearChildren(curve);
        gtk_widget_set_visible(curve, line != nullptr);
        if (line) {
            JsonNode *spec = toEditor(params);
            gtk_box_append(GTK_BOX(curve), muse::eqCurve(spec));
            json_node_unref(spec);
        }
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), line ? (jstr(jobj(jobj(s, "vendor"), "data"), "name") + " " + jstr(jobj(jobj(s, "product"), "data"), "name")).c_str()
                                                                     : "Select your headphones");
        sui::setSubtitle(row, line ? "Preset by " + jstr(data, "author") + "." : "Search by manufacturer or model.");
        gtk_widget_set_visible(remove, line != nullptr);
        if (line)
            arc::requestFor(row, "opra", J{{"op", "check"}}, [row](bool ok, JsonNode *v) {
                if (ok && jbool(jobj(v), "updated"))
                    sui::setSubtitle(row, "There's a newer version of this preset. Choose it again to update.");
            });
    });
}

// Low, Medium and High of ARC's, plus whatever the two numbers below are.
void crossfeed(GtkWidget *body)
{
    GtkWidget *g = muse::group();
    static const std::vector<std::pair<const char *, double>> kLevels = {{"low", 4.5}, {"medium", 6}, {"high", 9}};
    sui::comboRow(g, "Strength", nullptr, {{"Low", "low"}, {"Medium", "medium"}, {"High", "high"}, {"Custom", "custom"}},
                  [] {
                      JsonObject *s = arc::muse("crossfeed");
                      if (std::lround(jnum(s, "frequency", 700)) == 700)
                          for (const auto &[name, db] : kLevels)
                              if (std::fabs(db - jnum(s, "feed_level_db", 6)) < 0.01)
                                  return std::string(name);
                      return std::string("custom");
                  },
                  [](const std::string &v) {
                      for (const auto &[name, db] : kLevels)
                          if (v == name)
                              set("crossfeed", J{{"frequency", 700}, {"feed_level_db", db}});
                  }, {"arc:muse"});
    numberRow(g, "crossfeed", "Frequency (Hz)", 300, 2000, 10, 0, [] { return jnum(arc::muse("crossfeed"), "frequency", 700); },
              [](double v) { return J{{"frequency", int(std::lround(v))}}; });
    numberRow(g, "crossfeed", "Feed level (dB)", 1, 15, 0.5, 1, [] { return jnum(arc::muse("crossfeed"), "feed_level_db", 6); }, [](double v) { return J{{"feed_level_db", v}}; });
    gtk_box_append(GTK_BOX(body), g);
}

void leveling(GtkWidget *body)
{
    GtkWidget *g = muse::group();
    words::Words modes;
    for (const auto &w : words::kLeveling)
        if (std::string_view(w.value) != "off")
            modes.push_back(w);
    choice(g, "volume_leveling", "mode", "Mode", modes, "auto");
    numberRow(g, "volume_leveling", "Target volume level (LUFS)", -25, -14, 1, 0, [] { return jnum(arc::muse("volume_leveling"), "target_level_db", -14); },
              [](double v) { return J{{"target_level_db", v}}; });
    numberRow(g, "volume_leveling", "Volume adjustment (dB)", -15, -1, 1, 0, [] { return jnum(arc::muse("volume_leveling"), "default_gain_db", -5); },
              [](double v) { return J{{"default_gain_db", v}}; }, "For tracks with unknown loudness.");
    gtk_box_append(GTK_BOX(body), g);
}

double channelGain(guint i)
{
    JsonArray *g = jarr(arc::muse("balance"), "channel_gain_db");
    return i < jlen(g) ? json_array_get_double_element(g, i) : 0;
}

void balance(GtkWidget *body)
{
    GtkWidget *g = muse::group();
    // Both sides are one value on the wire: each row sends what the other one shows.
    auto rows = std::make_shared<std::array<GtkWidget *, 2>>();
    auto send = [rows](double) {
        return J{{"channel_gain_db", Jv::array({Jv(adw_spin_row_get_value(ADW_SPIN_ROW((*rows)[0]))), Jv(adw_spin_row_get_value(ADW_SPIN_ROW((*rows)[1])))})}};
    };
    for (guint i : {0u, 1u})
        (*rows)[i] = numberRow(g, "balance", i ? "Right (dB)" : "Left (dB)", -15, 0, 0.1, 1, [i] { return channelGain(i); }, send);
    flag(g, "balance", "mono_mode", "Mono", "Both ears get both channels.");
    gtk_box_append(GTK_BOX(body), g);
}

void conversion(GtkWidget *body)
{
    GtkWidget *g = muse::group();
    choice(g, "sample_rate_conversion", "mode", "Sample rate conversion", words::kSrcModes, "for_compatibility_only");
    GtkWidget *rate = rateRow(g, "Sample rate", {44100, 48000, 88200, 96000, 176400, 192000}, [] { return int(jnum(arc::muse("sample_rate_conversion"), "sample_rate", 44100)); },
                              [](int v) { set("sample_rate_conversion", J{{"sample_rate", v}}); });
    S().watch(rate, "arc:muse", [rate] { gtk_widget_set_visible(rate, jstr(arc::muse("sample_rate_conversion"), "mode") == "fixed_rate"); });
    choice(g, "sample_rate_conversion", "filter", "Filter", words::kSrcFilters, "minimum_phase_precise");
    gtk_box_append(GTK_BOX(body), g);
}

void dsd(GtkWidget *body)
{
    GtkWidget *g = muse::group();
    choice(g, "dsd", "dsd_to_pcm_filter", "DSD to PCM filter", words::kDsdFilters, "lowpass_30KHz");
    numberRow(g, "dsd", "DSD to PCM gain (dB)", 0, 6, 0.5, 1, [] { return jnum(arc::muse("dsd"), "dsd_to_pcm_gain_db", 6); }, [](double v) { return J{{"dsd_to_pcm_gain_db", v}}; });
    choice(g, "dsd", "modulator", "Sigma-delta modulator", words::kModulators, "5th_order_clans");
    gtk_box_append(GTK_BOX(body), g);
}

void headroom(GtkWidget *body)
{
    GtkWidget *g = muse::group();
    choice(g, "headroom_management", "mode", "Headroom management", words::kHeadroom, "auto");
    GtkWidget *gain = numberRow(g, "headroom_management", "Headroom adjustment (dB)", -30, 0, 0.5, 1, [] { return jnum(arc::muse("headroom_management"), "manual_gain_db", -3); },
                                [](double v) { return J{{"manual_gain_db", v}}; });
    S().watch(gain, "arc:muse", [gain] { gtk_widget_set_visible(gain, jstr(arc::muse("headroom_management"), "mode") == "manual"); });
    gtk_box_append(GTK_BOX(body), g);
}

void iconDialog(const std::string &id, const std::string &current)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Icon");
    adw_dialog_set_content_width(d, 360);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *w = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(w), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(w), sp::s);
    setMargins(w, sp::l);
    for (const auto &[wire, icon] : arc::kPresetIcons) {
        GtkWidget *b = iconButton(icon, wire, {"circular"});
        gtk_widget_set_size_request(b, 48, 48);
        if (current == wire)
            gtk_widget_add_css_class(b, "suggested-action");
        onClick(b, [d, id, w = std::string(wire)] {
            arc::call("updateDspPreset", J{{"dspPresetId", id}, {"icon", w}});
            adw_dialog_close(d);
        });
        adw_wrap_box_append(ADW_WRAP_BOX(w), b);
    }
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), w);
    adw_dialog_set_child(d, tv);
    adw_dialog_present(d, GTK_WIDGET(app().win));
}

GtkWidget *presetMenu(const std::string &id, const std::string &name, const std::string &icon)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
    gtk_widget_add_css_class(mb, "flat");
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "More");
    GSimpleActionGroup *g = g_simple_action_group_new();
    GMenu *m = g_menu_new();
    auto entry = [&](const char *text, const char *action, std::function<void()> fn) {
        GSimpleAction *a = g_simple_action_new(action, nullptr);
        on(a, "activate", std::move(fn));
        g_action_map_add_action(G_ACTION_MAP(g), G_ACTION(a));
        g_object_unref(a);
        g_menu_append(m, text, (std::string("preset.") + action).c_str());
    };
    entry("Rename", "rename", [id, name] {
        muse::nameDialog("Rename preset", "Name", name, "Rename", "Enter a name.", [id](const std::string &n) { arc::call("updateDspPreset", J{{"dspPresetId", id}, {"name", n}}); });
    });
    entry("Change icon", "icon", [id, icon] { iconDialog(id, icon); });
    entry("Delete", "delete", [id, name] {
        sui::confirm("Delete preset?", "“" + name + "” is removed from your account.", "Delete", true, [id] { arc::call("deleteDspPreset", J{{"dspPresetId", id}}); });
    });
    gtk_widget_insert_action_group(mb, "preset", G_ACTION_GROUP(g));
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(m));
    g_object_unref(g);
    g_object_unref(m);
    return mb;
}
} // namespace

AdwNavigationPage *pageArcMuse(const NavArgs &args)
{
    Page p = makePage(args, "MUSE", PageOptions{true, kWidth});
    GtkWidget *sync = iconButton("view-refresh-symbolic", "Sync presets");
    onClick(sync, [] { arc::call("museSync"); });
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), sync);
    pageShotHooks()["device"] = [] { deviceDialog(); return static_cast<GtkWidget *>(nullptr); };
    pageShotHooks()["new"] = [] { askNewPreset(); return static_cast<GtkWidget *>(nullptr); };

    GtkWidget *presets = muse::group("Preset");
    GtkWidget *edit = gtk_button_new_with_label("Edit presets");
    gtk_widget_add_css_class(edit, "flat");
    onClick(edit, [] { app().go("musepresets"); });
    groupSuffix(presets, edit);
    GtkWidget *chips = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(chips), sp::s);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(presets), chips);
    gtk_box_append(GTK_BOX(p.body), presets);
    auto shown = std::make_shared<std::string>("?");
    S().watch(chips, "arc:muse", [chips, shown] {
        JsonObject *m = arc::obj("muse");
        const std::string now = jsonText(jmember(m, "presets")) + jstr(m, "presetId");
        if (now == *shown)
            return;
        *shown = now;
        clearChildren(chips);
        JsonArray *ps = jarr(m, "presets");
        auto chip = [chips](const char *icon, const std::string &text, bool selected, std::function<void()> fn) {
            GtkWidget *b = gtk_button_new();
            GtkWidget *c = adw_button_content_new();
            adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), icon);
            adw_button_content_set_label(ADW_BUTTON_CONTENT(c), text.c_str());
            adw_button_content_set_can_shrink(ADW_BUTTON_CONTENT(c), TRUE);
            gtk_button_set_child(GTK_BUTTON(b), c);
            if (selected) {
                gtk_widget_add_css_class(b, "suggested-action");
                gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, "Selected", -1);
            }
            onClick(b, std::move(fn));
            adw_wrap_box_append(ADW_WRAP_BOX(chips), b);
        };
        for (guint i = 0; i < jlen(ps); ++i) {
            const std::string id = jstr(jat(ps, i), "dspPresetId");
            chip(arc::presetIcon(jstr(jat(ps, i), "icon")), jstr(jat(ps, i), "name"), id == jstr(m, "presetId"), [id] { arc::call("selectDspPreset", J{{"dspPresetId", id}}); });
        }
        chip("list-add-symbolic", "New preset", false, askNewPreset);
    });

    GtkWidget *out = muse::group();
    GtkWidget *output = sui::navRow("", "Playing here. Device settings.", deviceDialog);
    GtkWidget *outIcon = gtk_image_new();
    adw_action_row_add_prefix(ADW_ACTION_ROW(output), outIcon);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(out), output);
    gtk_box_append(GTK_BOX(p.body), out);
    S().watch(output, "arc:muse", [output, outIcon] {
        JsonObject *o = jobj(arc::obj("muse"), "output");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(output), jstr(o, "name").empty() ? "No output" : jstr(o, "name").c_str());
        gtk_image_set_from_icon_name(GTK_IMAGE(outIcon), arc::presetIcon(jstr(o, "icon")));
    });

    GtkWidget *sound = muse::group("Sound"), *conv = muse::group("Conversion");
    for (const auto &b : words::kBlocks) {
        const std::string id = b.id, key = b.key;
        GtkWidget *row = sui::navRow(b.title, "", [id] { app().go("musedetail", {{"block", id}}); });
        gtk_widget_set_name(row, ("arc-muse-" + id).c_str());
        GtkWidget *sw = nullptr;
        if (b.switchable) {
            sw = gtk_switch_new();
            gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
            gtk_accessible_update_property(GTK_ACCESSIBLE(sw), GTK_ACCESSIBLE_PROPERTY_LABEL, b.title, -1);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), sw);
        }
        S().watch(row, "arc:muse", [row, sw, &b] {
            sui::setSubtitle(row, blockText(b));
            if (sw && bool(gtk_switch_get_active(GTK_SWITCH(sw))) != jbool(arc::muse(b.key), "is_enabled"))
                gtk_switch_set_active(GTK_SWITCH(sw), !gtk_switch_get_active(GTK_SWITCH(sw)));
        });
        if (sw)
            on(sw, "notify::active", [sw, key] {
                const bool v = gtk_switch_get_active(GTK_SWITCH(sw));
                if (v != jbool(arc::muse(key.c_str()), "is_enabled"))
                    set(key, J{{"is_enabled", v}});
            });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(b.switchable ? sound : conv), row);
    }
    gtk_box_append(GTK_BOX(p.body), sound);
    gtk_box_append(GTK_BOX(p.body), conv);
    return p.page;
}

AdwNavigationPage *pageArcMuseDetail(const NavArgs &args)
{
    const words::Block *b = words::block(args.get("block").empty() ? "eq" : args.get("block"));
    if (!b)
        b = &words::kBlocks[0];
    Page p = makePage(args, b->title, PageOptions{true, kWidth});
    pageShotHooks()["pick"] = [] { pickHeadphones(); return static_cast<GtkWidget *>(nullptr); };
    GtkWidget *top = muse::group(nullptr, *b->help ? b->help : nullptr);
    if (b->switchable)
        flag(top, b->key, "is_enabled", b->title, nullptr);
    if (b->switchable || *b->help)
        gtk_box_append(GTK_BOX(p.body), top);
    const std::string id = b->id;
    (id == "eq" ? equalizer : id == "hpeq" ? headphones : id == "crossfeed" ? crossfeed : id == "leveling" ? leveling : id == "balance" ? balance
     : id == "src" ? conversion : id == "dsd" ? dsd : headroom)(p.body);
    return p.page;
}

// Drag to reorder, and a menu to rename, change the icon or delete.
AdwNavigationPage *pageArcMusePresets(const NavArgs &args)
{
    Page p = makePage(args, "Presets", PageOptions{true, kWidth});
    GtkWidget *add = iconButton("list-add-symbolic", "New preset");
    onClick(add, askNewPreset);
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), add);
    GtkWidget *g = muse::group();
    GtkWidget *empty = statusPage("audio-headphones-symbolic", "No presets", "A preset keeps every MUSE setting, one per pair of headphones for example.");
    sui::dynamicRows(g, {"arc:muse"}, [g, empty](std::vector<GtkWidget *> &rows) {
        JsonArray *ps = jarr(arc::obj("muse"), "presets");
        gtk_widget_set_visible(g, jlen(ps) > 0);
        gtk_widget_set_visible(empty, !jlen(ps));
        for (guint i = 0; i < jlen(ps); ++i) {
            const std::string id = jstr(jat(ps, i), "dspPresetId"), name = jstr(jat(ps, i), "name"), icon = jstr(jat(ps, i), "icon");
            GtkWidget *row = sui::actionRow(name);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(arc::presetIcon(icon)));
            if (id == jstr(arc::obj("muse"), "presetId"))
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), sui::checkMark());
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), presetMenu(id, name, icon));
            if (jlen(ps) > 1) {
                GtkWidget *handle = sui::dragHandle();
                adw_action_row_add_prefix(ADW_ACTION_ROW(row), handle);
                sui::makeReorderable(row, handle, int(i), [](int from, int to) {
                    std::vector<std::string> ids;
                    JsonArray *ps = jarr(arc::obj("muse"), "presets");
                    for (guint k = 0; k < jlen(ps); ++k)
                        ids.push_back(jstr(jat(ps, k), "dspPresetId"));
                    if (from == to || from < 0 || to < 0 || from >= int(ids.size()) || to >= int(ids.size()))
                        return;
                    const std::string moved = ids[size_t(from)];
                    ids.erase(ids.begin() + from);
                    ids.insert(ids.begin() + to, moved);
                    arc::call("reorderDspPresets", J{{"ids", Jv::strings(ids)}});
                });
            }
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            on(row, "activated", [id] { arc::call("selectDspPreset", J{{"dspPresetId", id}}); });
            rows.push_back(row);
        }
    });
    gtk_box_append(GTK_BOX(p.body), g);
    gtk_box_append(GTK_BOX(p.body), empty);
    return p.page;
}

} // namespace loom::gtk
