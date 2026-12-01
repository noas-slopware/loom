import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Credits tab: the filter input "Credits & roles", the sections "Credits", "Composers and performers" and
// "Production" (tiles with name and role; each collapses to one row of columns with "Show more" / "Show less"), a tile opens
// the credited-on listing, its "N tracks" link narrows the Tracks tab to the person, and "Release information" with the
// rows "Country", "Product", "Catalog" and the label (a click opens the album browser filtered to that label, DT-28).
ColumnLayout {
    id: root
    property var album: ({})
    property var openedSections: ({})
    signal openPerson(var person)
    signal showTracks(var person)
    signal openLabel(string name)

    readonly property var credited: album.credited || []
    property string filter: ""
    readonly property var matching: credited.filter(p => filter.trim() === "" || ((p.name || "") + " " + (p.role || "")).toLowerCase().indexOf(filter.trim().toLowerCase()) >= 0)
    readonly property var sections: [
        { id: "credits", title: "Credits", people: matching.filter(p => (Number(p.rank) || 0) <= 1) },
        { id: "composers", title: "Composers and performers", people: matching.filter(p => (Number(p.rank) || 0) >= 2 && (Number(p.rank) || 0) <= 4) },
        { id: "production", title: "Production", people: matching.filter(p => (Number(p.rank) || 0) >= 5) }
    ].filter(s => s.people.length > 0)
    readonly property var release: [
        { role: "Country", name: album.country || "" },
        { role: "Product", name: album.productCode || "" },
        { role: "Catalog", name: album.catalogNumber || "" }
    ].filter(r => r.name !== "")
    readonly property var labels: album.labels || []

    spacing: Kirigami.Units.largeSpacing

    Kirigami.SearchField {
        Layout.fillWidth: true
        Layout.maximumWidth: Kirigami.Units.gridUnit * 22
        placeholderText: "Credits & roles"
        text: root.filter
        onTextEdited: root.filter = text
    }
    Repeater {
        model: root.sections
        delegate: ColumnLayout {
            id: sec
            required property var modelData
            readonly property bool open: !!root.openedSections[modelData.id]
            readonly property int columns: Math.max(2, Math.floor((width + flow.spacing) / (Kirigami.Units.gridUnit * 9 + flow.spacing)))
            readonly property real tile: Math.floor((width - flow.spacing * (columns - 1)) / columns)
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            RowLayout {
                Layout.fillWidth: true
                Kirigami.Heading { Layout.fillWidth: true; level: 3; text: sec.modelData.title }
                Controls.Button {
                    visible: sec.modelData.people.length > sec.columns
                    flat: true
                    text: sec.open ? "Show less" : "Show more"
                    onClicked: { const o = Object.assign({}, root.openedSections); o[sec.modelData.id] = !sec.open; root.openedSections = o; }
                }
            }
            Flow {
                id: flow
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Repeater {
                    model: sec.open ? sec.modelData.people : sec.modelData.people.slice(0, sec.columns)
                    delegate: Controls.ItemDelegate {
                        id: person
                        required property var modelData
                        width: sec.tile
                        padding: Kirigami.Units.smallSpacing
                        onPressed: creditMenu.consumed = false
                        onClicked: if (!creditMenu.consumed) root.openPerson(modelData)
                        // Right click / long press: the person's menu (credited tiles carry the PerformerLite oid).
                        ContextTrigger {
                            id: creditMenu
                            menuKind: "artist"
                            menuOid: person.modelData.oid || ""
                            menuHint: ({ title: person.modelData.name || "", image: person.modelData.image || "" })
                        }
                        contentItem: ColumnLayout {
                            spacing: Kirigami.Units.smallSpacing
                            PersonAvatar {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.preferredWidth: Math.min(person.width - Kirigami.Units.largeSpacing * 2, Kirigami.Units.gridUnit * 8)
                                Layout.preferredHeight: Layout.preferredWidth
                                name: person.modelData.name || ""
                                imageKey: person.modelData.image || ""
                                requestSize: 300
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: person.modelData.name || ""
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                font.weight: Font.DemiBold
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                Layout.preferredHeight: roleMetrics.height * 2
                                text: person.modelData.role || ""
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignTop
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                                FontMetrics { id: roleMetrics; font: Ui.smallFont }
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: Ui.plural(person.modelData.trackCount || 0, "track")
                                horizontalAlignment: Text.AlignHCenter
                                color: Kirigami.Theme.linkColor
                                font.underline: trackLink.containsMouse
                                MouseArea {
                                    id: trackLink
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.showTracks(person.modelData)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Controls.Label {
        visible: root.credited.length > 0 && root.sections.length === 0
        text: "No credits match that."
        color: Kirigami.Theme.disabledTextColor
    }

    // "Release information": the album's country, product code, catalog number and labels.
    ColumnLayout {
        visible: root.release.length + root.labels.length > 0 && root.filter.trim() === ""
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading { level: 3; text: "Release information" }
        GridLayout {
            columns: 2
            columnSpacing: Kirigami.Units.gridUnit
            rowSpacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.release
                delegate: Item {
                    required property var modelData
                    Layout.columnSpan: 2
                    implicitHeight: rr.implicitHeight
                    implicitWidth: rr.implicitWidth
                    RowLayout {
                        id: rr
                        spacing: Kirigami.Units.gridUnit
                        Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 8; text: modelData.role; color: Kirigami.Theme.disabledTextColor }
                        Controls.Label { text: modelData.name }
                    }
                }
            }
            Repeater {
                model: root.labels
                delegate: Item {
                    required property string modelData
                    Layout.columnSpan: 2
                    implicitHeight: lr.implicitHeight
                    implicitWidth: lr.implicitWidth
                    RowLayout {
                        id: lr
                        spacing: Kirigami.Units.gridUnit
                        Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 8; text: "Label"; color: Kirigami.Theme.disabledTextColor }
                        Controls.Label {
                            text: modelData
                            color: Kirigami.Theme.linkColor
                            font.underline: lh.hovered
                            HoverHandler { id: lh; cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: root.openLabel(modelData) }
                            Accessible.role: Accessible.Link
                        }
                    }
                }
            }
        }
    }
    EmptyState {
        Layout.fillWidth: true
        visible: root.credited.length === 0
        iconName: "group"
        text: album.credited === undefined ? "Loading the credits…" : "Roon has no credits for this album."
    }
}
