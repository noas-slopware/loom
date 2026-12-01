#include "ProfileData.h"

#include "Wire.h"

namespace loom::intern2 {

bool profileFlag(const Value &field, const Bytes &profileId)
{
    if (field.isBool())
        return field.toBool();
    const Bytes blob = field.toByteArray();
    BinaryReader r(blob);
    const int32_t n = r.integer();
    for (int32_t i = 0; i < n && r.ok(); ++i) {
        const Bytes who = r.sooid();
        const bool on = r.boolean();
        if (r.ok() && who == profileId)
            return on;
    }
    return false;
}

int playCountFor(const Bytes &blob, const Bytes &profileId)
{
    BinaryReader r(blob);
    const int32_t n = r.integer();
    for (int32_t i = 0; i < n && r.ok(); ++i) {
        const Bytes who = r.sooid();
        r.flexLong();
        const int32_t count = r.integer();
        if (r.ok() && who == profileId)
            return count;
    }
    return 0;
}

int profileRatingFor(const Bytes &blob, const Bytes &profileId)
{
    BinaryReader r(blob);
    const int32_t n = r.integer();
    for (int32_t i = 0; i < n && r.ok(); ++i) {
        const Bytes who = r.sooid();
        const bool has = r.boolean();
        const int32_t v = has ? r.integer() : -1;
        if (r.ok() && who == profileId)
            return has ? v : -1;
    }
    return -1;
}

int64_t lastPlayedFor(const Bytes &blob, const Bytes &profileId)
{
    BinaryReader r(blob);
    const int32_t n = r.integer();
    for (int32_t i = 0; i < n && r.ok(); ++i) {
        const Bytes who = r.sooid();
        const int64_t last = int64_t(r.flexLong());
        r.integer();
        if (r.ok() && who == profileId)
            return last;
    }
    return 0;
}

} // namespace loom::intern2
