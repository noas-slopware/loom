import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Services, read-only: which streaming and scrobbling services the server is connected
// to and how each login stands. Roon's wording for the status; signing in or out stays in Roon.
ColumnLayout {
    id: root
    readonly property var logins: Roon.serviceLogins || []
    spacing: 0
    Component.onCompleted: Roon.muse("coreLoad")

    FormCard.FormHeader { title: "Connected to your server" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: root.logins.length === 0
            text: "No services reported yet."
            description: "They appear once Loom is connected to your Roon Core."
        }
        Repeater {
            model: root.logins
            delegate: ColumnLayout {
                id: svc
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator { visible: svc.index > 0 }
                FormCard.FormTextDelegate {
                    text: svc.modelData.name || svc.modelData.id
                    description: [svc.modelData.statusText || (svc.modelData.signedIn ? "Signed in" : ""), svc.modelData.username].filter(x => !!x).join(" · ")
                    trailing: Kirigami.Icon {
                        implicitWidth: Kirigami.Units.iconSizes.smallMedium
                        implicitHeight: implicitWidth
                        source: svc.modelData.signedIn ? "emblem-ok-symbolic" : (svc.modelData.status === "LoginFailed" || svc.modelData.status === "Suspended" || svc.modelData.status === "InvalidSubscription" ? "dialog-warning-symbolic" : "")
                        color: svc.modelData.signedIn ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.negativeTextColor
                    }
                }
            }
        }
    }
}
