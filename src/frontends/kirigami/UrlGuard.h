// Test runs never open anything outside the sandbox: Qt.openUrlExternally ends in QDesktopServices, which asks the
// registered handler for the URL's scheme first. This one only logs what would have opened.
#pragma once

#include <QDebug>
#include <QObject>
#include <QUrl>

namespace loom {

class UrlGuard : public QObject {
    Q_OBJECT
public slots:
    void blocked(const QUrl &url) { qInfo().noquote() << "BLOCKED openUrl" << url.toString(); }
};

} // namespace loom
