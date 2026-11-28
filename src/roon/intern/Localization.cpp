#include "Localization.h"
#include "Wire.h"

#include <QHash>
#include <QVariantMap>

#include <algorithm>

namespace loom::intern {

using namespace Qt::StringLiterals;

namespace {

struct SupportedLanguage {
    QLatin1StringView tag;
    QLatin1StringView scripts;   // space separated, lower-cased like LocalizationPicker.EnsureInit does
};

// Supported metadata languages and their scripts.
// Source: RoonServer/Appliance/languages.json (version 1) inside
// RoonServer_linuxx64.tar.bz2; the client loads the same file through
// AppEnvironment.PathForResource("languages.json") in
// Roon.Broker.Api.LocalizationPicker.EnsureInit (decomp/client/Roon.Broker.Api/
// Roon.Broker.Api/LocalizationPicker.cs, lines 150-168), lower-casing every script.
constexpr SupportedLanguage kSupportedLanguages[] = {
    {"en"_L1, "latn"_L1},
    {"de"_L1, "latn"_L1},
    {"fr"_L1, "latn"_L1},
    {"nl"_L1, "latn"_L1},
    {"ru"_L1, "cyrl"_L1},
    {"it"_L1, "latn"_L1},
    {"pl"_L1, "latn"_L1},
    {"hu"_L1, "latn"_L1},
    {"zh-Hans"_L1, "hans"_L1},
    {"sv"_L1, "latn"_L1},
    {"ja"_L1, "jpan"_L1},
    {"no"_L1, "latn"_L1},
    {"ko"_L1, "kore"_L1},
    {"es"_L1, "latn"_L1},
    {"da"_L1, "latn"_L1},
    {"vi"_L1, "hani latn"_L1},
    {"zh-Hant"_L1, "hant"_L1},
    {"th"_L1, "thai"_L1},
    {"pt"_L1, "latn"_L1},
    {"pt-BR"_L1, "latn"_L1},
    {"uk"_L1, "cyrl"_L1},
    {"en-simple"_L1, "latn"_L1},
};

bool hasScript(const QString &tag, QLatin1StringView script)
{
    for (const auto &l : kSupportedLanguages) {
        if (QLatin1StringView(l.tag) == tag) {
            const QStringList scripts = QString::fromLatin1(l.scripts).split(u' ');
            return scripts.contains(script);
        }
    }
    return false;
}

// Roon.Broker.Api.LocalizationPicker.GetLocalizationPicker: build the effective list.
QStringList effectiveLanguages(QStringList sel)
{
    for (qsizetype i = 0; i < sel.size(); ++i) {
        if (hasScript(sel.at(i), "latn"_L1)) {
            sel.insert(i + 1, QStringLiteral("latn"));
            break;
        }
    }
    for (qsizetype i = sel.size() - 1; i >= 0; --i) {
        if (hasScript(sel.at(i), "cyrl"_L1)) {
            sel.insert(i + 1, QStringLiteral("cyrl"));
            break;
        }
    }
    return sel;
}

// Roon.Metadata.LocalizationPicker, minus the ">" UI-language term rewrite
// (needs Roon's localization dictionary, which we do not have).
class Scorer {
public:
    explicit Scorer(const QStringList &selected)
    {
        int num = kNativeScore - 10;
        for (const QString &l : selected) {
            if (l.startsWith(u'>'))
                continue;   // UI language marker, only used by the dictionary rewrite
            if (!m_scores.contains(l))
                m_scores.insert(l, --num);
        }
    }

    int languageScore(const QString &lang, bool isNative, const QString &type) const
    {
        if (lang.isNull())
            return 0;
        if (lang == QLatin1String("*"))
            return 1;
        const auto it = m_scores.constFind(lang);
        if (it == m_scores.cend())
            return 0;
        const bool scriptTag = lang == QLatin1String("latn") || lang == QLatin1String("cyrl");
        if (isNative && type == QLatin1String("artistName") && !scriptTag)
            return kNativeScore;
        if (isNative && type != QLatin1String("artistName"))
            return kNativeScore;
        return *it;
    }

    int textScore(const LocalizedText &t, const QString &type) const
    {
        if (t.languages.isEmpty())
            return 0;
        const bool artist = type == QLatin1String("artistName");
        const bool native = artist ? t.isNative : t.languages.contains(QLatin1String("*"));
        int best = 0;   // Max() over scores that are all >= 0
        for (const QString &l : t.languages)
            best = std::max(best, languageScore(l, native, type));
        return best;
    }

private:
    static constexpr int kNativeScore = 1000;
    QHash<QString, int> m_scores;
};

} // namespace

QList<LocalizedText> decodeLocalizedList(const QByteArray &listBytes)
{
    QList<LocalizedText> out;
    BinaryReader r(listBytes);
    const qint32 count = r.integer();
    if (!r.ok() || count <= 0)
        return out;
    for (qint32 i = 0; i < count && !r.atEnd(); ++i) {
        const quint64 marker = r.flexLong();
        if (!r.ok())
            break;
        if (marker == 0)
            continue;   // null element
        if (marker != 1)
            break;      // by-reference elements are not expected here
        r.integer();    // typeId
        const qint32 len = r.integer();
        if (!r.ok() || len < 0)
            break;
        const bool truncated = len > r.remaining();
        const QByteArray body = r.bytes(truncated ? r.remaining() : len);   // best effort when cut short

        BinaryReader s(body);
        LocalizedText t;
        bool any = false;
        for (;;) {
            const quint32 idx = s.flexInt();
            if (!s.ok() || idx == 0)
                break;
            bool parsed = false;
            if (idx == 1) {
                const qint32 blen = s.integer();
                if (!s.ok() || blen < 0)
                    break;
                const QByteArray sub = s.bytes(std::min<qsizetype>(blen, s.remaining()));
                BinaryReader lr(sub);
                const qint32 n = lr.integer();
                QStringList langs;
                for (qint32 k = 0; k < n && lr.ok(); ++k) {
                    const auto str = lr.string();
                    if (!str)
                        break;
                    langs.append(*str);
                }
                if (blen > sub.size())
                    s.bytes(-1);   // the member itself was cut: poison, keep what we got
                t.languages = langs;
                parsed = true;
            } else if (idx == 2) {
                const auto str = s.string();
                if (!str)
                    break;
                t.text = *str;
                parsed = true;
            } else if (idx == 3) {
                const auto str = s.string();
                if (!s.ok())
                    break;
                t.sortKey = str.value_or(QString());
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
            out.append(t);
        if (truncated)
            break;
    }
    return out;
}

LocalizedText pickLocalization(const QList<LocalizedText> &items, const QStringList &selectedLanguages,
                               const QString &type)
{
    if (items.isEmpty())
        return {};
    const Scorer scorer(effectiveLanguages(selectedLanguages));
    int best = 0;
    const LocalizedText *pick = &items.first();   // First() when nothing scores above 0
    for (const LocalizedText &t : items) {
        const int score = scorer.textScore(t, type);
        if (score > best) {
            best = score;
            pick = &t;
        }
    }
    return *pick;
}

QString localizedName(const QVariant &lookupField, const QStringList &selectedLanguages, const QString &fallback)
{
    if (lookupField.metaType() != QMetaType::fromType<QVariantMap>())
        return fallback;
    const QVariantMap m = lookupField.toMap();
    const QVariant list = m.value(QStringLiteral("List"));
    if (list.metaType() != QMetaType::fromType<QByteArray>())
        return fallback;
    const QList<LocalizedText> items = decodeLocalizedList(list.toByteArray());
    if (items.isEmpty() || selectedLanguages.isEmpty())
        return fallback;
    const QString text = pickLocalization(items, selectedLanguages, m.value(QStringLiteral("Type")).toString()).text;
    return text.isEmpty() ? fallback : text;
}

QString nativeName(const QVariant &lookupField)
{
    const QVariantMap m = lookupField.toMap();
    const QByteArray list = m.value(QStringLiteral("List")).toByteArray();
    if (list.isEmpty())
        return {};
    for (const LocalizedText &t : decodeLocalizedList(list))
        if (t.isNative || t.languages.contains(QStringLiteral("*")))
            return t.text;
    return {};
}

} // namespace loom::intern
