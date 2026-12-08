// Settings > Color scheme: KColorSchemeManager's schemes for QML, so dark mode works off Plasma too.
// The choice is saved by KColorSchemeManager itself (Loomrc [UiSettings] ColorScheme).
#pragma once

#include <KColorSchemeManager>
#include <kcolorscheme_version.h>
#include <KColorSchemeModel>
#include <QAbstractItemModel>
#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

namespace loom {

class ColorSchemes : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // [{ id, name }] in KColorSchemeManager's order; id "" = follow the system (Plasma's) scheme.
    Q_PROPERTY(QVariantList schemes READ schemes CONSTANT)
    Q_PROPERTY(QString activeId READ activeId NOTIFY activeChanged)

public:
    explicit ColorSchemes(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    QVariantList schemes() const
    {
        QVariantList out;
        const QAbstractItemModel *m = KColorSchemeManager::instance()->model();
        for (int i = 0; i < m->rowCount(); ++i) {
            const QModelIndex idx = m->index(i, 0);
            out.append(QVariantMap{{QStringLiteral("id"), idx.data(KColorSchemeModel::IdRole).toString()},
                                   {QStringLiteral("name"), idx.data(KColorSchemeModel::NameRole).toString()}});
        }
        return out;
    }
    QString activeId() const { return KColorSchemeManager::instance()->activeSchemeId(); }
    Q_INVOKABLE void activate(const QString &id)
    {
#if KCOLORSCHEME_VERSION >= QT_VERSION_CHECK(6, 19, 0)
        KColorSchemeManager::instance()->activateSchemeId(id);
#else
        // KColorScheme < 6.19 (Debian 13, the AppImage build base) has no activateSchemeId: the index call is what it
        // wraps, and an invalid index (empty id) is the system scheme there too.
        KColorSchemeManager *m = KColorSchemeManager::instance();
        m->activateScheme(id.isEmpty() ? QModelIndex() : m->indexForSchemeId(id));
#endif
        emit activeChanged();
    }

signals:
    void activeChanged();
};

} // namespace loom
