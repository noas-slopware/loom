// JSON text exactly as QJsonDocument::toJson(QJsonDocument::Compact) writes it, for every place
// where the Qt daemon's output bytes are part of a contract (IPC v1 lines, MOO bodies).
// nlohmann's own dump() differs from Qt in numbers: Qt writes an integral double up to 2^53 as
// an integer ("50", "10000000"), anything else with QByteArray::number(d, 'g', shortest)
// ("0.1", "1e-05", "1e+16"), non-finite values as null. Strings: only '"', '\\' and controls
// below 0x20 are escaped (\b \f \n \r \t, else \u00xx), DEL, '/' and U+2028 are written raw;
// invalid UTF-8 becomes U+FFFD like QString::fromUtf8. Object keys in QString (UTF-16) order.
// Checked byte for byte against Qt 6.12 (tst_base).
#pragma once

#include "Json.h"

#include <string>

namespace loom::base {

std::string dumpJsonQtCompact(const Json &v);
// QJsonDocument::toJson() (Indented): 4 spaces a level, "key": value, an empty object or array
// still split over two lines ("{\n    }"), a trailing newline. pairing.json is written this way.
std::string dumpJsonQtIndented(const Json &v);

// QJsonDocument::fromJson's number typing, applied after parsing: a number whose value is
// integral and fits in qint64 is an integer, whatever its spelling ("2.0", "1e16", "-0.0"); an
// integer literal beyond qint64 is a double. It only shows in what is written back out: Qt sends a
// parsed "1e16" back as 10000000000000000, a computed double 1e16 as 1e+16.
void normalizeQtNumbers(Json &v);
// parseJson + normalizeQtNumbers.
Json parseJsonQt(std::string_view text, bool *ok = nullptr);

} // namespace loom::base
