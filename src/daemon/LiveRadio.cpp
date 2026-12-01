// LiveSource: Roon Radio (Zone.AutoSwim + the Swim session) and the queue header, read from the
// broker graph the way the official queue pane does (queue.broo), so they work without the
// extension link. See docs/ipc-protocol.md "Roon Radio and the queue".
#include "LiveSource.h"
#include "RoonController.h"

#include "intern/Args.h"
#include "intern/Session.h"

#include <QPointer>

namespace loom {

using namespace intern;

namespace {
QStringList stringsOf(const ObjectGraph &g, const QVariant &v)
{
    QStringList out;
    for (const QVariant &s : g.decodeInlineList(v.toByteArray(), PropType::String))
        if (!s.toString().isEmpty())
            out << s.toString();
    return out;
}
QStringList titlesOf(const ObjectGraph &g, const QVariant &v)
{
    QStringList out;
    for (const QVariant &m : g.decodeInlineList(v.toByteArray()))
        for (const char *f : {"Title", "Name", "DisplayName"}) {
            const QString t = m.toMap().value(QLatin1String(f)).toString();
            if (!t.isEmpty()) {
                out << t;
                break;
            }
        }
    return out;
}

// "Playing music similar to A, B and C" / "Shuffling A" (queue.broo radio running panel).
QString seedText(const ObjectGraph &g, const QVariantMap &desc, bool libraryOnly)
{
    if (desc.isEmpty())
        return {};
    QStringList seeds;
    for (const char *f : {"Performers", "Composers", "Genres", "Labels", "Playlists"})
        seeds << stringsOf(g, desc.value(QLatin1String(f)));
    for (const char *f : {"Albums", "Tracks", "Works", "Performances", "Tags"})
        seeds << titlesOf(g, desc.value(QLatin1String(f)));
    seeds.removeDuplicates();
    if (seeds.isEmpty())
        return {};
    QString names;
    if (seeds.size() == 1)
        names = seeds.first();
    else if (seeds.size() <= 3)
        names = seeds.mid(0, seeds.size() - 1).join(QStringLiteral(", ")) + QStringLiteral(" and ") + seeds.last();
    else
        names = seeds.mid(0, 3).join(QStringLiteral(", ")) + QStringLiteral(" and others");
    QString out = desc.value(QStringLiteral("LimitToSeed")).toBool() ? QStringLiteral("Shuffling ") + names
                                                                      : QStringLiteral("Playing music similar to ") + names;
    if (libraryOnly)
        out += QStringLiteral(" limited to library");
    return out;
}
} // namespace

void LiveSource::publishRadio()
{
    const RoonObject *zone = internalZone();
    if (!zone) {
        m_roon->setRadioInfo({});
        m_roon->setQueueInfo({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *swim = g.object(zone->ref(QStringLiteral("Swim")));
    const int loop = zone->field(QStringLiteral("Loop")).toInt();          // LoopMode: Disabled 0, Loop 1, LoopOne 2
    const bool channel = zone->field(QStringLiteral("Mode")).toInt() == 1; // ZoneMode: Track 0, Channel 1
    const bool running = swim && swim->field(QStringLiteral("IsEnabled")).toBool() && !channel;
    const bool libraryOnly = swim && swim->field(QStringLiteral("LibraryOnly")).toBool();
    m_roon->setRadioInfo({
        {QStringLiteral("auto"), zone->field(QStringLiteral("AutoSwim")).toBool()},
        {QStringLiteral("canAutoNow"), zone->field(QStringLiteral("CanAutoSwimNow")).toBool()},
        {QStringLiteral("running"), running},
        {QStringLiteral("channel"), channel},
        {QStringLiteral("loop"), loop},
        {QStringLiteral("paused"), loop != 0 || channel},
        {QStringLiteral("status"), swim ? swim->str(QStringLiteral("SwimStatus")) : QString()},
        {QStringLiteral("recomputing"), swim && swim->field(QStringLiteral("IsRecomputing")).toBool()},
        {QStringLiteral("supportsLibraryOnly"), swim && swim->field(QStringLiteral("SupportsLibraryOnly")).toBool()},
        {QStringLiteral("libraryOnly"), libraryOnly},
        {QStringLiteral("supportsExplicitFilter"), swim && swim->field(QStringLiteral("SupportsExplicitFilter")).toBool()},
        {QStringLiteral("explicitFilter"), swim && swim->field(QStringLiteral("ExplicitFilter")).toBool()},
        {QStringLiteral("supportsFeedback"), swim && swim->field(QStringLiteral("SupportsFeedback")).toBool()},
        {QStringLiteral("debugId"), swim ? swim->str(QStringLiteral("DebugId")) : QString()},
        {QStringLiteral("seed"), swim ? seedText(g, swim->field(QStringLiteral("Description")).toMap(), libraryOnly) : QString()},
    });

    // Queue header (queue.broo): remaining tracks/time from the Queue object; Clear's label rule.
    const RoonObject *q = g.object(zone->ref(QStringLiteral("Queue")));
    const QVariant curV = q ? q->field(QStringLiteral("CurrentItemIndex")) : QVariant();
    const int count = q ? q->field(QStringLiteral("Count")).toInt() : 0;
    const int current = curV.isValid() ? curV.toInt() : -1;
    // ZoneState wire ordinal (Roon.Broker.Api.ZoneState): Playing 0, Loading 1, Paused 2, Stopped 3.
    const int state = zone->field(QStringLiteral("State")).toInt();
    const bool idle = state == 2 || state == 3;
    const int remaining = q ? q->field(QStringLiteral("TrackCountRemaining")).toInt() : 0;
    QString clearLabel;
    if (count > 0) {
        if (current >= 0 && current <= count - 2)
            clearLabel = QStringLiteral("Clear upcoming");
        else if (current == count - 1 && !idle)
            clearLabel = QStringLiteral("Clear all");
        else
            clearLabel = remaining != 0 ? QStringLiteral("Clear upcoming") : QStringLiteral("Clear all");
    }
    m_roon->setQueueInfo({
        {QStringLiteral("count"), count},
        {QStringLiteral("currentIndex"), current},
        {QStringLiteral("trackCountRemaining"), remaining},
        {QStringLiteral("lengthSecondsRemaining"), q ? q->field(QStringLiteral("LengthSecondsRemaining")).toDouble() : 0.0},
        {QStringLiteral("lengthSeconds"), q ? q->field(QStringLiteral("LengthSeconds")).toDouble() : 0.0},
        {QStringLiteral("clearLabel"), clearLabel},
        {QStringLiteral("liveRadio"), channel},
    });
}

bool LiveSource::handleRadioCommand(const QString &command, const QVariantMap &args)
{
    static const QSet<QString> mine{QStringLiteral("radio"), QStringLiteral("endRadio"), QStringLiteral("setRadioLibraryOnly"),
                                    QStringLiteral("setRadioExplicitFilter"), QStringLiteral("clearQueueAuto"),
                                    QStringLiteral("radioThumb"), QStringLiteral("queueMoveTo")};
    if (!mine.contains(command))
        return false;
    const RoonObject *zone = internalZone();
    if (!zone)
        return command != QLatin1String("radio");   // "radio" falls back to the extension link
    const ObjectGraph &g = m_session->graph();
    const quint64 swim = zone->ref(QStringLiteral("Swim"));
    QPointer<LiveSource> self(this);
    auto done = [self](const QString &what) {
        return [self, what](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't %1 (%2).").arg(what, r.status));
            self->publishRadio();
        };
    };
    const QString cb = QStringLiteral("ResultCallback");
    if (command == QLatin1String("radio")) {
        m_session->callNoReply(zone->oid, QStringLiteral("Zone"), QStringLiteral("SetAutoSwim"), {QStringLiteral("bool")},
                               Args().boolean(args.value(QStringLiteral("on")).toBool()).data());
    } else if (command == QLatin1String("endRadio")) {
        if (swim)
            m_session->callNoReply(swim, QStringLiteral("Swim"), QStringLiteral("Clear"), {}, {});
    } else if (command == QLatin1String("setRadioLibraryOnly") || command == QLatin1String("setRadioExplicitFilter")) {
        if (swim)
            m_session->call(swim, QStringLiteral("Swim"), command == QLatin1String("setRadioLibraryOnly") ? QStringLiteral("SetLibraryOnly") : QStringLiteral("SetExplicitFilter"),
                            {QStringLiteral("bool"), cb}, Args().boolean(args.value(QStringLiteral("on")).toBool()).data(),
                            done(QStringLiteral("change Roon Radio")), 10000);
    } else if (command == QLatin1String("radioThumb")) {
        const quint64 item = args.value(QStringLiteral("id")).toULongLong();
        if (swim && item && g.object(item))
            m_session->callNoReply(swim, QStringLiteral("Swim"), QStringLiteral("SetThumbsUp"), {QStringLiteral("TransportItem"), QStringLiteral("bool")},
                                   Args().ref(item).boolean(args.value(QStringLiteral("up"), true).toBool()).data());
    } else if (command == QLatin1String("clearQueueAuto")) {
        // What Roon's "Clear upcoming"/"Clear all" link does: the Core decides with mode "auto".
        m_session->callNoReply(zone->oid, QStringLiteral("Zone"), QStringLiteral("Clear"), {QStringLiteral("string")}, Args().str(QStringLiteral("auto")).data());
        m_queueRefresh.start();
    } else if (command == QLatin1String("queueMoveTo")) {
        // {ids:[TransportItem oid], to:"next"|"end"}: the selection bar's Move to next / Move to end.
        const RoonObject *q = g.object(zone->ref(QStringLiteral("Queue")));
        QList<quint64> ids;
        for (const QVariant &v : args.value(QStringLiteral("ids")).toList())
            if (const quint64 id = v.toULongLong(); id && g.object(id))
                ids << id;
        if (!q || ids.isEmpty())
            return true;
        const bool next = args.value(QStringLiteral("to")).toString() == QLatin1String("next");
        const QVariant curV = q->field(QStringLiteral("CurrentItemIndex"));
        const int current = curV.isValid() ? curV.toInt() : -1;
        // InsertionPoint: Beginning 0, End 1, After 2, Before 3 (Roon.Broker.Api.InsertionPoint).
        quint64 relative = 0;
        int point = 1;
        if (next && current >= 0 && current < m_queueItems.size()) {
            point = 2;
            relative = m_queueItems.at(current);
        } else if (next) {
            point = 0;
        }
        m_session->call(q->oid, QStringLiteral("Queue"), QStringLiteral("MoveItems"),
                        {QStringLiteral("IEnumerable<TransportItem>"), QStringLiteral("InsertionPoint"), QStringLiteral("TransportItem"), cb},
                        Args().refCollection(ids).enumValue(point).ref(relative).data(), done(QStringLiteral("move the tracks")), 10000);
    }
    return true;
}

} // namespace loom
