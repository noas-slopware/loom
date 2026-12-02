// Settings > General > This device: the preferences of this window that Roon keeps per client and that a
// Qt application can honour itself: text size, hiding the pointer, and the artwork cache. (Roon's on-screen
// keyboard switch belongs to the device's own input method, so it is not offered here.)
#pragma once

#include <QCoreApplication>
#include <QCursor>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFont>
#include <QGuiApplication>
#include <QObject>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QtQmlIntegration/qqmlintegration.h>

namespace loom {

class ClientPrefs : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool hidePointer READ hidePointer WRITE setHidePointer NOTIFY changed)
    // 1.0 = the system's size; the application font is the system font times this.
    Q_PROPERTY(double textScale READ textScale WRITE setTextScale NOTIFY changed)

public:
    explicit ClientPrefs(QObject *parent = nullptr)
        : QObject(parent)
    {
        QSettings s;
        m_hide = s.value(QStringLiteral("client/hidePointer"), false).toBool();
        m_scale = s.value(QStringLiteral("client/textScale"), 1.0).toDouble();
        m_base = QGuiApplication::font();
        apply();
    }
    bool hidePointer() const { return m_hide; }
    double textScale() const { return m_scale; }
    void setHidePointer(bool on)
    {
        if (on == m_hide)
            return;
        m_hide = on;
        QSettings().setValue(QStringLiteral("client/hidePointer"), on);
        apply();
        emit changed();
    }
    void setTextScale(double v)
    {
        v = qBound(0.7, v, 2.0);
        if (qFuzzyCompare(v, m_scale))
            return;
        m_scale = v;
        QSettings().setValue(QStringLiteral("client/textScale"), v);
        apply();
        emit changed();
    }
    // The artwork cache (covers and portraits fetched from the Core), what it holds and emptying it.
    static QString cacheDir() { return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/art-v2"); }
    Q_INVOKABLE qint64 imageCacheBytes() const
    {
        qint64 n = 0;
        QDirIterator it(cacheDir(), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            n += it.fileInfo().size();
        }
        return n;
    }
    Q_INVOKABLE void clearImageCache()
    {
        QDir(cacheDir()).removeRecursively();
        emit changed();
    }
    // Roon's "Restart now": start this program again with the same arguments, then quit. A screenshot, mock or dry
    // run never launches anything (main.cpp sets sandboxed), it only quits.
    static inline bool sandboxed = false;
    Q_INVOKABLE void restart()
    {
        if (sandboxed)
            qInfo() << "BLOCKED restart (test run)";
        else
            QProcess::startDetached(QCoreApplication::applicationFilePath(), QCoreApplication::arguments().mid(1));
        QCoreApplication::quit();
    }

signals:
    void changed();

private:
    void apply()
    {
        if (m_hide)
            QGuiApplication::setOverrideCursor(Qt::BlankCursor);
        else
            while (QGuiApplication::overrideCursor())
                QGuiApplication::restoreOverrideCursor();
        QFont f = m_base;
        if (f.pointSizeF() > 0)
            f.setPointSizeF(m_base.pointSizeF() * m_scale);
        else if (f.pixelSize() > 0)
            f.setPixelSize(qRound(m_base.pixelSize() * m_scale));
        if (f != QGuiApplication::font())
            QGuiApplication::setFont(f);
    }
    bool m_hide = false;
    double m_scale = 1.0;
    QFont m_base;
};

} // namespace loom
