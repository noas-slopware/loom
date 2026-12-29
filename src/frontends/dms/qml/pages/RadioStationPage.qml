import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// Roon's Live Radio station page (component_internetradio_details, internetradiodetails.broo): the picture,
// the name (a long press copies it: "Copied to clipboard"), frequency and band, the location, "Explicit" and
// "Ad-free"; Add to library (when it isn't) and the station's ⋯ menu; its categories (each opens the category),
// "Website", "Keywords", "Description"; then "Streams": play, the format, the URL, "This stream is unavailable
// in your country", "Default stream" or "Make default". radioStationOpen {key} fills `radioStation`.
DFlickable {
    id: root
    property string key: ""
    signal openCategory(var row)
    signal toast(string text)
    readonly property var s: Roon.radioStation || ({})
    readonly property real margin: Style.spacingXL
    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true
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
        spacing: Style.spacingXL
        topPadding: Style.spacingM

        // Load failure: Roon's "Station unavailable" / "Station no longer exists" / "Error loading station".
        EmptyState { visible: root.failed; width: parent.width; icon: "radio"; text: root.err.title || ""; hint: root.err.text || "" }
        LoadingState { visible: !root.failed && (!!root.s.loading || root.s.key !== root.key); width: parent.width }

        // Header.
        Flow {
            visible: !root.failed && root.s.key === root.key && !root.s.loading
            width: parent.width
            spacing: Style.spacingXL
            CoverArt { width: Ui.compact ? parent.width : Ui.heroCover; height: width; imageKey: root.s.image || ""; radius: Style.cornerRadiusXL; placeholderIcon: "radio"; requestSize: 440 }
            Column {
                width: Ui.compact ? parent.width : parent.width - Ui.heroCover - Style.spacingXL
                spacing: Style.spacingS
                LineText {
                    id: nameText
                    width: parent.width
                    text: root.s.name || ""
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: Ui.titleSize
                    renderType: Text.QtRendering
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    // Roon: a long press on the name copies it.
                    TapHandler { onLongPressed: { clip.copy(root.s.name || ""); root.toast("Copied to clipboard"); } }
                }
                LineText { visible: text !== ""; width: parent.width; text: [root.s.frequencyBand || "", root.s.location || ""].filter(x => x).join(" · "); color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeLarge }
                Row {
                    spacing: Style.spacingS
                    Rectangle { visible: !!root.s.explicit; height: 24; width: ex.width + Style.spacingM * 2; radius: Style.cornerRadiusXS; color: Style.chipSurfaceNested; LineText { id: ex; anchors.centerIn: parent; text: "Explicit"; font.pixelSize: Style.fontSizeSmall } }
                    Rectangle { visible: !!root.s.adFree; height: 24; width: af.width + Style.spacingM * 2; radius: Style.cornerRadiusXS; color: Style.chipSurfaceNested; LineText { id: af; anchors.centerIn: parent; text: "Ad-free"; font.pixelSize: Style.fontSizeSmall } }
                }
                Row {
                    spacing: Style.spacingS
                    topPadding: Style.spacingS
                    LoomButton {
                        variant: "filled"
                        iconName: "play_arrow"
                        text: "Play"
                        enabled: (root.s.streams || []).some(x => x.available !== false)
                        onClicked: { const d = (root.s.streams || []).find(x => x.default && x.available !== false) || (root.s.streams || []).find(x => x.available !== false); if (d) Roon.muse("radioStreamPlay", { oid: String(d.oid) }); }
                    }
                    LoomButton { visible: !root.s.inLibrary; variant: "tonal"; iconName: "library_add"; text: "Add to library"; onClicked: Roon.muse("stationLibrary", { oid: String(root.s.oid), add: true }) }
                    LoomIconButton {
                        id: moreBtn
                        iconName: "more_horiz"
                        variant: "tonal"
                        tooltipText: "More"
                        onClicked: Ui.itemMenu("station", String(root.s.oid || ""), moreBtn, { context: "stationPage", title: root.s.name || "", subtitle: root.s.location || "", image: root.s.image || "", key: root.s.key || "" })
                    }
                }
            }
        }

        Flow {
            visible: !root.failed && (root.s.categories || []).length > 0
            width: parent.width
            spacing: Style.spacingS
            Repeater {
                model: root.s.categories || []
                delegate: LoomChip { required property var modelData; text: modelData.title || ""; onClicked: root.openCategory(modelData) }
            }
        }
        Column {
            visible: !root.failed && !!root.s.website
            width: parent.width
            spacing: Style.spacingXS
            LineText { text: "Website"; font.weight: Style.fontWeightMedium }
            LinkText { text: root.s.website || ""; color: Style.primary; onActivated: Ui.openExternal(root.s.website) }
        }
        Column {
            visible: !root.failed && (root.s.keywords || []).length > 0
            width: parent.width
            spacing: Style.spacingXS
            LineText { text: "Keywords"; font.weight: Style.fontWeightMedium }
            LineText { width: parent.width; text: (root.s.keywords || []).join(", "); color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        Column {
            visible: !root.failed && !!root.s.description
            width: parent.width
            spacing: Style.spacingXS
            LineText { text: "Description"; font.weight: Style.fontWeightMedium }
            LineText { width: parent.width; text: root.s.description || ""; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        Column {
            visible: !root.failed && (root.s.streams || []).length > 0
            width: parent.width
            spacing: 2
            LineText { text: "Streams"; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium; bottomPadding: Style.spacingS }
            Repeater {
                model: root.s.streams || []
                delegate: ListRow {
                    id: st
                    required property var modelData
                    required property int index
                    width: col.width
                    height: stCol.height + Style.spacingM * 2
                    first: index === 0
                    last: index === (root.s.streams || []).length - 1
                    interactive: false
                    LoomIconButton {
                        id: stPlay
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "play_arrow"
                        variant: "tonal"
                        enabled: st.modelData.available !== false
                        tooltipText: "Play"
                        onClicked: Roon.muse("radioStreamPlay", { oid: String(st.modelData.oid) })
                    }
                    Column {
                        id: stCol
                        anchors.left: stPlay.right; anchors.leftMargin: Style.spacingM
                        anchors.right: stDefault.left; anchors.rightMargin: Style.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: st.modelData.format || ""; font.weight: Style.fontWeightBold; color: Style.primary }
                        LineText { width: parent.width; text: st.modelData.url || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; elide: Text.ElideMiddle }
                        LineText { visible: st.modelData.available === false; width: parent.width; text: st.modelData.unavailableText || "This stream is unavailable in your country"; color: Style.error; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                    Item {
                        id: stDefault
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: st.modelData.default ? defText.width : makeDef.width
                        height: Style.buttonHeightXS
                        LineText { id: defText; visible: !!st.modelData.default; anchors.verticalCenter: parent.verticalCenter; text: "Default stream"; color: Style.onSurfaceVariant }
                        LoomButton { id: makeDef; visible: !st.modelData.default; variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Make default"; enabled: st.modelData.available !== false; onClicked: Roon.muse("radioStreamDefault", { oid: String(st.modelData.oid) }) }
                    }
                }
            }
        }
    }
}
