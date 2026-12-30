#include "ArtLoader.h"

#include "Backdrop.h"

#include <algorithm>

namespace loom::gtk {

namespace {
constexpr size_t kCacheMax = 400;
constexpr int kAtOnce = 6;   // from the Core, and as many from the web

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

ArtLoader::ArtLoader(const char *folder)
{
    m_session = SOUP_SESSION(g_object_new(SOUP_TYPE_SESSION, "max-conns-per-host", kAtOnce, "max-conns", 2 * kAtOnce, nullptr));
    shown = [](GObject *o) { return GTK_IS_WIDGET(o) && gtk_widget_get_mapped(GTK_WIDGET(o)); };
    // Pictures stay on disk between runs, so a start or a page shown again doesn't fetch them from the Core again (#20). The
    // Core answers with Cache-Control max-age and an ETag. A test run (base/TestIsolation.h) keeps its own folder.
    const char *test = g_getenv("LOOM_TEST_CACHE_DIR");
    gchar *dir = test && *test ? g_build_filename(test, "gtk-art", nullptr) : g_build_filename(g_get_user_cache_dir(), folder, "art", nullptr);
    m_disk = soup_cache_new(dir, SOUP_CACHE_SINGLE_USER);
    g_free(dir);
    soup_cache_set_max_size(m_disk, 512u * 1024 * 1024);
    soup_cache_load(m_disk);
    soup_session_add_feature(m_session, SOUP_SESSION_FEATURE(m_disk));
}

void ArtLoader::saveCache()
{
    if (m_disk)
        soup_cache_dump(m_disk);
}

ArtLoader::~ArtLoader()
{
    for (Fetch *f : m_waiting) {
        for (Waiter &w : f->waiters)
            dropGuard(&w.guard);
        delete f;
    }
    for (auto &[k, tex] : m_cache)
        g_object_unref(tex);
    m_cache.clear();
    g_clear_object(&m_session);
    g_clear_object(&m_disk);
}

void ArtLoader::clearCache()
{
    for (auto &[k, tex] : m_cache)
        g_object_unref(tex);
    m_cache.clear();
    m_order.clear();
    if (m_disk) {
        soup_cache_clear(m_disk);
        soup_cache_dump(m_disk);
    }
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

namespace {
bool isData(const std::string &key) { return key.rfind("data:", 0) == 0; }
}

std::string ArtLoader::urlFor(const std::string &key, int size, const std::string &aspect) const
{
    if (isData(key))   // the picture itself, in the key
        return key;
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

void ArtLoader::load(const std::string &key, int size, const std::string &aspect, GObject *guard, Done done, Failed failed)
{
    if (key.empty()) {
        if (failed)
            failed();
        return;
    }
    Request r{key, size, aspect, guard, std::move(done), std::move(failed)};
    const bool remote = isData(key) || key.rfind("http", 0) == 0 || key.rfind("//", 0) == 0;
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
        it->second->waiters.push_back({r.guard, r.done, r.failed});
        addGuard(&it->second->waiters.back().guard);
        return;
    }
    auto *f = new Fetch{this, url, {}};
    f->waiters.push_back({r.guard, r.done, r.failed});
    m_inflight[url] = f;
    addGuard(&f->waiters.back().guard);
    launch(f);
}

void ArtLoader::launch(Fetch *f)
{
    if (isData(f->url)) {
        GBytes *bytes = soup_uri_decode_data_uri(f->url.c_str(), nullptr);
        if (bytes && g_bytes_get_size(bytes) > 0) {
            decode(f, bytes, 404);   // a picture that doesn't decode won't on a second try either
            return;
        }
        if (bytes)
            g_bytes_unref(bytes);
        finishFetch(f, nullptr, 404);
        return;
    }
    f->core = !m_artBase.empty() && f->url.starts_with(m_artBase);
    m_waiting.push_back(f);
    next();
}

// Which picture is fetched next is decided when there is room for it, not when it was asked for: a page opened while another one's
// pictures are on their way doesn't wait for them. First what is on the page in front, then the rest, each in the order they were
// asked for. A picture nobody is there for any more is not fetched.
void ArtLoader::next()
{
    for (const bool core : {true, false})
        while (m_running[core] < kAtOnce) {
            auto pick = m_waiting.end();
            for (auto it = m_waiting.begin(); it != m_waiting.end();) {
                Fetch *f = *it;
                f->waiters.remove_if([](const Waiter &w) { return !w.guard; });
                if (f->waiters.empty()) {
                    m_inflight.erase(f->url);
                    delete f;
                    it = m_waiting.erase(it);
                    continue;
                }
                if (f->core == core) {
                    if (std::any_of(f->waiters.begin(), f->waiters.end(), [this](const Waiter &w) { return shown(w.guard); })) {
                        pick = it;
                        break;
                    }
                    if (pick == m_waiting.end())
                        pick = it;
                }
                ++it;
            }
            if (pick == m_waiting.end())
                break;
            Fetch *f = *pick;
            m_waiting.erase(pick);
            f->msg = soup_message_new("GET", f->url.c_str());
            if (!f->msg) {
                finishFetch(f, nullptr, 404);
                continue;
            }
            ++m_running[core];
            soup_session_send_and_read_async(m_session, f->msg, G_PRIORITY_DEFAULT, nullptr, &ArtLoader::onFetchDone, f);
        }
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

// The picture is decoded in a worker thread (a JPEG is a few ms on a desktop and tens on a phone: not on the main loop,
// where it would stall scrolling); the texture comes back to the main loop to be cached and handed out.
struct DecodeJob {
    ArtLoader *self;
    ArtLoader::Fetch *fetch;
    GBytes *bytes;
    guint status;
};

void ArtLoader::decode(Fetch *f, GBytes *bytes, guint status)
{
    auto *job = new DecodeJob{this, f, bytes, status};
    GTask *task = g_task_new(nullptr, nullptr, +[](GObject *, GAsyncResult *r, gpointer ud) {
        auto *j = static_cast<DecodeJob *>(ud);
        GdkTexture *tex = GDK_TEXTURE(g_task_propagate_pointer(G_TASK(r), nullptr));
        j->self->finishFetch(j->fetch, tex, j->status);
        if (tex)
            g_object_unref(tex);
        g_bytes_unref(j->bytes);
        delete j;
    }, job);
    g_task_set_task_data(task, job, nullptr);
    g_task_run_in_thread(task, +[](GTask *t, gpointer, gpointer td, GCancellable *) {
        auto *j = static_cast<DecodeJob *>(td);
        GdkTexture *tex = gdk_texture_new_from_bytes(j->bytes, nullptr);
        g_task_return_pointer(t, tex, nullptr);
    });
    g_object_unref(task);
}

void ArtLoader::onFetchDone(GObject *src, GAsyncResult *res, gpointer userData)
{
    auto *f = static_cast<Fetch *>(userData);
    ArtLoader *self = f->self;
    --self->m_running[f->core];
    GError *err = nullptr;
    GBytes *bytes = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);
    const guint status = f->msg ? soup_message_get_status(f->msg) : 0;
    if (err)
        g_error_free(err);
    g_clear_object(&f->msg);
    if (bytes && g_bytes_get_size(bytes) > 0 && status >= 200 && status < 300) {
        self->decode(f, bytes, status);
        self->next();
        return;
    }
    if (bytes)
        g_bytes_unref(bytes);
    self->finishFetch(f, nullptr, status);
    self->next();
}

void ArtLoader::finishFetch(Fetch *f, GdkTexture *tex, guint status)
{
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
    m_inflight.erase(f->url);
    if (tex)
        cache(f->url, tex);
    for (auto &w : f->waiters) {
        GObject *g = w.guard;
        dropGuard(&w.guard);
        if (!g)
            continue;
        if (tex && w.done)
            w.done(tex);
        else if (!tex && w.failed)
            w.failed();
    }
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

void ArtLoader::loadBackdrop(GtkPicture *picture, const std::string &key)
{
    if (!picture)
        return;
    // The latest cover asked for wins; an answer for an earlier one is dropped.
    const std::string want = key + "#backdrop";
    const char *had = static_cast<const char *>(g_object_get_data(G_OBJECT(picture), "art-key"));
    if (had && want == had)
        return;   // shown, or on its way
    g_object_set_data_full(G_OBJECT(picture), "art-key", g_strdup(want.c_str()), g_free);
    if (key.empty()) {
        gtk_picture_set_paintable(picture, nullptr);
        return;
    }
    static auto show = +[](GtkPicture *p, const std::string &want, GdkTexture *tex) {
        const char *cur = static_cast<const char *>(g_object_get_data(G_OBJECT(p), "art-key"));
        if (cur && want == cur)
            gtk_picture_set_paintable(p, GDK_PAINTABLE(tex));
    };
    if (const auto it = m_cache.find(want); it != m_cache.end()) {
        show(picture, want, it->second);
        return;
    }
    auto failed = [picture, want] {   // asked for again the next time
        const char *cur = static_cast<const char *>(g_object_get_data(G_OBJECT(picture), "art-key"));
        if (cur && want == cur)
            g_object_set_data(G_OBJECT(picture), "art-key", nullptr);
    };
    load(key, 400, "1by1", G_OBJECT(picture), [this, picture, want](GdkTexture *cover) {
        struct Job {
            ArtLoader *self;
            GWeakRef picture;
            std::string want;
        };
        auto *job = new Job{this, {}, want};
        g_weak_ref_init(&job->picture, picture);
        GTask *task = g_task_new(nullptr, nullptr, +[](GObject *, GAsyncResult *r, gpointer ud) {
            auto *j = static_cast<Job *>(ud);
            auto *tex = static_cast<GdkTexture *>(g_task_propagate_pointer(G_TASK(r), nullptr));
            auto *p = static_cast<GtkPicture *>(g_weak_ref_get(&j->picture));
            if (tex) {
                j->self->cache(j->want, tex);
                if (p)
                    show(p, j->want, tex);
                g_object_unref(tex);
            }
            g_clear_object(&p);
            g_weak_ref_clear(&j->picture);
            delete j;
        }, job);
        g_task_set_task_data(task, g_object_ref(cover), g_object_unref);
        g_task_run_in_thread(task, +[](GTask *t, gpointer, gpointer td, GCancellable *) {
            auto *cover = GDK_TEXTURE(td);
            const int w = gdk_texture_get_width(cover), h = gdk_texture_get_height(cover);
            GdkTextureDownloader *dl = gdk_texture_downloader_new(cover);
            gdk_texture_downloader_set_format(dl, GDK_MEMORY_R8G8B8A8_PREMULTIPLIED);
            gsize stride = 0;
            GBytes *data = gdk_texture_downloader_download_bytes(dl, &stride);
            gdk_texture_downloader_free(dl);
            const Pixels px = backdropPixels(static_cast<const uint8_t *>(g_bytes_get_data(data, nullptr)), w, h, stride);
            g_bytes_unref(data);
            GBytes *small = g_bytes_new(px.rgb.data(), px.rgb.size());
            GdkTexture *tex = gdk_memory_texture_new(px.width, px.height, GDK_MEMORY_R8G8B8, small, gsize(px.width) * 3);
            g_bytes_unref(small);
            g_task_return_pointer(t, tex, g_object_unref);
        });
        g_object_unref(task);
    }, failed);
}

} // namespace loom::gtk
