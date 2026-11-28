#include "ArtLoader.h"

#include <algorithm>

namespace loom::gtk {

namespace {
constexpr size_t kCacheMax = 400;

void addGuard(GObject **slot)
{
    if (*slot)
        g_object_add_weak_pointer(*slot, reinterpret_cast<gpointer *>(slot));
}
void dropGuard(GObject **slot)
{
    if (*slot)
        g_object_remove_weak_pointer(*slot, reinterpret_cast<gpointer *>(slot));
}
} // namespace

ArtLoader::ArtLoader()
{
    m_session = SOUP_SESSION(g_object_new(SOUP_TYPE_SESSION, "max-conns-per-host", 6, nullptr));
}

ArtLoader::~ArtLoader()
{
    for (auto &[k, tex] : m_cache)
        g_object_unref(tex);
    m_cache.clear();
    g_clear_object(&m_session);
}

void ArtLoader::setArtBase(const std::string &base)
{
    m_artBase = base;
    if (m_artBase.empty())
        return;
    while (!m_deferred.empty()) {
        Request r = m_deferred.front();
        if (m_deferred.front().guard)
            g_object_remove_weak_pointer(m_deferred.front().guard, reinterpret_cast<gpointer *>(&m_deferred.front().guard));
        m_deferred.pop_front();
        if (r.guard)
            start(r);
    }
}

std::string ArtLoader::urlFor(const std::string &key, int size, const std::string &aspect) const
{
    if (key.rfind("http://", 0) == 0 || key.rfind("https://", 0) == 0)
        return key;
    if (key.rfind("//", 0) == 0)
        return "https:" + key;
    if (m_artBase.empty() || key.empty())
        return {};
    if (key.rfind("api:", 0) == 0) {
        const int s = size > 0 ? size : 1000;
        return m_artBase + "/api/image/" + key.substr(4) + "?scale=fit&width=" + std::to_string(s) + "&height=" + std::to_string(s);
    }
    const std::string asp = aspect.empty() ? "1by1" : aspect;
    return size > 0 ? m_artBase + "/image/" + key + "." + asp + "_" + std::to_string(size) + ".jpg"
                    : m_artBase + "/image/" + key + ".jpg";
}

void ArtLoader::load(const std::string &key, int size, const std::string &aspect, GObject *guard, Done done)
{
    if (key.empty())
        return;
    Request r{key, size, aspect, guard, std::move(done)};
    const bool remote = key.rfind("http", 0) == 0 || key.rfind("//", 0) == 0;
    if (!remote && m_artBase.empty()) {
        m_deferred.push_back(std::move(r));
        Request &d = m_deferred.back();
        if (d.guard)
            g_object_add_weak_pointer(d.guard, reinterpret_cast<gpointer *>(&d.guard));
        return;
    }
    start(r);
}

void ArtLoader::start(const Request &r)
{
    const std::string url = urlFor(r.key, r.size, r.aspect);
    if (url.empty())
        return;
    if (auto it = m_cache.find(url); it != m_cache.end()) {
        if (r.done)
            r.done(it->second);
        return;
    }
    if (auto it = m_inflight.find(url); it != m_inflight.end()) {
        it->second->waiters.emplace_back(r.guard, r.done);
        addGuard(&it->second->waiters.back().first);
        return;
    }
    auto *f = new Fetch{this, url, {}};
    f->waiters.emplace_back(r.guard, r.done);
    m_inflight[url] = f;
    addGuard(&f->waiters.back().first);
    launch(f);
}

void ArtLoader::launch(Fetch *f)
{
    f->msg = soup_message_new("GET", f->url.c_str());
    if (!f->msg) {
        m_inflight.erase(f->url);
        for (auto &w : f->waiters)
            dropGuard(&w.first);
        delete f;
        return;
    }
    soup_session_send_and_read_async(m_session, f->msg, G_PRIORITY_DEFAULT, nullptr, &ArtLoader::onFetchDone, f);
}

void ArtLoader::cache(const std::string &url, GdkTexture *tex)
{
    if (auto it = m_cache.find(url); it != m_cache.end()) {
        g_object_unref(it->second);
        it->second = GDK_TEXTURE(g_object_ref(tex));
        return;
    }
    m_cache[url] = GDK_TEXTURE(g_object_ref(tex));
    m_order.push_back(url);
    while (m_order.size() > kCacheMax) {
        const std::string old = m_order.front();
        m_order.pop_front();
        if (auto it = m_cache.find(old); it != m_cache.end()) {
            g_object_unref(it->second);
            m_cache.erase(it);
        }
    }
}

void ArtLoader::onFetchDone(GObject *src, GAsyncResult *res, gpointer userData)
{
    auto *f = static_cast<Fetch *>(userData);
    ArtLoader *self = f->self;
    GError *err = nullptr;
    GBytes *bytes = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);
    GdkTexture *tex = nullptr;
    const guint status = f->msg ? soup_message_get_status(f->msg) : 0;
    if (err)
        g_error_free(err);
    if (bytes) {
        if (g_bytes_get_size(bytes) > 0 && status >= 200 && status < 300)
            tex = gdk_texture_new_from_bytes(bytes, nullptr);
        g_bytes_unref(bytes);
    }
    g_clear_object(&f->msg);
    // The Core answers a picture it hasn't got ready yet (a streaming cover it still fetches, a
    // busy image server) with an error, and a 404 only when there is none: ask again for the former.
    if (!tex && status != 404 && ++f->tries < 4) {
        g_timeout_add(500u * guint(f->tries), +[](gpointer d) -> gboolean {
            auto *fetch = static_cast<Fetch *>(d);
            fetch->self->launch(fetch);
            return G_SOURCE_REMOVE;
        }, f);
        return;
    }
    self->m_inflight.erase(f->url);
    if (tex)
        self->cache(f->url, tex);
    for (auto &w : f->waiters) {
        GObject *g = w.first;
        dropGuard(&w.first);
        if (tex && w.second && g)
            w.second(tex);
    }
    if (tex)
        g_object_unref(tex);
    delete f;
}

void ArtLoader::loadInto(GtkPicture *picture, const std::string &key, int size, const std::string &aspect)
{
    if (!picture)
        return;
    if (key.empty()) {
        gtk_picture_set_paintable(picture, nullptr);
        return;
    }
    // The picture may be reused for another key before this answer lands: remember the latest.
    g_object_set_data_full(G_OBJECT(picture), "art-key", g_strdup((key + "#" + std::to_string(size)).c_str()), g_free);
    const std::string want = key + "#" + std::to_string(size);
    load(key, size, aspect, G_OBJECT(picture), [picture, want](GdkTexture *tex) {
        const char *cur = static_cast<const char *>(g_object_get_data(G_OBJECT(picture), "art-key"));
        if (cur && want == cur)
            gtk_picture_set_paintable(picture, GDK_PAINTABLE(tex));
    });
}

} // namespace loom::gtk
