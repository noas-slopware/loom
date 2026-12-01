#include "ProfileData.h"

#include "Wire.h"

namespace loom::intern {

bool profileFlag(const QVariant &field, const QByteArray &profileId)
{
    if (field.metaType() == QMetaType::fromType<bool>())
        return field.toBool();
    BinaryReader r(field.toByteArray());
    const qint32 n = r.integer();
    for (qint32 i = 0; i < n && r.ok(); ++i) {
        const QByteArray who = r.sooid();
        const bool on = r.boolean();
        if (r.ok() && who == profileId)
            return on;
    }
    return false;
}

int playCountFor(const QByteArray &blob, const QByteArray &profileId)
{
    BinaryReader r(blob);
    const qint32 n = r.integer();
    for (qint32 i = 0; i < n && r.ok(); ++i) {
        const QByteArray who = r.sooid();
        r.flexLong();
        const qint32 count = r.integer();
        if (r.ok() && who == profileId)
            return count;
    }
    return 0;
}

int profileRatingFor(const QByteArray &blob, const QByteArray &profileId)
{
    BinaryReader r(blob);
    const qint32 n = r.integer();
    for (qint32 i = 0; i < n && r.ok(); ++i) {
        const QByteArray who = r.sooid();
        const bool has = r.boolean();
        const qint32 v = has ? r.integer() : -1;
        if (r.ok() && who == profileId)
            return has ? v : -1;
    }
    return -1;
}

qint64 lastPlayedFor(const QByteArray &blob, const QByteArray &profileId)
{
    BinaryReader r(blob);
    const qint32 n = r.integer();
    for (qint32 i = 0; i < n && r.ok(); ++i) {
        const QByteArray who = r.sooid();
        const qint64 last = qint64(r.flexLong());
        r.integer();
        if (r.ok() && who == profileId)
            return last;
    }
    return 0;
}

} // namespace loom::intern
