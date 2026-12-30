// GTK's picture loader (ArtLoader.h) against a slow server on this machine: what is in front comes first, and nobody fetches
// for a widget that is gone.
#include "Harness.h"

#include "frontends/gtk/ArtLoader.h"

#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

using loom::gtk::ArtLoader;

namespace {

struct Slow {   // answers every picture after 10 ms, and says who was asked for in which order
    SoupServer *server = soup_server_new(nullptr, nullptr);
    std::vector<std::string> asked;
    std::map<std::string, int> refuse;   // so many 503 first
    std::string base;
    Slow()
    {
        soup_server_add_handler(server, nullptr, +[](SoupServer *, SoupServerMessage *m, const char *path, GHashTable *, gpointer d) {
            auto *s = static_cast<Slow *>(d);
            s->asked.push_back(path);
            const bool no = s->refuse[path]-- > 0;
            soup_server_message_pause(m);
            g_object_set_data(G_OBJECT(m), "no", GINT_TO_POINTER(no));
            g_timeout_add(10, +[](gpointer p) -> gboolean {
                auto *msg = static_cast<SoupServerMessage *>(p);
                static const guint8 png[] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 0, 1, 0, 0, 0, 1, 8, 6, 0, 0, 0, 0x1f, 0x15, 0xc4, 0x89,
                                             0, 0, 0, 13, 'I', 'D', 'A', 'T', 0x78, 0x9c, 0x63, 0x60, 0x60, 0x60, 0x60, 0, 0, 0, 5, 0, 1, 0xa5, 0xf6, 0x45, 0x40,
                                             0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xae, 0x42, 0x60, 0x82};
                if (g_object_get_data(G_OBJECT(msg), "no"))
                    soup_server_message_set_status(msg, 503, nullptr);
                else {
                    soup_server_message_set_status(msg, 200, nullptr);
                    soup_server_message_set_response(msg, "image/png", SOUP_MEMORY_STATIC, reinterpret_cast<const char *>(png), sizeof png);
                }
                soup_server_message_unpause(msg);
                g_object_unref(msg);
                return G_SOURCE_REMOVE;
            }, g_object_ref(m));
        }, this, nullptr);
        soup_server_listen_local(server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, nullptr);
        GSList *uris = soup_server_get_uris(server);
        base = "http://127.0.0.1:" + std::to_string(g_uri_get_port(static_cast<GUri *>(uris->data)));
        g_slist_free_full(uris, reinterpret_cast<GDestroyNotify>(g_uri_unref));
    }
    ~Slow() { g_object_unref(server); }
    int place(const std::string &key) const
    {
        for (size_t i = 0; i < asked.size(); ++i)
            if (asked[i].find("/" + key + ".") != std::string::npos)
                return int(i);
        return -1;
    }
};

struct Bench {
    Slow server;
    std::string dir;
    ArtLoader *art;
    std::set<GObject *> front;   // the widgets on the page in front
    std::map<std::string, int> got, failed;
    Bench()
    {
        gchar *d = g_dir_make_tmp("loom-art-XXXXXX", nullptr);
        dir = d;
        g_free(d);
        setenv("LOOM_TEST_CACHE_DIR", dir.c_str(), 1);
        art = new ArtLoader;
        art->shown = [this](GObject *o) { return front.contains(o); };
        art->setArtBase(server.base);
    }
    ~Bench()
    {
        art->clearCache();
        delete art;
        std::filesystem::remove_all(dir);
    }
    GObject *ask(const std::string &key, bool inFront = false)
    {
        auto *o = static_cast<GObject *>(g_object_new(G_TYPE_OBJECT, nullptr));
        if (inFront)
            front.insert(o);
        art->load(key, 100, "1by1", o, [this, key](GdkTexture *) { ++got[key]; }, [this, key] { ++failed[key]; });
        return o;
    }
    template <typename F> bool until(F done, int ms = 20000)
    {
        const gint64 end = g_get_monotonic_time() + gint64(ms) * 1000;
        bool late = false;
        const guint t = g_timeout_add(guint(ms), +[](gpointer p) -> gboolean { *static_cast<bool *>(p) = true; return G_SOURCE_CONTINUE; }, &late);
        while (!done() && !late && g_get_monotonic_time() < end)
            g_main_context_iteration(nullptr, TRUE);
        g_source_remove(t);
        return done();
    }
};

} // namespace

TEST_CASE(the_page_in_front_comes_first)
{
    Bench b;
    std::vector<GObject *> all;
    for (int i = 0; i < 150; ++i)
        all.push_back(b.ask("home" + std::to_string(i)));
    for (int i = 0; i < 6; ++i)
        all.push_back(b.ask("album" + std::to_string(i), true));
    CHECK(b.until([&] { return b.got.size() == 156; }));
    int last = 0;
    for (int i = 0; i < 6; ++i)
        last = std::max(last, b.server.place("album" + std::to_string(i)));
    printf("the last picture in front was number %d of %d asked for\n", last + 1, int(b.server.asked.size()));
    CHECK(last < 12);   // six were already on their way
    CHECK_EQ(b.server.asked.size(), size_t(156));
    for (GObject *o : all)
        g_object_unref(o);
}

TEST_CASE(a_page_that_comes_back_goes_first_again)
{
    Bench b;
    std::vector<GObject *> all;
    for (int i = 0; i < 60; ++i)
        all.push_back(b.ask("home" + std::to_string(i)));
    b.front.insert(all[59]);                       // scrolled to, or its page shown again, after it was asked for
    all.push_back(b.ask("home58", true));           // the same picture for somebody in front
    CHECK(b.until([&] { return b.got.size() == 60; }));
    CHECK(b.server.place("home59") < 12);
    CHECK(b.server.place("home58") < 12);
    CHECK_EQ(b.got["home58"], 2);
    CHECK_EQ(b.server.asked.size(), size_t(60));
    for (GObject *o : all)
        g_object_unref(o);
}

TEST_CASE(nothing_is_fetched_for_a_widget_that_is_gone)
{
    Bench b;
    std::vector<GObject *> all;
    for (int i = 0; i < 100; ++i)
        all.push_back(b.ask("p" + std::to_string(i)));
    for (int i = 0; i < 80; ++i)
        g_object_unref(all[size_t(i)]);
    CHECK(b.until([&] { return b.got.size() == 20; }));
    CHECK(b.server.asked.size() <= 26);
    GObject *again = b.ask("p50");   // and it can be asked for again
    CHECK(b.until([&] { return b.got["p50"] == 1; }));
    g_object_unref(again);
    for (int i = 80; i < 100; ++i)
        g_object_unref(all[size_t(i)]);
}

TEST_CASE(a_busy_server_is_asked_again)
{
    Bench b;
    for (int i = 0; i < 8; ++i)
        b.server.refuse["/image/busy" + std::to_string(i) + ".1by1_100.jpg"] = 1;
    std::vector<GObject *> all;
    for (int i = 0; i < 20; ++i)
        all.push_back(b.ask((i < 8 ? "busy" : "free") + std::to_string(i)));
    CHECK(b.until([&] { return b.got.size() == 20; }));
    CHECK(b.failed.empty());
    CHECK_EQ(b.server.asked.size(), size_t(28));
    for (GObject *o : all)
        g_object_unref(o);
}

HARNESS_MAIN()
