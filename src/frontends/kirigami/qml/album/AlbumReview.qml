import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's review (or, for shows, the show notes) of the album page: the text clipped to a few lines with the expand arrow
// (`album_detail.review_toggle`; small screens "Read more"), then "\n\n - " and the author, links inside the text go to
// artists and albums, a source selector over the texts (a drop-down on desktop, a list of rows on a phone: the chosen one
// bold) and, once expanded, "Mentioned in this review" with the albums and performers the text links.
// reviews: [{text, source, language, author, mentions: [{kind, key, name}]}]
ColumnLayout {
    id: root
    property var reviews: []
    property bool isShow: false
    property bool narrow: false
    property int current: 0
    property bool expanded: false

    readonly property var list: reviews || []
    readonly property var shown: list.length > 0 ? list[Math.min(current, list.length - 1)] : null
    readonly property var mentions: shown && shown.mentions ? shown.mentions : []
    readonly property string body: shown ? String(shown.text || "") : ""
    readonly property real clampHeight: metrics.height * 1.4 * (narrow ? 5 : 6)
    readonly property bool clamped: !expanded && bodyLabel.implicitHeight > clampHeight + 2
    readonly property bool canToggle: clamped || expanded
    visible: !!shown

    onReviewsChanged: { current = 0; expanded = false; }
    spacing: Kirigami.Units.smallSpacing
    FontMetrics { id: metrics; font: bodyLabel.font }

    function sourceName(r) { return (r.source || "Roon") + (r.language ? " (" + r.language + ")" : ""); }
    function toggle() { expanded = !expanded; }
    // A link of the text: an artist by default (Roon's bare PerformerId), an album when the mentions say so.
    function follow(link) {
        const m = String(link).match(/^(\d+)$/);
        const hit = m ? mentions.find(x => String(x.key) === m[1]) : null;
        if (hit && hit.kind === "album")
            Router.go("album", hit.key);
        else
            Router.open(link);
    }

    // The source selector: only when there is more than one text.
    RowLayout {
        visible: root.list.length > 1
        Layout.fillWidth: true
        Controls.Label { text: "Review"; color: Kirigami.Theme.disabledTextColor; visible: !root.narrow }
        Controls.ComboBox {
            id: sourceBox
            visible: !root.narrow
            Layout.fillWidth: true
            model: root.list.map(r => root.sourceName(r))
            currentIndex: root.current
            onActivated: i => root.current = i
        }
        Controls.Button {
            id: sourceButton
            visible: root.narrow
            Layout.fillWidth: true
            text: root.shown ? root.sourceName(root.shown) : ""
            icon.name: "arrow-down"
            onClicked: sourceMenu.popup(sourceButton, 0, sourceButton.height)
            SheetMenu {
                id: sourceMenu
                Repeater {
                    model: root.list
                    delegate: Controls.MenuItem {
                        required property var modelData
                        required property int index
                        text: root.sourceName(modelData)
                        font.weight: index === root.current ? Font.Bold : Font.Normal
                        onTriggered: root.current = index
                    }
                }
            }
        }
    }

    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: root.expanded ? bodyLabel.implicitHeight : Math.min(bodyLabel.implicitHeight, root.clampHeight)
        clip: true
        Controls.Label {
            id: bodyLabel
            width: parent.width
            textFormat: Text.RichText
            wrapMode: Text.WordWrap
            lineHeight: 1.4
            text: Ui.formatEditorialHtml(root.body, Kirigami.Theme.linkColor.toString())
                  + (root.shown && root.shown.author ? "<p style=\"margin-top:6px\"><span style=\"color:" + Kirigami.Theme.disabledTextColor + "\">&nbsp;- </span>"
                     + (root.shown.url ? "<a href=\"" + root.shown.url + "\" style=\"color:" + Kirigami.Theme.linkColor + "; text-decoration:none;\">" + root.shown.author + "</a>"
                                       : root.shown.author) + "</p>" : "")
            onLinkActivated: link => root.follow(link)
            HoverHandler { cursorShape: bodyLabel.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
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
    Controls.Button {
        visible: root.canToggle
        Layout.alignment: Qt.AlignLeft
        flat: true
        icon.name: root.expanded ? "arrow-up" : "arrow-down"
        text: root.narrow ? (root.expanded ? "Show less" : "Read more") : ""
        display: root.narrow ? Controls.AbstractButton.TextBesideIcon : Controls.AbstractButton.IconOnly
        Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && !root.narrow)
        Controls.ToolTip.text: root.expanded ? "Show less" : "Read more"
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        onClicked: root.toggle()
    }

    // "Mentioned in this review": the albums and performers the expanded text links.
    ColumnLayout {
        visible: root.expanded && root.mentions.length > 0
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading { level: 4; text: "Mentioned in this review" }
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.mentions
                delegate: Kirigami.Chip {
                    required property var modelData
                    text: modelData.name
                    icon.name: modelData.kind === "album" ? "media-optical-audio" : "user"
                    closable: false
                    onClicked: Router.go(modelData.kind === "album" ? "album" : "artist", modelData.key)
                }
            }
        }
    }
}
