#include "json.h"

#include <glib.h>

#include <cmath>
#include <cstdio>

namespace loom::gtk {

JsonNode *jmember(JsonObject *o, const char *key)
{
    if (!o || !key || !json_object_has_member(o, key))
        return nullptr;
    JsonNode *n = json_object_get_member(o, key);
    if (!n || JSON_NODE_HOLDS_NULL(n))
        return nullptr;
    return n;
}

JsonObject *jobj(JsonNode *n)
{
    return n && JSON_NODE_HOLDS_OBJECT(n) ? json_node_get_object(n) : nullptr;
}

JsonArray *jarr(JsonNode *n)
{
    return n && JSON_NODE_HOLDS_ARRAY(n) ? json_node_get_array(n) : nullptr;
}

JsonObject *jobj(JsonObject *o, const char *key) { return jobj(jmember(o, key)); }
JsonArray *jarr(JsonObject *o, const char *key) { return jarr(jmember(o, key)); }

std::string jstr(JsonNode *n)
{
    if (!n || !JSON_NODE_HOLDS_VALUE(n))
        return {};
    switch (json_node_get_value_type(n)) {
    case G_TYPE_STRING: {
        const char *s = json_node_get_string(n);
        return s ? s : "";
    }
    case G_TYPE_INT64:
        return std::to_string(json_node_get_int(n));
    case G_TYPE_DOUBLE: {
        const double d = json_node_get_double(n);
        if (d == std::floor(d) && std::fabs(d) < 1e15)
            return std::to_string(gint64(d));
        char buf[64];
        std::snprintf(buf, sizeof buf, "%g", d);
        return buf;
    }
    case G_TYPE_BOOLEAN:
        return json_node_get_boolean(n) ? "true" : "false";
    default:
        return {};
    }
}

std::string jstr(JsonObject *o, const char *key) { return jstr(jmember(o, key)); }

double jnum(JsonNode *n, double def)
{
    if (!n || !JSON_NODE_HOLDS_VALUE(n))
        return def;
    switch (json_node_get_value_type(n)) {
    case G_TYPE_INT64:
        return double(json_node_get_int(n));
    case G_TYPE_DOUBLE:
        return json_node_get_double(n);
    case G_TYPE_BOOLEAN:
        return json_node_get_boolean(n) ? 1.0 : 0.0;
    case G_TYPE_STRING: {
        const char *s = json_node_get_string(n);
        if (!s || !*s)
            return def;
        char *end = nullptr;
        const double d = g_ascii_strtod(s, &end);
        return end && end != s ? d : def;
    }
    default:
        return def;
    }
}

double jnum(JsonObject *o, const char *key, double def) { return jnum(jmember(o, key), def); }
gint64 jint(JsonObject *o, const char *key, gint64 def) { return gint64(std::llround(jnum(jmember(o, key), double(def)))); }

bool jbool(JsonNode *n, bool def)
{
    if (!n || !JSON_NODE_HOLDS_VALUE(n))
        return def;
    switch (json_node_get_value_type(n)) {
    case G_TYPE_BOOLEAN:
        return json_node_get_boolean(n);
    case G_TYPE_INT64:
        return json_node_get_int(n) != 0;
    case G_TYPE_DOUBLE:
        return json_node_get_double(n) != 0.0;
    case G_TYPE_STRING: {
        const std::string s = jstr(n);
        return s == "true" || s == "1";
    }
    default:
        return def;
    }
}

bool jbool(JsonObject *o, const char *key, bool def) { return jbool(jmember(o, key), def); }
bool jhas(JsonObject *o, const char *key) { return jmember(o, key) != nullptr; }
guint jlen(JsonArray *a) { return a ? json_array_get_length(a) : 0; }

JsonObject *jat(JsonArray *a, guint i)
{
    if (!a || i >= json_array_get_length(a))
        return nullptr;
    return jobj(json_array_get_element(a, i));
}

std::string jstrAt(JsonArray *a, guint i)
{
    if (!a || i >= json_array_get_length(a))
        return {};
    return jstr(json_array_get_element(a, i));
}

std::string jsonText(JsonNode *n)
{
    if (!n)
        return "null";
    JsonGenerator *gen = json_generator_new();
    json_generator_set_root(gen, n);
    gsize len = 0;
    gchar *s = json_generator_to_data(gen, &len);
    std::string out(s ? s : "", len);
    g_free(s);
    g_object_unref(gen);
    return out;
}

JsonNode *jsonParse(const std::string &text)
{
    if (text.empty())
        return nullptr;
    JsonParser *p = json_parser_new();
    JsonNode *out = nullptr;
    if (json_parser_load_from_data(p, text.c_str(), gssize(text.size()), nullptr)) {
        if (JsonNode *root = json_parser_get_root(p))
            out = json_node_copy(root);
    }
    g_object_unref(p);
    return out;
}

// --- Jv ---
Jv::Jv(const char *s)
    : m_node(json_node_new(JSON_NODE_VALUE))
{
    json_node_set_string(m_node, s ? s : "");
}
Jv::Jv(const std::string &s)
    : m_node(json_node_new(JSON_NODE_VALUE))
{
    json_node_set_string(m_node, s.c_str());
}
Jv::Jv(bool b)
    : m_node(json_node_new(JSON_NODE_VALUE))
{
    json_node_set_boolean(m_node, b);
}
Jv::Jv(int i)
    : m_node(json_node_new(JSON_NODE_VALUE))
{
    json_node_set_int(m_node, i);
}
Jv::Jv(gint64 i)
    : m_node(json_node_new(JSON_NODE_VALUE))
{
    json_node_set_int(m_node, i);
}
Jv::Jv(double d)
    : m_node(json_node_new(JSON_NODE_VALUE))
{
    json_node_set_double(m_node, d);
}
Jv::Jv(const J &obj)
    : m_node(obj.node())
{
}
Jv::Jv(JsonNode *take)
    : m_node(take ? take : json_node_new(JSON_NODE_NULL))
{
}
Jv Jv::array(const std::vector<Jv> &items)
{
    JsonArray *a = json_array_new();
    for (const Jv &v : items)
        json_array_add_element(a, v.copy());
    JsonNode *n = json_node_new(JSON_NODE_ARRAY);
    json_node_take_array(n, a);
    return Jv(n);
}
Jv Jv::strings(const std::vector<std::string> &items)
{
    std::vector<Jv> v;
    v.reserve(items.size());
    for (const auto &s : items)
        v.emplace_back(s);
    return array(v);
}
Jv::Jv(const Jv &o)
    : m_node(json_node_copy(o.m_node))
{
}
Jv &Jv::operator=(const Jv &o)
{
    if (this != &o) {
        json_node_unref(m_node);
        m_node = json_node_copy(o.m_node);
    }
    return *this;
}
Jv::~Jv()
{
    if (m_node)
        json_node_unref(m_node);
}

// --- J ---
J::J()
    : m_obj(json_object_new())
{
}
J::J(std::initializer_list<std::pair<const char *, Jv>> items)
    : m_obj(json_object_new())
{
    for (const auto &[k, v] : items)
        json_object_set_member(m_obj, k, v.copy());
}
J::J(JsonObject *src)
    : m_obj(json_object_new())
{
    if (!src)
        return;
    GList *members = json_object_get_members(src);
    for (GList *it = members; it; it = it->next) {
        const char *k = static_cast<const char *>(it->data);
        json_object_set_member(m_obj, k, json_node_copy(json_object_get_member(src, k)));
    }
    g_list_free(members);
}
J::J(const J &o)
    : J(o.m_obj)
{
}
J &J::operator=(const J &o)
{
    if (this != &o) {
        json_object_unref(m_obj);
        m_obj = json_object_new();
        GList *members = json_object_get_members(o.m_obj);
        for (GList *it = members; it; it = it->next) {
            const char *k = static_cast<const char *>(it->data);
            json_object_set_member(m_obj, k, json_node_copy(json_object_get_member(o.m_obj, k)));
        }
        g_list_free(members);
    }
    return *this;
}
J::~J()
{
    if (m_obj)
        json_object_unref(m_obj);
}
J &J::set(const char *key, const Jv &v)
{
    json_object_set_member(m_obj, key, v.copy());
    return *this;
}
JsonNode *J::node() const
{
    JsonNode *n = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(n, m_obj);
    return n;
}
std::string J::text() const
{
    JsonNode *n = node();
    std::string s = jsonText(n);
    json_node_unref(n);
    return s;
}

// --- text ---
std::string esc(const std::string &s)
{
    gchar *e = g_markup_escape_text(s.c_str(), gssize(s.size()));
    std::string out(e ? e : "");
    g_free(e);
    return out;
}

std::string fmtTime(double seconds)
{
    if (!(seconds >= 0) || std::isnan(seconds))
        return "";
    const gint64 t = gint64(std::floor(seconds));
    const gint64 h = t / 3600, m = (t / 60) % 60, s = t % 60;
    char buf[48];
    if (h > 0)
        std::snprintf(buf, sizeof buf, "%lld:%02lld:%02lld", (long long)h, (long long)m, (long long)s);
    else
        std::snprintf(buf, sizeof buf, "%lld:%02lld", (long long)m, (long long)s);
    return buf;
}

std::string fmtLength(double seconds)
{
    const gint64 secs = gint64(seconds);
    const gint64 h = secs / 3600;
    const gint64 m = gint64(std::llround(double(secs % 3600) / 60.0));
    if (h > 0)
        return std::to_string(h) + " hr " + std::to_string(m) + " min";
    return std::to_string(m) + " min";
}

std::string fmtAlbumLength(double seconds, bool shortForm)
{
    const gint64 secs = std::max<gint64>(0, gint64(seconds));
    if (secs < 60)
        return shortForm ? std::to_string(secs) + " sec" : secs == 1 ? "1 second" : std::to_string(secs) + " seconds";
    if (secs < 3600) {
        const gint64 m = secs / 60;
        return shortForm ? std::to_string(m) + " min" : m == 1 ? "1 minute" : std::to_string(m) + " minutes";
    }
    const gint64 totalMin = (secs + 59) / 60;
    if (shortForm) {
        const gint64 h = (secs + 3599) / 3600;
        return h == 1 ? "1 hr" : std::to_string(h) + " hrs";
    }
    return std::to_string(totalMin / 60) + "hr " + std::to_string(totalMin % 60) + "min";
}

std::string fmtThousands(gint64 v)
{
    std::string s = std::to_string(v < 0 ? -v : v);
    for (int i = int(s.size()) - 3; i > 0; i -= 3)
        s.insert(size_t(i), ",");
    return v < 0 ? "-" + s : s;
}

std::string lower(const std::string &s)
{
    gchar *l = g_utf8_strdown(s.c_str(), gssize(s.size()));
    std::string out(l ? l : "");
    g_free(l);
    return out;
}

bool hasPrefix(const std::string &s, const char *p) { return s.rfind(p, 0) == 0; }

} // namespace loom::gtk
