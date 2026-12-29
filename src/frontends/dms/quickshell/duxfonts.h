// dux-qml-common's bundled fonts stay files on disk (23 MB): its assets/fonts/ URLs lead there instead of into the binary.
#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QQmlAbstractUrlInterceptor>
#include <QQmlEngine>

namespace loom {

inline QString duxFontsDir()
{
    static const QString dir = [] {
        const QString installed = QCoreApplication::applicationDirPath() + QStringLiteral("/../share/loom/fonts");
        return QDir::cleanPath(QDir(installed).exists() ? installed : QStringLiteral(LOOM_DUX_FONTS));
    }();
    return dir;
}

class DuxFontUrls : public QQmlAbstractUrlInterceptor {
public:
    QUrl intercept(const QUrl &url, DataType) override
    {
        static const QString prefix = QStringLiteral("/qt/qml/qs/DCommon/assets/fonts/");
        if (url.scheme() != QLatin1String("qrc") || !url.path().startsWith(prefix))
            return url;
        return QUrl::fromLocalFile(duxFontsDir() + QLatin1Char('/') + url.path().mid(prefix.size()));
    }
};

} // namespace loom
