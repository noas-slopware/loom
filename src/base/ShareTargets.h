// The compose pages of Mastodon and Bluesky with a text filled in (header-only: the Qt and GTK frontends both use it).
// Mastodon's own share page asks which server the person is on and remembers it; the text sits after the '#', so it is never
// sent to that page's server. Neither page takes a picture: a share card is copied to the clipboard to paste into the post.
#pragma once

#include <string>
#include <string_view>

namespace loom::share {

inline std::string percentEncoded(std::string_view s)
{
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : s) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.' || c == '~')
            out += char(c);
        else
            (out += '%') += hex[c >> 4], out += hex[c & 15];
    }
    return out;
}

// service: "mastodon" or "bluesky"; anything else gives an empty string.
inline std::string composeUrl(std::string_view service, std::string_view text)
{
    if (service == "mastodon")
        return "https://share.joinmastodon.org/#text=" + percentEncoded(text);
    if (service == "bluesky")
        return "https://bsky.app/intent/compose?text=" + percentEncoded(text);
    return {};
}

} // namespace loom::share
