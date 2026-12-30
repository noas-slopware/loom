import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Versions tab: a group per source ("In your library", TIDAL, Qobuz, KKBOX) with "Group all" on the library group; each
// version shows its name, track count, "Currently viewing", "Primary version", "Mixed track formats" or the formats,
// "Dynamic range", "Storage location" with the relative paths and "Add to library" for a streaming version; the row menu
// (library versions) makes a version primary or removes it from the group; a tap opens the version.
ColumnLayout {
    id: root
    property var versions: []
    property string oid                        // the open album
    property bool narrow: false
    property var selected: []                  // library versions ticked for "Group selected versions" (oids)

    spacing: Kirigami.Units.smallSpacing
    readonly property var groups: [
        { id: "library", label: "In your library", rows: versions.filter(v => !!v.library) },
        { id: "tidal", label: "TIDAL", rows: versions.filter(v => !v.library && v.onTidal) },
        { id: "qobuz", label: "Qobuz", rows: versions.filter(v => !v.library && !v.onTidal && v.onQobuz) },
        { id: "kkbox", label: "KKBOX", rows: versions.filter(v => !v.library && !v.onTidal && !v.onQobuz && v.onKkbox) }
    ].filter(g => g.rows.length > 0)

    Controls.Label {
        Layout.fillWidth: true
        text: "Groups multiple versions of the same album so they appear as a single cover. You can still open every version from here."
        wrapMode: Text.Wrap
        color: Kirigami.Theme.disabledTextColor
        font: Ui.smallFont
    }
    Controls.Button {
        visible: root.selected.length > 1
        icon.name: "merge"
        text: "Group selected versions"
        onClicked: { Roon.muse("versionsGroup", { oids: root.selected }); root.selected = []; }
    }
    // For the open album when it is one of the library's; the dialog lists the others.
    Controls.Button {
        readonly property var rows: root.versions.filter(v => !!v.library)
        visible: Roon.coreFeatures.copyAlbumEdits === true && rows.length > 1 && rows.some(v => !!v.current)
        icon.name: "edit-copy"
        text: "Copy edits to another version"
        onClicked: copyEdits.openFor(root.oid, rows)
    }
    CopyEditsDialog { id: copyEdits }
    Controls.Label {
        visible: root.versions.length === 0
        text: "No other versions."
        color: Kirigami.Theme.disabledTextColor
    }
    Repeater {
        model: root.groups
        delegate: ColumnLayout {
            id: group
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                ServiceMark { visible: group.modelData.id === "tidal"; size: Kirigami.Units.gridUnit }
                Kirigami.Heading { Layout.fillWidth: true; level: 3; text: group.modelData.label + " · " + group.modelData.rows.length; elide: Text.ElideRight }
                Controls.Button {
                    visible: group.modelData.id === "library" && group.modelData.rows.length > 1
                    flat: true
                    icon.name: "merge"
                    text: "Group all"
                    onClicked: Roon.muse("versionsGroup", { oids: group.modelData.rows.map(v => String(v.oid)).filter(o => o !== "" && o !== "undefined") })
                }
            }
            Repeater {
                model: group.modelData.rows
                delegate: Controls.ItemDelegate {
                    id: ver
                    required property var modelData
                    Layout.fillWidth: true
                    highlighted: !!modelData.current
                    onClicked: if (!modelData.current) Router.go("album", modelData.key)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Controls.CheckBox {
                            visible: !!ver.modelData.library && !!ver.modelData.oid
                            checked: root.selected.indexOf(String(ver.modelData.oid)) >= 0
                            onToggled: {
                                const o = String(ver.modelData.oid), l = root.selected.filter(x => x !== o);
                                root.selected = checked ? l.concat([o]) : l;
                            }
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: "Select to group"
                        }
                        CoverImage {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 3
                            Layout.preferredHeight: Kirigami.Units.gridUnit * 3
                            imageKey: ver.modelData.image || ""
                            requestSize: 120
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: ver.modelData.version || ver.modelData.title || ""; elide: Text.ElideRight }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: [ver.modelData.tracksText, ver.modelData.formatText || ver.modelData.format].filter(s => !!s).join(" · ")
                                elide: Text.ElideRight
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: !!ver.modelData.dynamicRange
                                text: "Dynamic range " + ver.modelData.dynamicRange
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: (ver.modelData.storageLocations || []).length > 0
                                text: "Storage location " + (ver.modelData.storageLocations || []).join(", ")
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                                elide: Text.ElideRight
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                        }
                        ColumnLayout {
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 0
                            Controls.Label {
                                Layout.alignment: Qt.AlignRight
                                visible: !!ver.modelData.current
                                text: "Currently viewing"
                                color: Kirigami.Theme.negativeTextColor
                                font: Ui.smallFont
                            }
                            Controls.Label {
                                Layout.alignment: Qt.AlignRight
                                visible: !!ver.modelData.primary && !ver.modelData.isDuplicate
                                text: "Primary version"
                                color: Kirigami.Theme.positiveTextColor
                                font: Ui.smallFont
                            }
                        }
                        Controls.Button {
                            visible: !!ver.modelData.canAddToLibrary
                            text: "Add to library"
                            icon.name: "list-add"
                            onClicked: Roon.muse("itemAction", { kind: "album", oid: String(ver.modelData.oid), action: "addLibrary" })
                        }
                        Controls.ToolButton {
                            id: verMore
                            visible: !!ver.modelData.library && !!ver.modelData.grouped && !!ver.modelData.oid
                            icon.name: "overflow-menu"
                            text: "More"
                            display: Controls.AbstractButton.IconOnly
                            onClicked: verMenu.popup(verMore, verMore.width - verMenu.width, verMore.height)
                            SheetMenu {
                                id: verMenu
                                Controls.MenuItem {
                                    text: "Make primary"
                                    icon.name: "starred-symbolic"
                                    enabled: !ver.modelData.primary
                                    onTriggered: Roon.muse("versionsMakePrimary", { oid: ver.modelData.oid })
                                }
                                Controls.MenuItem {
                                    text: "Remove from group"
                                    icon.name: "list-remove"
                                    onTriggered: Roon.muse("versionsRemove", { oid: ver.modelData.oid })
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
