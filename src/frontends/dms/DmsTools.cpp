#include "DmsTools.h"

#include <QCoreApplication>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QQuickItem>
#include <QPointer>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>

namespace {
bool sandboxed()
{
    const QStringList a = QCoreApplication::arguments();
    if (a.contains(QStringLiteral("--screenshot")) || a.contains(QStringLiteral("--mock")))
        return true;
    for (const QString &s : a)
        if (s.contains(QStringLiteral("loomd-mock")))
            return true;
    return false;
}
}

DmsTools::DmsTools(QObject *parent)
    : QObject(parent)
{
    m_pointerHidden = QSettings().value(QStringLiteral("client/hideMousePointer"), false).toBool();
    applyPointer();
}

void DmsTools::saveUrl(const QString &url, const QString &fileName)
{
    if (sandboxed()) {
        qWarning("loom: would save %s as %s (sandboxed)", qPrintable(url), qPrintable(fileName));
        emit saved(fileName, false);
        return;
    }
    if (!m_nam)
        m_nam = new QNetworkAccessManager(this);
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (dir.isEmpty() || !QDir(dir).exists())
        dir = QDir::homePath();
    const QFileInfo fi(fileName.isEmpty() ? QStringLiteral("LoomShareImage.png") : fileName);
    QString path = dir + QLatin1Char('/') + fi.fileName();
    for (int n = 2; QFile::exists(path); ++n)
        path = dir + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(" (%1).").arg(n) + fi.suffix();
    QNetworkRequest req{QUrl(url)};
    req.setAttribute(QNetworkRequest::HttpPipeliningAllowedAttribute, false);
    QNetworkReply *r = m_nam->get(req);
    connect(r, &QNetworkReply::finished, this, [this, r, path] {
        r->deleteLater();
        const QByteArray data = r->readAll();
        if (r->error() != QNetworkReply::NoError || data.isEmpty()) {
            emit saved(path, false);
            return;
        }
        QFile f(path);
        const bool ok = f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
        emit saved(path, ok);
    });
}

bool DmsTools::clearImageCache()
{
    if (sandboxed()) {
        qWarning("loom: would clear the image cache (sandboxed)");
        return true;
    }
    QDir d(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/art-v2"));
    return !d.exists() || d.removeRecursively();
}

void DmsTools::restart()
{
    if (sandboxed()) {
        qWarning("loom: would restart (sandboxed)");
        return;
    }
    QStringList args = QCoreApplication::arguments();
    if (!args.isEmpty())
        args.removeFirst();
    if (QProcess::startDetached(QCoreApplication::applicationFilePath(), args))
        QCoreApplication::quit();
}

namespace {
// Children before parents: QObject children and visual child items (a view's delegates are children of its content
// item, a Loader's item of the Loader), each object once.
void collectPostOrder(QObject *o, QSet<QObject *> &seen, QList<QObject *> &out)
{
    if (!o || seen.contains(o))
        return;
    seen.insert(o);
    for (QObject *c : o->children())
        collectPostOrder(c, seen, out);
    if (auto *item = qobject_cast<QQuickItem *>(o))
        for (QQuickItem *c : item->childItems())
            collectPostOrder(c, seen, out);
    out.append(o);
}
}

int DmsTools::releaseViews(QObject *page)
{
    if (!page)
        return 0;
    QSet<QObject *> seen;
    QList<QObject *> found;
    collectPostOrder(page, seen, found);
    QList<QPointer<QObject>> all(found.cbegin(), found.cend());
    int n = 0;
    for (const QPointer<QObject> &o : std::as_const(all)) {
        if (!o)
            continue;
        // A view's own DelegateModel goes with the view (emptying it first leaves the view cancelling an index it no
        // longer has); a DelegateModel declared in QML is emptied by itself.
        const auto isView = [](const QObject *v) {
            return v && (v->inherits("QQuickItemView") || v->inherits("QQuickPathView") || v->inherits("QQuickTableView")
                         || v->inherits("QQuickRepeater") || v->inherits("QQmlInstantiator"));
        };
        if (isView(o) || (o->inherits("QQmlDelegateModel") && !isView(o->parent()))) {
            o->setProperty("model", QVariant());
            ++n;
        }
    }
    return n;
}

void DmsTools::setPointerHidden(bool on)
{
    if (on == m_pointerHidden)
        return;
    m_pointerHidden = on;
    QSettings().setValue(QStringLiteral("client/hideMousePointer"), on);
    applyPointer();
    emit pointerHiddenChanged();
}

void DmsTools::applyPointer()
{
    if (m_pointerHidden && !m_overrideOn) {
        QGuiApplication::setOverrideCursor(QCursor(Qt::BlankCursor));
        m_overrideOn = true;
    } else if (!m_pointerHidden && m_overrideOn) {
        QGuiApplication::restoreOverrideCursor();
        m_overrideOn = false;
    }
}
