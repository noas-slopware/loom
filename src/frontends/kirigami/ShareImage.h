// The pictures Loom draws or shows for sharing, out of the window: to the clipboard, and into the Pictures folder. QML can
// grab an item (Item.grabToImage) and save it to a path it names, but it can neither put a picture on the clipboard nor see
// whether a file is there already.
#pragma once

#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QObject>
#include <QQuickItemGrabResult>
#include <QStandardPaths>
#include <QtQmlIntegration/qqmlintegration.h>

namespace loom {

class ShareImage : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit ShareImage(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    // True when the clipboard holds the picture afterwards (a compositor may refuse it).
    Q_INVOKABLE bool copy(QObject *grab) const
    {
        const QImage img = imageOf(grab);
        if (img.isNull())
            return false;
        QClipboard *cb = QGuiApplication::clipboard();
        cb->setImage(img);
        const QMimeData *now = cb->mimeData();
        return cb->ownsClipboard() && now && now->hasImage();
    }

    // Saves "<name>.png" in the Pictures folder, or "<name> (2).png" and so on when that is taken. The path, or "" when it
    // couldn't be written.
    Q_INVOKABLE QString saveToPictures(QObject *grab, const QString &name) const
    {
        const QImage img = imageOf(grab);
        const QString folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        if (img.isNull() || folder.isEmpty() || !QDir().mkpath(folder))
            return {};
        QString base = name;
        for (QChar &c : base)
            if (c.unicode() < 0x20 || QStringLiteral("/\\:*?\"<>|").contains(c))
                c = QLatin1Char('-');
        const QDir dir(folder);
        QString path = dir.filePath(base + QStringLiteral(".png"));
        for (int n = 2; QFileInfo::exists(path); ++n)
            path = dir.filePath(QStringLiteral("%1 (%2).png").arg(base).arg(n));
        return img.save(path) ? path : QString();
    }

private:
    static QImage imageOf(QObject *grab)
    {
        const auto *res = qobject_cast<QQuickItemGrabResult *>(grab);
        return res ? res->image().convertToFormat(QImage::Format_RGB32) : QImage();
    }
};

} // namespace loom
