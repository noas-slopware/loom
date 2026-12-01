import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Live Radio station page (component_internetradio_details, internetradiodetails.broo): the picture,
// the name (a long press copies it: "Copied to clipboard"), frequency and band, the location, "Explicit" and
// "Ad-free"; Add to library (when it isn't) and the station's ⋯ menu; its categories (each opens the category),
// "Website", "Keywords", "Description"; then "Streams": play, the format, the URL, "This stream is unavailable
// in your country", "Default stream" or "Make default". radioStationOpen {key} fills `radioStation`.
Flickable {
    id: root
    property string key: ""
    signal openCategory(var row)
    signal toast(string text)
    readonly property var s: Roon.radioStation || ({})
    readonly property real margin: Ui.spacingXL
    contentHeight: col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}
    onKeyChanged: if (key) Roon.muse("radioStationOpen", { key: key })
    Component.onCompleted: if (key) Roon.muse("radioStationOpen", { key: key })
    Component.onDestruction: Roon.muse("radioStationClose", {})
    ClipboardHelper { id: clip }
    readonly property bool failed: !!s.failed && s.key === key
    readonly property var err: s.error || ({})

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Ui.spacingXL
        topPadding: Ui.spacingM

        // Load failure: Roon's "Station unavailable" / "Station no longer exists" / "Error loading station".
        Column {
            visible: root.failed
            width: parent.width
            spacing: Ui.spacingS
            DIcon { name: "radio"; size: Ui.iconSizeLarge; color: Theme.onSurfaceVariant }
            StyledText { text: root.err.title || ""; font.pixelSize: Ui.fontSizeXXLarge }
            StyledText { visible: !!root.err.text; text: root.err.text || ""; color: Theme.onSurfaceVariant }
        }
        BusyIndicator { visible: !root.failed && (!!root.s.loading || root.s.key !== root.key); running: visible }

        // Header.
        Flow {
            visible: !root.failed && root.s.key === root.key && !root.s.loading
            width: parent.width
            spacing: Ui.spacingXL
            CoverArt { width: Ui.compact ? parent.width : 220; height: width; imageKey: root.s.image || ""; radius: Theme.radius("xl"); placeholderIcon: "radio"; requestSize: 440 }
            Column {
                width: Ui.compact ? parent.width : parent.width - 220 - Ui.spacingXL
                spacing: Ui.spacingS
                StyledText {
                    id: nameText
                    width: parent.width
                    text: root.s.name || ""
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: Ui.compact ? Ui.fontSizeXXLarge : Ui.fontSizeDisplay
                    renderType: Text.QtRendering
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    // Roon: a long press on the name copies it.
                    TapHandler { onLongPressed: { clip.copy(root.s.name || ""); root.toast("Copied to clipboard"); } }
                }
                StyledText { visible: text !== ""; width: parent.width; text: [root.s.frequencyBand || "", root.s.location || ""].filter(x => x).join(" · "); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeLarge }
                Row {
                    spacing: Ui.spacingS
                    Rectangle { visible: !!root.s.explicit; height: 24; width: ex.width + Ui.spacingM * 2; radius: Theme.radius("xs"); color: Theme.surfaceContainerHighest; StyledText { id: ex; anchors.centerIn: parent; text: "Explicit"; font.pixelSize: Ui.fontSizeSmall } }
                    Rectangle { visible: !!root.s.adFree; height: 24; width: af.width + Ui.spacingM * 2; radius: Theme.radius("xs"); color: Theme.surfaceContainerHighest; StyledText { id: af; anchors.centerIn: parent; text: "Ad-free"; font.pixelSize: Ui.fontSizeSmall } }
                }
                Row {
                    spacing: Ui.spacingS
                    topPadding: Ui.spacingS
                    DButton {
                        variant: "filled"
                        iconName: "play_arrow"
                        text: "Play"
                        enabled: (root.s.streams || []).some(x => x.available !== false)
                        onClicked: { const d = (root.s.streams || []).find(x => x.default && x.available !== false) || (root.s.streams || []).find(x => x.available !== false); if (d) Roon.muse("radioStreamPlay", { oid: String(d.oid) }); }
                    }
                    DButton { visible: !root.s.inLibrary; variant: "tonal"; iconName: "library_add"; text: "Add to library"; onClicked: Roon.muse("stationLibrary", { oid: String(root.s.oid), add: true }) }
                    DIconButton {
                        id: moreBtn
                        icon: "more_horiz"
                        variant: "tonal"
                        tooltip: "More"
                        onClicked: Ui.itemMenu("station", String(root.s.oid || ""), moreBtn, { context: "stationPage", title: root.s.name || "", subtitle: root.s.location || "", image: root.s.image || "", key: root.s.key || "" })
                    }
                }
            }
        }

        Flow {
            visible: !root.failed && (root.s.categories || []).length > 0
            width: parent.width
            spacing: Ui.spacingS
            Repeater {
                model: root.s.categories || []
                delegate: DChip { required property var modelData; text: modelData.title || ""; onClicked: root.openCategory(modelData) }
            }
        }
        Column {
            visible: !root.failed && !!root.s.website
            width: parent.width
            spacing: Ui.spacingXS
            StyledText { text: "Website"; font.weight: Ui.fontWeightMedium }
            LinkText { text: root.s.website || ""; color: Theme.primary; onActivated: Ui.openExternal(root.s.website) }
        }
        Column {
            visible: !root.failed && (root.s.keywords || []).length > 0
            width: parent.width
            spacing: Ui.spacingXS
            StyledText { text: "Keywords"; font.weight: Ui.fontWeightMedium }
            StyledText { width: parent.width; text: (root.s.keywords || []).join(", "); color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        Column {
            visible: !root.failed && !!root.s.description
            width: parent.width
            spacing: Ui.spacingXS
            StyledText { text: "Description"; font.weight: Ui.fontWeightMedium }
            StyledText { width: parent.width; text: root.s.description || ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        Column {
            visible: !root.failed && (root.s.streams || []).length > 0
            width: parent.width
            spacing: 2
            StyledText { text: "Streams"; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium; bottomPadding: Ui.spacingS }
            Repeater {
                model: root.s.streams || []
                delegate: ListRow {
                    id: st
                    required property var modelData
                    required property int index
                    width: col.width
                    height: stCol.height + Ui.spacingM * 2
                    first: index === 0
                    last: index === (root.s.streams || []).length - 1
                    interactive: false
                    DIconButton {
                        id: stPlay
                        anchors.verticalCenter: parent.verticalCenter
                        icon: "play_arrow"
                        variant: "tonal"
                        enabled: st.modelData.available !== false
                        tooltip: "Play"
                        onClicked: Roon.muse("radioStreamPlay", { oid: String(st.modelData.oid) })
                    }
                    Column {
                        id: stCol
                        anchors.left: stPlay.right; anchors.leftMargin: Ui.spacingM
                        anchors.right: stDefault.left; anchors.rightMargin: Ui.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText { width: parent.width; text: st.modelData.format || ""; font.weight: Ui.fontWeightBold; color: Theme.primary }
                        StyledText { width: parent.width; text: st.modelData.url || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; elide: Text.ElideMiddle }
                        StyledText { visible: st.modelData.available === false; width: parent.width; text: st.modelData.unavailableText || "This stream is unavailable in your country"; color: Theme.error; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                    Item {
                        id: stDefault
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: st.modelData.default ? defText.width : makeDef.width
                        height: Ui.buttonHeightXS
                        StyledText { id: defText; visible: !!st.modelData.default; anchors.verticalCenter: parent.verticalCenter; text: "Default stream"; color: Theme.onSurfaceVariant }
                        DButton { id: makeDef; visible: !st.modelData.default; variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Make default"; enabled: st.modelData.available !== false; onClicked: Roon.muse("radioStreamDefault", { oid: String(st.modelData.oid) }) }
                    }
                }
            }
        }
    }
}
