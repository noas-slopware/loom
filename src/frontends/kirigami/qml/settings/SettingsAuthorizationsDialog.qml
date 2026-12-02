import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `dialog_extension_authorizations`: the extensions the Core has authorized. Per row: the publisher (blue,
// large), the display name and "Version <v>", the author's email as a link that copies it, a "Website" link, "Services
// authorized: <list>", "Last seen: <when> at <ip>", and a remove button that deauthorizes it. Done closes. Loom's own
// authorization is required, so it can't be removed. Rows come from loomd's extensionAuthorizations; the fields
// `email`, `website`, `services` (list of names) and `lastConnectedMs` are shown when loomd sends them.
SheetDialog {
    id: root
    title: "Authorizations"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    ]

    // Roon's "when": Just now, N second(s) / minute(s) / hour(s) / day(s) ago, then a short date.
    function when(ms) {
        const n = Number(ms) || 0;
        if (n <= 0)
            return "";
        const s = Math.max(0, Math.floor((Date.now() - n) / 1000));
        const plural = (v, u) => v + " " + u + (v === 1 ? "" : "s") + " ago";
        if (s < 5) return "Just now";
        if (s < 60) return plural(s, "second");
        if (s < 3600) return plural(Math.floor(s / 60), "minute");
        if (s < 86400) return plural(Math.floor(s / 3600), "hour");
        if (s < 86400 * 7) return plural(Math.floor(s / 86400), "day");
        return new Date(n).toLocaleDateString(Qt.locale(), "MMM d");
    }
    property string copyNote: ""
    Timer { id: noteTimer; interval: 2500; onTriggered: root.copyNote = "" }

    ColumnLayout {
        spacing: 0
        TextEdit { id: clip; visible: false }
        Controls.Label {
            visible: root.copyNote !== ""
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            text: root.copyNote
            color: Kirigami.Theme.positiveTextColor
        }
        ListView {
            id: rep
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 28
            Layout.preferredHeight: Math.min(contentHeight, Kirigami.Units.gridUnit * 26)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: Roon.extensionAuthorizations
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                width: ListView.view.width
                readonly property bool isSelf: modelData.extensionId === Roon.selfExtensionId
                readonly property string seen: modelData.lastSeenText || root.when(modelData.lastConnectedMs)
                hoverEnabled: false
                down: false
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!row.modelData.publisher
                            elide: Text.ElideRight
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                            color: Kirigami.Theme.linkColor
                            text: row.modelData.publisher || ""
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: (row.modelData.name || row.modelData.extensionId || "")
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!row.modelData.version
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                            text: "Version " + (row.modelData.version || "")
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!row.modelData.email
                            font: Ui.smallFont
                            color: Kirigami.Theme.linkColor
                            elide: Text.ElideRight
                            text: "<a href=\"copy\">" + (row.modelData.email || "") + "</a>"
                            textFormat: Text.StyledText
                            linkColor: Kirigami.Theme.linkColor
                            onLinkActivated: {
                                clip.text = String(row.modelData.email);
                                clip.selectAll();
                                clip.copy();
                                root.copyNote = "Copied to clipboard";
                                noteTimer.restart();
                            }
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!row.modelData.website
                            font: Ui.smallFont
                            elide: Text.ElideRight
                            text: "<a href=\"" + (row.modelData.website || "") + "\">Website</a>"
                            textFormat: Text.StyledText
                            linkColor: Kirigami.Theme.linkColor
                            onLinkActivated: link => Qt.openUrlExternally(link)
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: (row.modelData.services || []).length > 0
                            font: Ui.smallFont
                            wrapMode: Text.Wrap
                            color: Kirigami.Theme.disabledTextColor
                            text: "Services authorized: " + (row.modelData.servicesText || (row.modelData.services || []).join(", "))
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: row.seen !== "" || !!row.modelData.lastIp
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                            elide: Text.ElideRight
                            text: "Last seen: " + (row.seen !== "" ? row.seen : "unknown") + (row.modelData.lastIp ? " at " + row.modelData.lastIp : "")
                        }
                    }
                    Controls.ToolButton {
                        enabled: !row.isSelf
                        icon.name: row.isSelf ? "lock" : "edit-delete"
                        display: Controls.AbstractButton.IconOnly
                        text: row.isSelf ? "Required" : "Remove"
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: Roon.revokeAuthorization(row.modelData.oid)
                    }
                }
            }
        }
        Controls.Label {
            visible: rep.count === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            color: Kirigami.Theme.disabledTextColor
            text: "No authorized extensions."
        }
    }
}
