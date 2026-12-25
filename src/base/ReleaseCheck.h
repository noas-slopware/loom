// "Is there a newer Loom?" for the AppImages, which no package manager updates. A release build carries its tag
// (packaging/appimage/build-appimage.sh); Settings > About asks the daemon, which reads GitHub's release list. Header-only:
// loomd and arcd each have their own HTTP client.
#pragma once

#include "Json.h"

#include <string>

namespace loom::base {

inline constexpr const char *kReleasesUrl = "https://api.github.com/repos/noas-slopware/loom/releases?per_page=30";

// The prop `loomRelease` from GitHub's answer (newest first, betas included): {current, newest, url}, `newest` empty while
// `current` is the newest one. A tag the list doesn't have says nothing.
inline Json releaseNews(const Json &releases, const std::string &current)
{
    Json out{{"current", current}, {"newest", ""}, {"url", ""}};
    if (!releases.is_array() || current.empty())
        return out;
    const Json *newest = nullptr;
    for (const Json &r : releases) {
        const std::string tag = jstr(r, "tag_name");
        if (tag.empty() || jbool(r, "draft"))
            continue;
        if (tag == current) {
            if (newest) {
                out["newest"] = jstr(*newest, "tag_name");
                // Only ever the project's own page: the frontends open it in the browser.
                out["url"] = "https://github.com/noas-slopware/loom/releases/tag/" + jstr(*newest, "tag_name");
            }
            return out;
        }
        if (!newest)
            newest = &r;
    }
    return out;
}

} // namespace loom::base
