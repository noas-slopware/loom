// Test runs never open anything outside the sandbox: Qt.openUrlExternally ends in QDesktopServices, which asks the
// registered handler for the URL's scheme first. This one only logs what would have opened, or in our AppImage opens the
// link in the host's own environment (base/HostEnvironment.h).
#pragma once

#include "base/HostEnvironment.h"

#include <QDebug>
#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QUrl>

namespace loom {

class UrlGuard : public QObject {
    Q_OBJECT
public slots:
    void blocked(const QUrl &url) { qInfo().noquote() << "BLOCKED openUrl" << url.toString(); }
    void openOnHost(const QUrl &url)
    {
        QProcess p;
        QProcessEnvironment env;
        for (const std::string &v : base::hostEnvironment(base::appImageDir()))
            if (const size_t eq = v.find('='); eq != std::string::npos)
                env.insert(QString::fromLocal8Bit(v.substr(0, eq).c_str()), QString::fromLocal8Bit(v.substr(eq + 1).c_str()));
        p.setProcessEnvironment(env);
        p.setProgram(QStringLiteral("xdg-open"));
        p.setArguments({url.toString(QUrl::FullyEncoded)});
        if (!p.startDetached())
            qWarning().noquote() << "could not start xdg-open for" << url.toString();
    }
};

} // namespace loom
