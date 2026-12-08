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

QString s_iconFamily = QStringLiteral("Material Symbols Rounded");

QJsonObject readJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

// Shape.js corner table.
qreal cornerFor(const QString &token)
{
    static const QHash<QString, qreal> corners = {
        {QStringLiteral("xxs"), 2}, {QStringLiteral("xs"), 4}, {QStringLiteral("s"), 8},
        {QStringLiteral("m"), 12}, {QStringLiteral("l"), 16}, {QStringLiteral("lIncreased"), 20},
        {QStringLiteral("xl"), 28}, {QStringLiteral("xlIncreased"), 32}, {QStringLiteral("xxl"), 48},
    };
    return corners.value(token, 12);
}

} // namespace

DmsTheme::DmsTheme(QObject *parent)
    : QObject(parent)
    , m_iconFontFamily(s_iconFamily)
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

void DmsTheme::setIconFontFamily(const QString &family)
{
    if (!family.isEmpty())
        s_iconFamily = family;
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
    m_popupTransparency = s.value(QStringLiteral("popupTransparency")).toDouble(1.0);
    m_reduceMotion = s.value(QStringLiteral("reduceMotion")).toBool(false) || s.value(QStringLiteral("motionDuration")).toDouble(0) < 0;
}

QColor DmsTheme::color(const QString &role) const
{
    return m_palette.value(role, QColor(Qt::magenta));
}

qreal DmsTheme::radius(const QString &token) const
{
    if (m_fixedRadius >= 0)
        return m_fixedRadius;
    return qRound(cornerFor(token) * m_shapeScale);
}

qreal DmsTheme::fullRadius(qreal width, qreal height) const
{
    const qreal half = qMax<qreal>(0, qMin(width, height)) / 2;
    if (m_fixedRadius >= 0)
        return qMin(half, m_fixedRadius);
    return half * qMin<qreal>(1, m_shapeScale);
}

qreal DmsTheme::buttonRadius(qreal width, qreal height, qreal sizeHeight, bool pressed, bool round) const
{
    if (!pressed && round)
        return fullRadius(width, height);
    QString token;
    if (sizeHeight <= 40)
        token = pressed ? QStringLiteral("s") : QStringLiteral("m");
    else if (sizeHeight <= 56)
        token = pressed ? QStringLiteral("m") : QStringLiteral("l");
    else
        token = pressed ? QStringLiteral("l") : QStringLiteral("xl");
    return radius(token);
}

QColor DmsTheme::withAlpha(const QColor &c, qreal alpha) const
{
    QColor out = c;
    out.setAlphaF(float(qBound(0.0, alpha, 1.0)));
    return out;
}

} // namespace loom
