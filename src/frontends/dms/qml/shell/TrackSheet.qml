import QtQuick
import QtQuick.Controls.Basic
import Loom

// Lyrics, credits or file info ("View file info…" / "View TIDAL info…") of one track, in an M3
// modal side sheet (max 400 wide).
Popup {
    id: root
    focus: true
    readonly property var s: Roon.trackSheet
    signal openArtist(string key)
    modal: true
    dim: true
    x: parent.width - width
    y: 0
    width: Math.min(400, parent.width)
    height: parent.height
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerLow; topLeftRadius: Theme.radius("l"); bottomLeftRadius: Theme.radius("l") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    enter: Transition { NumberAnimation { property: "x"; from: root.parent.width; to: root.parent.width - root.width; duration: Ui.defaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultSpatial } }
    exit: Transition { NumberAnimation { property: "x"; to: root.parent.width; duration: Ui.fastEffects } }

    contentItem: Flickable {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        id: flick
        clip: true
        contentHeight: body.height
        boundsBehavior: Flickable.StopAtBounds
        // The bar sits in the sheet's right padding, never over the text.
        ScrollBar.vertical: ScrollBar { parent: root.contentItem.parent; x: root.width - width - Ui.spacingXS; y: root.topPadding; height: root.availableHeight }
        SmoothWheel {}
        Column {
            id: body
            width: parent.width
            spacing: Ui.spacingL
            // Title beside the close button: the button lines up with the title's first line.
            Item {
                width: parent.width
                height: Math.max(closeButton.height, sheetTitle.height)
                StyledText {
                    id: sheetTitle
                    width: parent.width - closeButton.width - Ui.spacingS
                    topPadding: Math.max(0, (closeButton.height - titleMetrics.height) / 2)
                    text: (root.s.kind === "credits" ? "Credits · " : root.s.kind === "info" ? (root.s.heading || "File info") + " · " : "Lyrics · ") + (root.s.title || "")
                    font.pixelSize: Ui.fontSizeXLarge
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    verticalAlignment: Text.AlignTop
                    FontMetrics { id: titleMetrics; font: sheetTitle.font }
                }
                DIconButton { id: closeButton; anchors.right: parent.right; anchors.top: parent.top; icon: "close"; tooltip: "Close"; onClicked: root.close() }
            }
            StyledText {
                width: parent.width
                visible: root.s.kind === "lyrics"
                text: root.s.text || ""
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Ui.fontSizeLarge
                lineHeight: 1.3
            }
            StyledText {
                width: parent.width
                visible: root.s.kind === "lyrics" && !!root.s.footer
                text: "Lyrics by " + (root.s.footer || "")
                color: Theme.onSurfaceVariant
            }
            // File info: Roon's label / value pairs, each value selectable (paths get copied).
            Column {
                width: parent.width
                spacing: Ui.spacingM
                visible: root.s.kind === "info"
                // Several tracks (the selection's file info): one group per track, as Roon's dialog lists them.
                Repeater {
                    model: root.s.kind === "info" && (root.s.items || []).length > 1 ? root.s.items : []
                    delegate: Column {
                        id: grp
                        required property var modelData
                        width: parent.width
                        spacing: Ui.spacingS
                        StyledText { width: parent.width; text: grp.modelData.title; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                        Repeater {
                            model: grp.modelData.rows
                            delegate: Column {
                                required property var modelData
                                width: parent.width
                                spacing: 2
                                StyledText { text: modelData.label; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                                TextEdit {
                                    width: parent.width
                                    text: modelData.value
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: TextEdit.WrapAnywhere
                                    color: Theme.onSurface
                                    selectionColor: Theme.withAlpha(Theme.primary, 0.3)
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Ui.fontSizeMedium
                                }
                            }
                        }
                    }
                }
                Repeater {
                    model: root.s.kind === "info" && (root.s.items || []).length <= 1 ? root.s.rows : []
                    delegate: Column {
                        required property var modelData
                        width: parent.width
                        spacing: 2
                        StyledText { text: modelData.label; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        TextEdit {
                            width: parent.width
                            text: modelData.value
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.WrapAnywhere
                            color: Theme.onSurface
                            selectionColor: Theme.withAlpha(Theme.primary, 0.3)
                            font.family: Theme.fontFamily
                            font.pixelSize: Ui.fontSizeLarge
                        }
                    }
                }
                DButton {
                    visible: !!root.s.url
                    variant: "tonal"
                    iconName: "open_in_new"
                    text: "View on " + (root.s.service || "the service")
                    onClicked: {
                        // Screenshot / mock runs must not start a browser.
                        if (Roon.mock || Qt.application.arguments.indexOf("--dry-run") >= 0) console.log("loom: would open " + root.s.url);
                        else Qt.openUrlExternally(root.s.url);
                    }
                }
            }
            Column {
                width: parent.width
                spacing: 2
                visible: root.s.kind === "credits"
                Repeater {
                    id: people
                    model: root.s.kind === "credits" ? root.s.credits : []
                    // Rows one tone above the sheet so the segments show; long names and roles elide.
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: 60
                        first: index === 0
                        last: index === people.count - 1
                        restColor: Theme.surfaceContainerHigh
                        menuKind: modelData.oid ? "artist" : ""
                        menuOid: modelData.oid ? String(modelData.oid) : ""
                        menuHint: ({ title: modelData.name || "", round: true })
                        onClicked: { root.close(); root.openArtist(modelData.key); }
                        Column {
                            width: parent.width
                            anchors.verticalCenter: parent.verticalCenter
                            StyledText { width: parent.width; text: modelData.name; font.pixelSize: Ui.fontSizeLarge }
                            StyledText { width: parent.width; text: modelData.role; color: Theme.onSurfaceVariant; visible: text !== "" }
                        }
                    }
                }
            }
        }
    }
}
