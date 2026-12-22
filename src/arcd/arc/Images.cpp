#include "Images.h"

#include "Crypto.h"

#include "base/Log.h"
#include "base/System.h"

#include <algorithm>
#include <filesystem>

namespace arc {

using namespace loom::base;

Images::Images(Session &session, const Config &config) : m_session(session), m_dir(config.cacheDir + "/images")
{
    mkpath(m_dir, 0700);
}

void Images::registerCalls(ipc::Server &server)
{
    server.addCall("image", [this](const Json &args, ipc::Reply reply) {
        get(jstr(args, "uri"), jstrOr(args, "scale", "300sq"), [reply](bool ok, const std::string &r) {
            reply(ok, ok ? Json {{"path", r}} : Json(r));
        });
    });
}

std::string Images::fileFor(const std::string &uri, const std::string &scale) const
{
    // The key ("umlaaaaa") and extension when the URI has the usual shape, else a hash.
    std::string name;
    const size_t slash = uri.find("image/");
    if (slash != std::string::npos) {
        std::string rest = uri.substr(slash + 6);
        const size_t q = rest.find('?');
        if (q != std::string::npos)
            rest.resize(q);
        const size_t dot = rest.find('.');
        const size_t ext = rest.rfind('.');
        const std::string key = rest.substr(0, dot);
        const std::string e = ext == std::string::npos ? std::string() : rest.substr(ext);
        bool clean = !key.empty() && key.size() < 64;
        for (char c : key)
            clean = clean && (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-');
        if (clean && e.size() <= 5)
            name = key + "." + scale + e;
    }
    if (name.empty())
        name = toHex(crypto::sha256(uri + "|" + scale)).substr(0, 32) + ".img";
    for (auto &c : name)
        if (c == '/')
            c = '_';
    return m_dir + "/" + name;
}

void Images::addFallbackDir(const std::string &dir)
{
    if (std::find(m_fallback.begin(), m_fallback.end(), dir) == m_fallback.end())
        m_fallback.push_back(dir);
}

// A downloaded cover of the same image at any size ("<key>.<scale>.<ext>").
std::string Images::fallbackFor(const std::string &uri) const
{
    const std::string name = fileFor(uri, "x");
    const std::string base = name.substr(name.rfind('/') + 1);
    const size_t dot = base.find('.');
    if (dot == std::string::npos || base.ends_with(".img"))
        return {};
    const std::string key = base.substr(0, dot + 1);
    for (const auto &dir : m_fallback) {
        std::error_code ec;
        for (const auto &e : std::filesystem::directory_iterator(dir, ec))
            if (e.path().filename().string().starts_with(key))
                return e.path().string();
    }
    return {};
}

std::string Images::cached(const std::string &uri, const std::string &scale) const
{
    const std::string f = fileFor(uri, scale);
    return fileExists(f) ? f : std::string();
}

void Images::get(const std::string &uri, const std::string &scale, std::function<void(bool, const std::string &)> done)
{
    if (uri.empty())
        return done(false, "uri required");
    const std::string file = fileFor(uri, scale);
    if (fileExists(file))
        return done(true, file);
    auto &waiters = m_waiting[file];
    waiters.push_back(std::move(done));
    if (waiters.size() > 1)
        return;
    std::string url = uri.starts_with("api:") ? m_session.core().expandApiUri(uri, scale) : fillImageTokens(uri, scale);
    auto finish = [this, file, uri](bool ok, const std::string &r) {
        std::string res = r;
        if (!ok)
            if (std::string fb = fallbackFor(uri); !fb.empty()) {
                ok = true;
                res = fb;
            }
        auto w = std::move(m_waiting[file]);
        m_waiting.erase(file);
        for (auto &fn : w)
            fn(ok, res);
    };
    if (url.starts_with("api:") || m_session.forcedOffline())
        return finish(false, "not connected");
    http::Request r;
    if (m_session.core().isCoreUrl(url)) {
        r = m_session.core().coreRequest(url);
    } else {
        r.url = url;
        m_session.cloud().applyCloudTls(r);
        r.followRedirects = true;
    }
    r.timeoutMs = 30000;
    http::Client::instance().send(r, [file, finish](http::Response &resp) {
        if (!resp.ok() || resp.body.empty())
            return finish(false, resp.error.empty() ? "HTTP " + std::to_string(resp.status) : resp.error);
        std::string err;
        if (!writeFileAtomic(file, resp.body, mode_t(0600), &err))
            return finish(false, err);
        finish(true, file);
    });
}

} // namespace arc
