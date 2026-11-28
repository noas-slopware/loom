// Client-side name localization, ported from the official Roon client.
//
// Roon objects carry Name/Title plus a LocalizedName/LocalizedTitle field of
// type Sooloos.Broker.Api.LocalizedTextLookup {List, Map, Type}. The client
// chooses which text to show from the user's language list.
//
// Wire layout of the `List` member (LengthPrefixed, so ObjectGraph hands it
// over as raw bytes; the outer flexInt length is already stripped):
//
//   flexInt count
//   count x Object value:           marker flexLong (0 = null, 1 = inline)
//                                   flexInt typeId, flexInt len,
//                                   len bytes of sparse LocalizedText fields
//   LocalizedText sparse fields:    flexInt 1-based member index, 0 ends
//     1 Languages  LengthPrefixed:  flexInt len, then flexInt n, n x string
//     2 Text       String:          flexInt len + utf8 (len -1 = null)
//     3 SortKey    String
//     4 IsNative   Bool:            1 byte
//
// Members that equal their default are omitted (IsNative false, SortKey null).
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace loom::intern {

struct LocalizedText {
    bool isNative = false;
    QStringList languages;
    QString text;
    QString sortKey;
};

// Parses the raw `List` bytes. Truncated or malformed input yields whatever
// was parsed before the damage; never crashes.
QList<LocalizedText> decodeLocalizedList(const QByteArray &listBytes);

// Port of Roon.Broker.Api.LocalizationPicker (wrapper: inserts "latn" after
// the first selected language that uses the Latin script and "cyrl" after the
// last one that uses Cyrillic) over Roon.Metadata.LocalizationPicker (scoring).
// `type` is LocalizedTextLookup.Type, e.g. "artistName". Returns a default
// LocalizedText when `items` is empty.
LocalizedText pickLocalization(const QList<LocalizedText> &items, const QStringList &selectedLanguages,
                               const QString &type);

// Takes the inline map ObjectGraph produces for a LocalizedTextLookup field
// ({$type, List, Map, Type}) and returns the picked text, or `fallback` when
// anything is missing, empty or undecodable.
QString localizedName(const QVariant &lookupField, const QStringList &selectedLanguages, const QString &fallback);

// The native-script name (Roon shows it under the picked name when they differ), or "".
QString nativeName(const QVariant &lookupField);

} // namespace loom::intern
