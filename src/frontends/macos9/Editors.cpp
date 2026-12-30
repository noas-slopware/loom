#include "Editors.h"
#include "AlbumParts.h"

#include "App.h"
#include "Files.h"
#include "Images.h"
#include "Sheets.h"
#include "Text.h"

#include "base/Strings.h"
#include "base/Loop.h"
#include "daemon2/Ipc.h"
#include "daemon2/live/HttpFetch2.h"

#include <algorithm>
#include <format>
#include <map>
#include <memory>
#include <set>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;

// The tags as they are in the file.
void fileTags(const Json &file)
{
    const ListDialog l = listDialog("File Tags", 460, 300, {{"Name", 130, [](const Json &r) { return jstr(r, "key"); }}, {"Value", 270, [](const Json &r) { return jstr(r, "value"); }}}, false);
    const std::string name = jstr(file, "filename").empty() ? jstr(file, "path") : jstr(file, "filename");
    l.note->set(name.empty() ? jstr(file, "title") : name.substr(name.find_last_of("/\\") + 1));
    l.table->rows.setList(asArray(jget(file, "fileTags")));
    l.dialog->button("Done", {});
    l.dialog->layout();
}

namespace {

using Rows_ = std::vector<FormRow>;
using Pending = std::shared_ptr<Json>;
const Json &prop(const std::string &name) { return Backend::get().prop(name); }
void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }
std::string clock(double seconds) { return std::format("{}:{:02}", int(seconds) / 60, int(seconds) % 60); }
std::string shown(const Json &v) { return v.is_null() ? "" : v.is_string() ? v.get<std::string>() : v.is_boolean() ? (v.get<bool>() ? "Yes" : "No") : v.dump(); }

std::string pictureFile()
{
    const auto files = chooseFiles("Choose a picture (PNG or JPEG).", {"png", "jpg", "jpeg"}, false);
    return files.empty() ? std::string() : files[0];
}

void askNumber(const std::string &title, const std::string &label, int now, std::function<void(int)> then)
{
    askText(title, label, now ? std::to_string(now) : "", "OK", [then = std::move(then)](const std::string &t) {
        if (const int n = base::parseInt32(base::trimmed(t)).value_or(0); n > 0)
            then(n);
        else
            SysBeep(1);
    });
}

// A list the Core filters: artists, roles, genres.
struct Picker {
    std::string title, prop;
    std::vector<Column> columns;
    std::function<void(const std::string &filter)> load;
    std::function<Json(const Json &)> rows;
    std::function<void()> clear;
    std::function<bool(const Json &)> then;   // false: not this one
    std::string other = {};                   // another button
    std::function<void(Dialog *, const std::string &typed)> otherwise = {};
};
void show(Picker p)
{
    p.load("");
    const ListDialog l = listDialog(p.title, 380, 300, p.columns, true);
    const auto fill = [l, p] {
        const Json rows = p.rows(prop(p.prop));
        l.note->set(jbool(prop(p.prop), "loading") ? "Loading…" : rows.empty() ? (base::trimmed(l.filter->text()).empty() ? "Type a name." : "Nothing found.") : "");
        l.table->rows.setList(rows);
        l.dialog->enableDefault(false);
    };
    l.table->selectionChanged = [l] { l.dialog->enableDefault(l.table->selected() > 0); };
    l.table->open = [l](int, bool) { l.dialog->press(0); };
    l.filter->changed = [l, p] { p.load(base::trimmed(l.filter->text())); };
    l.dialog->button("Choose", [l, p] {
        const Json r = chosenRow(l.table);
        if (r.empty() || !p.then(r))
            return false;
        p.clear();
        return true;
    });
    l.dialog->cancelButton("Cancel", p.clear);
    if (p.otherwise)
        l.dialog->sideButton(p.other, [l, p] {
            p.otherwise(l.dialog, base::trimmed(l.filter->text()));
            return false;
        });
    l.dialog->watch(std::set<std::string>{p.prop}, fill);
    l.dialog->layout();
    fill();
    l.dialog->focus(l.filter);
}

void pickArtist(std::function<void(const Json &performer)> then)
{
    show({.title = "Choose Artist", .prop = "artistPicker", .columns = {{"Name", 310, [](const Json &r) { return jstr(r, "name"); }}},
          .load = [](const std::string &f) { call("artistPicker", Json{{"filter", f}}); }, .rows = [](const Json &p) { return asArray(jget(p, "rows")); }, .clear = [] { call("artistPickerClear"); },
          .then = [then](const Json &r) {
              then(jstr(r, "key").empty() ? Json{{"name", jstr(r, "name")}} : Json{{"id", jstr(r, "key")}, {"name", jstr(r, "name")}});
              return true;
          },
          .other = "Create Artist…", .otherwise = [then](Dialog *d, const std::string &typed) {
              askText("Create Artist", "Name:", typed, "Create", [then, d](const std::string &n) {
                  if (base::trimmed(n).empty())
                      return;
                  then(Json{{"name", base::trimmed(n)}});
                  d->cancel();
              });
          }});
}

Json pickerItems(const Json &p, const char *kind) { return jstr(p, "kind") == kind ? asArray(jget(p, "items")) : Json::array(); }

// One the Server knows, or whatever was typed.
void pickNamed(const std::string &title, const std::string &kind, std::function<void(const std::string &)> then)
{
    show({.title = title, .prop = "editPicker", .columns = {{"Name", 310, [](const Json &r) { return jstr(r, "name"); }}},
          .load = [kind](const std::string &f) { call("editPicker", Json{{"kind", kind}, {"filter", f}}); },
          .rows = [kind](const Json &p) { return pickerItems(p, kind.c_str()); }, .clear = [] { call("editPickerClear"); },
          .then = [then](const Json &r) {
              then(jstr(r, "name"));
              return true;
          },
          .other = "Use What I Typed", .otherwise = [then](Dialog *d, const std::string &typed) {
              if (typed.empty())
                  return SysBeep(1);
              then(typed);
              d->cancel();
          }});
}

void pickRole(std::function<void(const std::string &)> then)
{
    show({.title = "Choose Role", .prop = "editPicker", .columns = {{"Role", 310, [](const Json &r) { return jstr(r, "name"); }}}, .load = [](const std::string &f) { call("editPicker", Json{{"kind", "roles"}, {"filter", f}}); },
          .rows = [](const Json &p) { return pickerItems(p, "roles"); }, .clear = [] { call("editPickerClear"); }, .then = [then](const Json &r) {
              then(jstr(r, "name"));
              return true;
          }});
}

void pickParentGenre(const std::string &self, std::function<void(const std::string &oid, const std::string &name)> then)
{
    show({.title = "Parent Genre", .prop = "editPicker",
          .columns = {{"Genres in Roon", 310, [](const Json &r) { return std::string(size_t(std::clamp(jint(r, "level"), 0, 6)) * 4, ' ') + jstr(r, "name"); }}},
          .load = [](const std::string &f) { call("editPicker", Json{{"kind", "genres"}, {"filter", f}}); }, .rows = [](const Json &p) { return pickerItems(p, "genres"); }, .clear = [] { call("editPickerClear"); },
          .then = [self, then](const Json &r) {
              std::map<std::string, Json> all;
              for (const Json &g : pickerItems(prop("editPicker"), "genres"))
                  all[jstr(g, "oid")] = g;
              for (std::string at = jstr(r, "oid"); !at.empty(); at = jstr(all[at], "parent"))
                  if (jstr(all[at], "name") == self) {
                      ask("A genre can't be its own parent.", "Choose a genre that is not one of its subgenres.", {{"OK"}});
                      return false;
                  }
              then(jstr(r, "oid"), jstr(r, "name"));
              return true;
          },
          .other = "Make Top-Level", .otherwise = [then](Dialog *d, const std::string &) {
              then("", "");
              d->cancel();
          }});
}

// One of Roon's genres, or a name of one's own.
void pickGenre(std::function<void(const std::string &)> then)
{
    show({.title = "Add Genre", .prop = "editPicker",
          .columns = {{"Genres in Roon", 310, [](const Json &r) { return std::string(size_t(std::clamp(jint(r, "level"), 0, 6)) * 4, ' ') + jstr(r, "name"); }}},
          .load = [](const std::string &f) { call("editPicker", Json{{"kind", "genres"}, {"filter", f}}); }, .rows = [](const Json &p) { return pickerItems(p, "genres"); }, .clear = [] { call("editPickerClear"); },
          .then = [then](const Json &r) {
              then(jstr(r, "name"));
              return true;
          },
          .other = "New Genre…", .otherwise = [then](Dialog *d, const std::string &typed) {
              askText("New Genre", "Name:", typed, "Add", [then, d](const std::string &t) {
                  if (base::trimmed(t).empty())
                      return;
                  then(base::trimmed(t));
                  d->cancel();
              });
          }});
}

// ---- albums, tracks, artists, compositions

Json oidArgs(const std::string &kind, const std::vector<std::string> &oids)
{
    Json a{{"kind", kind}};
    if (oids.size() == 1)
        a["oid"] = oids[0];
    else
        a["oids"] = oids;
    return a;
}

// What a value comes from, and choosing another source.
void addSources(FormRow &row, const std::string &key, const Json &u, const Pending &pending, FormDialog &d)
{
    const std::string from = pending->contains(key) ? "edit" : jstr(u, "preference");
    const auto use = [key, pending, &d](const Json &v) {
        return [key, pending, &d, v] {
            (*pending)[key] = v;
            d.redo();
        };
    };
    Entries menu;
    if (jbool(u, "hasMeta"))
        menu.push_back({.text = "Prefer Roon", .run = use(Json{{"pref", "meta"}}), .checked = from == "meta"});
    if (jbool(u, "hasFile"))
        menu.push_back({.text = "Prefer File", .run = use(Json{{"pref", "file"}}), .checked = from == "file"});
    if (jbool(u, "canBase"))
        menu.push_back({.text = "Prefer Best", .run = use(Json{{"pref", "base"}}), .checked = from == "base"});
    if (jbool(u, "hasEdit") && !jget(u, "edit").is_null())
        menu.push_back({.text = "Clear My Edit", .run = use(Json{{"pref", "edit"}, {"value", nullptr}})});
    if (pending->contains(key))
        menu.push_back({.text = "Undo This Change", .run = [key, pending, &d] {
                            pending->erase(key);
                            d.redo();
                        }});
    if (!menu.empty())
        row.more = [menu] { return menu; };
    if (pending->contains(key))
        row.help = jstr((*pending)[key], "pref") == "meta" ? "Will be Roon's." : jstr((*pending)[key], "pref") == "file" ? "Will be the file's." : jstr((*pending)[key], "pref") == "base" ? "Will be the best one." : "Changed.";
}

} // namespace

void addPicture(Rows_ &rows, const std::string &key, const std::string &label, FormDialog &d)
{
    struct Preview {
        base::Lifetime life;
        ~Preview() { Images::get().forget(this); }
    };
    static constexpr int side = 96;
    const auto p = std::make_shared<Preview>();
    Images::get().want(p.get(), {{key, side}});
    Images::get().arrived.connect(p->life, [key, form = d.form](const ImageKey &k) {
        if (k.first == key)
            form->redraw();
    });
    rows.push_back({.kind = FormRow::Kind::Picture, .label = label, .height = side, .paint = [p, key, icon = label == "Photo" ? Icon::Artist : Icon::Album](const Rect &r) { drawCover({key, side}, rect(r.left, r.top, r.left + side, r.top + side), icon); },
                    .press = [key, label](const Rect &r, Point at, const std::function<void()> &) {
                        if (at.h < r.left + side)
                            showPicture(key, label);
                    }});
}

namespace {

// A menu's entry for choosing a country, before what is there.
void addCountries(FormRow &row, std::function<void(const std::string &)> put)
{
    row.more = [put = std::move(put), old = row.more] {
        Entries out = {{.text = "Choose Country…", .run = [put] { pickNamed("Release Country", "countries", put); }}};
        if (old) {
            out.push_back(line());
            for (Entry &e : old())
                out.push_back(std::move(e));
        }
        return out;
    };
}

void addField(Rows_ &rows, const std::string &key, const Json &u, const Pending &pending, FormDialog &d)
{
    const std::string kind = jstr(u, "kind"), label = jstr(u, "label");
    const Json change = jget(*pending, key);
    const Json now = change.contains("value") ? change["value"] : jget(u, "value");
    const auto put = [key, pending, &d](const Json &v) {
        (*pending)[key] = v;
        d.redo();
    };
    const auto value = [put](const Json &v) { put(Json{{"pref", "edit"}, {"value", v}}); };
    if (key == "rating") {   // in half stars
        std::vector<Option> stars = {{"None", 0}};
        for (int n = 1; n <= 10; ++n)
            stars.push_back({n % 2 ? std::format("{}.5 stars", n / 2) : counted(n / 2, "star"), n});
        FormRow r = choice(key, label, stars, now.is_number() ? now : Json(0), value);
        addSources(r, key, u, pending, d);
        rows.push_back(std::move(r));
    } else if (kind == "string" || kind == "date" || kind == "int" || kind == "datetime") {
        const bool time = kind == "datetime";   // "2024-04-17T12:41:39", with a space on screen
        std::string text = shown(now);
        if (time)
            text = base::replaceAll(text, "T", " ");
        FormRow r = field(key, label + (jbool(u, "required") ? " *" : ""), text, [value, time, number = kind == "int"](const std::string &t) {
            const std::string s = base::trimmed(t);
            value(number ? Json(base::parseInt32(s).value_or(0)) : Json(time ? base::replaceAll(s, " ", "T") : s));
        });
        addSources(r, key, u, pending, d);
        if (kind == "date" && r.help.empty())
            r.help = "YYYY, YYYY-MM or YYYY-MM-DD.";
        if (key == "country")
            addCountries(r, [value](const std::string &t) { value(t); });
        rows.push_back(std::move(r));
    } else if (kind == "bool") {
        FormRow r = check(label, now.is_boolean() && now.get<bool>(), value);
        addSources(r, key, u, pending, d);
        rows.push_back(std::move(r));
    } else if (kind == "enum") {
        std::vector<Option> options;
        for (const Json &c : asArray(jget(u, "choices")))
            options.push_back({shown(c), c});
        FormRow r = choice(key, label, options, now, value);
        addSources(r, key, u, pending, d);
        rows.push_back(std::move(r));
    } else if (kind == "strings" || kind == "performers" || kind == "credits") {
        Json values = change.contains("values") ? change["values"] : jget(u, "values");
        if (!values.is_array() || (values.empty() && !change.contains("values")))
            values = asArray(jget(u, "base"));
        rows.push_back(head(label, change.contains("values") ? "Changed." : ""));
        const auto all = [put](const Json &v) { put(Json{{"values", v}}); };
        const auto nameOf = [](const Json &v) { return v.is_string() ? v.get<std::string>() : jget(v, "performer").is_object() ? jstr(jget(v, "performer"), "name") : jstr(v, "name"); };
        std::vector<size_t> order(values.size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = i;
        static bool byRole = false;
        if (kind == "credits" && values.size() > 1) {
            std::vector<std::string> by;
            for (const Json &v : values)
                by.push_back(base::toLowerAscii(byRole ? jstr(v, "role") + " " + nameOf(v) : nameOf(v) + " " + jstr(v, "role")));
            std::stable_sort(order.begin(), order.end(), [&by](size_t a, size_t b) { return by[a] < by[b]; });
            rows.push_back(choice(key + "Order", "Sort by", {{"Name", false}, {"Role", true}}, byRole, [&d](const Json &v) {
                byRole = v.get<bool>();
                d.redo();
            }));
        }
        const auto shared = std::make_shared<const Json>(values);   // one for all the buttons: an album has hundreds of credits
        for (const size_t i : order)
            rows.push_back(buttons({{"Remove", [all, shared, i] {
                                         Json rest = *shared;
                                         rest.erase(i);
                                         all(rest);
                                     }}}, nameOf(values[i]), jstr(values[i], "role")));
        // What was taken out can come back.
        if (change.contains("values"))
            for (const Json &v : asArray(jget(u, "values")).empty() ? asArray(jget(u, "base")) : asArray(jget(u, "values")))
                if (std::find(values.begin(), values.end(), v) == values.end())
                    rows.push_back(buttons({{"Restore", [all, shared, v] {
                                                 Json next = *shared;
                                                 next.push_back(v);
                                                 all(next);
                                             }}}, nameOf(v), (jstr(v, "role").empty() ? "" : jstr(v, "role") + ", ") + std::string("removed")));
        rows.push_back(buttons({{"Add…", [key, kind, label, values, all] {
                                     const auto with = [values, all](const Json &v) {
                                         Json next = values;
                                         next.push_back(v);
                                         all(next);
                                     };
                                     if (key == "genres")
                                         pickGenre([with](const std::string &t) { with(t); });
                                     else if (key == "labels")
                                         pickNamed("Add Label", "labels", with);
                                     else if (kind == "strings")
                                         askText(label, "Value:", "", "Add", [with](const std::string &t) {
                                             if (!base::trimmed(t).empty())
                                                 with(base::trimmed(t));
                                         });
                                     else
                                         pickArtist([kind, with](const Json &performer) {
                                             if (kind == "performers")
                                                 with(performer);
                                             else
                                                 pickRole([with, performer](const std::string &role) { with(Json{{"performer", performer}, {"role", role}}); });
                                         });
                                 }}}));
    } else if (kind == "image") {
        const Json &v = jget(u, "value").is_object() ? jget(u, "value") : jget(u, "base");
        const Json &file = jget(change, "upload");
        const std::string upload = jstr(file, jget(file, "path").is_string() ? "path" : "from"), picture = jstr(v, "key");
        const std::string preview = upload.empty() ? picture : jget(file, "path").is_string() ? "file:" + upload : upload;
        if (!preview.empty())
            addPicture(rows, preview, label, d);
        FormRow r = buttons({{"Choose Picture…", [put] {
                                  if (const std::string path = pictureFile(); !path.empty())
                                      put(Json{{"pref", "edit"}, {"upload", Json{{"path", path}}}});
                              }},
                             {"From an Address…", [put, &d] {
                                  askText("Picture from the Internet", "Address:", "", "Get", [put, &d](const std::string &typed) {
                                      const std::string url = base::trimmed(typed);
                                      if (url.empty())
                                          return;
                                      daemon2::net::httpFetchAsync(base::Loop::instance(), {.url = url, .timeoutMs = 30000}, [put, url, g = d.life()](std::optional<daemon2::net::HttpResponse> r) {
                                          if (!g)
                                              return;
                                          if (!r || r->status != 200 || r->body.empty())
                                              ask("The picture couldn't be loaded.", "", {{"OK"}});
                                          else
                                              put(Json{{"pref", "edit"}, {"upload", Json{{"data", base::base64Encode(r->body)}, {"from", url}}}});
                                      });
                                  });
                              }}}, preview.empty() ? label : "");
        addSources(r, key, u, pending, d);
        if (!upload.empty())
            r.help = jget(file, "path").is_string() ? macPath(upload) : upload;
        else if (r.help.empty() && jint(v, "width"))
            r.help = std::format("{} x {} pixels", jint(v, "width"), jint(v, "height"));
        else if (r.help.empty() && picture.empty())
            r.help = "No image";
        rows.push_back(std::move(r));
    } else if (kind == "grouping") {
        const Json &g = jget(u, "value").is_object() ? jget(u, "value") : jget(u, "base");
        rows.push_back(check("Disable multi-part compositions on this album", change.is_object(), [put, key, pending, &d](bool on) {
            if (on) {
                put(Json{{"pref", "edit"}});
            } else {
                pending->erase(key);
                d.redo();
            }
        }, std::format("{}, {}", counted(jint(g, "trackCount"), "track"), counted(jint(g, "performanceCount"), "performance"))));
    }
}

void discEditor(const std::string &album, const Json &disc, int count);

void discList(const std::string &album)
{
    const ListDialog l = listDialog("Discs", 520, 300, {{"", 40, [](const Json &r) { return std::to_string(jint(r, "mediaNumber")); }, {}, teFlushRight},
                                                        {"Title", 166, [](const Json &r) { return jstr(r, "displayTitle").empty() ? "Disc " + std::to_string(jint(r, "mediaNumber")) : jstr(r, "displayTitle"); }},
                                                        {"Tracks", 46, [](const Json &r) { return std::to_string(jint(r, "trackCount")); }, {}, teFlushRight},
                                                        {"Year", 44, [](const Json &r) { return jstr(r, "releaseDate").substr(0, 4); }},
                                                        {"Length", 64, [](const Json &r) { return clock(jint(r, "lengthSeconds")); }, {}, teFlushRight},
                                                        {"Identified As", 110, [](const Json &r) { return !jbool(r, "identified") ? "" : jstr(r, "memberAlbumTitle").empty() ? "An album in Roon" : jstr(r, "memberAlbumTitle"); }}}, true);
    const auto fill = [l] {
        const Json &info = prop("editInfo");
        const std::string q = base::toLowerAscii(base::trimmed(l.filter->text()));
        Json rows = Json::array();
        for (const Json &d : asArray(jget(info, "discs")))
            if (q.empty() || base::toLowerAscii(jstr(d, "displayTitle")).find(q) != std::string::npos)
                rows.push_back(d);
        l.note->set(jstr(info, "discStatus"));
        l.table->rows.setList(std::move(rows));
    };
    l.filter->changed = fill;
    l.table->open = [l, album](int i, bool) { discEditor(album, l.table->rows.row(i), int(asArray(jget(prop("editInfo"), "discs")).size())); };
    l.dialog->button("Done", {});
    l.dialog->sideButton("Edit…", [l] {
        if (const auto at = l.table->selection(); at.empty())
            SysBeep(1);
        else
            l.table->open(at[0], false);
        return false;
    });
    l.dialog->needs(l.table);
    l.dialog->watch(std::set<std::string>{"editInfo"}, fill);
    l.dialog->layout();
    fill();
}

// Tracks and albums: what can be done with them besides editing.
void moreOptions(const std::string &kind, const std::vector<std::string> &oids)
{
    const bool album = kind == "album", one = oids.size() == 1;
    showForm("Options", 480, 340, {"editInfo"}, [=](FormDialog &) {
        const bool hidden = jbool(jget(prop("editInfo"), "hidden"), "value");
        const std::string what = album ? "Album" : "Track", names = what + (one ? "" : "s"), low = base::toLowerAscii(names);
        const Json many{{"kind", kind}, {"oids", oids}};
        const auto simple = [many](const char *method) { return [many, method] { call(method, many); }; };
        const std::string these = one ? "this " + low : "these " + low, them = album ? "albums" : "tracks";
        const auto explained = [](const char *title, std::function<void()> run, std::string help) {
            FormRow r = buttons({{title, std::move(run)}});
            r.help = std::move(help);
            return r;
        };
        Rows_ rows = {head("Visibility in Roon", hidden ? "Unhides " + them + " you've previously hidden in Roon. To see all hidden " + them + ", visit Preferences." : "Sets " + these + " as hidden. By default, hidden " + them + " are not shown in Roon, although this can be changed in Preferences."),
                      buttons({{(hidden ? "Unhide " : "Hide ") + names, [many, hidden] {
                                    Json a = many;
                                    a["hide"] = !hidden;
                                    call("libHide", a);
                                }}})};
        // An album or a track that only streams has no file.
        if (const Json &title = jget(prop("editInfo"), "title"); !one || !title.is_object() || jbool(title, "hasFile")) {
            rows.push_back(head(one ? "Your file" : "Your files"));
            rows.push_back(explained("Rescan", simple("libReScan"), album ? "Rescans " + these + " for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album."
                                                                         : "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder."));
            rows.push_back(explained("Re-identify", simple("libReIdentify"), "Tries to match " + these + " to Roon's database, just like a new import. This will not affect any edits you've made previously."));
            rows.push_back(explained("Re-analyze", simple("libReAnalyze"), "Re-analyzes " + std::string(album ? "the tracks" : one ? "this file" : "these files") + " for corruption and queues " + (one && !album ? "it" : "them") + " for another round of audio analysis."));
        }
        if (album && one) {
            rows.push_back(head("Identify album", "Search Roon's database to find a better match for this album."));
            rows.push_back(buttons({{"Identify Album…", [oids] { identifyAlbum(oids[0]); }}}));
            rows.push_back(head("Missing or extra tracks", "It's possible that some tracks were separated from this album during identification. Don't worry, you can easily find those tracks and group them all together."));
            rows.push_back(buttons({{"Group Tracks…", [oids] { groupTracks(Json{{"albums", oids}}); }}}));
        } else if (album) {
            rows.push_back(head("Alternate versions", "Groups multiple versions of the same album so they appear as a single cover in Roon. You can still access every version of the album from its page."));
            rows.push_back(buttons({{"Group Alternate Versions", [oids] { call("versionsGroup", Json{{"oids", oids}}); }}}));
            rows.push_back(head("Merge albums", "Merges the selected albums into one new album."));
            rows.push_back(buttons({{"Merge Albums…", [oids] {
                                         if (oids.size() > 150)
                                             ask("Too many albums are selected.", "Please try this with 150 or fewer albums at a time.", {{"OK"}});
                                         else
                                             groupTracks(Json{{"albums", oids}});
                                     }}}));
        } else {
            rows.push_back(head(one ? "Group track" : "Group tracks", "Opens the track grouping editor, where you can confirm the track list and create a new album."));
            rows.push_back(buttons({{one ? "Group Track…" : "Group Tracks…", [oids] { groupTracks(Json{{"tracks", oids}}); }}}));
        }
        rows.push_back(head("Delete", "Permanently deletes files from your hard drive. Tracks from streaming services will be removed from your favorites on the streaming service, and will no longer appear in your Roon library."));
        rows.push_back(buttons({{"Delete " + names + "…", [kind, oids] { call("previewDelete", oidArgs(kind, oids)); }}}));
        return rows;
    });
}

void revertEdits(const std::string &kind, const std::vector<std::string> &oids)
{
    auto chosen = std::make_shared<std::set<std::string>>();
    const Json all = asArray(jget(prop("editInfo"), "revert"));
    showForm("Revert Edits", 420, 260, {}, [chosen, all](FormDialog &d) {
        Rows_ rows = {note("This brings the metadata back to its original state. It permanently undoes the edits you've made in Roon.")};
        for (const Json &r : all)
            rows.push_back(check(jstr(r, "label"), chosen->contains(jstr(r, "key")), [chosen, key = jstr(r, "key"), &d](bool on) {
                on ? void(chosen->insert(key)) : void(chosen->erase(key));
                d.redo();
            }));
        if (all.empty())
            rows.push_back(note("There is nothing to revert."));
        d.enableDefault(!chosen->empty());
        return rows;
    }, [=](FormDialog &d) {
        d.button("Revert", [=, &d] {
            ask("Are you sure you want to revert " + std::string(chosen->size() == 1 ? "this edit" : "these edits") + "?", "What you changed in Roon will be lost.", {{"Cancel"}, {"Revert", [=, &d] {
                Json a = oidArgs(kind, oids);
                a["fields"] = Json(*chosen);
                call("editRevert", a);
                d.cancel();
            }}});
            return false;
        });
        d.cancelButton();
        d.sideButton("Select All", [chosen, all, &d] {
            for (const Json &r : all)
                chosen->insert(jstr(r, "key"));
            d.redo();
            return false;
        });
    });
}

const std::pair<const char *, const char *> kTrackFields[] = {{"title", "Title"}, {"mediaNumber", "Media number"}, {"trackNumber", "Track number"}, {"live", "Live"}, {"performanceLocation", "Recording location"},
                                                              {"performanceStartDate", "Recording start date"}, {"performanceEndDate", "Recording end date"}};
const std::pair<const char *, const char *> kAlbumFields[] = {{"title", "Title"}, {"performedBy", "Album artist"}, {"originalReleaseDate", "Original release date"}, {"releaseDate", "Release date"}, {"compilation", "Compilation"},
                                                              {"labels", "Labels"}, {"country", "Release country"}, {"productCode", "Product code"}, {"catalogNumber", "Catalog number"}};

std::string fieldName(const std::string &kind, const std::string &key)
{
    for (const auto &[k, label] : kind == "album" ? std::vector(std::begin(kAlbumFields), std::end(kAlbumFields)) : std::vector(std::begin(kTrackFields), std::end(kTrackFields)))
        if (key == k)
            return label;
    static const std::map<std::string, std::string> more = {{"bootleg", "Bootleg"}, {"explicit", "Explicit"}, {"hidden", "Hidden"}, {"importDate", "Import date"}, {"live", "Live"}, {"period", "Period"}, {"form", "Form"}, {"type", "Type"}};
    const auto m = more.find(key);
    return m == more.end() ? capitals(key) : m->second;
}

// Genres, labels, credits and primary artist links of several items: what is added to all of them and removed from all.
std::string listed(const Json &v)
{
    const Json &who = jget(v, "performer");
    const std::string role = jstr(v, "role");
    return v.is_string() ? v.get<std::string>() : (who.is_object() ? jstr(who, "name") : jstr(v, "name")) + (role.empty() ? "" : ", " + role);
}

void removeFromAll(const std::string &label, const Json &values, std::function<void(const Json &)> then)
{
    const ListDialog l = listDialog("Remove " + label, 400, 300, {{"Name", 330, [](const Json &r) { return listed(jget(r, "v")); }}}, true);
    const auto fill = [l, values] {
        const std::string q = base::toLowerAscii(base::trimmed(l.filter->text()));
        Json rows = Json::array();
        for (const Json &v : values)
            if (q.empty() || base::toLowerAscii(listed(v)).find(q) != std::string::npos)
                rows.push_back(Json{{"v", v}});
        l.table->rows.setList(std::move(rows));
    };
    l.note->set("What you choose is removed from every item that has it.");
    l.filter->changed = fill;
    l.dialog->button("Remove", [l, then] {
        Json chosen = Json::array();
        for (int i : l.table->selection())
            chosen.push_back(jget(l.table->rows.row(i), "v"));
        if (chosen.empty())
            return false;
        then(chosen);
        return true;
    });
    l.dialog->needs(l.table);
    l.dialog->cancelButton();
    l.dialog->layout();
    fill();
}

void addListField(Rows_ &rows, const std::string &key, const std::string &label, const Json &values, const Pending &pending, FormDialog &d)
{
    const Json now = jget(*pending, key);
    const Json adds = asArray(jget(now, "adds")), removes = asArray(jget(now, "removes"));
    const auto put = [key, pending, &d](const Json &more, const Json &less) {
        more.empty() && less.empty() ? void(pending->erase(key)) : void((*pending)[key] = Json{{"adds", more}, {"removes", less}});
        d.redo();
    };
    Json left = Json::array();   // still to remove
    for (const Json &v : values)
        if (std::find(removes.begin(), removes.end(), v) == removes.end())
            left.push_back(v);
    rows.push_back(head(label, left.empty() ? "" : counted(int(left.size()), "value") + " in these items."));
    for (const auto &[list, said] : {std::pair{&adds, "Will be added to all of them."}, {&removes, "Will be removed from all of them."}})
        for (size_t i = 0; i < list->size(); ++i) {
            Json rest = *list;
            rest.erase(i);
            rows.push_back(buttons({{"Undo", [put, rest, adds, removes, added = list == &adds] { added ? put(rest, removes) : put(adds, rest); }}}, listed((*list)[i]), said));
        }
    const auto add = [put, adds, removes](const Json &v) {
        Json next = adds;
        if (std::find(next.begin(), next.end(), v) == next.end())
            next.push_back(v);
        put(next, removes);
    };
    rows.push_back(buttons({{"Add…", [key, label, add] {
                                 if (key == "genres")
                                     return pickGenre([add](const std::string &t) { add(t); });
                                 if (key == "labels")
                                     return pickNamed("Add Label", "labels", add);
                                 pickArtist([key, add](const Json &performer) {
                                     key == "credits" ? pickRole([add, performer](const std::string &role) { add(Json{{"performer", performer}, {"role", role}}); }) : add(performer);
                                 });
                             }},
                            {"Remove…", [label, left, put, adds, removes] {
                                 removeFromAll(label, left, [put, adds, removes](const Json &chosen) {
                                     Json next = removes;
                                     for (const Json &v : chosen)
                                         next.push_back(v);
                                     put(adds, next);
                                 });
                             }, !left.empty()}}));
}

// As the Server's call wants them: a known artist by the id only.
Json bare(const Json &v)
{
    const auto who = [](const Json &p) { return jstr(p, "id").empty() ? Json{{"name", jstr(p, "name")}} : Json{{"id", jstr(p, "id")}}; };
    if (!v.is_object())
        return v;
    return jget(v, "performer").is_object() ? Json{{"performer", who(jget(v, "performer"))}, {"role", jstr(v, "role")}} : who(v);
}

const std::vector<Option> kDiscMetadata = {{"Unchanged", ""}, {"Show", "display"}, {"Hide", "hide"}};
bool offersDiscMetadata(const std::string &kind) { return kind == "album" && jbool(prop("coreFeatures"), "displayDiscMetadata"); }

// Whether Roon's metadata or the files' is preferred, field by field.
void sourcePreferences(const std::string &kind, const std::vector<std::string> &oids)
{
    const Pending prefs = std::make_shared<Json>(Json::object());
    showForm("Sources", 440, 300, {}, [kind, prefs, n = oids.size()](FormDialog &d) {
        d.enableDefault(!prefs->empty());
        Rows_ rows = {note("Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files or from Roon, you can set that up here."),
                      head("Set preference for " + counted(int(n), kind))};
        for (const auto &[key, label] : kind == "album" ? std::vector(std::begin(kAlbumFields), std::end(kAlbumFields)) : std::vector(std::begin(kTrackFields), std::end(kTrackFields)))
            rows.push_back(choice(key, label, {{"Unchanged", ""}, {"Prefer Roon", "meta"}, {"Prefer File", "file"}}, jstr(*prefs, key), [prefs, &d, key = std::string(key)](const Json &v) {
                v == "" ? void(prefs->erase(key)) : void((*prefs)[key] = v);
                d.redo();
            }));
        if (offersDiscMetadata(kind))
            rows.push_back(choice("displayDiscMetadata", "Disc metadata", kDiscMetadata, jstr(*prefs, "displayDiscMetadata"), [prefs, &d](const Json &v) {
                v == "" ? void(prefs->erase("displayDiscMetadata")) : void((*prefs)["displayDiscMetadata"] = v);
                d.redo();
            }));
        return rows;
    }, [kind, oids, prefs](FormDialog &d) {
        d.button("Save", [kind, oids, prefs] {
            Json a = oidArgs(kind, oids);
            a["fields"] = Json::object();
            a["prefs"] = *prefs;
            call("editSave", a);
            return true;
        });
        d.cancelButton();
    });
}

constexpr const char *kFileDate = "_fileDate";   // among the changes: the import date is to come from the files

void metadataEditor(const std::string &kind, const std::vector<std::string> &oids)
{
    const bool multi = oids.size() > 1, many = oids.size() >= 1000;   // Roon: so many only get their sources chosen
    Pending pending = std::make_shared<Json>(Json::object());
    call("editLoad", oidArgs(kind, oids));
    const std::string what = kind == "work" ? "Composition" : kind == "album" ? "Album" : kind == "track" ? "Track" : kind == "composer" ? "Composer" : "Artist";
    showForm("Edit " + what + (multi ? "s" : ""), 520, 350, {"editInfo"}, [=](FormDialog &d) {
        const Json &info = prop("editInfo");
        d.enableDefault(!pending->empty());
        if (jbool(info, "failed"))
            return Rows_{note("Roon couldn't load this for editing.")};
        if (jbool(info, "loading") || jstr(info, "kind") != kind)
            return Rows_{note("Loading…")};
        Rows_ rows = {head(jstr(jget(info, "header"), "title"), jstr(jget(info, "header"), "performedBy"))};
        const auto put = [pending, &d](const std::string &key) {
            return [pending, &d, key](const Json &v) {
                (*pending)[key] = Json{{"pref", "edit"}, {"value", v}};
                d.redo();
            };
        };
        if (many) {
            rows.push_back(note("Set the preference for all of them: Roon's metadata or the file's."));
            const auto line = [&](const char *key, const char *label, const std::vector<Option> &options = {{"Unchanged", ""}, {"Prefer Roon", "meta"}, {"Prefer File", "file"}}) {
                rows.push_back(choice(key, label, options, jstr(*pending, key), [pending, &d, key](const Json &v) {
                    v == "" ? void(pending->erase(key)) : void((*pending)[key] = v);
                    d.redo();
                }));
            };
            if (kind == "album")
                for (const auto &[key, label] : kAlbumFields)
                    line(key, label);
            else
                for (const auto &[key, label] : kTrackFields)
                    line(key, label);
            if (offersDiscMetadata(kind))
                line("displayDiscMetadata", "Disc metadata", kDiscMetadata);
        } else if (multi) {
            // As the editor for one of them has it.
            static const std::vector<std::string> first = {"title", "performedBy", "mainPerformers", "version", "type", "trackNumber", "mediaNumber", "genres", "labels", "country", "productCode", "catalogNumber", "releaseDate", "originalReleaseDate",
                                                           "recordingStartDate", "recordingEndDate", "performanceLocation", "performanceStartDate", "performanceEndDate", "credits", "live", "pick", "explicit", "bootleg", "compilation"};
            std::vector<std::string> order;   // the known ones, then the rest
            for (const std::string &key : first)
                if (jget(info, "fields").contains(key))
                    order.push_back(key);
            for (const auto &[key, f] : jget(info, "fields").items())
                if (key != "hidden" && std::find(first.begin(), first.end(), key) == first.end())   // that is under Options
                    order.push_back(key);
            for (const std::string &key : order) {
                const Json &f = jget(jget(info, "fields"), key.c_str());
                if (jget(f, "values").is_array()) {
                    static const std::map<std::string, std::string> names = {{"genres", "Genres"}, {"labels", "Labels"}, {"credits", "Credits"}, {"mainPerformers", "Primary Artist Links"}, {"composers", "Composers"}};
                    if (const auto n = names.find(key); n != names.end())   // a kind that isn't known here must not be written
                        addListField(rows, key, n->second, jget(f, "values"), pending, d);
                    continue;
                }
                if (jget(f, "value").is_structured())
                    continue;
                const bool changed = pending->contains(key), mixed = !changed && jbool(f, "mixed");
                const Json now = changed ? jget((*pending)[key], "value") : jget(f, "value");
                const std::string label = key == "explicit" ? "Contains explicit lyrics" : jstr(f, "label").empty() ? fieldName(kind, key) : jstr(f, "label");
                const bool time = key == "importDate";   // see addField
                if (kind == "album" && key == "type") {
                    std::vector<Option> types = {{"Main", "Main"}, {"Single", "Single"}, {"EP", "ExtendedPlay"}, {"Soundtrack", "Soundtrack"}, {"Other", "Other"}};
                    if (mixed)
                        types.insert(types.begin(), {"They Differ", nullptr});
                    rows.push_back(choice(key, "Album type", types, now, [run = put(key)](const Json &v) {
                        if (v.is_string())
                            run(v);
                    }));
                    continue;
                }
                rows.push_back(jget(f, "value").is_boolean() || now.is_boolean() ? check(label, now.is_boolean() && now.get<bool>(), put(key))
                                                                                 : field(key, label, mixed ? "" : time ? base::replaceAll(shown(now), "T", " ") : shown(now), [time, run = put(key)](const std::string &t) { run(time ? base::replaceAll(base::trimmed(t), " ", "T") : base::trimmed(t)); }));
                rows.back().help = mixed ? "They differ." : changed ? "Changed." : "";
                if (key == "country")
                    addCountries(rows.back(), [run = put(key)](const std::string &t) { run(t); });
            }
        } else {
            for (const Json &k : asArray(jget(info, "order")))
                if (const Json &u = jget(info, jstr(k)); u.is_object() && k != "hidden")   // that is under Options
                    addField(rows, jstr(k), u, pending, d);
            if (kind == "album" && !asArray(jget(info, "discs")).empty()) {
                rows.push_back(head("Discs", jstr(info, "discStatus")));
                rows.push_back(buttons({{"Edit Discs…", [oids] { discList(oids[0]); }}}, "", jstr(info, "discText")));
            }
        }
        const Json &from = multi ? jget(info, "importDate") : jget(jget(info, "importDate"), "fileTimes");
        const auto known = [&from](const char *time) { return jget(from, time).is_boolean() ? jbool(from, time) : !jget(from, time).is_null(); };
        if (kind == "track" && !many && from.is_object()) {
            // Instead of a date of one's own: that of each file.
            const std::string now = jstr(*pending, kFileDate);
            const auto take = [pending, now, &d](const char *which) {
                return [pending, now, which, &d] {
                    now == which ? void(pending->erase(kFileDate)) : void((*pending)[kFileDate] = which);
                    pending->erase("importDate");
                    d.redo();
                };
            };
            rows.push_back(buttons({{"From Creation Date", take("creation"), known("fromCreation")}, {"From Modification Date", take("modification"), known("fromModification")}}, "",
                                   now.empty() ? "Takes the date from the files." : "Will be the " + now + " date of " + (oids.size() == 1 ? "the file." : "each file.")));
        }
        for (FormRow &r : rows)
            if (r.kind == FormRow::Kind::Text)   // the first change counts when it is typed, not when the field is left
                r.typing = [&d, was = r.text, some = !pending->empty()](const std::string &t) { d.enableDefault(some || t != was); };
        return rows;
    }, [=](FormDialog &d) {
        d.button("Save", [=] {
            Json a = oidArgs(kind, oids);
            if (const std::string from = jstr(*pending, kFileDate); !from.empty()) {
                a["importDate"] = from;
                pending->erase(kFileDate);
            }
            a["fields"] = many ? Json::object() : *pending;
            if (multi)
                for (const char *key : {"credits", "mainPerformers", "composers"})
                    if (Json &f = a["fields"]; f.contains(key))
                        for (const char *list : {"adds", "removes"})
                            for (Json &v : f[key][list])
                                if (std::string_view(key) != "composers")
                                    v = bare(v);
                                else if (jstr(v, "key").empty())
                                    v["key"] = jstr(v, "id");
            if (many)
                a["prefs"] = *pending;
            call("editSave", a);
            return true;
        });
        d.cancelButton();
        d.sideButton("Revert Edits…", [kind, oids] {
            revertEdits(kind, oids);
            return false;
        });
        if (multi && !many && (kind == "album" || kind == "track"))
            d.sideButton("Sources…", [kind, oids] {
                sourcePreferences(kind, oids);
                return false;
            });
        if (kind == "album" || kind == "track")
            d.sideButton("Options…", [kind, oids] {
                moreOptions(kind, oids);
                return false;
            });
        d.closed = [] { call("editClear"); };
        d.mayCancel = [pending, &d] {
            if (pending->empty())
                return true;
            ask("Do you want to save the changes you made?", "", {{"Save", [&d] { d.press(0); }}, {"Cancel"}, {"Don't Save", [pending, &d] {
                pending->clear();
                d.cancel();
            }}});
            return false;
        };
    });
}

// ---- one disc of a set

void identifyDisc(const std::string &album, int disc, int count);

void discEditor(const std::string &album, const Json &disc, int count)
{
    const int n = jint(disc, "mediaNumber");
    const auto unit = [&](const char *key) { return jget(disc, key).is_object() ? shown(jget(jget(disc, key), "value")) : shown(jget(disc, key)); };
    struct State {
        std::string title, year, art, upload = {};
        std::set<std::string> revert = {};
    };
    const std::string art = jstr(jget(disc, "artwork"), "preference");
    const State loaded{unit("title"), unit("releaseDate").substr(0, 4), art == "meta" || art == "file" || art == "edit" ? art : "base"};
    auto st = std::make_shared<State>(loaded);
    showForm(std::format("Disc {}", n), 440, 330, {}, [=](FormDialog &d) {
        const std::string link = jstr(disc, "memberAlbumTitle");
        Rows_ rows = {fact("Identified as", !jbool(disc, "identified") ? "Not identified" : link.empty() ? "An album in Roon" : link), buttons({{"Identify Disc…", [=] { identifyDisc(album, n, count); }}}),
                      field("title", "Disc title", st->title, [st](const std::string &t) { st->title = base::trimmed(t); }), field("year", "Release year", st->year, [st](const std::string &t) { st->year = base::trimmed(t); }),
                      choice("art", "Disc artwork", {{"Prefer Best", "base"}, {"Prefer Roon", "meta"}, {"Prefer File", "file"}, {"My Picture", "edit"}}, st->art, [st, &d](const Json &v) {
                          st->art = v.get<std::string>();
                          d.redo();
                      })};
        if (st->art == "edit" && !st->upload.empty())
            addPicture(rows, "file:" + st->upload, "", d);
        rows.push_back(buttons({{"Choose Picture…", [st, &d] {
                                     if (const std::string path = pictureFile(); !path.empty())
                                         st->upload = path, st->art = "edit";
                                     d.redo();
                                 }}}, "", st->art == "edit" ? macPath(st->upload) : ""));
        rows.push_back(head("Revert edits", jbool(disc, "identified") && !link.empty() ? "Reverting the title also removes the link to " + link + ", and the year and artwork that came from it." : ""));
        for (const char *key : {"Title", "Year", "Artwork"})
            rows.push_back(check(key, st->revert.contains(key), [st, key, &d](bool on) {
                on ? void(st->revert.insert(key)) : void(st->revert.erase(key));
                d.redo();
            }));
        return rows;
    }, [=](FormDialog &d) {
        d.button("Save", [=] {
            const auto edited = [](const std::string &v) { return Json{{"pref", "edit"}, {"value", v}}; };
            Json e{{"mediaNumber", n}};
            if (st->revert.contains("Title"))
                e["title"] = Json{{"pref", "meta"}}, e["link"] = "revert";
            else if (st->title != loaded.title)
                e["title"] = edited(st->title);
            if (st->revert.contains("Year"))
                e["releaseDate"] = Json{{"pref", "meta"}};
            else if (st->year != loaded.year)
                e["releaseDate"] = edited(st->year);
            if (st->revert.contains("Artwork"))
                e["artwork"] = Json{{"pref", "base"}};
            else if (!st->upload.empty())
                e["artwork"] = Json{{"pref", "edit"}, {"upload", Json{{"path", st->upload}}}};
            else if (st->art != loaded.art)
                e["artwork"] = Json{{"pref", st->art}};
            call("editSave", Json{{"kind", "album"}, {"oid", album}, {"fields", Json::object()}, {"discs", Json::array({e})}});
            return true;
        });
        d.cancelButton();
    });
}

// ---- identifying

std::string albumLine(const Json &a)
{
    return jstr(a, "title") + (jstr(a, "performedBy").empty() ? "" : " - " + jstr(a, "performedBy")) + (jint(a, "year") ? std::format(" ({})", jint(a, "year")) : "");
}

// Artist and Album to look for. What is typed is searched for with Return or the button.
void addSearch(Rows_ &rows, const Json &p, const std::string &method, const std::string &tags)
{
    const std::string artist = jstr(p, "artistHint"), album = jstr(p, "albumHint");
    const auto search = [method](const std::string &by, const std::string &title) { call(method, Json{{"album", title}, {"artist", by}}); };
    rows.push_back(field("artist", "Artist", artist, [=](const std::string &t) { search(base::trimmed(t), album); }));
    rows.push_back(field("album", "Album", album, [=](const std::string &t) { search(artist, base::trimmed(t)); }));
    rows.push_back(check("Use file tag info", jbool(p, "useFileTags"), [tags](bool on) { call(tags, Json{{"on", on}}); }));
    rows.push_back(buttons({{"Search", [=] { search(artist, album); }}}));
}

void identifyDisc(const std::string &album, int disc, int count)
{
    call("discIdentifyStart", Json{{"mediaNumber", disc}});
    showForm(std::format("Identify Disc {} of {}", disc, count), 480, 330, {"identify"}, [=](FormDialog &d) {
        const Json &p = prop("identify");
        if (jstr(p, "mode") != "disc" || jint(p, "mediaNumber") != disc)
            return Rows_{note("Loading…")};
        Rows_ rows = {note(jstr(p, "text") + "\nFills in this disc's title, year and artwork from the album you pick.")};
        addSearch(rows, p, "discIdentifySearch", "discIdentifyUseFileTags");
        const bool results = jbool(p, "showingResults");
        const std::string phase = jstr(p, results ? "searchPhase" : "phase");
        rows.push_back(head(results ? "Search results" : "Suggested from this disc's track layout"));
        if (results)
            rows.push_back(buttons({{"Back to Suggestions", [] { call("discIdentifyBack"); }}}));
        if (phase.empty() || phase == "Loading") {
            rows.push_back(note("Loading…"));
            return rows;
        }
        const std::string why = results ? jstr(p, "error") : phase == "Failed" ? "Couldn't look up suggestions." : jbool(p, "noSuggestions") ? "No albums match this disc's track layout." : "";
        if (!why.empty())
            rows.push_back(note(why));
        const auto choose = [album, disc, &d](const std::string &link, bool set) {
            Json e{{"mediaNumber", disc}, {"link", set ? "deny" : "identify"}};
            if (!set)
                e["memberAlbumId"] = link;
            call("editSave", Json{{"kind", "album"}, {"oid", album}, {"fields", Json::object()}, {"discs", Json::array({e})}});
            App::get().close(&d);
        };
        for (const Json &a : asArray(jget(p, results ? "results" : "suggestions"))) {
            const bool set = jbool(a, "isSet"), taken = jbool(a, "linkedElsewhere");
            rows.push_back(note(set ? jstr(jget(p, "album"), "title") : albumLine(a)));
            rows.push_back(buttons({{"Choose", [=] { choose(jstr(a, "linkId"), set); }, !taken}}, "",
                                   set ? std::format("This is the set you are editing. Choosing it leaves the disc as \"Disc {}\".", disc) : taken ? "Already linked to another disc in this set." : ""));
        }
        return rows;
    }, [](FormDialog &d) {
        d.cancelButton();
        d.closed = [] { call("identifyClear"); };
    });
}

// ---- which tracks are on which disc

void findMissing()
{
    const ListDialog l = listDialog("Find Missing Tracks", 540, 320, {{"", 46, [](const Json &r) { return jstr(r, "number"); }}, {"Title", 180, [](const Json &r) { return jstr(r, "title"); }},
                                                                      {"Artist", 120, [](const Json &r) { return jstr(r, "artist"); }}, {"Album", 130, [](const Json &r) { return jstr(r, "album"); }}}, true);
    const auto fill = [l] {
        const Json &f = jget(prop("albumizer"), "findMissing");
        l.note->set(jbool(f, "loading") ? "Searching…" : jbool(f, "failed") ? "Search could not be completed." : jstr(f, "countText").empty() ? "Search by file name, artist, album or title." : jstr(f, "countText"));
        l.table->rows.setList(asArray(jget(f, "results")));
        l.dialog->enableDefault(l.table->selected() > 0);
    };
    l.table->selectionChanged = [l] { l.dialog->enableDefault(l.table->selected() > 0); };
    const auto search = [l] {
        if (const std::string t = base::trimmed(l.filter->text()); !t.empty())
            call("albumizerFindMissing", Json{{"text", t}});
    };
    l.filter->entered = search;
    l.dialog->button("Add to Album", [l] {
        Json tracks = Json::array();
        for (int i : l.table->selection())
            tracks.push_back(jstr(l.table->rows.row(i), "track"));
        if (tracks.empty())
            return false;
        const auto add = [l, tracks](int disc) {
            Json a{{"tracks", tracks}};
            if (disc > 0)
                a["mediaNumber"] = disc;
            call("albumizerAddTracks", a);
            App::get().close(l.dialog);
        };
        Entries to = {{.text = "Keep Original Disc Numbers", .run = [add] { add(0); }}};
        for (const Json &d : asArray(jget(prop("albumizer"), "discs")))
            to.push_back({.text = std::format("Add to Disc {}", jint(d, "mediaNumber")), .run = [add, n = jint(d, "mediaNumber")] { add(n); }});
        to.push_back({.text = "Add to New Disc…", .run = [add] { askNumber("New Disc", "Disc number:", 0, add); }});
        popUpMenu(mouse(), to);
        return false;
    });
    l.dialog->cancelButton("Done");
    l.dialog->sideButton("Search", [search] {
        search();
        return false;
    });
    l.dialog->watch(std::set<std::string>{"albumizer"}, fill);
    l.dialog->layout();
    fill();
    l.dialog->focus(l.filter);
}

} // namespace

void identifyAlbum(const std::string &oid)
{
    struct State {
        std::string mode, chosen;
    };
    auto st = std::make_shared<State>();
    call("identifyStart", Json{{"oid", oid}});
    showForm("Identify Album", 560, 350, {"identify"}, [st, oid](FormDialog &d) {
        const Json &p = prop("identify");
        const std::string mode = jstr(p, "mode"), status = jstr(p, "status"), error = jstr(p, "error");
        if (mode.empty() || mode == "disc" || jstr(jget(p, "album"), "oid") != oid)
            return Rows_{note("Loading…")};
        if (st->mode != mode) {   // the next step starts at its top
            st->mode = mode;
            d.form->restart();
        }
        Rows_ rows;
        const Json list = asArray(jget(p, "list"));
        const bool matched = !asArray(jget(p, "sourceAlbumIds")).empty();
        const Action basic{"Use Basic File Information", [] { call("identifyRevertToTags"); }};
        const auto pick = [&] {
            for (const Json &a : list) {
                FormRow r = check(albumLine(a), st->chosen == jstr(a, "oid"), [st, &d, o = jstr(a, "oid")](bool) {
                    st->chosen = o;
                    d.redo();
                });
                r.radio = true;
                rows.push_back(std::move(r));
            }
            rows.push_back(buttons({{"Next", [st] { call("identifyChoose", Json{{"oid", st->chosen}}); }, !st->chosen.empty()}}));
        };
        if (mode == "autofind") {
            if (status == "InProgress" && list.empty() && error.empty())
                return Rows_{note("Automatically detecting your album…")};
            if (!error.empty())
                rows.push_back(note("Error while trying to detect your album: " + error));
            if (!list.empty()) {
                rows.push_back(head("Please check if your album is below", "If so, select it to continue."));
                pick();
            }
            std::vector<Action> other = {{"Search Manually", [album = jstr(p, "albumHint"), artist = jstr(p, "artistHint")] { call("identifySearch", Json{{"album", album}, {"artist", artist}}); }}};
            if (matched)
                other.push_back(basic);
            rows.push_back(head("Not there?"));
            rows.push_back(buttons(std::move(other)));
            return rows;
        }
        if (mode == "search") {
            rows.push_back(head("Manually search for your album", "Give us some clues to help find your album."));
            addSearch(rows, p, "identifySearch", "identifyUseFileTags");
            if (status == "InProgress" && jstr(p, "searchStatus") == "Good")
                rows.push_back(note("Searching…"));
            if (!error.empty())
                rows.push_back(note(error));
            if (!list.empty()) {
                rows.push_back(head("Results"));
                pick();
            }
            std::vector<Action> other;
            if (jbool(p, "hasAutoFind"))
                other.push_back({"Back", [] { call("identifyBack"); }});
            if (matched)
                other.push_back(basic);
            if (!other.empty())
                rows.push_back(buttons(std::move(other)));
            return rows;
        }
        const Json editions = asArray(jget(p, "editions"));
        if (editions.empty())
            return Rows_{note(status == "InProgress" ? "Loading…" : error.empty() ? "No results found." : error), buttons({{"Back", [] { call("identifyBack"); }}})};
        const int n = int(editions.size()), at = std::clamp(jint(p, "selected"), 0, n - 1);
        const Json &e = editions[size_t(at)];
        std::string about = jstr(e, "performedBy");
        for (const char *key : {"releaseDate", "labels", "format"})
            if (const std::string t = shown(jget(e, key)); !t.empty())
                about += (about.empty() ? "" : ", ") + t;
        rows.push_back(head(jstr(e, "releaseTitle").empty() ? jstr(p, "header") : jstr(e, "releaseTitle"), about));
        if (n > 1)
            rows.push_back(buttons({{"Previous Edition", [at] { call("identifyEdition", Json{{"index", at - 1}}); }, at > 0}, {"Next Edition", [at] { call("identifyEdition", Json{{"index", at + 1}}); }, at + 1 < n}}, "",
                                   std::format("{} of {}", at + 1, n)));
        rows.push_back(head("Let's make sure everything is in order", "Match your files with the correct metadata track."));
        const Json lines = asArray(jget(p, "rows"));
        for (int i = 0; i < int(lines.size()); ++i) {
            const Json &r = lines[size_t(i)], &track = jget(r, "track"), file = jget(r, "file"), edit = jget(r, "editable");
            const Json &from = track.is_object() ? track : edit;
            const auto numbered = [&](const char *key) { return shown(jget(from, key)).empty() ? std::string("?") : shown(jget(from, key)); };
            FormRow row = fact(numbered("mediaNumber") + "-" + numbered("trackNumber") + " " + (jstr(from, "title").empty() ? "Untitled" : jstr(from, "title")),
                               file.is_object() ? jstr(file, "filename") + "  " + clock(jdouble(file, "length")) : "No matching file.");
            if (jbool(r, "badLength"))
                row.help = "The length doesn't match.";
            row.more = [=, own = !track.is_object(), last = int(lines.size()) - 1] {
                const auto move = [i](int by) { return [i, by] { call("identifyMoveFile", Json{{"from", i}, {"to", i + by}}); }; };
                Entries menu = {{.text = "Move File Up", .run = move(-1), .enabled = file.is_object() && i > 0}, {.text = "Move File Down", .run = move(1), .enabled = file.is_object() && i < last}};
                if (own)
                    menu.push_back({.text = "Edit Row…", .run = [i, edit] {
                                        auto v = std::make_shared<std::array<std::string, 3>>(std::array{shown(jget(edit, "mediaNumber")), shown(jget(edit, "trackNumber")), jstr(edit, "title")});
                                        showForm("Edit Row", 360, 140, {}, [v](FormDialog &) {
                                            const auto line = [v](const char *label, size_t k) { return field(label, label, (*v)[k], [v, k](const std::string &t) { (*v)[k] = base::trimmed(t); }); };
                                            return Rows_{line("Disc", 0), line("Track", 1), line("Title", 2)};
                                        }, [i, v](FormDialog &f) {
                                            f.button("OK", [i, v] {
                                                Json a{{"row", i}, {"title", (*v)[2]}};
                                                if (const auto x = base::parseInt32((*v)[0]))
                                                    a["mediaNumber"] = *x;
                                                if (const auto x = base::parseInt32((*v)[1]))
                                                    a["trackNumber"] = *x;
                                                call("identifyEditRow", a);
                                                return true;
                                            });
                                            f.cancelButton();
                                        });
                                    }});
                if (file.is_object())
                    menu.push_back({.text = "File Information…", .run = [file] { ask(jstr(file, "filename"), jstr(file, "path"), {{"OK"}}, false); }});
                if (!asArray(jget(file, "fileTags")).empty())
                    menu.push_back({.text = "File Tags…", .run = [file] { fileTags(file); }});
                return menu;
            };
            rows.push_back(std::move(row));
        }
        rows.push_back(buttons({{"Add Row", [] { call("identifyAddRow"); }}}, "", "If you have files on the right side that don't match with anything on the left side, adding a row can help you fix up the album."));
        for (const std::string &t : {jstr(p, "mismatchText"), error})
            if (!t.empty())
                rows.push_back(note(t));
        rows.push_back(buttons({{jbool(p, "saving") ? "Saving…" : "Save", [] { call("identifySave"); }, !jbool(p, "saving")}, {"None of These Look Right", [] { call("identifyBack"); }}}));
        return rows;
    }, [](FormDialog &d) {
        d.cancelButton("Close");
        d.closed = [] { call("identifyClear"); };
    });
}

void groupTracks(const Json &start)
{
    call("albumizerStart", start);
    auto d = std::make_unique<Dialog>("Edit Track Grouping", 610, 370);
    Dialog *raw = d.get();
    auto *note = raw->add<Paragraph>("Loading…");
    auto *discs = raw->add<Table>(std::vector<Column>{{"Disc", 130, [](const Json &r) { return jstr(r, "title"); }}, {"Tracks", 46, [](const Json &r) { return std::to_string(jint(r, "trackCount")); }, {}, teFlushRight}});
    auto *tracks = raw->add<Table>(std::vector<Column>{{"No.", 40, [](const Json &r) { return std::to_string(jint(r, "trackNumber")); }, {}, teFlushRight},
                                                       {"Title", 160, [](const Json &r) { return jstr(r, "title") + (jbool(r, "duplicate") ? " (duplicate)" : ""); }},
                                                       {"Artist", 82, [](const Json &r) { return jstr(r, "artist"); }}, {"Time", 58, [](const Json &r) { return jstr(r, "duration"); }, {}, teFlushRight}});
    discs->bold = [](const Json &r) { return jint(r, "mediaNumber") == jint(prop("albumizer"), "currentDisc"); };
    // Questions of the Core are asked once each.
    auto asked = std::make_shared<std::string>();
    const auto fill = [=] {
        const Json &p = prop("albumizer");
        const Json all = asArray(jget(p, "discs"));
        const int current = jint(p, "currentDisc");
        note->set(jbool(p, "failed") ? "Roon couldn't read these tracks." : jbool(p, "loading") || p.empty() ? "Loading…" : jstr(p, "summary") + (jstr(p, "warning").empty() ? "" : "\n" + jstr(p, "warning")));
        discs->rows.setList(all);
        for (const Json &x : all)
            if (jint(x, "mediaNumber") == current)
                tracks->rows.setList(asArray(jget(x, "tracks")));
        raw->enableDefault(!all.empty() && !jbool(p, "saving"));
        raw->enable("Revert…", jbool(p, "isEdited"));
        raw->layout();
        const auto back = [current] { call("albumizerSelectDisc", Json{{"disc", current}}); };
        const Json &fix = jget(p, "confirmFixDuplicates"), &sure = jget(p, "confirmSave");
        const std::string now = fix.is_object() ? "fix" : sure.is_object() ? "save" : "";
        if (now == *asked)
            return;
        *asked = now;
        if (now == "fix")
            ask(jstr(fix, "text"), jstr(fix, "text2"), {{capitals(jstr(fix, "organize")), [] { call("albumizerOrganize"); }}, {jstr(fix, "skip"), back}});
        else if (now == "save")
            ask(jstr(sure, "title"), jstr(sure, "text"), {{"Save", [] { call("albumizerSave", Json{{"confirmDuplicates", true}}); }}, {"Cancel", back}});
    };
    discs->open = [discs](int i, bool) { call("albumizerSelectDisc", Json{{"disc", jint(discs->rows.row(i), "mediaNumber")}}); };
    discs->selectionChanged = [discs] {
        if (const auto at = discs->selection(); at.size() == 1)
            if (const int n = jint(discs->rows.row(at[0]), "mediaNumber"); n != jint(prop("albumizer"), "currentDisc"))
                call("albumizerSelectDisc", Json{{"disc", n}});
    };
    const auto discMenu = [discs] {
        const Json &p = prop("albumizer");
        const auto at = discs->selection();
        const int count = discs->rows.count(), first = at.empty() ? -1 : at[0], media = at.empty() ? 0 : jint(discs->rows.row(first), "mediaNumber");
        Json chosen = Json::array();
        for (int i : at)
            chosen.push_back(jint(discs->rows.row(i), "mediaNumber"));
        const auto move = [first](int by) { return [first, by] { call("albumizerMoveDisc", Json{{"from", first}, {"to", first + by}}); }; };
        Entries into;
        for (const Json &t : asArray(jget(p, "discs"))) {
            Json from = Json::array();
            int moved = 0;
            for (int i : at)
                if (const Json &x = discs->rows.row(i); jint(x, "mediaNumber") != jint(t, "mediaNumber")) {
                    from.push_back(jint(x, "mediaNumber"));
                    moved += jint(x, "trackCount");
                }
            if (!from.empty())
                into.push_back({.text = "Merge " + counted(moved, "track") + " into " + jstr(t, "title"), .run = [from, to = jint(t, "mediaNumber")] { call("albumizerMergeDiscs", Json{{"discs", from}, {"to", to}}); }});
        }
        Entries out = {{.text = "Move Disc Up", .run = move(-1), .enabled = at.size() == 1 && first > 0}, {.text = "Move Disc Down", .run = move(1), .enabled = at.size() == 1 && first + 1 < count},
                       {.text = "Set Disc Number…", .run = [media] { askNumber("Disc Number", "Number:", media, [media](int n) { call("albumizerSetDisc", Json{{"disc", media}, {"mediaNumber", n}}); }); }, .enabled = at.size() == 1},
                       {.text = at.size() > 1 ? "Remove Discs…" : "Remove Disc…", .run = [chosen] {
                            ask("Remove " + counted(int(chosen.size()), "disc") + " from this album?", "", {{"Cancel"}, {"Remove", [chosen] { call("albumizerRemoveDiscs", Json{{"discs", chosen}}); }}});
                        }, .enabled = !at.empty()}, line()};
        if (count > 1 && !at.empty()) {
            out.insert(out.end(), into.begin(), into.end());
            out.push_back(line());
        }
        out.push_back({.text = "Re-number Discs", .run = [] { call("albumizerRenumberDiscs"); }, .enabled = jbool(p, "canRenumberDiscs")});
        out.push_back({.text = "Sort Discs", .run = [] { call("albumizerSortDiscs"); }, .enabled = jbool(p, "canSortDiscs")});
        out.push_back({.text = "Organize Discs", .run = [] { call("albumizerOrganize"); }});
        return out;
    };
    const auto trackMenu = [tracks] {
        const Json &p = prop("albumizer");
        const int disc = jint(p, "currentDisc"), count = tracks->rows.count();
        Json now = Json::object();
        for (const Json &x : asArray(jget(p, "discs")))
            if (jint(x, "mediaNumber") == disc)
                now = x;
        const auto at = tracks->selection();
        const bool one = at.size() == 1;
        const int first = at.empty() ? -1 : at[0];
        const Json row = at.empty() ? Json::object() : tracks->rows.row(first);
        Json chosen = Json::array();
        for (int i : at)
            chosen.push_back(jstr(tracks->rows.row(i), "oid"));
        const auto move = [disc, first](int by) { return [disc, first, by] { call("albumizerMoveTrack", Json{{"disc", disc}, {"from", first}, {"to", first + by}}); }; };
        const auto to = [chosen](int n) { call("albumizerMoveTracks", Json{{"tracks", chosen}, {"to", n}}); };
        const auto set = [oid = jstr(row, "oid")](const char *key) { return [oid, key](int n) { call("albumizerSetTrack", Json{{"track", oid}, {key, n}}); }; };
        Entries out = {{.text = "Move Track Up", .run = move(-1), .enabled = one && first > 0}, {.text = "Move Track Down", .run = move(1), .enabled = one && first + 1 < count},
                       {.text = "Set Track Number…", .run = [row, set] { askNumber("Track Number", "Number:", jint(row, "trackNumber"), set("trackNumber")); }, .enabled = one}, line()};
        for (const Json &x : asArray(jget(p, "discs")))
            if (const int n = jint(x, "mediaNumber"); n != disc)
                out.push_back({.text = std::format("Move to Disc {}", n), .run = [to, n] { to(n); }, .enabled = !at.empty()});
        out.push_back({.text = "Move to New Disc…", .run = [to] { askNumber("New Disc", "Disc number:", 0, to); }, .enabled = !at.empty()});
        out.push_back({.text = at.size() > 1 ? "Remove Tracks…" : "Remove Track…", .run = [chosen] {
                           ask("Remove " + counted(int(chosen.size()), "track") + " from this album?", "", {{"Cancel"}, {"Remove", [chosen] { call("albumizerRemoveTracks", Json{{"tracks", chosen}}); }}});
                       }, .enabled = !at.empty()});
        out.push_back({.text = "File Information…", .run = [row] {
                           ask(jstr(row, "title"), std::format("Disc {}, track {}\n{}\n{}", jint(row, "fileMediaNumber"), jint(row, "fileTrackNumber"), jstr(row, "album"), jstr(row, "path")), {{"OK"}}, false);
                       }, .enabled = one});
        out.push_back({.text = "File Tags…", .run = [row] { fileTags(row); }, .enabled = one && !asArray(jget(row, "fileTags")).empty()});
        out.push_back(line());
        out.push_back({.text = "Re-number Tracks", .run = [disc] { call("albumizerRenumberTracks", Json{{"disc", disc}}); }, .enabled = jbool(now, "canRenumberTracks")});
        out.push_back({.text = "Sort Tracks", .run = [disc] { call("albumizerSortTracks", Json{{"disc", disc}}); }, .enabled = jbool(now, "canSortTracks")});
        return out;
    };
    discs->menu = [discMenu](Point at) { contextualMenu(at, discMenu()); };
    tracks->menu = [trackMenu](Point at) { contextualMenu(at, trackMenu()); };
    raw->button(jstr(prop("albumizer"), "saveLabel").empty() ? "Save" : jstr(prop("albumizer"), "saveLabel"), [] {
        const Json &w = jget(prop("albumizer"), "renumberWarning");
        const auto save = [] { call("albumizerSave"); };
        if (w.is_object())
            ask(jstr(w, "title"), base::replaceAll(jstr(w, "text"), "Re-number and save", "Re-number and Save"), {{"Re-number and Save", [] { call("albumizerSave", Json{{"renumber", true}}); }}, {"Save", save}, {"Cancel"}});
        else
            save();
        return false;
    });
    raw->cancelButton("Close", [] { call("albumizerClear"); });
    const auto menuButton = [raw](const char *title, auto entries) {
        raw->sideButton(title, [entries] {
            popUpMenu(mouse(), entries());
            return false;
        });
    };
    menuButton("Discs", discMenu);
    menuButton("Tracks", trackMenu);
    raw->sideButton("Find Missing…", [] {
        findMissing();
        return false;
    });
    raw->sideButton("Revert…", [] {
        ask("Revert all changes made here?", "", {{"Cancel"}, {"Revert", [] { call("albumizerRevert"); }}});
        return false;
    });
    raw->framed = {discs, tracks};
    raw->arrange = [=](Rect r) {
        const int h = note->fit(widthOf(r));
        note->place(box(r.left, r.top, widthOf(r), h));
        const short top = short(r.top + h + 8);
        discs->place(rect(r.left, top, r.left + 196, r.bottom));
        tracks->place(rect(r.left + 206, top, r.right, r.bottom));
    };
    raw->watch(std::set<std::string>{"albumizer"}, fill);
    App::get().show(std::move(d));
    fill();
    raw->focus(tracks);
}

// ---- genres, stations, playlists, tags, plays

namespace {

void genreEditor(const std::string &oid)
{
    struct State {
        bool begun = false, parentMine = false, textMine = false;
        std::string parent, parentName, text;
        Json edit() const { return Json{{"parentCustom", parentMine}, {"parentOid", parent}, {"descriptionCustom", textMine}, {"description", text}}; }
        Json before;
    };
    auto st = std::make_shared<State>();
    call("loadGenreEdit", Json{{"oid", oid}});
    showForm("Edit Genre", 460, 280, {"genreEdit"}, [st](FormDialog &d) {
        const Json &g = prop("genreEdit");
        const bool there = g.contains("parentCustom") && !jbool(g, "loading") && !jbool(g, "failed");
        d.enableDefault(false);
        if (!there)
            return Rows_{note(jbool(g, "failed") ? "Roon didn't send the editor for this genre." : "Loading…")};
        if (!std::exchange(st->begun, true)) {
            st->parentMine = jbool(g, "parentCustom");
            st->parent = jstr(g, "parentEditOid") == "0" ? "" : jstr(g, "parentEditOid");
            st->parentName = jstr(g, "parentEdit");
            st->textMine = jbool(g, "descriptionCustom");
            st->text = jstr(g, "descriptionEdit");
            st->before = st->edit();
        }
        d.enableDefault(st->edit() != st->before);
        const auto source = [&](const char *id, bool State::*mine) {
            return choice(id, "Use", {{"Prefer Roon", false}, {"My Edit", true}}, (*st).*mine, [st, mine, &d](const Json &v) {
                (*st).*mine = v.get<bool>();
                d.redo();
            });
        };
        const std::string parent = st->parentMine ? st->parentName : jstr(g, "parentMeta");
        Rows_ rows = {head(jstr(g, "name")), source("parent", &State::parentMine), fact("Parent genre", parent.empty() ? "Top-level genre" : parent)};
        if (st->parentMine)
            rows.push_back(buttons({{"Choose Genre…", [st, &d, name = jstr(g, "name")] {
                                         pickParentGenre(name, [st, &d](const std::string &o, const std::string &n) {
                                             st->parent = o;
                                             st->parentName = n;
                                             d.redo();
                                         });
                                     }}}));
        rows.push_back(head("Description"));
        rows.push_back(source("text", &State::textMine));
        if (st->textMine)
            rows.push_back(buttons({{"Edit Text…", [st, &d] {
                                         askLongText("Description", st->text, "OK", [st, &d, alive = d.life()](const std::string &t) {
                                             if (!alive)
                                                 return;
                                             st->text = t;
                                             d.redo();
                                         });
                                     }}}, "", st->text.empty() ? "No value" : st->text));
        else
            rows.push_back(note(jstr(g, "descriptionMeta").empty() ? "No value" : jstr(g, "descriptionMeta")));
        return rows;
    }, [st](FormDialog &d) {
        d.button("Save", [st] {
            call("saveGenreEdit", st->edit());
            return true;
        });
        d.cancelButton();
        d.sideButton("Copy Description", [st] {
            copyText(st->textMine ? st->text : jstr(prop("genreEdit"), "descriptionMeta"));
            return false;
        });
    });
}

// `key` empty: the one the backend made for an address (addStation).
void stationEditor(const std::string &key)
{
    if (!key.empty())
        call("liveRadioStationEdit", Json{{"key", key}});
    struct Draft {
        Json was, changed = Json::object();
        bool sent = false;
        Json now(const char *what) const { return changed.contains(what) ? changed[what] : jget(was, what); }
    };
    auto st = std::make_shared<Draft>();
    showForm(key.empty() ? "Add Station" : "Edit Station", 460, 330, {"liveRadio"}, [st](FormDialog &d) {
        const Json &radio = prop("liveRadio"), &edit = jget(radio, "stationEdit");
        const std::string why = jstr(jget(edit, "error"), "text"), missing = jstr(jget(radio, "addError"), "text");
        if (!edit.is_object() || edit.empty()) {
            d.enableDefault(false);
            return Rows_{note(missing.empty() ? "Looking for the station…" : missing)};
        }
        if (st->was.is_null() || jstr(st->was, "key") != jstr(edit, "key"))
            st->was = edit;
        if (st->sent && jbool(edit, "saved"))
            base::Loop::instance().invokeLater([&d] { App::get().close(&d); }, d.life());
        if (!why.empty())
            st->sent = false;
        d.enableDefault(!jbool(edit, "saving"));
        Rows_ rows;
        if (!why.empty())
            rows.push_back(note(why));
        const auto reset = [st, &d](const std::string &name) {
            return [st, name, &d] {
                return Entries{{.text = "Reset", .run = [st, name, &d] {
                                    st->changed.erase(name);
                                    d.redo();
                                }}};
            };
        };
        for (const auto &[label, name] : {std::pair{"Name", "name"}, {"Description", "description"}, {"Website", "website"}, {"Broadcast location", "location"}, {"Frequency", "frequency"}, {"Band", "band"}}) {
            const Json now = st->now(name);
            FormRow r = field(name, label, now.is_string() ? now.get<std::string>() : "", [st, name = name, &d](const std::string &t) {
                st->changed[name] = base::trimmed(t);
                d.redo();
            });
            if (st->changed.contains(name) && st->changed[name] != jget(st->was, name))
                r.more = reset(name);
            if (std::string_view(name) == "description") {   // of many lines
                r = buttons({{"Edit Text…", [st, &d, text = r.text] {
                                  askLongText("Description", text, "OK", [st, &d, alive = d.life()](const std::string &t) {
                                      if (!alive)
                                          return;
                                      st->changed["description"] = base::trimmed(t);
                                      d.redo();
                                  });
                              }}}, label, r.text);
                if (st->changed.contains(name))
                    r.more = reset(name);
            }
            rows.push_back(std::move(r));
        }
        const auto list = [&](const char *key, const char *title, const char *one) {
            const Json all = asArray(st->now(key));
            rows.push_back(head(title));
            const auto put = [st, key, &d](Json next) {
                st->changed[key] = std::move(next);
                d.redo();
            };
            for (size_t i = 0; i < all.size(); ++i)
                rows.push_back(field(key + std::to_string(i), std::to_string(i + 1), all[i].is_string() ? all[i].get<std::string>() : "", [put, all, i](const std::string &t) {
                    Json next = all;
                    base::trimmed(t).empty() ? void(next.erase(i)) : void(next[i] = base::trimmed(t));
                    put(std::move(next));
                }));
            rows.push_back(buttons({{"Add…", [put, all, one] {
                                         askText("Edit Station", one, "", "Add", [put, all](const std::string &t) {
                                             Json next = all;
                                             next.push_back(base::trimmed(t));
                                             put(std::move(next));
                                         });
                                     }}}));
            if (st->changed.contains(key))
                rows.back().actions.push_back({"Reset", [st, key = std::string(key), &d] {
                                                   st->changed.erase(key);
                                                   d.redo();
                                               }});
        };
        list("languages", "Languages", "Language:");
        list("urls", "Stream URLs", "Stream URL:");
        const bool gone = st->changed.contains("removeImage");
        if (const std::string image = st->changed.contains("image") ? "file:" + jstr(st->changed, "image") : jstr(st->was, "image"); !gone && !image.empty())
            addPicture(rows, image, "", d);
        rows.push_back(head("Image", gone ? "It will be removed." : st->changed.contains("image") ? macPath(jstr(st->changed, "image")) : ""));
        rows.push_back(buttons({{"Choose Image…", [st, &d] {
                                     if (const std::string path = pictureFile(); !path.empty()) {
                                         st->changed.erase("removeImage");
                                         st->changed["image"] = path;
                                         d.redo();
                                     }
                                 }}, {"Remove Image", [st, &d] {
                                     st->changed.erase("image");
                                     st->changed["removeImage"] = true;
                                     d.redo();
                                 }, !gone && !jstr(st->was, "image").empty()}}));
        return rows;
    }, [st, key](FormDialog &d) {
        d.button(key.empty() ? "Add Station" : "Save", [st, key] {
            if (st->changed.empty() && !key.empty())
                return true;
            Json a = st->changed;
            a["key"] = jstr(st->was, "key");
            st->sent = true;
            call("liveRadioStationSave", a);
            return false;   // closes when Roon has it, or says why not
        });
        d.cancelButton();
        d.closed = [] {
            call("liveRadioStationClose");
            call("liveRadioAddErrorClear");
        };
    });
}

std::vector<Option> owners()
{
    std::vector<Option> out = {{"Shared (all profiles)", ""}};
    for (const Json &p : asArray(prop("profiles")))
        out.push_back({jstr(p, "name"), jstr(p, "oid").empty() ? jstr(p, "id") : jstr(p, "oid")});
    return out;
}
Json playlistRow(const std::string &oid)
{
    for (const char *id : {"playlists", "railPlaylists"})
        if (const Model *m = Backend::get().model(id))
            for (int i = 0; i < m->count(); ++i)
                if (const Json r = m->get(i); jstr(r, "oid") == oid)
                    return r;
    return Json::object();
}

// The oid of the profile a tag belongs to, "" for a shared one.
Json tagOwner(const std::string &oid)
{
    for (const Json &t : asArray(prop("tags")))
        if (jstr(t, "oid") == oid)
            for (const Json &p : asArray(prop("profiles")))
                if (!jstr(t, "profile").empty() && jstr(p, "id") == jstr(t, "profile"))
                    return jget(p, "oid");
    return jstr(prop("tagInfo"), "oid") == oid && jbool(prop("tagInfo"), "shared") ? Json("") : Json();
}

std::vector<Option> playlistPlaces()
{
    std::vector<Option> places = {{"Top level", ""}};
    for (const Json &f : asArray(prop("playlistFolders")))
        if (jbool(f, "custom") || jbool(f, "isRoonFolder"))
            places.push_back({jstr(f, "name"), jstr(f, "id")});
    return places;
}

} // namespace

void copyPlaylists(const std::vector<std::string> &oids)
{
    auto folder = std::make_shared<std::string>();
    showForm("Copy " + std::to_string(oids.size()) + " Playlists", 380, 90, {"playlistFolders"}, [folder](FormDialog &d) {
        return Rows_{choice("folder", "Copy to", playlistPlaces(), *folder, [folder, &d](const Json &v) {
            *folder = v.is_string() ? v.get<std::string>() : std::string();
            d.redo();
        })};
    }, [oids, folder](FormDialog &d) {
        d.button("Copy", [=] {
            for (const std::string &oid : oids)
                call("copyPlaylistToFolder", Json{{"oid", oid}, {"name", jstr(playlistRow(oid), "title") + " (copy)"}, {"folder", *folder}});
            return true;
        });
        d.cancelButton();
    });
}

void copyToFolder(const std::string &oid, const std::string &title)
{
    auto name = std::make_shared<std::string>(title), folder = std::make_shared<std::string>();
    showForm("Copy Playlist", 400, 110, {"playlistFolders"}, [name, folder](FormDialog &d) {
        return Rows_{field("name", "Name", *name, [name](const std::string &t) { *name = base::trimmed(t); }),
                     choice("folder", "Copy to", playlistPlaces(), *folder, [folder, &d](const Json &v) {
                         *folder = v.is_string() ? v.get<std::string>() : std::string();
                         d.redo();
                     })};
    }, [oid, title, name, folder](FormDialog &d) {
        d.button("Copy", [=] {
            call("copyPlaylistToFolder", Json{{"oid", oid}, {"name", name->empty() ? title : *name}, {"folder", *folder}});
            return true;
        });
        d.cancelButton();
    });
}

void askPlaylist(const std::string &title, const std::string &button, const std::string &called, const std::string &in, std::function<void(const std::string &, const std::string &)> done)
{
    auto name = std::make_shared<std::string>(called), folder = std::make_shared<std::string>(in);
    showForm(title, 400, 110, {"playlistFolders"}, [name, folder](FormDialog &d) {
        Rows_ rows{needed(field("name", "Name", *name, [name](const std::string &t) { *name = base::trimmed(t); }), d)};
        if (const auto places = playlistPlaces(); places.size() > 1)
            rows.push_back(choice("folder", "In", places, *folder, [folder, &d](const Json &v) {
                *folder = v.is_string() ? v.get<std::string>() : std::string();
                d.redo();
            }));
        return rows;
    }, [=](FormDialog &d) {
        d.button(button, [=] {
            if (name->empty())
                return false;
            done(*name, *folder);
            return true;
        });
        d.cancelButton();
    });
}

void movePlaylists(const std::vector<std::string> &oids)
{
    auto folder = std::make_shared<std::string>();
    showForm(oids.size() == 1 ? "Move Playlist" : "Move " + std::to_string(oids.size()) + " Playlists", 380, 90, {"playlistFolders"}, [folder](FormDialog &d) {
        return Rows_{choice("folder", "Move to", playlistPlaces(), *folder, [folder, &d](const Json &v) {
            *folder = v.is_string() ? v.get<std::string>() : std::string();
            d.redo();
        })};
    }, [oids, folder](FormDialog &d) {
        d.button("Move", [=] {
            for (const std::string &oid : oids)
                call("movePlaylist", Json{{"oid", oid}, {"folderId", *folder}});
            return true;
        });
        d.cancelButton();
    });
}

namespace {

void playlistEditor(const std::string &oid, const Json &hint)
{
    call("playlistExtras", Json{{"oid", oid}});
    showForm("Edit Playlist", 440, 230, {"playlistExtras", "playlistInfo", "playlistFolders", "profiles"}, [oid, hint](FormDialog &d) {
        const Json &extras = prop("playlistExtras"), &info = prop("playlistInfo");
        const Json row = playlistRow(oid);
        const std::string title = jstr(info, "oid") == oid && !jstr(info, "title").empty() ? jstr(info, "title") : jstr(hint, "title");
        if (jbool(extras, "readOnly"))
            return Rows_{head(title, jstr(extras, "readOnlyNote")), buttons({{"Save a Local Copy", [oid, &d] {
                                                                                  call("clonePlaylistToLocal", Json{{"oid", oid}});
                                                                                  App::get().close(&d);
                                                                              }}})};
        Rows_ rows = {field("name", "Name", title, [oid](const std::string &t) {
                          if (!base::trimmed(t).empty())
                              call("renamePlaylist", Json{{"oid", oid}, {"name", base::trimmed(t)}});
                      }),
                      choice("owner", "Owner", owners(), row.empty() ? Json() : Json(jstr(row, "owner")), [oid](const Json &v) { call("setPlaylistOwner", Json{{"oid", oid}, {"profileOid", v}}); })};
        std::vector<Option> folders = {{"Top level", ""}};
        for (const Json &f : asArray(prop("playlistFolders")))
            if (jbool(f, "custom") || jbool(f, "isRoonFolder"))
                folders.push_back({jstr(f, "name"), jstr(f, "id")});
        rows.push_back(choice("folder", "Folder", folders, Json(jstr(row, "folderId")), [oid](const Json &v) { call("movePlaylist", Json{{"oid", oid}, {"folderId", v}}); }));
        if (jbool(extras, "supportsCover")) {
            std::vector<Action> actions = {{"Choose Picture…", [oid] {
                                                if (const std::string path = pictureFile(); !path.empty())
                                                    call("playlistCover", Json{{"oid", oid}, {"path", path}});
                                            }}};
            if (jbool(extras, "hasCustomCover"))
                actions.push_back({"Remove Picture", [oid] { call("playlistCover", Json{{"oid", oid}, {"remove", true}}); }});
            rows.push_back(buttons(std::move(actions), "Picture", jstr(extras, "coverError")));
        }
        rows.push_back(buttons({{"Copy to Folder…", [oid, title] { copyToFolder(oid, title); }}}));
        return rows;
    });
}

void tagEditor(const std::string &oid, const Json &hint)
{
    showForm("Edit Tag", 420, 120, {"tagInfo", "tags", "profiles"}, [oid, hint](FormDialog &) {
        const Json &info = prop("tagInfo");
        const bool here = jstr(info, "oid") == oid;
        return Rows_{field("name", "Name", here && !jstr(info, "name").empty() ? jstr(info, "name") : jstr(hint, "title"), [oid](const std::string &t) {
                         if (!base::trimmed(t).empty())
                             call("renameTag", Json{{"oid", oid}, {"name", base::trimmed(t)}});
                     }),
                     choice("owner", "Owner", owners(), tagOwner(oid), [oid](const Json &v) { call("setTagOwner", Json{{"oid", oid}, {"profileOid", v}}); })};
    });
}

} // namespace

bool canEdit(const std::string &kind)
{
    static const std::set<std::string> kinds = {"album", "track", "queue", "artist", "composer", "work", "playlist", "tag", "genre", "station"};
    return kinds.contains(kind);
}

void addStation()
{
    const auto url = std::make_shared<std::string>();
    showForm("Add Station", 420, 130, {}, [url](FormDialog &d) {
        return Rows_{note("Enter the URL of any internet radio stream in MP3, AAC, or FLAC format. You can also enter links to TuneIn stations."),
                     needed(field("url", "URL", *url, [url](const std::string &t) { *url = t; }), d)};
    }, [url](FormDialog &d) {
        d.button("Continue", [url] {
            if (base::trimmed(*url).empty())
                return false;
            call("liveRadioStationAdd", Json{{"url", base::trimmed(*url)}});
            stationEditor("");
            return true;
        });
        d.cancelButton();
    });
}

void editItems(const std::string &kind, const std::vector<std::string> &oids, const Json &hint)
{
    if (kind == "station")
        stationEditor(jstr(hint, "stationKey"));
    else if (oids.empty())
        SysBeep(1);
    else if (kind == "genre")
        genreEditor(oids[0]);
    else if (kind == "playlist")
        playlistEditor(oids[0], hint);
    else if (kind == "tag")
        tagEditor(oids[0], hint);
    else
        metadataEditor(kind == "queue" ? "track" : kind, oids);
}

void editPlays(const Json &which, int n)
{
    auto to = std::make_shared<Json>();
    showForm("Edit History", 420, 150, {"profiles"}, [n, to](FormDialog &d) {
        std::vector<Option> profiles = owners();
        profiles.erase(profiles.begin());
        d.enableDefault(!to->is_null());
        return Rows_{note("Editing " + counted(n, "play") + "."), choice("to", "Move to profile", profiles, *to, [to, &d](const Json &v) {
                         *to = v;
                         d.redo();
                     })};
    }, [which, n, to](FormDialog &d) {
        d.button("Move", [which, n, to] {
            Json a = which;
            a["profile"] = *to;
            call("historyMove", a);
            App::get().message("Moved " + counted(n, "play"));
            return true;
        });
        d.cancelButton();
        d.sideButton("Delete Plays…", [which, n, &d] {
            ask("Remove " + counted(n, "play") + " from your history?", "You can't undo this.", {{"Cancel"}, {"Remove", [which, n, &d] {
                                                                                                                                 call("historyDelete", which);
                                                                                                                                 App::get().close(&d);
                                                                                                                             }}});
            return false;
        });
    });
}

} // namespace loom::macos9
