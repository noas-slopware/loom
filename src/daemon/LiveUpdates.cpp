// LiveSource: Settings > About, the Roon Server card's updates (Broker.Updates): current and
// available version, status and progress, Check for updates, Update (download, install, relaunch)
// and the change log. See docs/ipc-protocol.md "Updates".
#include "LiveSource.h"
#include "RoonController.h"

#include "intern/Session.h"

#include <QPointer>

namespace loom {

using namespace intern;

namespace {
QString versionText(const QVariant &v) { return v.toMap().value(QStringLiteral("DisplayValue")).toString(); }
QString statusName(int s)
{
    switch (s) {
    case 0: return QStringLiteral("upToDate");
    case 1: return QStringLiteral("checking");
    case 2: return QStringLiteral("downloading");
    case 3: return QStringLiteral("installing");
    case 4: return QStringLiteral("available");
    case 5: return QStringLiteral("pending");
    case 6: return QStringLiteral("error");
    case 7: return QStringLiteral("languageDownloading");
    case 8: return QStringLiteral("languageInstalling");
    case 9: return QStringLiteral("languageError");
    default: return QStringLiteral("indeterminate");
    }
}
} // namespace

void LiveSource::publishUpdates()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setUpdates({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid(QStringLiteral("Broker")));
    const RoonObject *u = broker ? g.object(broker->ref(QStringLiteral("Updates"))) : nullptr;
    if (!u) {
        m_roon->setUpdates({});
        return;
    }
    QVariantMap out{
        {QStringLiteral("supported"), u->field(QStringLiteral("IsSupported")).toBool()},
        {QStringLiteral("disabled"), u->field(QStringLiteral("IsDisabled")).toBool()},
        {QStringLiteral("current"), versionText(u->field(QStringLiteral("CurrentVersion")))},
        {QStringLiteral("available"), versionText(u->field(QStringLiteral("AvailableVersion")))},
        {QStringLiteral("status"), statusName(u->field(QStringLiteral("Status")).toInt())},
        {QStringLiteral("progress"), u->field(QStringLiteral("Progress"))},
        {QStringLiteral("wasJustUpdated"), u->field(QStringLiteral("WasJustUpdated")).toBool()},
        {QStringLiteral("hasChangeLog"), u->field(QStringLiteral("HasChangeLog")).toBool()},
        {QStringLiteral("changeLog"), m_updatesChangeLog},
    };
    m_roon->setUpdates(out);
}

bool LiveSource::handleUpdatesCommand(const QString &command, const QVariantMap &)
{
    if (command != QLatin1String("updatesCheck") && command != QLatin1String("updatesInstall")
        && command != QLatin1String("updatesChangeLog") && command != QLatin1String("updatesRelaunch"))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const RoonObject *broker = m_session->graph().object(m_session->serviceOid(QStringLiteral("Broker")));
    const quint64 u = broker ? broker->ref(QStringLiteral("Updates")) : 0;
    if (!u)
        return true;
    if (command == QLatin1String("updatesCheck")) {
        m_session->callNoReply(u, QStringLiteral("Updates"), QStringLiteral("CheckForUpdates"), {}, {});
    } else if (command == QLatin1String("updatesInstall")) {
        // Roon's "Update" button on the Roon Server card: download, install, relaunch the Core.
        m_session->callNoReply(u, QStringLiteral("Updates"), QStringLiteral("DownloadAndInstallAndRelaunch"), {}, {});
    } else if (command == QLatin1String("updatesRelaunch")) {
        m_session->callNoReply(u, QStringLiteral("Updates"), QStringLiteral("Relaunch"), {}, {});
    } else {
        QPointer<LiveSource> self(this);
        m_session->call(u, QStringLiteral("Updates"), QStringLiteral("GetChangeLog"), {QStringLiteral("ResultCallback<string>")}, {},
                        [self](const CallResult &r) {
            if (!self || !r.success)
                return;
            self->m_updatesChangeLog = self->m_session->graph().decodeReturnValue(r.payload).toString();
            self->publishUpdates();
        }, 15000);
    }
    return true;
}

} // namespace loom
