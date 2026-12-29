import QtQuick
import Loom
import qs.DCommon.Common

// Roon's review / biography block as an M3 card: the text of the first editorial source (in the
// user's order) clamped to three lines with Read more, a facts column on the right, and when open,
// filter chips to switch to the other sources Roon has (Roon's "Read more" list).
Rectangle {
    id: root
    property var texts: []          // [{text, source, url, author}] ranked
    property var facts: []          // [{label, value}]
    property int current: 0
    property bool open: false
    // Roon's editorial markdown links its own artists by bare PerformerId ("[まふまふ](819294)");
    // only real web links go to the browser (a bare id handed to the desktop became a qrc: URL).
    signal openArtist(string key)
    signal openAlbum(string key)
    // Roon's text links are [[<id>|<name>]]; the id's low byte is its type, so the text's `mentions` (loomd reads the
    // same links) say which ids are albums. Everything else with a number is a performer.
    function follow(link) {
        if (/^\d+$/.test(link)) {
            const m = Array.prototype.slice.call((root.shown && root.shown.mentions) || []).find(x => String(x.key) === link);
            if (m && m.kind === "album") root.openAlbum(link);
            else root.openArtist(link);
        }
        else if (/^https?:\/\//i.test(link))
            Ui.openExternal(link);
        else if (/^\/\//.test(link))
            Ui.openExternal("https:" + link);
        else
            console.warn("EditorialCard: unhandled link", link);
    }
    function formatMarkdown(t) {
        // Headings stay (formatEditorialHtml keeps # lines as headings); Roon's [[id|name]] links become links.
        return Ui.formatEditorialHtml(String(t).replace(/\[\[(\d+)\|([^\]]+)\]\]/g, "[$2]($1)"), Style.primary);
    }
    readonly property var shown: texts.length ? texts[Math.min(current, texts.length - 1)] : null
    // Collapsed, Roon shows the article's first paragraph (never a heading or the start of a
    // second block), clamped; open shows the whole article.
    readonly property var blocks: shown ? String(shown.text || "").split(/\n\s*\n/).map(b => b.trim()).filter(b => b !== "") : []
    // A paragraph of only a picture (Wikipedia's lead image) is no lead: collapsed, pictures are left out.
    function withoutImages(t) { return String(t).replace(/!\[[^\]]*\]\([^)]*\)/g, "").replace(/^\s+/, ""); }
    readonly property string lead: blocks.find(b => !/^#/.test(b) && withoutImages(b).trim() !== "") || ""
    readonly property real clampHeight: body.font.pixelSize * 1.35 * 3 + 4
    readonly property bool clamped: !open && body.implicitHeight > clampHeight
    // "Read more" only when it shows something: more of the article, or other sources.
    readonly property bool hasMore: blocks.length > 1 || clamped || open || texts.length > 1
    onTextsChanged: { current = 0; open = false; }

    // Facts with no value aren't drawn, so a card of only empty facts is no card at all.
    readonly property bool hasFacts: facts.some(f => !!f.value)
    readonly property bool filled: !!shown || hasFacts   // a page with a `visible` of its own asks this too
    visible: filled
    height: row.height + Style.spacingL * 2
    radius: Style.cornerRadiusXL
    color: Style.hostChipSurface
    Behavior on height { NumberAnimation { duration: Style.expressiveDurations.expressiveDefaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveDefaultSpatial } }

    Row {
        id: row
        x: Style.spacingL; y: Style.spacingL
        width: parent.width - Style.spacingL * 2
        spacing: Style.spacingXL
        Column {
            id: textCol
            visible: !!root.shown
            width: parent.width - (factCol.visible ? factCol.width + parent.spacing : 0)
            spacing: Style.spacingS
            // A short text would leave the source line and Read more floating halfway up the facts: the gap goes above
            // them, so their middle lines up with the last fact's line.
            readonly property real gap: factCol.visible ? factCol.height - clipBox.height - srcRow.height - spacing
                                                         + (srcRow.height - Math.ceil(factLine.height)) / 2
                                                         - (sources.visible ? sources.height + spacing : 0) : 0
            FontMetrics { id: factLine; font.family: Style.fontFamily; font.pixelSize: Style.fontSizeSmall }
            // Markdown ignores maximumLineCount: clip the first paragraph to three lines with a fade.
            Item {
                id: clipBox
                width: parent.width
                height: root.open ? body.implicitHeight : Math.min(body.implicitHeight, root.clampHeight)
                clip: true
                LineText {
                    id: body
                    width: parent.width
                    // Collapsed, Roon shows the opening paragraph without pictures; open shows
                    // the whole article. Markdown links ignore linkColor and the palette (Qt's
                    // fixed blue, unreadable in dark): colour their text inline.
                    text: {
                        if (!root.shown)
                            return "";
                        const t = root.open ? root.shown.text : root.withoutImages(root.lead);
                        return root.formatMarkdown(t);
                    }
                    textFormat: Text.RichText
                    onLinkActivated: link => root.follow(link)
                    HoverHandler { cursorShape: body.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    font.pixelSize: Style.fontSizeLarge
                    lineHeight: 1.35
                }
                Rectangle {
                    visible: root.clamped
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 28
                    gradient: Gradient {
                        GradientStop { position: 0; color: Style.withAlpha(Style.hostChipSurface, 0) }
                        GradientStop { position: 1; color: Style.hostChipSurface }
                    }
                }
            }
            Item {
                visible: textCol.gap > textCol.spacing
                width: 1
                height: Math.max(0, textCol.gap - textCol.spacing)
            }
            Row {
                id: srcRow
                width: parent.width
                spacing: Style.spacingS
                LineText {
                    width: parent.width - (more.visible ? more.width + parent.spacing : 0)
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.shown ? "From " + root.shown.source + (root.shown.author ? " · " + root.shown.author : "") : ""
                    textFormat: Text.PlainText
                    color: Style.onSurfaceVariant
                    font.pixelSize: Style.fontSizeSmall
                }
                LoomButton {
                    id: more
                    visible: root.hasMore
                    variant: "text"
                    text: root.open ? "Show less" : "Read more"
                    iconName: root.open ? "expand_less" : "expand_more"
                    iconTrailing: true
                    buttonHeight: Style.buttonHeightXS
                    onClicked: root.open = !root.open
                }
            }
            // The other sources Roon has text from.
            Flow {
                id: sources
                visible: root.open && root.texts.length > 1
                width: parent.width
                spacing: Style.spacingXS
                Repeater {
                    model: root.texts
                    delegate: LoomChip {
                        required property var modelData
                        required property int index
                        text: modelData.source + (modelData.language ? " · " + modelData.language : "")
                        selected: index === root.current
                        onClicked: root.current = index
                    }
                }
            }
        }
        Column {
            id: factCol
            visible: root.hasFacts
            width: root.shown ? 220 : parent.width
            spacing: Style.spacingXS
            Repeater {
                model: root.facts
                delegate: Row {
                    required property var modelData
                    visible: !!modelData.value
                    spacing: Style.spacingM
                    LineText { width: 104; text: modelData.label; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.onSurfaceVariant }
                    LineText { width: factCol.width - 104 - Style.spacingM; text: modelData.value; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap }
                }
            }
        }
    }
}
