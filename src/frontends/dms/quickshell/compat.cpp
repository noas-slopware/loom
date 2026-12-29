#include "compat.h"

#include "spring.hpp"

#include <QScreen>

namespace loom::qs {

Quickshell::Quickshell(QObject *parent) : QObject(parent)
{
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &Quickshell::screensChanged);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &Quickshell::screensChanged);
}

// As QML's Screen has them: the size and the pixel ratio are what the library reads.
QVariantList Quickshell::screens() const
{
    QVariantList out;
    for (const QScreen *s : QGuiApplication::screens())
        out << QVariantMap{{QStringLiteral("name"), s->name()}, {QStringLiteral("width"), s->size().width()},
                           {QStringLiteral("height"), s->size().height()}, {QStringLiteral("devicePixelRatio"), s->devicePixelRatio()}};
    return out;
}

QVariant Quickshell::env(const QString &name) const
{
    const QByteArray key = name.toUtf8();
    return qEnvironmentVariableIsSet(key.constData()) ? QVariant(qEnvironmentVariable(key.constData())) : QVariant::fromValue(nullptr);
}

QVariantList Quickshell::springCoefficients(double stiffness, double damping, double mass, double seconds) const
{
    const auto v = ::qs::core::springCoefficients(stiffness, damping, mass, seconds);
    return QVariantList(v.begin(), v.end());
}

QsWindowAttached::QsWindowAttached(QObject *owner) : QObject(owner), m_item(qobject_cast<QQuickItem *>(owner))
{
    if (m_item)
        connect(m_item, &QQuickItem::windowChanged, this, &QsWindowAttached::windowChanged);
}

} // namespace loom::qs
