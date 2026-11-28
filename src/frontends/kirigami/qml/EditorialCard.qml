import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's review / biography block (DMS EditorialCard): the first editorial source's text (in the
// user's order) clamped to its first paragraph with Read more; open shows the whole article and
// chips for the other sources. facts [{label, value}] (album: Length / Format / Dynamic range /
// Added / Label) sit on the right, or under the text when narrow; empty facts aren't drawn.
// Links: Roon's own artists (bare PerformerId) open the artist via Router, web links the browser.
Kirigami.AbstractCard {
    id: card
    property var texts: []          // [{text, source, url, author}]
    property var facts: []
    property int current: 0
    property bool expanded: false
    signal openArtist(string key)   // never emitted any more (links go through Router); kept so old handlers still load

    readonly property var shown: (texts && texts.length > 0) ? texts[Math.min(current, texts.length - 1)] : null
    readonly property var blocks: shown ? String(shown.text || "").split(/\n\s*\n/).map(b => b.trim()).filter(b => b !== "") : []
    readonly property string lead: blocks.find(b => !/^#/.test(b) && b.replace(/!\[[^\]]*\]\([^)]*\)/g, "").trim() !== "") || ""
    readonly property real clampHeight: bodyMetrics.height * 1.4 * 4
    readonly property bool clamped: !expanded && bodyLbl.implicitHeight > clampHeight + 2
    readonly property bool hasMore: blocks.length > 1 || clamped || expanded || texts.length > 1
    readonly property bool hasFacts: (facts || []).some(f => !!f.value)
    readonly property bool wide: width > Kirigami.Units.gridUnit * 34
    visible: !!shown || hasFacts

    onTextsChanged: { current = 0; expanded = false; }

    FontMetrics { id: bodyMetrics; font: bodyLbl.font }

    contentItem: GridLayout {
        columns: card.wide ? 2 : 1
        columnSpacing: Kirigami.Units.gridUnit
        rowSpacing: Kirigami.Units.largeSpacing

        ColumnLayout {
            visible: !!card.shown
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            spacing: Kirigami.Units.smallSpacing

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: card.expanded ? bodyLbl.implicitHeight : Math.min(bodyLbl.implicitHeight, card.clampHeight)
                clip: true
                Controls.Label {
                    id: bodyLbl
                    width: parent.width
                    textFormat: Text.RichText
                    wrapMode: Text.WordWrap
                    lineHeight: 1.4
                    text: {
                        if (!card.shown)
                            return "";
                        const t = card.expanded ? card.shown.text : card.lead.replace(/!\[[^\]]*\]\([^)]*\)/g, "");
                        return Ui.formatEditorialHtml(t, Kirigami.Theme.linkColor.toString());
                    }
                    onLinkActivated: link => Router.open(link)
                    HoverHandler { cursorShape: bodyLbl.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
                }
                Rectangle {
                    visible: card.clamped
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
                Controls.Label {
                    Layout.fillWidth: true
                    text: card.shown ? "From " + (card.shown.source || "Roon") + (card.shown.author ? " · " + card.shown.author : "") : ""
                    textFormat: Text.PlainText
                    color: Kirigami.Theme.disabledTextColor
                    font: Ui.smallFont
                    elide: Text.ElideRight
                }
                Controls.Button {
                    visible: card.hasMore
                    flat: true
                    text: card.expanded ? "Show less" : "Read more"
                    icon.name: card.expanded ? "arrow-up" : "arrow-down"
                    onClicked: card.expanded = !card.expanded
                }
            }
            Flow {
                visible: card.expanded && card.texts.length > 1
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: card.texts || []
                    delegate: Kirigami.Chip {
                        required property var modelData
                        required property int index
                        text: modelData.source || ("Source " + (index + 1))
                        closable: false
                        checkable: true
                        checked: index === card.current
                        onClicked: card.current = index
                    }
                }
            }
        }

        GridLayout {
            visible: card.hasFacts
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: card.wide && card.shown ? Kirigami.Units.gridUnit * 14 : -1
            Layout.fillWidth: !card.wide || !card.shown
            columns: 2
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: Kirigami.Units.smallSpacing
            Repeater {
                model: (card.facts || []).filter(f => !!f.value)
                delegate: Controls.Label {
                    required property var modelData
                    required property int index
                    Layout.row: index
                    Layout.column: 0
                    Layout.alignment: Qt.AlignTop
                    text: modelData.label
                    color: Kirigami.Theme.disabledTextColor
                }
            }
            Repeater {
                model: (card.facts || []).filter(f => !!f.value)
                delegate: Controls.Label {
                    required property var modelData
                    required property int index
                    Layout.row: index
                    Layout.column: 1
                    Layout.fillWidth: true
                    text: modelData.value
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
