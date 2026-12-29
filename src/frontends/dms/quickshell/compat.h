// The Quickshell types dux-qml-common's widgets use, for Loom's own QML engine (see README.md).
#pragma once

#include <QGuiApplication>
#include <QObject>
#include <QPointF>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

namespace loom::qs {

class Quickshell : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(int iconThemeRevision READ iconThemeRevision CONSTANT)

public:
    explicit Quickshell(QObject *parent = nullptr);
    QVariantList screens() const;
    int iconThemeRevision() const { return 0; }

    Q_INVOKABLE QVariant env(const QString &name) const;
    // image://icon/ is Quickshell's own provider: Loom shows no icon theme icons through the library.
    Q_INVOKABLE QString iconPath(const QString &) const { return {}; }
    Q_INVOKABLE QString iconPath(const QString &, const QVariant &) const { return {}; }
    Q_INVOKABLE QVariantList springCoefficients(double stiffness, double damping, double mass, double seconds) const;
    Q_INVOKABLE QVariantList springFrameCoefficients(double stiffness, double damping, double mass, double frameTime) const
    {
        return springCoefficients(stiffness, damping, mass, frameTime);
    }

signals:
    void screensChanged();
};

class QsWindowAttached : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QQuickWindow *window READ window NOTIFY windowChanged)

public:
    explicit QsWindowAttached(QObject *owner);
    QQuickWindow *window() const { return m_item ? m_item->window() : nullptr; }
    Q_INVOKABLE QPointF itemPosition(QQuickItem *item) const { return item ? item->mapToScene(QPointF()) : QPointF(); }

signals:
    void windowChanged();

private:
    QQuickItem *m_item;
};

class QsWindow : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    QML_ATTACHED(QsWindowAttached)

public:
    static QsWindowAttached *qmlAttachedProperties(QObject *owner) { return new QsWindowAttached(owner); }
};

namespace Edges {
Q_NAMESPACE
QML_ELEMENT
enum Enum { None = 0, Top = 1, Left = 2, Right = 4, Bottom = 8 };
Q_ENUM_NS(Enum)
}

namespace PopupAdjustment {
Q_NAMESPACE
QML_ELEMENT
enum Enum { None = 0, Slide = 3, Flip = 12, Resize = 48, All = 63 };
Q_ENUM_NS(Enum)
}

class PopupAnchorRect : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(qreal x MEMBER x NOTIFY changed)
    Q_PROPERTY(qreal y MEMBER y NOTIFY changed)
    Q_PROPERTY(qreal width MEMBER width NOTIFY changed)
    Q_PROPERTY(qreal height MEMBER height NOTIFY changed)

public:
    using QObject::QObject;
    qreal x = 0, y = 0, width = 0, height = 0;

signals:
    void changed();
};

class PopupAnchorMargins : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int left MEMBER left NOTIFY changed)
    Q_PROPERTY(int right MEMBER right NOTIFY changed)
    Q_PROPERTY(int top MEMBER top NOTIFY changed)
    Q_PROPERTY(int bottom MEMBER bottom NOTIFY changed)

public:
    using QObject::QObject;
    int left = 0, right = 0, top = 0, bottom = 0;

signals:
    void changed();
};

class PopupAnchor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickWindow *window MEMBER m_window NOTIFY changed)
    Q_PROPERTY(loom::qs::PopupAnchorRect *rect READ rect CONSTANT)
    Q_PROPERTY(loom::qs::PopupAnchorMargins *margins READ margins CONSTANT)
    Q_PROPERTY(int edges MEMBER m_edges NOTIFY changed)
    Q_PROPERTY(int gravity MEMBER m_gravity NOTIFY changed)
    Q_PROPERTY(int adjustment MEMBER m_adjustment NOTIFY changed)

public:
    explicit PopupAnchor(QObject *parent = nullptr) : QObject(parent), m_rect(this), m_margins(this) {}
    PopupAnchorRect *rect() { return &m_rect; }
    PopupAnchorMargins *margins() { return &m_margins; }
    Q_INVOKABLE void updateAnchor() {}

signals:
    void changed();

private:
    QQuickWindow *m_window = nullptr;
    PopupAnchorRect m_rect;
    PopupAnchorMargins m_margins;
    int m_edges = 0, m_gravity = 0, m_adjustment = 0;
};

class Region : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qreal x MEMBER m_x NOTIFY changed)
    Q_PROPERTY(qreal y MEMBER m_y NOTIFY changed)
    Q_PROPERTY(qreal width MEMBER m_width NOTIFY changed)
    Q_PROPERTY(qreal height MEMBER m_height NOTIFY changed)
    Q_PROPERTY(qreal radius MEMBER m_radius NOTIFY changed)

public:
    using QObject::QObject;

signals:
    void changed();

private:
    qreal m_x = 0, m_y = 0, m_width = 0, m_height = 0, m_radius = 0;
};

} // namespace loom::qs
