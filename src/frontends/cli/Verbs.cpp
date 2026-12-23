// The verb engine: parses a verb's argument spec, resolves names (zones, outputs) to ids, sends the
// calls, waits for loomd's message, or prints a prop. The verbs themselves are in VerbTable.inc.
#include "Verbs.h"
#include "Arc.h"

#include "Flow.h"

#include "base/Strings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <memory>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jstr;
using client2::displayWidth;
using client2::fitCols;
using client2::sanitize;

namespace {

struct Noun {
    const char *name;
    const char *summary;
};

struct Verb {
    const char *cmd;
    const char *sub;
    const char *spec;     // "name name:type ?name:type", see parseSpec
    const char *calls;    // a method name (args = every named value), or a JSON list of [method, args-template]
    const char *prop;     // reader: the prop (dotted path) to print, else null
    const char *cols;     // reader: "path[:Label],..."; empty prints every scalar field
    const char *load;     // reader: a call that makes loomd fill the prop (sent first)
    const char *rows;     // parity rows this verb closes (docs/roon-parity.md ids)
    const char *confirm;  // Roon's confirmation text: the verb needs --yes
    const char *desc;
    const char *close = nullptr;   // reader: a call that closes what `load` opened, sent after printing
};

#include "VerbTable.inc"

// ---- spec ----------------------------------------------------------------------------------------
// Tokens: name (a string), ?name (optional), name:TYPE with TYPE one of
//   s string, i integer, n number, b on/off, j JSON, z zone (name or id -> id), o output (-> id),
//   e output (-> its endpoint oid), r the rest of the line as one string, l the rest as a list,
//   O the rest as a list of outputs (ids), m a JSON object merged into the args, Z the selected
//   zone (--zone), not a positional.

struct Arg {
    std::string name;
    char type = 's';
    bool optional = false;
    std::vector<std::pair<std::string, std::string>> choices;   // type k: "name=value|name=value"
};

std::vector<Arg> parseSpec(const char *spec)
{
    std::vector<Arg> out;
    std::string s = spec ? spec : "";
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && s[i] == ' ')
            ++i;
        size_t e = s.find(' ', i);
        if (e == std::string::npos)
            e = s.size();
        std::string t = s.substr(i, e - i);
        i = e;
        if (t.empty())
            continue;
        Arg a;
        if (t[0] == '?') {
            a.optional = true;
            t.erase(0, 1);
        }
        if (const size_t c = t.find(':'); c != std::string::npos) {
            a.type = t[c + 1];
            if (a.type == 'k' && c + 2 < t.size() && t[c + 2] == '(') {
                std::string body = t.substr(c + 3, t.size() - c - 4);
                size_t k = 0;
                while (k <= body.size()) {
                    size_t e2 = body.find('|', k);
                    if (e2 == std::string::npos)
                        e2 = body.size();
                    const std::string item = body.substr(k, e2 - k);
                    const size_t eq = item.find('=');
                    a.choices.push_back(eq == std::string::npos ? std::make_pair(item, item) : std::make_pair(item.substr(0, eq), item.substr(eq + 1)));
                    k = e2 + 1;
                }
            }
            t.resize(c);
        }
        a.name = t;
        out.push_back(a);
    }
    return out;
}

bool positional(const Arg &a) { return a.type != 'Z'; }

std::string argHuman(const Arg &a)
{
    std::string n = a.name;
    for (auto &c : n)
        c = char(std::toupper((unsigned char)c));
    if (a.type == 'r' || a.type == 'l' || a.type == 'O')
        n += "...";
    if (a.type == 'm')
        n = "JSON_OBJECT";
    if (a.type == 'b')
        n = "on|off";
    if (a.type == 'k') {
        n.clear();
        for (const auto &c : a.choices)
            n += (n.empty() ? "" : "|") + c.first;
    }
    if (a.type == 'q')
        n += "|never";
    return a.optional ? "[" + n + "]" : n;
}

std::string verbUsage(const Verb &v)
{
    std::string s = std::string(v.cmd) + " " + v.sub;
    for (const Arg &a : parseSpec(v.spec))
        if (positional(a))
            s += " " + argHuman(a);
    return s;
}

// ---- value parsing ---------------------------------------------------------------------------------

std::string lowerOf(const std::string &s) { return base::toLowerAscii(s); }

bool parseOnOff(const std::string &s, bool *out)
{
    const std::string l = lowerOf(s);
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

// Output of any zone: id, endpoint name or a unique prefix of it.
const Json *findOutput(const App &a, const std::string &name, std::string *err)
{
    const Json *exact = nullptr, *prefix = nullptr;
    int prefixes = 0;
    const std::string l = lowerOf(name);
    for (const auto &z : a.store.prop("zones"))
        for (const auto &o : jget(z, "outputs")) {
            const std::string id = jstr(o, "id"), n = lowerOf(jstr(o, "name")), en = lowerOf(jstr(o, "endpointName"));
            if (id == name || jstr(o, "endpointOid") == name || n == l || en == l) {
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

struct Built {
    Json values = Json::object();   // name -> value, in spec order
    std::string error;
    int code = Ok;
};

Built buildArgs(App &a, const std::vector<Arg> &spec, const std::vector<std::string> &pos)
{
    Built b;
    size_t p = 0;
    for (const Arg &s : spec) {
        if (s.type == 'Z') {
            std::string err;
            const Json &z = a.targetZone(&err);
            if (z.is_null()) {
                b.error = err;
                b.code = Failed;
                return b;
            }
            b.values[s.name] = jstr(z, "id");
            continue;
        }
        if (p >= pos.size()) {
            if (s.optional)
                continue;
            b.code = Usage;
            return b;
        }
        const std::string &t = pos[p];
        auto bad = [&b, &s](const std::string &why) {
            b.error = s.name + ": " + why;
            b.code = Usage;
        };
        switch (s.type) {
        case 'i': {
            const auto n = base::parseInt32(t);
            if (!n) {
                bad("needs a whole number");
                return b;
            }
            b.values[s.name] = *n;
            ++p;
            break;
        }
        case 'n': {
            const auto n = base::parseDouble(t);
            if (!n) {
                bad("needs a number");
                return b;
            }
            b.values[s.name] = *n;
            ++p;
            break;
        }
        case 'q': {
            const std::string l = lowerOf(t);
            if (l == "never" || l == "none" || l == "default" || l == "null" || l == "auto") {
                b.values[s.name] = Json();
            } else {
                const auto n = base::parseDouble(t);
                if (!n) {
                    bad("needs a number or never");
                    return b;
                }
                b.values[s.name] = *n;
            }
            ++p;
            break;
        }
        case 'k': {
            const std::string l = lowerOf(t);
            bool found = false;
            for (const auto &c : s.choices)
                if (l == lowerOf(c.first) || t == c.second) {
                    const auto n = base::parseInt32(c.second);
                    b.values[s.name] = n && std::to_string(*n) == c.second ? Json(*n) : Json(c.second);
                    found = true;
                    break;
                }
            if (!found) {
                std::string list;
                for (const auto &c : s.choices)
                    list += (list.empty() ? "" : ", ") + c.first;
                bad("one of " + list);
                return b;
            }
            ++p;
            break;
        }
        case 'b': {
            bool v = false;
            if (!parseOnOff(t, &v)) {
                bad("needs on or off");
                return b;
            }
            b.values[s.name] = v;
            ++p;
            break;
        }
        case 'j':
        case 'm': {
            bool ok = false;
            Json j = base::parseJson(t, &ok);
            if (!ok || (s.type == 'm' && !j.is_object())) {
                bad(s.type == 'm' ? "needs a JSON object" : "needs JSON");
                return b;
            }
            b.values[s.name] = j;
            ++p;
            break;
        }
        case 'z': {
            std::string err;
            const Json &z = a.store.findZone(t, &err);
            if (z.is_null()) {
                b.error = err;
                b.code = Failed;
                return b;
            }
            b.values[s.name] = jstr(z, "id");
            ++p;
            break;
        }
        case 'o':
        case 'e': {
            std::string err;
            const Json *o = findOutput(a, t, &err);
            if (!o) {
                b.error = err;
                b.code = Failed;
                return b;
            }
            b.values[s.name] = jstr(*o, s.type == 'e' ? "endpointOid" : "id");
            ++p;
            break;
        }
        case 'f': {   // a file on this machine (loomd reads it, so the path goes out absolute)
            std::error_code ec;
            const std::string full = std::filesystem::absolute(t, ec).lexically_normal().string();
            if (!std::filesystem::is_regular_file(full, ec)) {
                bad("no such file: " + full);
                return b;
            }
            b.values[s.name] = full;
            ++p;
            break;
        }
        case 'u': {   // an id, or "root" for the top of the tree (an empty id)
            b.values[s.name] = lowerOf(t) == "root" ? std::string() : t;
            ++p;
            break;
        }
        case 'p': {   // a secret: "-" reads one line from stdin, so it stays out of ps
            std::string v = t;
            if (t == "-") {
                v.clear();
                int ch;
                while ((ch = std::getchar()) != EOF && ch != '\n')
                    v += char(ch);
            }
            b.values[s.name] = v;
            ++p;
            break;
        }
        case 'r': {
            std::string r;
            for (; p < pos.size(); ++p)
                r += (r.empty() ? "" : " ") + pos[p];
            b.values[s.name] = r;
            break;
        }
        case 'l': {
            Json l = Json::array();
            for (; p < pos.size(); ++p)
                l.push_back(pos[p]);
            b.values[s.name] = l;
            break;
        }
        case 'O': {
            Json l = Json::array();
            for (; p < pos.size(); ++p) {
                std::string err;
                const Json *o = findOutput(a, pos[p], &err);
                if (!o) {
                    b.error = err;
                    b.code = Failed;
                    return b;
                }
                l.push_back(jstr(*o, "id"));
            }
            b.values[s.name] = l;
            break;
        }
        default:
            b.values[s.name] = t;
            ++p;
            break;
        }
    }
    if (p < pos.size())
        b.code = Usage;   // too many
    return b;
}

// "$name" strings in a template become the argument's value; an absent optional drops the key.
Json substitute(const Json &tmpl, const Json &values)
{
    if (tmpl.is_string()) {
        const std::string s = tmpl.get<std::string>();
        if (s.size() > 1 && s[0] == '$') {
            const std::string k = s.substr(1);
            return values.contains(k) ? values[k] : Json();
        }
        return tmpl;
    }
    if (tmpl.is_object()) {
        Json o = Json::object();
        for (auto it = tmpl.begin(); it != tmpl.end(); ++it) {
            if (it.value().is_string() && it.value().get<std::string>().size() > 1 && it.value().get<std::string>()[0] == '$'
                && !values.contains(it.value().get<std::string>().substr(1)))
                continue;
            o[it.key()] = substitute(it.value(), values);
        }
        return o;
    }
    if (tmpl.is_array()) {
        Json l = Json::array();
        for (const auto &x : tmpl)
            l.push_back(substitute(x, values));
        return l;
    }
    return tmpl;
}

struct CallSpec {
    std::string method;
    Json args;
};

std::vector<CallSpec> buildCalls(const Verb &v, const std::vector<Arg> &spec, const Json &values)
{
    std::vector<CallSpec> out;
    const std::string c = v.calls ? v.calls : "";
    if (c.empty())
        return out;
    if (c[0] != '[') {
        Json args = Json::object();
        for (const Arg &s : spec) {
            if (!values.contains(s.name))
                continue;
            if (s.type == 'm') {
                for (auto it = values[s.name].begin(); it != values[s.name].end(); ++it)
                    args[it.key()] = it.value();
            } else {
                args[s.name] = values[s.name];
            }
        }
        out.push_back({c, args});
        return out;
    }
    bool ok = false;
    const Json list = base::parseJson(c, &ok);
    for (const auto &entry : list) {
        Json args = substitute(entry.size() > 1 ? entry[1] : Json::object(), values);
        for (const Arg &s : spec)
            if (s.type == 'm' && values.contains(s.name))
                for (auto it = values[s.name].begin(); it != values[s.name].end(); ++it)
                    args[it.key()] = it.value();
        out.push_back({entry[0].get<std::string>(), args});
    }
    return out;
}

// ---- printing --------------------------------------------------------------------------------------

// A dotted path; a key applied to a list collects it from every element (lists are joined).
Json pathGet(const Json &root, const std::string &path)
{
    Json cur = root;
    size_t i = 0;
    while (!path.empty() && i <= path.size()) {
        size_t e = path.find('.', i);
        if (e == std::string::npos)
            e = path.size();
        const std::string key = path.substr(i, e - i);
        if (cur.is_array()) {
            Json next = Json::array();
            for (const auto &x : cur) {
                const Json &v = jget(x, key);
                if (v.is_array())
                    for (const auto &y : v)
                        next.push_back(y);
                else if (!v.is_null())
                    next.push_back(v);
            }
            cur = next;
        } else if (cur.is_object() && cur.contains(key)) {
            cur = cur[key];
        } else {
            return Json();
        }
        i = e + 1;
        if (e == path.size())
            break;
    }
    return cur;
}

std::string scalarText(const Json &v)
{
    if (v.is_string())
        return sanitize(v.get<std::string>());
    if (v.is_boolean())
        return v.get<bool>() ? "yes" : "no";
    if (v.is_number_integer())
        return std::to_string(v.get<int64_t>());
    if (v.is_number_float()) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%g", v.get<double>());
        return buf;
    }
    if (v.is_null())
        return "";
    if (v.is_array()) {
        std::string s;
        for (const auto &x : v) {
            if (!s.empty())
                s += ", ";
            s += x.is_object() ? sanitize(jstr(x, "name").empty() ? jstr(x, "title") : jstr(x, "name")) : scalarText(x);
        }
        return s;
    }
    if (v.is_object())
        return sanitize(jstr(v, "name").empty() ? jstr(v, "title") : jstr(v, "name"));
    return "";
}

struct Col {
    std::string path, label;
};

std::vector<Col> parseCols(const char *cols)
{
    std::vector<Col> out;
    std::string s = cols ? cols : "";
    size_t i = 0;
    while (i < s.size()) {
        size_t e = s.find(',', i);
        if (e == std::string::npos)
            e = s.size();
        std::string t = s.substr(i, e - i);
        i = e + 1;
        Col c;
        if (const size_t k = t.find(':'); k != std::string::npos) {
            c.label = t.substr(k + 1);
            t.resize(k);
        } else {
            c.label = t;
        }
        c.path = t;
        if (!c.path.empty())
            out.push_back(c);
    }
    return out;
}

void printValue(App &a, const Verb &v, const Json &val)
{
    if (a.o.json) {
        a.printJson(val);
        return;
    }
    const std::vector<Col> cols = parseCols(v.cols);
    if (val.is_null()) {
        a.out(a.dim("Nothing here."));
        return;
    }
    if (val.is_array()) {
        if (val.empty()) {
            a.out(a.dim("Nothing here."));
            return;
        }
        if (cols.empty() || !val[0].is_object()) {
            for (const auto &x : val)
                a.out(scalarText(x));
            return;
        }
        std::vector<int> w(cols.size(), 0);
        std::vector<std::vector<std::string>> rows;
        for (const auto &r : val) {
            std::vector<std::string> row;
            for (size_t c = 0; c < cols.size(); ++c) {
                row.push_back(scalarText(pathGet(r, cols[c].path)));
                w[c] = std::max(w[c], std::min(40, displayWidth(row.back())));
            }
            rows.push_back(row);
        }
        std::string head;
        for (size_t c = 0; c < cols.size(); ++c) {
            w[c] = std::max(w[c], displayWidth(cols[c].label));
            head += c + 1 < cols.size() ? fitCols(cols[c].label, w[c]) + "  " : cols[c].label;
        }
        a.out(a.dim(head));
        for (const auto &row : rows) {
            std::string line;
            for (size_t c = 0; c < cols.size(); ++c)
                line += (c + 1 < cols.size() ? fitCols(row[c], w[c]) + "  " : row[c]);
            a.out(line);
        }
        return;
    }
    if (val.is_object()) {
        if (cols.empty()) {
            for (auto it = val.begin(); it != val.end(); ++it) {
                const Json &x = it.value();
                if (x.is_array() && !x.empty() && x[0].is_object())
                    a.out(fitCols(it.key(), 24) + " " + std::to_string(x.size()) + (x.size() == 1 ? " item" : " items"));
                else if (!x.is_object())
                    a.out(fitCols(it.key(), 24) + " " + scalarText(x));
            }
            return;
        }
        int w = 0;
        for (const Col &c : cols)
            w = std::max(w, displayWidth(c.label));
        for (const Col &c : cols)
            a.out(fitCols(c.label, w) + "  " + scalarText(pathGet(val, c.path)));
        return;
    }
    a.out(scalarText(val));
}

Json modelRows(App &a, const std::string &id)
{
    Json out = Json::array();
    if (const client2::Model *m = a.store.findModel(id))
        for (int i = 0; i < m->count(); ++i)
            out.push_back(m->row(i));
    return out;
}

// "@wait" {prop, when: {path: value}, ms}: hold the next call until the prop `prop` changes to a state where every
// path (inside the prop) has its value; "@result" {prop, match: {path: value}, ok, text}: wait for that prop, then print
// its `text` (exit 1 when `ok` is false) instead of loomd's message.
bool stateHolds(App &a, const Json &args)
{
    const std::string top = jstr(args, "prop");
    const Json &root = a.store.prop(top);
    const Json &when = jget(args, "when");
    if (when.is_object())
        for (auto it = when.begin(); it != when.end(); ++it) {
            const Json &have = jpath(root, it.key());
            if (it.value().is_boolean() ? (have.is_boolean() ? have.get<bool>() != it.value().get<bool>() : true)
                                        : have != it.value())
                return false;
        }
    const Json &match = jget(args, "match");
    if (match.is_object())
        for (auto it = match.begin(); it != match.end(); ++it)
            if (jpath(root, it.key()) != it.value())
                return false;
    // "any": one of several states (a "*" value means: there is something there).
    const Json &any = jget(args, "any");
    if (any.is_array() && !any.empty()) {
        bool hit = false;
        for (const auto &alt : any)
            for (auto it = alt.begin(); it != alt.end(); ++it) {
                const Json &have = jpath(root, it.key());
                if (it.value().is_string() && it.value().get<std::string>() == "*" ? (!have.is_null() && !(have.is_string() && have.get<std::string>().empty())) : have == it.value())
                    hit = true;
            }
        if (!hit)
            return false;
    }
    return true;
}

void runSteps(App &a, std::shared_ptr<std::vector<CallSpec>> calls, size_t i)
{
    for (; i < calls->size(); ++i) {
        const CallSpec &c = (*calls)[i];
        if (c.method == "@wait" || c.method == "@result") {
            const Json args = c.args;
            const bool isResult = c.method == "@result";
            const int ms = jget(args, "ms").is_number() ? int(args["ms"].get<int64_t>()) : 8000;
            auto over = std::make_shared<bool>(false);
            if (jbool(args, "msg")) {   // a failure message from loomd ends the wait at once
                auto arm = std::make_shared<std::function<void()>>();
                *arm = [&a, over, arm, ms] {
                    a.awaitMessage(ms, [&a, over, arm](const std::string &m) {
                        if (*over || m.empty())
                            return;
                        if (failureWords(m)) {
                            *over = true;
                            finishWith(a, false, m);
                            return;
                        }
                        (*arm)();
                    });
                };
                (*arm)();
            }
            (jbool(args, "now") ? waitPropNow : waitProp)(a, jstr(args, "prop"), [&a, args] { return stateHolds(a, args); }, ms, [&a, calls, i, args, isResult, over](bool ok) {
                if (*over)
                    return;
                *over = true;
                if (!ok) {
                    a.fail(TimedOut, "Roon didn't answer in time (waiting for " + jstr(args, "prop") + ").");
                    return;
                }
                if (!isResult) {
                    runSteps(a, calls, i + 1);
                    return;
                }
                const Json &root = a.store.prop(jstr(args, "prop"));
                const std::string okPath = jstr(args, "ok");
                const Json &okv = jpath(root, okPath);
                bool good = okPath.empty() || !okv.is_boolean() || okv.get<bool>();
                const std::string failPath = jstr(args, "fail");
                std::string failText;
                if (!failPath.empty()) {   // a non-empty text there is Roon's error
                    const Json &fv = jpath(root, failPath);
                    if (fv.is_string() && !fv.get<std::string>().empty()) {
                        good = false;
                        failText = fv.get<std::string>();
                    }
                }
                const std::string textPath = jstr(args, "text");
                const Json &tv = jpath(root, textPath);
                std::string text = tv.is_string() ? tv.get<std::string>() : std::string();
                if (const std::string listPath = jstr(args, "list"); !listPath.empty()) {   // one line per row, {key} filled from the row
                    std::string lines;
                    for (const auto &row : jpath(root, listPath)) {
                        std::string l = jstr(args, "item");
                        for (auto it = row.begin(); it != row.end(); ++it) {
                            const std::string tok = "{" + it.key() + "}";
                            for (size_t at; (at = l.find(tok)) != std::string::npos;)
                                l.replace(at, tok.size(), scalarText(it.value()));
                        }
                        lines += (lines.empty() ? "" : "\n") + l;
                    }
                    if (!lines.empty())
                        text = lines;
                }
                if (!failText.empty())
                    text = failText;
                if (good && text.empty())
                    text = jstr(args, "say");
                for (size_t k = i + 1; k < calls->size(); ++k)   // the calls after the result (closing what was opened)
                    if ((*calls)[k].method[0] != '@')
                        a.ipc.call((*calls)[k].method, (*calls)[k].args);
                finishWith(a, good, text);
            });
            return;
        }
        if (c.method == "@say") {
            const Json &t = jget(c.args, "text");
            if (!a.o.json && t.is_string())
                a.out(sanitize(t.get<std::string>()));
            continue;
        }
        a.ipc.call(c.method, c.args);
    }
    finishWithMessage(a);
}

const ExtVerb *findExt(const std::string &cmd, const std::string &sub)
{
    for (const ExtVerb &e : extVerbs())
        if (cmd == e.cmd && sub == e.sub)
            return &e;
    return nullptr;
}

const Verb *findVerb(const std::string &cmd, const std::string &sub)
{
    for (const Verb &v : kVerbs)
        if (cmd == v.cmd && sub == v.sub)
            return &v;
    return nullptr;
}

} // namespace

int runVerb(App &a, bool *handled)
{
    *handled = false;
    const ExtVerb *own = arcMode() ? findArcVerb(a.o.command, a.o.arg(0)) : nullptr;
    if (own && a.o.args.empty())
        a.o.args.push_back(own->sub);
    if (!own && arcMode() && !arcMissing(a.o.command, a.o.arg(0)).empty()) {
        *handled = true;
        std::fprintf(stderr, "loom: Roon ARC doesn't have '%s%s%s'. Without --arc, loom uses loomd, which does.\n", a.o.command.c_str(), a.o.args.empty() ? "" : " ", a.o.arg(0).c_str());
        return Failed;
    }
    if (a.o.args.empty())
        return Ok;
    const Verb *v = own ? nullptr : findVerb(a.o.command, a.o.args[0]);
    if (!v) {
        const ExtVerb *e = own ? own : findExt(a.o.command, a.o.args[0]);
        if (!e)
            return Ok;
        *handled = true;
        const std::vector<std::string> epos(a.o.args.begin() + 1, a.o.args.end());
        if (epos.size() < e->minArgs) {
            std::fprintf(stderr, "loom: needs %s %s %s\n", e->cmd, e->sub, e->usage);
            return Usage;
        }
        return a.run("full", [&a, e, epos] {
            ExtCtx c{a, epos};
            e->fn(c);
        });
    }
    *handled = true;
    const std::vector<Arg> spec = parseSpec(v->spec);
    size_t required = 0;
    for (const Arg &s : spec)
        if (positional(s) && !s.optional)
            ++required;
    const std::vector<std::string> pos(a.o.args.begin() + 1, a.o.args.end());
    if (pos.size() < required) {
        std::fprintf(stderr, "loom: %s\n", ("needs " + verbUsage(*v)).c_str());
        return Usage;
    }
    // Arguments that need no zone or output can be checked before connecting; the rest in the callback.
    return a.run("full", [&a, v, spec, pos] {
        Built b = buildArgs(a, spec, pos);
        if (b.code != Ok) {
            if (b.code == Usage)
                std::fprintf(stderr, "loom: %s\n", (b.error.empty() ? "bad arguments: " + verbUsage(*v) : b.error).c_str());
            a.fail(b.code == Usage ? Usage : Failed, b.code == Usage ? "" : b.error);
            return;
        }
        if (v->confirm && !a.o.flag("yes")) {
            a.fail(Failed, std::string(v->confirm) + " Run it again with --yes to go ahead; nothing was sent.");
            return;
        }
        // Reader.
        if (v->prop) {
            std::string propPath = v->prop;
            for (auto it = b.values.begin(); it != b.values.end(); ++it) {
                const std::string tok = "$" + it.key();
                for (size_t at; (at = propPath.find(tok)) != std::string::npos;)
                    propPath.replace(at, tok.size(), it.value().is_string() ? it.value().get<std::string>() : "");
            }
            auto finished = std::make_shared<bool>(false);
            // A prop that is still loading ({loading: true}) is not printed until its next change, unless time ran out.
            auto print = [&a, v, finished, propPath](bool force) {
                if (*finished)
                    return;
                const Json val = propPath.starts_with("model:") ? modelRows(a, propPath.substr(6)) : pathGet(a.store.props(), propPath);
                if (!force && val.is_object() && (jbool(val, "loading") || jstr(val, "status") == "InProgress"))
                    return;
                *finished = true;
                a.disarmTimeout();
                printValue(a, *v, val);
                if (v->close && *v->close)
                    a.ipc.call(v->close);
                a.done(Ok);
            };
            const std::string top = propPath.substr(0, propPath.find('.'));
            const bool isModel = top.starts_with("model:");
            if (v->load && *v->load) {
                a.store.propChanged.connect([top, print](const std::string &n) {
                    if (n == top)
                        print(false);
                });
                if (isModel)
                    a.store.modelChanged.connect([&a, top, print](const std::string &id, const client2::ModelChange &c) {
                        const client2::Model *m = a.store.findModel(id);
                        if (id == top.substr(6) && c.reset && m && !m->loading)
                            print(false);
                    });
                a.awaitMessage(2500, [print](const std::string &) { print(true); });
                std::vector<CallSpec> pre = buildCalls(Verb{v->cmd, v->sub, v->spec, v->load, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
                                                       spec, b.values);
                for (const CallSpec &c : pre)
                    a.ipc.call(c.method, c.args);
            } else {
                print(true);
            }
            return;
        }
        // Writer: the calls in order. "@wait" and "@result" steps hold the rest back until loomd's prop answers.
        auto calls = std::make_shared<std::vector<CallSpec>>(buildCalls(*v, spec, b.values));
        runSteps(a, calls, 0);
    });
}

void applyVerbHelp(std::vector<CommandHelp> &list)
{
    static std::deque<std::string> store;
    struct HelpVerb {
        std::string cmd, usage, desc;
    };
    std::vector<HelpVerb> all;
    const auto there = [](const char *cmd, const char *sub) { return !arcMode() || (arcMissing(cmd, sub).empty() && !(*sub && findArcVerb(cmd, sub))); };
    if (arcMode())
        for (const ExtVerb &e : arcVerbs())
            all.push_back({e.cmd, std::string(e.cmd) + " " + e.sub + (*e.usage ? " " : "") + e.usage, e.desc});
    for (const Verb &v : kVerbs)
        if (there(v.cmd, v.sub))
            all.push_back({v.cmd, verbUsage(v), std::string(v.desc) + (v.confirm ? " (needs --yes)" : "")});
    for (const ExtVerb &e : extVerbs())
        if (there(e.cmd, e.sub))
            all.push_back({e.cmd, std::string(e.cmd) + " " + e.sub + (*e.usage ? " " : "") + e.usage, e.desc});
    std::vector<std::string> nouns;
    for (const HelpVerb &v : all)
        if (std::find(nouns.begin(), nouns.end(), v.cmd) == nouns.end())
            nouns.push_back(v.cmd);
    for (const std::string &n : nouns) {
        std::string usage, details = "Verbs:\n";
        for (const HelpVerb &v : all) {
            if (n != v.cmd)
                continue;
            usage += (usage.empty() ? "" : "\n       loom ") + v.usage;
            std::string line = "  " + v.usage;
            line.resize(std::max<size_t>(line.size() + 2, 38), ' ');
            details += line + v.desc + "\n";
        }
        auto it = std::find_if(list.begin(), list.end(), [&n](const CommandHelp &c) { return n == c.name; });
        if (it != list.end()) {
            store.push_back(std::string(it->usage) + "\n       loom " + usage);
            const char *u = store.back().c_str();
            store.push_back((it->details && *it->details ? std::string(it->details) + "\n\n" : std::string()) + details);
            it->usage = u;
            it->details = store.back().c_str();
        } else {
            const char *summary = "";
            for (const Noun &nn : kNouns)
                if (n == nn.name)
                    summary = nn.summary;
            for (const ExtNoun &nn : extNouns())
                if (n == nn.name)
                    summary = nn.summary;
            if (arcMode())
                for (const ExtNoun &nn : arcNouns())
                    if (n == nn.name)
                        summary = nn.summary;
            store.push_back(n);
            const char *name = store.back().c_str();
            store.push_back(usage);
            const char *u = store.back().c_str();
            store.push_back(details);
            list.push_back({name, u, summary, store.back().c_str()});
        }
    }
}

} // namespace loom::cli
