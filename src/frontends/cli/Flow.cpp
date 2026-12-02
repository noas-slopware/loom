#include "Flow.h"

#include "base/Loop.h"
#include "base/Strings.h"

#include "client2/Text.h"

#include <cctype>

namespace loom::cli {

using base::jget;
using base::jstr;

const Json &jpath(const Json &root, const std::string &path)
{
    static const Json none;
    const Json *cur = &root;
    size_t i = 0;
    while (i <= path.size() && !path.empty()) {
        size_t e = path.find('.', i);
        if (e == std::string::npos)
            e = path.size();
        const std::string key = path.substr(i, e - i);
        if (cur->is_array()) {
            const auto n = base::parseInt32(key);
            if (!n || *n < 0 || size_t(*n) >= cur->size())
                return none;
            cur = &(*cur)[size_t(*n)];
        } else if (cur->is_object() && cur->contains(key)) {
            cur = &(*cur)[key];
        } else {
            return none;
        }
        if (e == path.size())
            break;
        i = e + 1;
    }
    return *cur;
}

namespace {

struct Waiter {
    explicit Waiter(base::Loop &l) : timer(l) {}
    base::Timer timer;
    bool finished = false;
};

void startWait(App &a, const std::string &top, std::function<bool()> ready, int ms, std::function<void(bool)> cb, bool now)
{
    auto w = std::make_shared<Waiter>(a.loop);
    auto finish = [w, cb](bool ok) {
        if (w->finished)
            return;
        w->finished = true;
        w->timer.stop();
        cb(ok);
    };
    w->timer.setSingleShot(true);
    w->timer.setCallback([finish] { finish(false); });
    w->timer.start(ms);
    a.store.propChanged.connect([w, top, ready, finish](const std::string &n) {
        if (w->finished || (!top.empty() && n != top))
            return;
        if (ready())
            finish(true);
    });
    if (now && ready())
        finish(true);
}

} // namespace

void waitModel(App &a, const std::string &id, int ms, std::function<void(bool)> cb)
{
    auto w = std::make_shared<Waiter>(a.loop);
    auto finish = [w, cb](bool ok) {
        if (w->finished)
            return;
        w->finished = true;
        w->timer.stop();
        cb(ok);
    };
    w->timer.setSingleShot(true);
    w->timer.setCallback([finish] { finish(false); });
    w->timer.start(ms);
    a.store.modelChanged.connect([&a, w, id, finish](const std::string &mid, const client2::ModelChange &) {
        if (w->finished || mid != id)
            return;
        const client2::Model *m = a.store.findModel(id);
        if (m && m->known && !m->loading)
            finish(true);
    });
}

void waitProp(App &a, const std::string &top, std::function<bool()> ready, int ms, std::function<void(bool)> cb)
{
    startWait(a, top, std::move(ready), ms, std::move(cb), false);
}

void waitPropNow(App &a, const std::string &top, std::function<bool()> ready, int ms, std::function<void(bool)> cb)
{
    startWait(a, top, std::move(ready), ms, std::move(cb), true);
}

Json parseLoose(const std::string &s)
{
    if (s == "true")
        return true;
    if (s == "false")
        return false;
    if (const auto n = base::parseInt32(s); n && std::to_string(*n) == s)
        return *n;
    if (!s.empty() && (std::isdigit(static_cast<unsigned char>(s[0])) || s[0] == '-' || s[0] == '.')) {
        if (const auto d = base::parseDouble(s))
            return *d;
    }
    if (!s.empty() && (s[0] == '{' || s[0] == '[' || s[0] == '"')) {
        bool ok = false;
        Json j = base::parseJson(s, &ok);
        if (ok)
            return j;
    }
    return s;
}

bool parseSwitch(const std::string &s, bool *out)
{
    const std::string l = base::toLowerAscii(s);
    if (l == "on" || l == "true" || l == "yes" || l == "1") {
        *out = true;
        return true;
    }
    if (l == "off" || l == "false" || l == "no" || l == "0") {
        *out = false;
        return true;
    }
    return false;
}

const Json *findOutputRow(App &a, const std::string &name, std::string *err)
{
    const Json *exact = nullptr, *prefix = nullptr;
    int prefixes = 0;
    const std::string l = base::toLowerAscii(name);
    for (const auto &z : a.store.prop("zones"))
        for (const auto &o : jget(z, "outputs")) {
            const std::string n = base::toLowerAscii(jstr(o, "name")), en = base::toLowerAscii(jstr(o, "endpointName"));
            if (jstr(o, "id") == name || jstr(o, "endpointOid") == name || n == l || en == l) {
                if (!exact)
                    exact = &o;
            } else if (n.starts_with(l) || en.starts_with(l)) {
                prefix = &o;
                ++prefixes;
            }
        }
    if (exact)
        return exact;
    if (prefixes == 1)
        return prefix;
    if (err)
        *err = prefixes > 1 ? "'" + name + "' matches more than one output" : "no output called '" + name + "'";
    return nullptr;
}

std::string zoneNameById(App &a, const std::string &id)
{
    for (const auto &z : a.store.prop("zones"))
        if (jstr(z, "id") == id)
            return jstr(z, "name");
    return {};
}

bool failureWords(const std::string &m)
{
    for (const char *w : {"Couldn't", "couldn't", "can't", "Can't", "didn't", "isn't", "refused", "Invalid", "not accepted", "Unable", "unable",
                          "failed", "Failed", "error", "Error", "Nothing to"})
        if (m.find(w) != std::string::npos)
            return true;
    return false;
}

void finishWithMessage(App &a, int ms)
{
    a.awaitMessage(ms, [&a](const std::string &m) {
        if (a.o.json)
            a.printJson(Json{{"ok", !failureWords(m)}, {"message", m}});
        else if (!m.empty())
            a.out(client2::sanitize(m));
        a.done(failureWords(m) ? Failed : Ok);
    });
}

void finishSent(App &a, const std::string &okText, int ms)
{
    a.awaitMessage(ms, [&a, okText](const std::string &m) {
        finishWith(a, m.empty() || !failureWords(m), m.empty() ? okText : m);
    });
}

void finishWith(App &a, bool ok, const std::string &text)
{
    if (a.o.json) {
        a.printJson(Json{{"ok", ok}, {"message", text}});
        a.done(ok ? Ok : Failed);
        return;
    }
    if (ok && !text.empty())
        a.out(client2::sanitize(text));
    a.fail(ok ? Ok : Failed, ok ? std::string() : text);
}

} // namespace loom::cli
