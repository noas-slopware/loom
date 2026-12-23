// Client-side helpers QML can't do alone (Roon does them in its own client): saving a share card to the desktop,
// clearing this device's image cache, hiding the mouse pointer, restarting the app.
#pragma once

#include <QImage>
#include <QJSValue>
#include <QObject>
#include <QQuickItem>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

class QNetworkAccessManager;

class DmsTools : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Tools)
    QML_SINGLETON
    Q_PROPERTY(bool pointerHidden READ pointerHidden WRITE setPointerHidden NOTIFY pointerHiddenChanged)
public:
    explicit DmsTools(QObject *parent = nullptr);
    // Downloads `url` (the Core's temp image) to the desktop as `fileName` (" (2)" ... when taken); saved(path, ok).
    Q_INVOKABLE void saveUrl(const QString &url, const QString &fileName);
    // Share cards: a picture to the clipboard (from the Core's temp image, or drawn by Loom), or an item drawn at width x height
    // to the Pictures folder as `fileName`, never over an existing file (" (2)" ...). The callback gets (ok) or (ok, path).
    Q_INVOKABLE void copyImageUrl(const QString &url, const QJSValue &done);
    Q_INVOKABLE void copyImageItem(QQuickItem *item, int width, int height, const QJSValue &done);
    Q_INVOKABLE void saveImageItem(QQuickItem *item, int width, int height, const QString &fileName, const QJSValue &done);
    // Removes the image cache on disk; the app restarts to drop what is in memory too.
    Q_INVOKABLE bool clearImageCache();
    // Starts a new instance with the same arguments and quits (test runs only log it).
    Q_INVOKABLE void restart();
    // A page the shell's Loader just dropped: its context is already cleared, but the object lives until its deferred
    // delete, and its views may still hold asynchronous delegate incubations (item views create their cache-buffer
    // delegates asynchronously). Those would then fail on the cleared context ("Object or context destroyed during
    // incubation" / "Cannot create delegate"). Emptying every view's model, innermost first, cancels them cleanly.
    // Returns how many views and models it emptied.
    Q_INVOKABLE int releaseViews(QObject *page);
    bool pointerHidden() const { return m_pointerHidden; }
    void setPointerHidden(bool on);
signals:
    void saved(const QString &path, bool ok);
    void pointerHiddenChanged();
private:
    void applyPointer();
    static bool copyImage(const QImage &image);
    void grab(QQuickItem *item, int width, int height, std::function<void(const QImage &)> done);
    QNetworkAccessManager *m_nam = nullptr;
    bool m_pointerHidden = false;
    bool m_overrideOn = false;
};
