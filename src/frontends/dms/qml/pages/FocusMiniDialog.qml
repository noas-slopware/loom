import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Roon's small-screen Focus (dialog_albumbrowser_minifocus, dialog_artistbrowser_minifocus, dialog_composerbrowser_minifocus,
// dialog_trackfocus, dialog_workfocus): every column of the page's Focus in one dialog, as wrap panels of "name (count)"
// chips in Roon's order, with the Sort by dropdown and Create Smart Playlist where the page has them, and "Done". The
// Inspector column is a button that opens Roon's Inspector dialog (menu_focus_inspector: the counts, Exportable, Banned
// (in library), Identified, Corrupt, Duplicates, Available) with its own "Done". Same signals as AlbumFocusPanel.
LoomDialog {
    id: root
    property var columns: []
    property var applied: []
    property var modes: ({})
    property string page: "albums"
    property bool sortable: true
    property bool canSmart: false
    property var inspector: null          // the Inspector column while its dialog is open
    signal valueClicked(var column, var value)
    signal moreClicked(var column)
    signal modeChosen(string column, string mode)
    signal smartRequested

    heading: "Focus"
    dialogWidth: 560
    function isApplied(col, v) { return root.applied.some(f => f.column === col && f.id === v.id); }
    function modeOf(col) { return root.modes[col] || (col === "labels" ? "any" : "all"); }
    function hasMore(c) {
        return c.more !== "" || (c.id === "decade" && (c.years || []).length > 1) || (c.id === "samplerate" && !!c.bitrate && c.bitrate.max > 0);
    }

    Row {
        visible: root.sortable
        spacing: Style.spacingM
        LineText { anchors.verticalCenter: parent.verticalCenter; text: "Sort by"; color: Style.onSurfaceVariant }
        SortButton { page: root.page }
    }
    Repeater {
        model: root.columns
        delegate: Column {
            id: col
            required property var modelData
            readonly property bool isInspector: modelData.id === "inspector"
            width: parent.width
            spacing: Style.spacingS
            Row {
                spacing: Style.spacingS
                LineText {
                    text: col.modelData.title.toUpperCase()
                    font.pixelSize: Style.fontSizeSmall
                    font.weight: Style.fontWeightBold
                    font.letterSpacing: 0.8
                    color: Style.onSurfaceVariant
                    anchors.verticalCenter: parent.verticalCenter
                }
                // And / Or of dialog_minifocus_list.
                LoomChip {
                    visible: !!col.modelData.multi
                    text: root.modeOf(col.modelData.id) === "any" ? "Match any" : "Match all"
                    iconName: root.modeOf(col.modelData.id) === "any" ? "join_full" : "join_inner"
                    onClicked: root.modeChosen(col.modelData.id, root.modeOf(col.modelData.id) === "any" ? "all" : "any")
                }
            }
            LoomButton {
                visible: col.isInspector
                variant: "tonal"
                buttonHeight: Style.buttonHeightXS
                text: "Inspector"
                iconName: "tune"
                onClicked: root.inspector = col.modelData
            }
            Flow {
                visible: !col.isInspector
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: col.isInspector ? [] : col.modelData.values
                    delegate: LoomChip {
                        required property var modelData
                        selected: root.isApplied(col.modelData.id, modelData)
                        enabled: !modelData.disabled
                        text: modelData.text + (modelData.count >= 0 ? " (" + modelData.count + ")" : "")
                        onClicked: root.valueClicked(col.modelData, modelData)
                    }
                }
                LineText {
                    visible: (col.modelData.values || []).length === 0 && !!col.modelData.empty
                    text: col.modelData.empty || ""
                    color: Style.onSurfaceVariant
                }
            }
            LinkText {
                visible: !col.isInspector && root.hasMore(col.modelData)
                text: "View more"
                color: Style.primary
                onActivated: root.moreClicked(col.modelData)
            }
        }
    }
    buttons: [
        LoomButton { visible: root.canSmart && root.applied.length > 0; variant: "text"; iconName: "playlist_add"; text: "Create Smart Playlist"; onClicked: { root.close(); root.smartRequested(); } },
        LoomButton { text: "Done"; onClicked: root.close() }
    ]

    // Roon's Inspector dialog (menu_focus_inspector, focus_inspector_done).
    onInspectorChanged: if (inspector) inspectorDialog.get().open()
    Lazy {
        id: inspectorDialog
        LoomDialog {
            id: inspectorDialog
            parent: Overlay.overlay
            heading: "Inspector"
            dialogWidth: 420
            onClosed: root.inspector = null
            Flow {
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: root.inspector ? root.inspector.values : []
                    delegate: LoomChip {
                        required property var modelData
                        selected: root.inspector && root.isApplied(root.inspector.id, modelData)
                        enabled: !modelData.disabled
                        text: modelData.text + (modelData.kind === "range" ? "" : modelData.count >= 0 ? " (" + modelData.count + ")" : "")
                        onClicked: root.valueClicked(root.inspector, modelData)
                    }
                }
            }
            buttons: [ LoomButton { text: "Done"; onClicked: inspectorDialog.close() } ]
        }
    }
}
