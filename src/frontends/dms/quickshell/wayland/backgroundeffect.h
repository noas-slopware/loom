// Quickshell.Wayland's BackgroundEffect: taken, without effect (as in dux-qt-runtime built without Wayland).
#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

namespace loom::qs {

class BackgroundEffectAttached : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QObject *blurRegion MEMBER m_region NOTIFY blurRegionChanged)

public:
    using QObject::QObject;

signals:
    void blurRegionChanged();

private:
    QObject *m_region = nullptr;
};

class BackgroundEffect : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    QML_ATTACHED(BackgroundEffectAttached)

public:
    static BackgroundEffectAttached *qmlAttachedProperties(QObject *owner) { return new BackgroundEffectAttached(owner); }
};

} // namespace loom::qs
