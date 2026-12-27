#include "Localization.h"
#include "Wire.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

namespace loom::intern2 {

namespace {

struct SupportedLanguage {
    std::string_view tag;
    std::string_view scripts;   // space separated, lower-cased like LocalizationPicker.EnsureInit does
};

// Supported metadata languages and their scripts.
// Source: RoonServer/Appliance/languages.json (version 1) inside
// RoonServer_linuxx64.tar.bz2; the client loads the same file through
// AppEnvironment.PathForResource("languages.json") in
// Roon.Broker.Api.LocalizationPicker.EnsureInit (decomp/client/Roon.Broker.Api/
// Roon.Broker.Api/LocalizationPicker.cs, lines 150-168), lower-casing every script.
constexpr SupportedLanguage kSupportedLanguages[] = {
    {"en", "latn"},      {"de", "latn"},      {"fr", "latn"}, {"nl", "latn"},      {"ru", "cyrl"},
    {"it", "latn"},      {"pl", "latn"},      {"hu", "latn"}, {"zh-Hans", "hans"}, {"sv", "latn"},
    {"ja", "jpan"},      {"no", "latn"},      {"ko", "kore"}, {"es", "latn"},      {"da", "latn"},
    {"vi", "hani latn"}, {"zh-Hant", "hant"}, {"th", "thai"}, {"pt", "latn"},      {"pt-BR", "latn"},
    {"uk", "cyrl"},      {"en-simple", "latn"},
};

bool contains(const std::vector<std::string> &list, std::string_view s)
{
    return std::ranges::find(list, s) != list.end();
}

bool hasScript(const std::string &tag, std::string_view script)
{
    for (const auto &l : kSupportedLanguages) {
        if (l.tag == tag)
            return l.scripts.find(script) != std::string_view::npos;   // all of them have four letters
    }
    return false;
}

// Roon.Broker.Api.LocalizationPicker.GetLocalizationPicker: build the effective list.
std::vector<std::string> effectiveLanguages(std::vector<std::string> sel)
{
    for (size_t i = 0; i < sel.size(); ++i) {
        if (hasScript(sel[i], "latn")) {
            sel.insert(sel.begin() + ptrdiff_t(i) + 1, "latn");
            break;
        }
    }
    for (size_t i = sel.size(); i-- > 0;) {
        if (hasScript(sel[i], "cyrl")) {
            sel.insert(sel.begin() + ptrdiff_t(i) + 1, "cyrl");
            break;
        }
    }
    return sel;
}

// Roon.Metadata.LocalizationPicker, minus the ">" UI-language term rewrite
// (needs Roon's localization dictionary, which we do not have).
class Scorer {
public:
    explicit Scorer(const std::vector<std::string> &selected)
    {
        int num = kNativeScore - 10;
        for (const std::string &l : selected) {
            if (l.starts_with('>'))
                continue;   // UI language marker, only used by the dictionary rewrite
            if (!scoreOf(l))
                m_scores.emplace_back(l, --num);
        }
    }

    int languageScore(const std::string &lang, bool isNative, const std::string &type) const
    {
        if (lang == "*")
            return 1;
        const int *score = scoreOf(lang);
        if (!score)
            return 0;
        const bool scriptTag = lang == "latn" || lang == "cyrl";
        if (isNative && type == "artistName" && !scriptTag)
            return kNativeScore;
        if (isNative && type != "artistName")
            return kNativeScore;
        return *score;
    }

    int textScore(const LocalizedText &t, const std::string &type) const
    {
        if (t.languages.empty())
            return 0;
        const bool artist = type == "artistName";
        const bool native = artist ? t.isNative : contains(t.languages, "*");
        int best = 0;   // Max() over scores that are all >= 0
        for (const std::string &l : t.languages)
            best = std::max(best, languageScore(l, native, type));
        return best;
    }

    // The best one; the first when nothing scores above 0.
    LocalizedText *pick(std::vector<LocalizedText> &items, const std::string &type) const
    {
        int best = 0;
        LocalizedText *pick = &items.front();
        for (LocalizedText &t : items) {
            const int score = textScore(t, type);
            if (score > best) {
                best = score;
                pick = &t;
            }
        }
        return pick;
    }

private:
    const int *scoreOf(const std::string &lang) const
    {
        for (const auto &[l, score] : m_scores)
            if (l == lang)
                return &score;
        return nullptr;
    }
    static constexpr int kNativeScore = 1000;
    std::vector<std::pair<std::string, int>> m_scores;   // a handful
};

} // namespace

std::vector<LocalizedText> decodeLocalizedList(const Bytes &listBytes)
{
    std::vector<LocalizedText> out;
    BinaryReader r(listBytes);
    const int32_t count = r.integer();
    if (!r.ok() || count <= 0)
        return out;
    for (int32_t i = 0; i < count && !r.atEnd(); ++i) {
        const uint64_t marker = r.flexLong();
        if (!r.ok())
            break;
        if (marker == 0)
            continue;   // null element
        if (marker != 1)
            break;      // by-reference elements are not expected here
        r.integer();    // typeId
        const int32_t len = r.integer();
        if (!r.ok() || len < 0)
            break;
        const bool truncated = len > r.remaining();
        const Bytes body = r.bytes(truncated ? r.remaining() : len);   // best effort when cut short

        BinaryReader s(body);
        LocalizedText t;
        bool any = false;
        for (;;) {
            const uint32_t idx = s.flexInt();
            if (!s.ok() || idx == 0)
                break;
            bool parsed = false;
            if (idx == 1) {
                const int32_t blen = s.integer();
                if (!s.ok() || blen < 0)
                    break;
                const Bytes sub = s.bytes(std::min<int64_t>(blen, s.remaining()));
                BinaryReader lr(sub);
                const int32_t n = lr.integer();
                std::vector<std::string> langs;
                for (int32_t k = 0; k < n && lr.ok(); ++k) {
                    auto str = lr.string();
                    if (!str)
                        break;
                    langs.push_back(std::move(*str));
                }
                if (int64_t(blen) > int64_t(sub.size()))
                    s.bytes(-1);   // the member itself was cut: poison, keep what we got
                t.languages = std::move(langs);
                parsed = true;
            } else if (idx == 2) {
                auto str = s.string();
                if (!str)
                    break;
                t.text = std::move(*str);
                parsed = true;
            } else if (idx == 3) {
                const auto str = s.string();
                if (!s.ok())
                    break;
                t.sortKey = str.value_or(std::string());
                parsed = true;
            } else if (idx == 4) {
                const bool v = s.boolean();
                if (!s.ok())
                    break;
                t.isNative = v;
                parsed = true;
            } else {
                break;   // unknown member: cannot size it
            }
            any = any || parsed;
        }
        if (any)
            out.push_back(std::move(t));
        if (truncated)
            break;
    }
    return out;
}

LocalizedText pickLocalization(const std::vector<LocalizedText> &items, const std::vector<std::string> &selectedLanguages,
                               const std::string &type)
{
    if (items.empty())
        return {};
    std::vector<LocalizedText> all = items;
    return std::move(*Scorer(effectiveLanguages(selectedLanguages)).pick(all, type));
}

std::string localizedName(const Value &lookupField, const std::vector<std::string> &selectedLanguages,
                          const std::string &fallback)
{
    if (!lookupField.isMap())
        return fallback;
    const Value &list = lookupField.get("List");
    if (!list.isBytes())
        return fallback;
    std::vector<LocalizedText> items = decodeLocalizedList(list.toByteArray());
    if (items.empty() || selectedLanguages.empty())
        return fallback;
    std::string text = std::move(Scorer(effectiveLanguages(selectedLanguages)).pick(items, lookupField.get("Type").toString())->text);
    return text.empty() ? fallback : text;
}

std::string nativeName(const Value &lookupField)
{
    const Bytes list = lookupField.get("List").toByteArray();
    if (list.empty())
        return {};
    for (const LocalizedText &t : decodeLocalizedList(list))
        if (t.isNative || contains(t.languages, "*"))
            return t.text;
    return {};
}

} // namespace loom::intern2
