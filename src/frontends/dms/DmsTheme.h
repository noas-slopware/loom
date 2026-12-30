// Theme singleton: Dux Modular Shell's live Material You palette, typography
// and design tokens, so DuxRoon looks like the shell around it.
//
// Palette: ~/.cache/dms/dms-colors.json ({mode, colors:{light,dark}}), the file the
// shell itself watches. Typography: ~/.cache/dms/dms-typography.json. Shape:
// radiusStrength / fixedRadius in ~/.config/dms/settings.json. Token values are
// copied from DMS's DCommon/Common (Style.qml, Shape.js), MIT.
// Changes are picked up through QFileSystemWatcher on the directories (matugen
// replaces files atomically); nothing polls.
// GENERATED role list: keep in sync with dms-colors.json keys.
#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

namespace loom {

class DmsTheme : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Theme)
    QML_SINGLETON

    Q_PROPERTY(QColor primary READ primary NOTIFY paletteChanged)
    Q_PROPERTY(QColor onPrimary READ onPrimary NOTIFY paletteChanged)
    Q_PROPERTY(QColor primaryContainer READ primaryContainer NOTIFY containersChanged)
    Q_PROPERTY(QColor onPrimaryContainer READ onPrimaryContainer NOTIFY containersChanged)
    Q_PROPERTY(QColor secondary READ secondary NOTIFY paletteChanged)
    Q_PROPERTY(QColor onSecondary READ onSecondary NOTIFY paletteChanged)
    Q_PROPERTY(QColor secondaryContainer READ secondaryContainer NOTIFY containersChanged)
    Q_PROPERTY(QColor onSecondaryContainer READ onSecondaryContainer NOTIFY containersChanged)
    Q_PROPERTY(QColor tertiary READ tertiary NOTIFY paletteChanged)
    Q_PROPERTY(QColor onTertiary READ onTertiary NOTIFY paletteChanged)
    Q_PROPERTY(QColor tertiaryContainer READ tertiaryContainer NOTIFY containersChanged)
    Q_PROPERTY(QColor onTertiaryContainer READ onTertiaryContainer NOTIFY containersChanged)
    Q_PROPERTY(QColor error READ error NOTIFY paletteChanged)
    Q_PROPERTY(QColor onError READ onError NOTIFY paletteChanged)
    Q_PROPERTY(QColor errorContainer READ errorContainer NOTIFY paletteChanged)
    Q_PROPERTY(QColor onErrorContainer READ onErrorContainer NOTIFY paletteChanged)
    Q_PROPERTY(QColor background READ background NOTIFY paletteChanged)
    Q_PROPERTY(QColor surface READ surface NOTIFY paletteChanged)
    Q_PROPERTY(QColor onSurface READ onSurface NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceVariant READ surfaceVariant NOTIFY paletteChanged)
    Q_PROPERTY(QColor onSurfaceVariant READ onSurfaceVariant NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceDim READ surfaceDim NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceBright READ surfaceBright NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceContainerLowest READ surfaceContainerLowest NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceContainerLow READ surfaceContainerLow NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceContainer READ surfaceContainer NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceContainerHigh READ surfaceContainerHigh NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceContainerHighest READ surfaceContainerHighest NOTIFY paletteChanged)
    Q_PROPERTY(QColor outline READ outline NOTIFY paletteChanged)
    Q_PROPERTY(QColor outlineVariant READ outlineVariant NOTIFY paletteChanged)
    Q_PROPERTY(QColor inverseSurface READ inverseSurface NOTIFY paletteChanged)
    Q_PROPERTY(QColor inverseOnSurface READ inverseOnSurface NOTIFY paletteChanged)
    Q_PROPERTY(QColor inversePrimary READ inversePrimary NOTIFY paletteChanged)
    Q_PROPERTY(QColor shadow READ shadow NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceTint READ surfaceTint NOTIFY paletteChanged)

    // The shell doesn't use the palette's container roles as they are: it derives them, and their text, from the surfaces they
    // stand on (its Common/Theme.qml). DuxBackends.qml does the same with the library's code and hands them over here.
    Q_PROPERTY(QVariantMap containers READ containers WRITE setContainers NOTIFY containersChanged)

    Q_PROPERTY(bool fromShell READ fromShell NOTIFY paletteChanged)
    // "shell" follows Dux Modular Shell's light/dark, or "light" / "dark".
    Q_PROPERTY(QString preference READ preference WRITE setPreference NOTIFY paletteChanged)

    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY typographyChanged)
    Q_PROPERTY(QString monoFontFamily READ monoFontFamily NOTIFY typographyChanged)
    Q_PROPERTY(QString displayFontFamily READ displayFontFamily NOTIFY typographyChanged)
    Q_PROPERTY(qreal fontScale READ fontScale NOTIFY typographyChanged)
    Q_PROPERTY(int fontWeight READ fontWeight NOTIFY typographyChanged)

    Q_PROPERTY(qreal shapeScale READ shapeScale NOTIFY shapeChanged)
    Q_PROPERTY(qreal fixedRadius READ fixedRadius NOTIFY shapeChanged)
    // The shell's Theme.reduceMotion: settings.json reduceMotion, or motion turned off (motionDuration < 0).
    Q_PROPERTY(bool reduceMotion READ reduceMotion NOTIFY shapeChanged)


    // As dux-qml-common's Style reads its theme (DuxBackends.qml hands it this object): DMS's names for three roles, the
    // type scale, and springs. Whatever isn't here, Style derives from the roles. Its popupTransparency is left out on
    // purpose: the shell's see-through popups count on the compositor's blur, and a menu inside a window has none.
    Q_PROPERTY(bool isLightMode READ isLight NOTIFY paletteChanged)
    Q_PROPERTY(QColor primaryText READ onPrimary NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceText READ onSurface NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceVariantText READ onSurfaceVariant NOTIFY paletteChanged)
    Q_PROPERTY(QColor scrimColor READ scrim NOTIFY paletteChanged)
    Q_PROPERTY(bool blurLayersActive READ no CONSTANT)
    Q_PROPERTY(bool connectedSurfaceBlurEnabled READ no CONSTANT)
    Q_PROPERTY(qreal fontSizeXSmall READ fontSizeXSmall NOTIFY typographyChanged)
    Q_PROPERTY(qreal fontSizeSmall READ fontSizeSmall NOTIFY typographyChanged)
    Q_PROPERTY(qreal fontSizeMedium READ fontSizeMedium NOTIFY typographyChanged)
    Q_PROPERTY(qreal fontSizeLarge READ fontSizeLarge NOTIFY typographyChanged)
    Q_PROPERTY(qreal fontSizeXLarge READ fontSizeXLarge NOTIFY typographyChanged)
    Q_PROPERTY(qreal fontSizeXXLarge READ fontSizeXXLarge NOTIFY typographyChanged)
    Q_PROPERTY(qreal fontSizeDisplay READ fontSizeDisplay NOTIFY typographyChanged)
    Q_PROPERTY(qreal fontSizeDisplayLarge READ fontSizeDisplayLarge NOTIFY typographyChanged)
    // Loom's own preferences, set by DuxBackends.qml: Settings > General "Text size" and Settings > Appearance "Tooltips".
    Q_PROPERTY(qreal textScale READ textScale WRITE setTextScale NOTIFY typographyChanged)
    Q_PROPERTY(int tooltipDelay READ tooltipDelay WRITE setTooltipDelay NOTIFY tooltipDelayChanged)
    // The shell's settings.json, only the keys Style reads that mean something inside a window.
    Q_PROPERTY(QVariantMap shellSettings READ shellSettings NOTIFY shapeChanged)

public:
    explicit DmsTheme(QObject *parent = nullptr);

    // A role as it is in the palette.
    Q_INVOKABLE QColor color(const QString &role) const;
    QVariantMap containers() const { return m_containers; }
    void setContainers(const QVariantMap &containers);
    QColor primary() const { return color(QStringLiteral("primary")); }
    QColor onPrimary() const { return color(QStringLiteral("on_primary")); }
    QColor primaryContainer() const { return m_containers.value(QStringLiteral("primaryContainer"), color(QStringLiteral("primary_container"))).value<QColor>(); }
    QColor onPrimaryContainer() const { return m_containers.value(QStringLiteral("onPrimaryContainer"), color(QStringLiteral("on_primary_container"))).value<QColor>(); }
    QColor secondary() const { return color(QStringLiteral("secondary")); }
    QColor onSecondary() const { return color(QStringLiteral("on_secondary")); }
    QColor secondaryContainer() const { return m_containers.value(QStringLiteral("secondaryContainer"), color(QStringLiteral("secondary_container"))).value<QColor>(); }
    QColor onSecondaryContainer() const { return m_containers.value(QStringLiteral("onSecondaryContainer"), color(QStringLiteral("on_secondary_container"))).value<QColor>(); }
    QColor tertiary() const { return color(QStringLiteral("tertiary")); }
    QColor onTertiary() const { return color(QStringLiteral("on_tertiary")); }
    QColor tertiaryContainer() const { return m_containers.value(QStringLiteral("tertiaryContainer"), color(QStringLiteral("tertiary_container"))).value<QColor>(); }
    QColor onTertiaryContainer() const { return m_containers.value(QStringLiteral("onTertiaryContainer"), color(QStringLiteral("on_tertiary_container"))).value<QColor>(); }
    QColor error() const { return color(QStringLiteral("error")); }
    QColor onError() const { return color(QStringLiteral("on_error")); }
    QColor errorContainer() const { return color(QStringLiteral("error_container")); }
    QColor onErrorContainer() const { return color(QStringLiteral("on_error_container")); }
    QColor background() const { return color(QStringLiteral("background")); }
    QColor surface() const { return color(QStringLiteral("surface")); }
    QColor onSurface() const { return color(QStringLiteral("on_surface")); }
    QColor surfaceVariant() const { return color(QStringLiteral("surface_variant")); }
    QColor onSurfaceVariant() const { return color(QStringLiteral("on_surface_variant")); }
    QColor surfaceDim() const { return color(QStringLiteral("surface_dim")); }
    QColor surfaceBright() const { return color(QStringLiteral("surface_bright")); }
    QColor surfaceContainerLowest() const { return color(QStringLiteral("surface_container_lowest")); }
    QColor surfaceContainerLow() const { return color(QStringLiteral("surface_container_low")); }
    QColor surfaceContainer() const { return color(QStringLiteral("surface_container")); }
    QColor surfaceContainerHigh() const { return color(QStringLiteral("surface_container_high")); }
    QColor surfaceContainerHighest() const { return color(QStringLiteral("surface_container_highest")); }
    QColor outline() const { return color(QStringLiteral("outline")); }
    QColor outlineVariant() const { return color(QStringLiteral("outline_variant")); }
    QColor inverseSurface() const { return color(QStringLiteral("inverse_surface")); }
    QColor inverseOnSurface() const { return color(QStringLiteral("inverse_on_surface")); }
    QColor inversePrimary() const { return color(QStringLiteral("inverse_primary")); }
    QColor shadow() const { return color(QStringLiteral("shadow")); }
    QColor scrim() const { return color(QStringLiteral("scrim")); }
    QColor surfaceTint() const { return color(QStringLiteral("surface_tint")); }

    bool isLight() const { return m_isLight; }
    bool fromShell() const { return m_fromShell; }
    QString fontFamily() const { return m_fontFamily; }
    QString monoFontFamily() const { return m_monoFontFamily; }
    QString displayFontFamily() const { return m_displayFontFamily; }
    qreal fontScale() const { return m_fontScale; }
    int fontWeight() const { return m_fontWeight; }
    qreal shapeScale() const { return m_shapeScale; }
    qreal fixedRadius() const { return m_fixedRadius; }
    bool reduceMotion() const { return m_reduceMotion; }
    bool no() const { return false; }
    qreal fontSizeXSmall() const { return scaled(10); }
    qreal fontSizeSmall() const { return scaled(12); }
    qreal fontSizeMedium() const { return scaled(14); }
    qreal fontSizeLarge() const { return scaled(16); }
    qreal fontSizeXLarge() const { return scaled(20); }
    qreal fontSizeXXLarge() const { return scaled(28); }
    qreal fontSizeDisplay() const { return scaled(36); }
    qreal fontSizeDisplayLarge() const { return scaled(57); }
    qreal textScale() const { return m_textScale; }
    void setTextScale(qreal scale);
    int tooltipDelay() const { return m_tooltipDelay; }
    void setTooltipDelay(int ms);
    QVariantMap shellSettings() const { return m_shellSettings; }
    Q_INVOKABLE QVariantMap springPreset(const QString &name) const;

    // For screenshots/tests: force a mode instead of following the shell.
    void setForcedMode(const QString &mode);
    QString preference() const;
    void setPreference(const QString &pref);

signals:
    void paletteChanged();
    void containersChanged();
    void typographyChanged();
    void shapeChanged();
    void tooltipDelayChanged();

private:
    void watch();
    void reload();
    void loadPalette();
    void loadTypography();
    void loadShape();

    QString m_cacheDir;
    QString m_configDir;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QHash<QString, QColor> m_palette;
    QVariantMap m_containers;
    QString m_forcedMode;
    bool m_isLight = true;
    bool m_fromShell = false;
    QString m_fontFamily;
    QString m_monoFontFamily;
    QString m_displayFontFamily;
    qreal m_fontScale = 1.0;
    int m_fontWeight = 400;
    qreal m_shapeScale = 1.0;
    qreal m_fixedRadius = -1;
    qreal scaled(qreal px) const { return qRound(px * m_fontScale * m_textScale); }
    qreal m_textScale = 1;
    int m_tooltipDelay = 400;
    QVariantMap m_shellSettings;
    bool m_reduceMotion = false;
};

} // namespace loom
