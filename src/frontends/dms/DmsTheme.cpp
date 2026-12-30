#include "DmsTheme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QtMath>

namespace loom {

namespace {


QJsonObject readJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

} // namespace

DmsTheme::DmsTheme(QObject *parent)
    : QObject(parent)
{
    QString override = qEnvironmentVariable("LOOM_DMS_DIR");
    if (override.isEmpty())
        override = qEnvironmentVariable("DUXROON_DMS_DIR");
    if (!override.isEmpty()) {
        m_cacheDir = override;
        m_configDir = override;
    } else {
        m_cacheDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/dms");
        m_configDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/dms");
    }
    m_forcedMode = qEnvironmentVariable("LOOM_THEME_MODE");
    if (m_forcedMode.isEmpty())
        m_forcedMode = qEnvironmentVariable("DUXROON_THEME_MODE");
    if (m_forcedMode.isEmpty()) {
        const QString pref = QSettings().value(QStringLiteral("ui/theme")).toString();
        if (pref == QLatin1String("light") || pref == QLatin1String("dark"))
            m_forcedMode = pref;
    }

    // matugen writes several files in a row; settle before re-reading.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(150);
    connect(&m_debounce, &QTimer::timeout, this, [this] {
        reload();
        watch();   // a replaced file drops out of the watcher
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });

    reload();
    watch();
}

void DmsTheme::setForcedMode(const QString &mode)
{
    m_forcedMode = mode;
    loadPalette();
    emit paletteChanged();
}

QString DmsTheme::preference() const
{
    return m_forcedMode.isEmpty() ? QStringLiteral("shell") : m_forcedMode;
}

void DmsTheme::setPreference(const QString &pref)
{
    QSettings().setValue(QStringLiteral("ui/theme"), pref);
    setForcedMode(pref == QLatin1String("shell") ? QString() : pref);
}

void DmsTheme::watch()
{
    for (const QString &dir : {m_cacheDir, m_configDir})
        if (QFileInfo::exists(dir) && !m_watcher.directories().contains(dir))
            m_watcher.addPath(dir);
    for (const QString &file : {m_cacheDir + QStringLiteral("/dms-colors.json"),
                                m_cacheDir + QStringLiteral("/dms-typography.json"),
                                m_configDir + QStringLiteral("/settings.json")})
        if (QFileInfo::exists(file) && !m_watcher.files().contains(file))
            m_watcher.addPath(file);
}

void DmsTheme::reload()
{
    loadPalette();
    loadTypography();
    loadShape();
    emit paletteChanged();
    emit typographyChanged();
    emit shapeChanged();
}

void DmsTheme::loadPalette()
{
    QJsonObject root = readJson(m_cacheDir + QStringLiteral("/dms-colors.json"));
    m_fromShell = root.contains(QStringLiteral("colors"));
    if (!m_fromShell)
        root = readJson(QStringLiteral(":/loom/theme/fallback-colors.json"));

    QString mode = m_forcedMode;
    if (mode.isEmpty())
        mode = root.value(QStringLiteral("mode")).toString(QStringLiteral("light"));
    m_isLight = mode != QLatin1String("dark");

    const QJsonObject colors = root.value(QStringLiteral("colors")).toObject()
                                   .value(m_isLight ? QStringLiteral("light") : QStringLiteral("dark")).toObject();
    m_palette.clear();
    for (auto it = colors.begin(); it != colors.end(); ++it)
        m_palette.insert(it.key(), QColor(it.value().toString()));
}

void DmsTheme::loadTypography()
{
    const QJsonObject t = readJson(m_cacheDir + QStringLiteral("/dms-typography.json"));
    m_fontFamily = t.value(QStringLiteral("fontFamily")).toString();
    m_monoFontFamily = t.value(QStringLiteral("monoFontFamily")).toString(QStringLiteral("monospace"));
    m_displayFontFamily = t.value(QStringLiteral("displayFontFamily")).toString(QStringLiteral("DM Serif Display"));
    m_fontScale = t.value(QStringLiteral("fontScale")).toDouble(1.0);
    m_fontWeight = t.value(QStringLiteral("fontWeight")).toInt(400);
    if (m_fontFamily.isEmpty())
        m_fontFamily = QStringLiteral("sans-serif");
}

void DmsTheme::loadShape()
{
    const QJsonObject s = readJson(m_configDir + QStringLiteral("/settings.json"));
    // Style.qml: shapeScale = fixedRadius >= 0 ? fixedRadius / 12 : radiusStrength / 50.
    m_fixedRadius = s.value(QStringLiteral("fixedRadius")).toDouble(-1);
    const qreal strength = qBound(0.0, s.value(QStringLiteral("radiusStrength")).toDouble(50), 100.0);
    m_shapeScale = m_fixedRadius >= 0 ? m_fixedRadius / 12.0 : qRound(strength) / 50.0;
    m_reduceMotion = s.value(QStringLiteral("reduceMotion")).toBool(false) || s.value(QStringLiteral("motionDuration")).toDouble(0) < 0;

    m_shellSettings.clear();
    for (const char *key : {"enableRippleEffects", "scrollbarsEnabled", "scrollShadowsEnabled", "sectionDividerOpacity", "springBounce",
                            "switchStateIcons", "textRenderType", "textRenderQuality", "containerSaturation"})
        if (const QJsonValue v = s.value(QLatin1String(key)); !v.isUndefined())
            m_shellSettings.insert(QLatin1String(key), v.toVariant());
}

void DmsTheme::setContainers(const QVariantMap &containers)
{
    if (containers == m_containers)
        return;
    m_containers = containers;
    emit containersChanged();
}

void DmsTheme::setTextScale(qreal scale)
{
    if (qFuzzyCompare(scale, m_textScale))
        return;
    m_textScale = scale;
    emit typographyChanged();
}

void DmsTheme::setTooltipDelay(int ms)
{
    if (ms == m_tooltipDelay)
        return;
    m_tooltipDelay = ms;
    emit tooltipDelayChanged();
}

// Style.qml's springSpecs and springDampingScales: a Style with a theme asks the theme for its springs.
QVariantMap DmsTheme::springPreset(const QString &name) const
{
    static const QHash<QString, QPair<qreal, qreal>> specs = {
        {QStringLiteral("fastSpatial"), {800, 33.9}},   {QStringLiteral("defaultSpatial"), {380, 31.2}},
        {QStringLiteral("slowSpatial"), {200, 22.6}},   {QStringLiteral("fastEffects"), {3800, 123.3}},
        {QStringLiteral("defaultEffects"), {1600, 80}}, {QStringLiteral("slowEffects"), {800, 56.6}},
    };
    static const qreal scales[] = {1.22, 1.0, 0.82};
    const auto [stiffness, damping] = specs.value(name, {380, 31.2});
    const int bounce = m_shellSettings.value(QStringLiteral("springBounce"), 1).toInt();
    const qreal scale = name.endsWith(QLatin1String("Spatial")) && bounce >= 0 && bounce < 3 ? scales[bounce] : 1.0;
    return {{QStringLiteral("stiffness"), stiffness}, {QStringLiteral("damping"), damping * scale}, {QStringLiteral("mass"), 1}};
}

QColor DmsTheme::color(const QString &role) const
{
    return m_palette.value(role, QColor(Qt::magenta));
}

} // namespace loom
