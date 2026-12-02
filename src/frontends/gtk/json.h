// Small JSON helpers over json-glib: null-safe readers and a tiny builder for call args.
#pragma once

#include <json-glib/json-glib.h>

#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace loom::gtk {

// G_CALLBACK for lambdas (the macro splits a lambda body at its commas).
template <typename F>
inline void (*cb(F f))() { return reinterpret_cast<void (*)()>(f); }

// --- readers (every one accepts nullptr) ---
JsonNode *jmember(JsonObject *o, const char *key);   // nullptr when missing or JSON null
JsonObject *jobj(JsonNode *n);
JsonArray *jarr(JsonNode *n);
JsonObject *jobj(JsonObject *o, const char *key);
JsonArray *jarr(JsonObject *o, const char *key);
std::string jstr(JsonNode *n);                       // strings as is, numbers formatted, else ""
std::string jstr(JsonObject *o, const char *key);
double jnum(JsonNode *n, double def = 0.0);
double jnum(JsonObject *o, const char *key, double def = 0.0);
gint64 jint(JsonObject *o, const char *key, gint64 def = 0);
bool jbool(JsonNode *n, bool def = false);
bool jbool(JsonObject *o, const char *key, bool def = false);
bool jhas(JsonObject *o, const char *key);
guint jlen(JsonArray *a);
JsonObject *jat(JsonArray *a, guint i);
std::string jstrAt(JsonArray *a, guint i);
std::string jsonText(JsonNode *n);                   // compact serialisation
JsonNode *jsonParse(const std::string &text);        // nullptr on error (caller owns)

// --- builder ---
class J;
// One JSON value: implicit from the C++ types call args use.
class Jv {
public:
    Jv(const char *s);
    Jv(const std::string &s);
    Jv(bool b);
    Jv(int i);
    Jv(gint64 i);
    Jv(double d);
    Jv(const J &obj);
    Jv(JsonNode *take);                               // takes ownership
    static Jv array(const std::vector<Jv> &items);
    static Jv strings(const std::vector<std::string> &items);
    Jv(const Jv &o);
    Jv &operator=(const Jv &o);
    ~Jv();
    JsonNode *node() const { return m_node; }
    JsonNode *copy() const { return json_node_copy(m_node); }

private:
    JsonNode *m_node = nullptr;
};

// A JSON object under construction: J{{"key", key}, {"how", "now"}}.
class J {
public:
    J();
    J(std::initializer_list<std::pair<const char *, Jv>> items);
    explicit J(JsonObject *src);                      // shallow copy of an existing object's members
    J(const J &o);
    J &operator=(const J &o);
    ~J();
    J &set(const char *key, const Jv &v);
    JsonObject *obj() const { return m_obj; }
    JsonNode *node() const;                           // new node (caller owns)
    std::string text() const;

private:
    JsonObject *m_obj = nullptr;
};

// --- text ---
std::string esc(const std::string &s);                // Pango markup escape
std::string fmtTime(double seconds);                  // m:ss / h:mm:ss
std::string fmtLength(double seconds);                // "1 hr 4 min" / "44 min"
// Roon's album_details_format_length: "N seconds", "N minutes", "1hr 4min"; short (small screens): "N sec", "N min", "N hrs".
std::string fmtAlbumLength(double seconds, bool shortForm);
std::string fmtThousands(gint64 v);
std::string lower(const std::string &s);
bool hasPrefix(const std::string &s, const char *p);

} // namespace loom::gtk
