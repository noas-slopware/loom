pragma Singleton
import QtQuick
import LoomKirigami

// shared/arc/ArcClient.qml with this app's messages (a passive notification).
ArcClient {
    roon: Roon
    onMessage: text => { if (Router.window) Router.window.showPassiveNotification(text); }
    onOpenUrl: url => Qt.openUrlExternally(url)
}
