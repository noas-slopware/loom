import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// Lyrics, credits or file info ("View file info…" / "View TIDAL info…") of one track, in an M3
// modal side sheet (max 400 wide).
LoomPopup {
    id: root
    modal: true
    placesItself: true
    margins: 0
    surfaceRadius: Style.cornerRadiusL
    rightRadius: 0
    readonly property var s: Roon.trackSheet
    signal openArtist(string key)
    // Roon's lyrics text size and the credits' "Sort by" (Name / Role).
    property string lyricsSize: "normal"
    property string creditSort: "name"
    readonly property var file: s.file || ({})
    ClipboardHelper { id: sheetClip }
    // The credits by section (Composers and performers, Production; by Role: Credits and Release information).
    readonly property var creditSections: {
        const rows = Array.prototype.slice.call(s.credits || []);
        if (creditSort === "role") {
            rows.sort((a, b) => String(a.role || "").localeCompare(String(b.role || "")));
            return [{ title: "Credits", rows: rows }];
        }
        rows.sort((a, b) => String(a.name || "").localeCompare(String(b.name || "")));
        const out = [];
        for (const t of ["Composers and performers", "Production"]) {
            const r = rows.filter(c => (c.section || "Composers and performers") === t);
            if (r.length) out.push({ title: t, rows: r });
        }
        return out;
    }
    onClosed: if (Roon.trackSheet && Roon.trackSheet.kind) Roon.setTrackSheet({})
    x: parent ? parent.width - width : 0
    y: 0
    width: parent ? Math.min(400, parent.width) : 400
    height: parent ? parent.height : 0
    padding: Style.spacingXL
    enter: Transition { NumberAnimation { property: "x"; from: root.parent.width; to: root.parent.width - root.width; duration: Style.expressiveDurations.expressiveDefaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveDefaultSpatial } }
    exit: Transition { NumberAnimation { property: "x"; to: root.parent.width; duration: Style.expressiveDurations.expressiveFastEffects } }

    contentItem: DFlickable {
        id: flick
        clip: true
        contentHeight: body.height
        // The bar sits in the sheet's right padding, never over the text.
        Column {
            id: body
            width: parent.width
            spacing: Style.spacingL
            // Title beside the close button: the button lines up with the title's first line.
            Item {
                width: parent.width
                height: Math.max(closeButton.height, sheetTitle.height)
                LineText {
                    id: sheetTitle
                    width: parent.width - closeButton.width - Style.spacingS
                    topPadding: Math.max(0, (closeButton.height - titleMetrics.height) / 2)
                    text: (root.s.kind === "credits" ? "Track credits for " : root.s.kind === "info" ? (root.s.heading || "File info") + " · " : "Lyrics · ") + (root.s.title || "")
                    font.pixelSize: Style.fontSizeXLarge
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    verticalAlignment: Text.AlignTop
                    FontMetrics { id: titleMetrics; font: sheetTitle.font }
                }
                LoomIconButton { id: closeButton; anchors.right: parent.right; anchors.top: parent.top; iconName: "close"; tooltipText: "Close"; onClicked: root.close() }
            }
            ChoiceField {
                visible: root.s.kind === "lyrics"
                fieldWidth: 200
                value: root.lyricsSize
                options: [{ value: "normal", label: "Normal text size" }, { value: "medium", label: "Large text size" }, { value: "big", label: "Extra-large text size" }]
                onChoose: v => root.lyricsSize = v
            }
            LineText {
                width: parent.width
                visible: root.s.kind === "lyrics"
                text: root.s.text || ""
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: root.lyricsSize === "big" ? Style.fontSizeXXLarge : root.lyricsSize === "medium" ? Style.fontSizeXLarge : Style.fontSizeLarge
                lineHeight: 1.3
            }
            LineText {
                width: parent.width
                visible: root.s.kind === "lyrics" && !!(root.s.byline || root.s.footer)
                text: root.s.byline || ("Lyrics by " + (root.s.footer || ""))
                color: Style.onSurfaceVariant
            }
            LineText { visible: root.s.kind === "lyrics" && !!root.s.licensedBy; text: root.s.licensedBy || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            LinkText { visible: root.s.kind === "lyrics" && !!root.s.licensedBy; text: root.s.licenseUrl || "http://www.lyricfind.com"; color: Style.primary; font.pixelSize: Style.fontSizeSmall; onActivated: Ui.openWeb(root.s.licenseUrl || "http://www.lyricfind.com") }
            // File info: Roon's label / value pairs, each value selectable (paths get copied).
            Column {
                width: parent.width
                spacing: Style.spacingM
                visible: root.s.kind === "info"
                // Several tracks (the selection's file info): one group per track, as Roon's dialog lists them.
                Repeater {
                    model: root.s.kind === "info" && (root.s.items || []).length > 1 ? root.s.items : []
                    delegate: Column {
                        id: grp
                        required property var modelData
                        width: parent.width
                        spacing: Style.spacingS
                        LineText { width: parent.width; text: grp.modelData.title; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
                        Repeater {
                            model: grp.modelData.rows
                            delegate: Column {
                                required property var modelData
                                width: parent.width
                                spacing: 2
                                LineText { text: modelData.label; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                                TextEdit {
                                    width: parent.width
                                    text: modelData.value
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: TextEdit.WrapAnywhere
                                    color: Style.onSurface
                                    selectionColor: Style.withAlpha(Style.primary, 0.3)
                                    font.family: Style.fontFamily
                                    font.pixelSize: Style.fontSizeMedium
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
                        LineText { text: modelData.label; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                        TextEdit {
                            width: parent.width
                            text: modelData.value
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.WrapAnywhere
                            color: Style.onSurface
                            selectionColor: Style.withAlpha(Style.primary, 0.3)
                            font.family: Style.fontFamily
                            font.pixelSize: Style.fontSizeLarge
                        }
                    }
                }
                // Roon's file actions: copy the path, open its folder, the file's tags.
                Flow {
                    width: parent.width
                    spacing: Style.spacingS
                    visible: !!root.file.path || (root.file.fileTags || []).length > 0
                    LoomButton { visible: !!root.file.path; variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: "content_copy"; text: "Copy file path to clipboard"; onClicked: { sheetClip.copy(root.file.localPath || root.file.path); Roon.message("Copied to clipboard"); } }
                    LoomButton { visible: !!root.file.directory; variant: "text"; buttonHeight: Style.buttonHeightXS; iconName: "folder_open"; text: "Open file location"; onClicked: Ui.openWeb("file://" + root.file.directory) }
                    LoomButton { visible: (root.file.fileTags || []).length > 0; variant: "text"; buttonHeight: Style.buttonHeightXS; iconName: "sell"; text: "File tags"; onClicked: fileTags.get().open() }
                }
                LoomButton {
                    visible: !!root.s.url
                    variant: "tonal"
                    iconName: "open_in_new"
                    text: "View on " + (root.s.service || "the service")
                    onClicked: {
                        // Screenshot / mock runs must not start a browser.
                        if (Roon.mock || Qt.application.arguments.indexOf("--dry-run") >= 0) console.log("loom: would open " + root.s.url);
                        else Ui.openExternal(root.s.url);
                    }
                }
            }
            Column {
                width: parent.width
                spacing: 2
                visible: root.s.kind === "credits"
                // "on <album>" and "by <main performers>", then Sort by.
                LinkText { visible: !!root.s.albumTitle; text: "on " + (root.s.albumTitle || ""); color: Style.primary; linkEnabled: !!root.s.albumKey; onActivated: { root.close(); Window.window.openAlbum(root.s.albumKey); } }
                CreditLine { width: parent.width; visible: (root.s.mainPerformers || []).length > 0; label: "by"; people: root.s.mainPerformers || []; onOpenArtist: key => { root.close(); root.openArtist(key); } }
                Row {
                    spacing: Style.spacingS
                    topPadding: Style.spacingS
                    bottomPadding: Style.spacingS
                    LineText { text: "Sort by"; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                    ChoiceField { fieldWidth: 140; value: root.creditSort; options: [{ value: "name", label: "Name" }, { value: "role", label: "Role" }]; onChoose: v => root.creditSort = v }
                }
                Repeater {
                    model: root.s.kind === "credits" ? root.creditSections : []
                    delegate: Column {
                        required property var modelData
                        width: parent.width
                        spacing: 2
                        LineText { text: modelData.title; color: Style.primary; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
                        Repeater {
                            model: modelData.rows
                            delegate: ListRow {
                                required property var modelData
                                width: parent.width
                                height: 56
                                menuKind: modelData.oid ? "artist" : ""
                                menuOid: modelData.oid ? String(modelData.oid) : ""
                                onClicked: { root.close(); root.openArtist(modelData.key); }
                                Column {
                                    width: parent.width
                                    anchors.verticalCenter: parent.verticalCenter
                                    LineText { width: parent.width; text: modelData.name; font.pixelSize: Style.fontSizeLarge }
                                    LineText { width: parent.width; text: modelData.role; color: Style.onSurfaceVariant; visible: text !== "" }
                                }
                            }
                        }
                    }
                }
                // "Release information": a Label row opens the album browser on that label.
                LineText { visible: (root.s.releaseInformation || []).length > 0; text: "Release information"; color: Style.primary; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
                Repeater {
                    model: root.s.kind === "credits" ? root.s.releaseInformation || [] : []
                    delegate: Row {
                        required property var modelData
                        width: parent.width
                        spacing: Style.spacingM
                        LineText { width: 110; text: modelData.role || ""; color: Style.onSurfaceVariant }
                        LinkText {
                            text: modelData.name || ""
                            linkEnabled: !!modelData.label
                            color: modelData.label ? Style.primary : Style.onSurface
                            onActivated: { root.close(); Window.window.openLabel(modelData.label === true ? modelData.name : (modelData.label || modelData.name)); }
                        }
                    }
                }
                Repeater {
                    id: people
                    model: []
                    // Rows one tone above the sheet so the segments show; long names and roles elide.
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: 60
                        first: index === 0
                        last: index === people.count - 1
                        menuKind: modelData.oid ? "artist" : ""
                        menuOid: modelData.oid ? String(modelData.oid) : ""
                        menuHint: ({ title: modelData.name || "", round: true })
                        onClicked: { root.close(); root.openArtist(modelData.key); }
                        Column {
                            width: parent.width
                            anchors.verticalCenter: parent.verticalCenter
                            LineText { width: parent.width; text: modelData.name; font.pixelSize: Style.fontSizeLarge }
                            LineText { width: parent.width; text: modelData.role; color: Style.onSurfaceVariant; visible: text !== "" }
                        }
                    }
                }
            }
        }
    }
    // Roon's "File tags" (dialog_file_tags): the file's own tags.
    Lazy {
        id: fileTags
        LoomDialog {
            id: fileTags
            heading: "File tags"
            dialogWidth: 440
            Repeater {
                model: root.file.fileTags || []
                delegate: Row {
                    required property var modelData
                    width: parent.width
                    spacing: Style.spacingM
                    LineText { width: 140; text: modelData.key || ""; color: Style.onSurfaceVariant }
                    LineText { width: parent.width - 140 - Style.spacingM; text: modelData.value || ""; wrapMode: Text.WrapAnywhere }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: fileTags.close() } ]
        }
    }
}
