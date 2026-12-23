// Async cover-art fetcher (libsoup-3.0 -> GdkTexture) with an in-memory cache.
#pragma once

#include <gtk/gtk.h>
#include <libsoup/soup.h>

#include <functional>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

namespace loom::gtk {

class ArtLoader {
public:
    using Done = std::function<void(GdkTexture *)>;

    explicit ArtLoader(const char *folder = "loom-gtk");   // under the user's cache folder
    ~ArtLoader();

    void setArtBase(const std::string &base);
    // Settings > Clear image cache: forget every picture held in memory and on disk (shown ones come back as they are asked
    // for again).
    void clearCache();
    // The disk cache's index, written when the app quits (the pictures themselves are written as they arrive).
    void saveCache();
    size_t cacheSize() const { return m_cache.size(); }
    bool hasBase() const { return !m_artBase.empty(); }
    std::string urlFor(const std::string &key, int size, const std::string &aspect) const;
    // Calls done (on the main loop) with the texture unless guard was finalized first. failed is called instead when there is no
    // picture to be had (or no key).
    using Failed = std::function<void()>;
    void load(const std::string &key, int size, const std::string &aspect, GObject *guard, Done done, Failed failed = {});
    void loadInto(GtkPicture *picture, const std::string &key, int size = 300, const std::string &aspect = "1by1");

private:
    struct Request {
        std::string key;
        int size;
        std::string aspect;
        GObject *guard;
        Done done;
        Failed failed;
    };
    struct Waiter {
        GObject *guard;
        Done done;
        Failed failed;
    };
public:   // named by the decode job
    struct Fetch {
        ArtLoader *self;
        std::string url;
        std::list<Waiter> waiters;
        SoupMessage *msg = nullptr;   // the request in flight (its status says whether to retry)
        int tries = 0;
    };
private:
    void launch(Fetch *f);
    void decode(Fetch *f, GBytes *bytes, guint status);   // takes bytes
    void start(const Request &r);
    static void onFetchDone(GObject *src, GAsyncResult *res, gpointer userData);
    void finishFetch(Fetch *f, GdkTexture *tex, guint status);
    void cache(const std::string &url, GdkTexture *tex);

    SoupSession *m_session = nullptr;
    SoupCache *m_disk = nullptr;   // the Core's pictures on disk (Cache-Control: max-age, ETag), as the Qt frontends keep them
    std::string m_artBase;
    std::unordered_map<std::string, GdkTexture *> m_cache;
    std::list<std::string> m_order;
    std::unordered_map<std::string, Fetch *> m_inflight;
    std::list<Request> m_deferred;
};

} // namespace loom::gtk
