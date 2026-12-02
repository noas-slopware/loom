import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One track in a streaming shelf's three-column block (Roon: cover, title with the E mark and the
// length, "on <album>", "by <artist>", the TIDAL / library marks). Click plays it; the album and
// artist are links; ⋮ opens the track menu.
Controls.ItemDelegate {
    id: root
    property string imageKey
    property string title
    property string album
    property string albumKey
    property string artist
    property string artistKey
    property string length
    property string oid
    property string service: "tidal"
    property bool explicitContent: false
    property bool tidal: false
    property bool inLibrary: false
    property bool compactCell: false
    // True from a long press or right click until the next press: the call site's onClicked
    // checks it so the release after a long press doesn't also play the track.
    readonly property bool holdConsumed: hold.consumed

    hoverEnabled: true
    leftPadding: Kirigami.Units.smallSpacing
    rightPadding: 0
    topPadding: Kirigami.Units.smallSpacing
    bottomPadding: Kirigami.Units.smallSpacing
    implicitHeight: Kirigami.Units.iconSizes.huge + topPadding + bottomPadding
    onPressed: hold.consumed = false
    ContextTrigger {
        id: hold
        menuKind: "track"
        menuOid: root.oid
        menuContext: "search"
        menuHint: ({ title: root.title, subtitle: root.artist, image: root.imageKey })
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing
        CoverImage {
            Layout.preferredWidth: Kirigami.Units.iconSizes.huge
            Layout.preferredHeight: Kirigami.Units.iconSizes.huge
            Layout.alignment: Qt.AlignVCenter
            imageKey: root.imageKey
            requestSize: 120
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 0
            ServiceTitleLine {
                Layout.fillWidth: true
                title: root.title
                explicitContent: root.explicitContent
                showSourceMarks: false
            }
            LinkText {
                Layout.fillWidth: true
                visible: root.album !== ""
                text: "on " + root.album
                href: root.albumKey ? Router.href("album", root.albumKey) : ""
                baseColor: Kirigami.Theme.disabledTextColor
                font: Ui.smallFont
            }
            LinkText {
                Layout.fillWidth: true
                visible: root.artist !== ""
                text: "by " + root.artist
                href: root.artistKey ? Router.href("artist", root.artistKey) : ""
                baseColor: Kirigami.Theme.disabledTextColor
                font: Ui.smallFont
            }
        }
        ColumnLayout {
            Layout.alignment: Qt.AlignVCenter
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.alignment: Qt.AlignRight
                text: root.length
                color: Kirigami.Theme.disabledTextColor
                font: Ui.smallFont
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: Kirigami.Units.smallSpacing
                visible: root.tidal || root.inLibrary
                ServiceMark { visible: root.tidal; service: root.service; size: Kirigami.Units.gridUnit * 0.8; color: Kirigami.Theme.disabledTextColor }
                Kirigami.Icon {
                    visible: root.inLibrary
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    source: "folder-music"
                    color: Kirigami.Theme.disabledTextColor
                    isMask: true
                }
            }
        }
        Controls.ToolButton {
            icon.name: "overflow-menu"
            text: "More"
            display: Controls.AbstractButton.IconOnly
            Layout.alignment: Qt.AlignVCenter
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: if (root.oid && Router.window)
                Router.window.openContextMenu("track", root.oid, { context: "search", title: root.title, subtitle: root.artist, image: root.imageKey })
        }
    }
}
