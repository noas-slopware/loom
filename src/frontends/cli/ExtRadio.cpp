// Live Radio: the station editor (edit a station, add one by URL with its fields), the list load errors, and the stream
// choices of a station. loomd keeps the received station while an editor is open, so editing is: open, wait, save, wait, close.
#include "Ext.h"

#include "base/Strings.h"

#include "client2/Text.h"

#include <algorithm>
#include <filesystem>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jstr;
using client2::fitCols;
using client2::sanitize;

namespace {

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

const Json &lr(App &a) { return a.store.prop("liveRadio"); }

void printEditor(App &a, const Json &e)
{
    if (a.o.json) {
        a.printJson(e);
        return;
    }
    a.out(a.bold(sanitize(jstr(e, "title"))) + a.dim("  " + jstr(e, "mode")));
    const std::pair<const char *, const char *> rows[] = {{"name", "Name"}, {"description", "Description"}, {"website", "Website"}, {"location", "Broadcast location"}, {"frequency", "Frequency"}, {"band", "Band"}};
    for (const auto &r : rows)
        a.out(fitCols(r.second, 20) + sanitize(jstr(e, r.first)) + a.dim("  [" + std::string(r.first) + "]"));
    std::string langs, urls;
    for (const auto &l : jget(e, "languages"))
        langs += (langs.empty() ? "" : ", ") + l.get<std::string>();
    a.out(fitCols("Languages", 20) + sanitize(langs) + a.dim("  [languages]"));
    for (const auto &u : jget(e, "urls"))
        a.out(fitCols("Stream URL", 20) + sanitize(u.get<std::string>()) + a.dim("  [urls]"));
    a.out(fitCols("Image", 20) + (jstr(e, "image").empty() ? std::string("(none)") : sanitize(jstr(e, "image"))) + a.dim("  [--image PATH, --remove-image]"));
}

// The changes of the --set options (KEY=VALUE: name, description, website, location, frequency, band, languages=a,b, urls=u1,u2).
bool collectChanges(App &a, Json *args)
{
    static const char *keys[] = {"name", "description", "website", "location", "frequency", "band", "languages", "urls"};
    for (const std::string &t : a.o.all("set")) {
        const size_t eq = t.find('=');
        const std::string k = lower(t.substr(0, eq)), v = eq == std::string::npos ? "" : t.substr(eq + 1);
        if (eq == std::string::npos || std::find(std::begin(keys), std::end(keys), k) == std::end(keys)) {
            a.fail(Usage, "--set takes name, description, website, location, frequency, band, languages=A,B or urls=URL,URL");
            return false;
        }
        if (k == "languages" || k == "urls") {
            Json l = Json::array();
            for (const std::string &p : base::split(v, ','))
                if (!base::trimmed(p).empty())
                    l.push_back(base::trimmed(p));
            (*args)[k] = l;
        } else {
            (*args)[k] = v;
        }
    }
    if (a.o.values.count("image")) {
        std::error_code ec;
        const std::string path = std::filesystem::absolute(a.o.value("image"), ec).lexically_normal().string();
        if (!std::filesystem::is_regular_file(path, ec)) {
            a.fail(Failed, "no such image file: " + path);
            return false;
        }
        (*args)["image"] = path;
    }
    if (a.o.flag("remove-image"))
        (*args)["removeImage"] = true;
    return true;
}

void saveAndWait(App &a, const std::string &key, Json args, const std::string &okText)
{
    args["key"] = key;
    a.ipc.call("liveRadioStationSave", args);
    waitProp(a, "liveRadio", [&a] { const Json &e = jget(lr(a), "stationEdit"); return jbool(e, "saved") || !jget(e, "error").is_null(); }, 20000, [&a, okText](bool ok) {
        const Json e = jget(lr(a), "stationEdit");
        a.ipc.call("liveRadioStationClose");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't answer in time.");
            return;
        }
        if (!jget(e, "error").is_null()) {
            a.fail(Failed, sanitize(jstr(e["error"], "text")));
            return;
        }
        finishWith(a, true, okText);
    });
}

// loom radio edit-station KEY [--set field=value]... [--image PATH] [--remove-image]
void editStation(ExtCtx &c)
{
    App &a = c.a;
    Json args = Json::object();
    if (!collectChanges(a, &args))
        return;
    const std::string key = c.pos[0];
    a.ipc.call("liveRadioStationEdit", Json{{"key", key}});
    waitProp(a, "liveRadio", [&a, key] { const Json &e = jget(lr(a), "stationEdit"); return jstr(e, "key") == key && jstr(e, "mode") == "edit"; }, 10000, [&a, key, args](bool ok) {
        if (!ok) {
            a.fail(Failed, "Roon couldn't open that station for editing (is it one of yours? loom radio library lists them).");
            return;
        }
        if (args.empty()) {
            printEditor(a, jget(lr(a), "stationEdit"));
            a.ipc.call("liveRadioStationClose");
            a.done(Ok);
            return;
        }
        saveAndWait(a, key, args, "Saved.");
    });
}

// loom radio new-station URL [--set field=value]... [--image PATH]: the Add dialog and the editor in one go
void newStation(ExtCtx &c)
{
    App &a = c.a;
    Json args = Json::object();
    if (!collectChanges(a, &args))
        return;
    a.ipc.call("liveRadioStationAdd", Json{{"url", c.pos[0]}});
    waitProp(a, "liveRadio", [&a] { const Json &l = lr(a); return jstr(jget(l, "addError"), "text") != "" || jstr(jget(l, "stationEdit"), "mode") == "create"; }, 20000, [&a, args](bool ok) {
        const Json l = lr(a);
        if (!ok) {
            a.fail(TimedOut, "Roon didn't answer in time.");
            return;
        }
        if (!jstr(jget(l, "addError"), "text").empty()) {
            a.ipc.call("liveRadioAddErrorClear");
            a.fail(Failed, sanitize(jstr(l["addError"], "text")));
            return;
        }
        const Json e = jget(l, "stationEdit");
        if (a.o.flag("dry-run")) {
            printEditor(a, e);
            a.ipc.call("liveRadioStationClose");
            a.done(Ok);
            return;
        }
        saveAndWait(a, jstr(e, "key"), args, "Added to My Live Radio.");
    });
}

void loadErrors(ExtCtx &c)
{
    App &a = c.a;
    const Json &st = a.store.prop("modelStatus");
    Json rows = Json::array();
    for (auto it = st.begin(); it != st.end(); ++it)
        if (it.key().find("radio") != std::string::npos || (c.pos.size() && it.key().find(c.pos[0]) != std::string::npos) || it.key().starts_with("shelf:"))
            rows.push_back(Json{{"model", it.key()}, {"status", jstr(it.value(), "status")}, {"network", jbool(it.value(), "network")}, {"text", jstr(it.value(), "text")}});
    if (a.o.json) {
        a.printJson(rows);
        a.done(Ok);
        return;
    }
    if (rows.empty())
        a.out(a.dim("Nothing failed to load."));
    for (const auto &r : rows)
        a.out(fitCols(jstr(r, "model"), 36) + fitCols(jstr(r, "status"), 16) + (jbool(r, "network") ? "Network error. " : "") + sanitize(jstr(r, "text").empty() ? "Error loading content" : jstr(r, "text")));
    a.done(Ok);
}

} // namespace

void extRadio(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"radio", "edit-station", "KEY [--set name=...] [--set description=...] [--set website=...] [--set location=...] [--set frequency=...] [--set band=...] [--set languages=A,B] [--set urls=URL,URL] [--image PATH] [--remove-image]", "Show the editor of a station of yours, or save the fields you set (the image from a file).", "SV-74 SV-75 SV-76 SV-77", 1, editStation},
        {"radio", "new-station", "URL [--set field=value]... [--image PATH] [--dry-run]", "Add a Live Radio station by URL and save it with the fields you set (Roon's Add dialog and editor); Roon's error texts for a bad URL or an invalid field.", "SV-71 SV-73 SV-74 SV-75 SV-77 SV-78", 1, newStation},
        {"radio", "load-error", "[TEXT]", "What failed to load on the Live Radio and streaming pages (the error states).", "SV-70 SV-08 SV-10", 0, loadErrors},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
