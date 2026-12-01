import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Credits page: "Track credits", then the sections "Release information" (label, country, product code,
// catalog number), "Composers and performers" and "Production", each row a role (right aligned) and a name that
// opens the artist. Roon.nowPlayingFile carries `credits` [{key, oid, name, role, section}] and
// `releaseInformation` [{label, value}]; until it lands (or when the Core has none) the plain credit groups of
// the track ("Performed by", "Composed by", ...) stand in under "Credits".
ColumnLayout {
    id: root
    property var credits: []
    property var release: []
    property var groups: []           // [{label, people}] fallback
    readonly property var sections: {
        const order = ["Composers and performers", "Production"], out = [];
        for (const s of order) {
            const rows = (root.credits || []).filter(c => (c.section || "Composers and performers") === s);
            if (rows.length) out.push({ title: s, rows: rows });
        }
        return out;
    }
    spacing: Kirigami.Units.largeSpacing

    Kirigami.Heading { Layout.fillWidth: true; level: 1; text: "Track credits"; wrapMode: Text.Wrap }

    Section {
        visible: (root.release || []).length > 0
        title: "Release information"
        Repeater {
            model: root.release
            delegate: Line { required property var modelData; role: modelData.label || ""; name: modelData.value || "" }
        }
    }
    Repeater {
        model: root.sections
        delegate: Section {
            required property var modelData
            title: modelData.title
            Repeater {
                model: modelData.rows
                delegate: Line { required property var modelData; role: modelData.role || ""; name: modelData.name || ""; key: modelData.key || "" }
            }
        }
    }
    Section {
        visible: root.sections.length === 0 && (root.groups || []).length > 0
        title: "Credits"
        Repeater {
            model: root.groups
            delegate: ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 0
                Controls.Label { text: modelData.label; color: Kirigami.Theme.disabledTextColor }
                CreditLine { Layout.fillWidth: true; people: modelData.people; font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.2 }
            }
        }
    }

    component Section: ColumnLayout {
        property string title
        default property alias rows: body.data
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { text: parent.title; font.weight: Font.DemiBold }
        Kirigami.Separator { Layout.fillWidth: true }
        ColumnLayout { id: body; Layout.fillWidth: true; spacing: Kirigami.Units.smallSpacing }
    }
    // One row: the role on the left half, right aligned, the name on the right half.
    component Line: RowLayout {
        property string role
        property string name
        property string key
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            Layout.preferredWidth: 1
            Layout.fillWidth: true
            text: parent.role
            horizontalAlignment: Text.AlignRight
            color: Kirigami.Theme.disabledTextColor
            wrapMode: Text.Wrap
        }
        LinkText {
            Layout.preferredWidth: 1
            Layout.fillWidth: true
            text: parent.name
            href: parent.key !== "" ? Router.href("artist", parent.key) : ""
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }
    }
}
