// "Is there a newer Loom?" for the AppImages, which no package manager updates. A release build carries its tag
// (packaging/appimage/build-appimage.sh); Settings > About asks the daemon, which reads GitHub's releases. Header-only:
// loomd and arcd each have their own HTTP client.
#pragma once

#include "Json.h"

#include <functional>
#include <string>
#include <string_view>

namespace loom::base {

// The newest release only, betas included: one release is 60 KB of JSON, nearly all of it about its files.
inline constexpr const char *kNewestReleaseUrl = "https://api.github.com/repos/noas-slopware/loom/releases?per_page=1";
inline constexpr const char *kReleaseByTagUrl = "https://api.github.com/repos/noas-slopware/loom/releases/tags/";

// Fetches a URL; `done` gets the HTTP status (0 without an answer) and the body.
using ReleaseAsk = std::function<void(const std::string &url, std::function<void(int status, std::string_view body)> done)>;

// Calls `news` with the prop `loomRelease`: {current, newest, url}, `newest` empty while `current` is the newest one or was
// never released. No call without a clear answer.
inline void checkRelease(const std::string &current, ReleaseAsk ask, std::function<void(Json)> news)
{
    // It goes into a URL.
    if (current.empty() || current.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_") != std::string::npos)
        return;
    ask(kNewestReleaseUrl, [current, ask, news](int status, std::string_view body) {
        const std::string newest = status == 200 ? jstr(jat(parseJson(body), 0), "tag_name") : std::string();
        if (newest.empty())
            return;
        const Json none{{"current", current}, {"newest", ""}, {"url", ""}};
        if (newest == current) {
            news(none);
            return;
        }
        ask(kReleaseByTagUrl + current, [current, newest, none, news](int status, std::string_view) {
            if (status == 404)
                news(none);
            else if (status == 200)
                // Only ever the project's own page: the frontends open it in the browser.
                news({{"current", current}, {"newest", newest}, {"url", "https://github.com/noas-slopware/loom/releases/tag/" + newest}});
        });
    });
}

} // namespace loom::base
