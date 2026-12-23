pragma Singleton
import QtQuick
import Loom

// shared/arc/ArcClient.qml with this app's messages (the window's snackbar).
ArcClient {
    roon: Roon
    onMessage: text => Roon.message(text)
    onOpenUrl: url => Ui.openExternal(url)
}
