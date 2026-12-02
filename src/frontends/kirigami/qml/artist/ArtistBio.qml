import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's artist biography (DT-53): the text clipped to a few lines and ended by " - " + its author, a toggle that opens
// the whole text, the source choice (a drop-down on a wide page, a menu of rows on a small one) and, under the open text,
// "Mentioned in this biography" with the artists and albums its links name. Links in the text open the artist, album or work.
ColumnLayout {
    id: root
    property var texts: []                  // artist.bioSources: [{text, source, author, url, sourceId, mentions}]
    property bool compact: false            // a small screen: "Read more" instead of the arrow
    property int current: 0
    property bool expanded: false

    readonly property var shown: (texts && texts.length > 0) ? texts[Math.min(current, texts.length - 1)] : null
    readonly property string body: shown ? String(shown.text || "") : ""
    readonly property string withAuthor: shown && shown.author ? body.replace(/\s+$/, "") + "\n\n - " + shown.author : body
    readonly property var mentions: shown ? (shown.mentions || []) : []
    readonly property real clampHeight: bodyMetrics.height * 1.4 * 5
    readonly property bool clamped: !expanded && bodyLbl.implicitHeight > clampHeight + 2
    visible: !!shown
    spacing: Kirigami.Units.smallSpacing
    onTextsChanged: { current = 0; expanded = false; }

    FontMetrics { id: bodyMetrics; font: bodyLbl.font }
    function pickSource(i) { current = i; }
    // Screenshot hooks.
    function shotExpand() { expanded = true; }
    function shotSources() { sourceMenu.popup(sourceButton, 0, sourceButton.height); }

    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: root.expanded ? bodyLbl.implicitHeight : Math.min(bodyLbl.implicitHeight, root.clampHeight)
        clip: true
        Controls.Label {
            id: bodyLbl
            width: parent.width
            textFormat: Text.RichText
            wrapMode: Text.WordWrap
            lineHeight: 1.4
            text: Ui.formatEditorialHtml(root.withAuthor, Kirigami.Theme.linkColor.toString())
            onLinkActivated: link => Router.open(link)
            HoverHandler { cursorShape: bodyLbl.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        Rectangle {
            visible: root.clamped
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: Kirigami.Units.gridUnit * 1.5
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.alpha(Kirigami.Theme.backgroundColor, 0) }
                GradientStop { position: 1.0; color: Kirigami.Theme.backgroundColor }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Controls.ToolButton {
            id: sourceButton
            visible: root.texts.length > 1
            icon.name: "view-list-text"
            text: root.shown ? (root.shown.source || "Roon") : ""
            display: Controls.AbstractButton.TextBesideIcon
            down: sourceMenu.visible
            Accessible.role: Accessible.ButtonMenu
            onClicked: sourceMenu.popup(sourceButton, 0, sourceButton.height)
            SheetMenu {
                id: sourceMenu
                Repeater {
                    model: root.texts
                    delegate: Controls.MenuItem {
                        required property var modelData
                        required property int index
                        text: (modelData.source || "Roon") + (modelData.author ? " · " + modelData.author : "")
                        checkable: true
                        checked: index === root.current
                        onTriggered: root.pickSource(index)
                    }
                }
            }
        }
        Item { Layout.fillWidth: true }
        Controls.ToolButton {
            visible: root.clamped || root.expanded
            icon.name: root.expanded ? "arrow-up" : "arrow-down"
            text: root.compact ? (root.expanded ? "Show less" : "Read more") : (root.expanded ? "Show less" : "Show more")
            display: root.compact ? Controls.AbstractButton.TextBesideIcon : Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && display === Controls.AbstractButton.IconOnly)
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.expanded = !root.expanded
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.expanded && root.mentions.length > 0
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading { Layout.fillWidth: true; level: 4; text: "Mentioned in this biography" }
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.mentions
                delegate: Kirigami.Chip {
                    required property var modelData
                    text: modelData.name || ""
                    icon.name: modelData.kind === "album" ? "media-optical-audio" : "view-media-artist"
                    closable: false
                    onClicked: Router.go(modelData.kind === "album" ? "album" : "artist", modelData.key)
                }
            }
        }
    }
}
