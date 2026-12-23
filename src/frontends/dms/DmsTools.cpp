#include "CacheLocation.h"
#include "DmsTools.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMimeData>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QQuickItem>
#include <QQuickItemGrabResult>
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

// The clipboard has the picture afterwards, or this says no: a compose page without a picture to paste helps nobody.
bool DmsTools::copyImage(const QImage &image)
{
    QClipboard *c = QGuiApplication::clipboard();
    if (image.isNull() || !c)
        return false;
    c->setImage(image);
    return c->mimeData() && c->mimeData()->hasImage();
}

void DmsTools::copyImageUrl(const QString &url, const QJSValue &done)
{
    const QUrl u(url);
    if (sandboxed() && u.host() != QLatin1String("127.0.0.1")) {
        qWarning("loom: would copy the picture at %s (sandboxed)", qPrintable(url));
        done.call({false});
        return;
    }
    if (!m_nam)
        m_nam = new QNetworkAccessManager(this);
    QNetworkRequest req{u};
    req.setAttribute(QNetworkRequest::HttpPipeliningAllowedAttribute, false);
    QNetworkReply *r = m_nam->get(req);
    connect(r, &QNetworkReply::finished, this, [r, done] {
        r->deleteLater();
        done.call({r->error() == QNetworkReply::NoError && copyImage(QImage::fromData(r->readAll()))});
    });
}

void DmsTools::grab(QQuickItem *item, int width, int height, std::function<void(const QImage &)> done)
{
    const auto result = item ? item->grabToImage(QSize(width, height)) : QSharedPointer<QQuickItemGrabResult>();
    if (!result) {
        done({});
        return;
    }
    connect(result.data(), &QQuickItemGrabResult::ready, this, [result, done, size = QSize(width, height)] {
        QImage img = result->image();
        if (!img.isNull() && img.size() != size)
            img = img.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        img.setDevicePixelRatio(1);
        done(img);
    }, Qt::SingleShotConnection);
}

void DmsTools::copyImageItem(QQuickItem *item, int width, int height, const QJSValue &done)
{
    grab(item, width, height, [done](const QImage &img) { done.call({copyImage(img)}); });
}

void DmsTools::saveImageItem(QQuickItem *item, int width, int height, const QString &fileName, const QJSValue &done)
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (sandboxed()) {   // a test run writes only where the test says
        dir = qEnvironmentVariable("LOOM_TEST_PICTURES_DIR");
        if (dir.isEmpty()) {
            qWarning("loom: would save %s (sandboxed)", qPrintable(fileName));
            done.call({false, fileName});
            return;
        }
    }
    if (dir.isEmpty() || !QDir().mkpath(dir))
        dir = QDir::homePath();
    grab(item, width, height, [done, dir, fileName](const QImage &img) {
        const QFileInfo fi(fileName);
        QFile f;
        for (int n = 1; n < 1000 && !img.isNull(); ++n) {
            f.setFileName(dir + QLatin1Char('/') + (n == 1 ? fi.fileName() : fi.completeBaseName() + QStringLiteral(" (%1).").arg(n) + fi.suffix()));
            if (f.open(QIODevice::WriteOnly | QIODevice::NewOnly) || !QFile::exists(f.fileName()))
                break;
        }
        const bool ok = f.isOpen() && img.save(&f, "PNG");
        if (f.isOpen() && !ok)
            f.remove();
        done.call({ok, f.fileName()});
    });
}

bool DmsTools::clearImageCache()
{
    if (sandboxed()) {
        qWarning("loom: would clear the image cache (sandboxed)");
        return true;
    }
    QDir d(loom::cacheLocation() + QStringLiteral("/art-v2"));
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
