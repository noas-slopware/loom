import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "EditUtil.js" as U

// One field of Roon's multi editors (Multi*EditUnit): the common value, or "Mixed" when the items differ; a field goes out only after
// the user changed it. Lists (genres, labels, primary artist links, credits) are adds and removes: chips for what is added or taken
// away, "Add" and "Remove" to pick more. `host` is the multi editor (MultiEditDialog): host.fields, host.edits, setEdit(key, value),
// listShown / listAdd / listRemove, and the picker requests below.
ColumnLayout {
    id: root
    property var host
    property var def                       // { id, label, type: text | country | int | date | bool | strings | performers | credits }
    signal addPerformer()
    signal addCredit()
    signal removeObjects()

    readonly property var u: host.unit(def.id)
    readonly property bool edited: host.edits[def.id] !== undefined
    readonly property bool mixed: !!u.mixed && !edited
    readonly property string kind: def.type
    readonly property bool isList: kind === "strings" || kind === "performers" || kind === "credits"
    readonly property var le: host.listEdit(def.id)

    spacing: Kirigami.Units.smallSpacing

    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { Layout.fillWidth: true; text: root.def.label; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
        Controls.Label {
            visible: root.mixed && !root.isList
            text: "Mixed"
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
        }
    }

    Loader {
        Layout.fillWidth: true
        sourceComponent: {
            switch (root.kind) {
            case "text": return cText;
            case "country": return cCountry;
            case "int": return cInt;
            case "date": return cDate;
            case "bool": return cBool;
            case "choice": return cChoice;
            case "datetime": return cDateTime;
            case "strings": return cStrings;
            case "performers": return cPerformers;
            case "credits": return cCredits;
            }
            return cText;
        }
    }

    Component {
        id: cText
        Controls.TextField {
            text: root.edited ? String(root.host.edits[root.def.id]) : (root.u.mixed || U.blank(root.u.value) ? "" : String(root.u.value))
            placeholderText: root.u.mixed ? "Mixed" : "No value set"
            onTextEdited: root.host.setEdit(root.def.id, text)
        }
    }
    Component {
        id: cCountry
        TypeaheadField {
            kind: "countries"
            text: root.edited ? String(root.host.edits[root.def.id]) : (root.u.mixed || U.blank(root.u.value) ? "" : String(root.u.value))
            placeholderText: root.u.mixed ? "Mixed" : "No value set"
            onTextEdited: root.host.setEdit(root.def.id, text)
        }
    }
    Component {
        id: cInt
        Controls.TextField {
            text: root.edited ? String(root.host.edits[root.def.id]) : (root.u.mixed || U.blank(root.u.value) ? "" : String(root.u.value))
            placeholderText: root.u.mixed ? "Mixed" : "No value set"
            inputMethodHints: Qt.ImhDigitsOnly
            validator: RegularExpressionValidator { regularExpression: /^\d{0,9}$/ }
            onTextEdited: root.host.setEdit(root.def.id, text)
        }
    }
    Component {
        id: cDate
        DateBoxes {
            text: root.edited ? String(root.host.edits[root.def.id]) : (root.u.mixed || U.blank(root.u.value) ? "" : String(root.u.value))
            onEdited: value => root.host.setEdit(root.def.id, value)
        }
    }
    // An optional enum (the albums' type): "Mixed" until picked.
    Component {
        id: cChoice
        Controls.ComboBox {
            readonly property string shown: root.edited ? String(root.host.edits[root.def.id]) : (root.u.mixed || U.blank(root.u.value) ? "" : String(root.u.value))
            model: root.def.choices || []
            currentIndex: (root.def.choices || []).indexOf(shown)
            displayText: currentIndex < 0 ? (root.u.mixed ? "Mixed" : "No value set") : currentText
            onActivated: idx => root.host.setEdit(root.def.id, (root.def.choices || [])[idx])
        }
    }
    // A typed date and time ("YYYY-MM-DD HH:MM:SS", local; the tracks' import date: Roon's six parts).
    Component {
        id: cDateTime
        Controls.TextField {
            text: root.edited ? String(root.host.edits[root.def.id]).replace("T", " ") : (root.u.mixed || U.blank(root.u.value) ? "" : String(root.u.value).replace("T", " "))
            placeholderText: root.u.mixed ? "Mixed" : "YYYY-MM-DD HH:MM:SS"
            inputMethodHints: Qt.ImhPreferNumbers
            validator: RegularExpressionValidator { regularExpression: /^[\d -:]{0,19}$/ }
            color: root.edited && !/^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}$/.test(text) ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
            onTextEdited: root.host.setEdit(root.def.id, text.replace(" ", "T"))
        }
    }
    Component {
        id: cBool
        Controls.CheckBox {
            id: box
            readonly property int want: root.edited ? (root.host.edits[root.def.id] ? Qt.Checked : Qt.Unchecked)
                                      : root.u.mixed ? Qt.PartiallyChecked : (root.u.value ? Qt.Checked : Qt.Unchecked)
            text: want === Qt.PartiallyChecked ? "Mixed" : want === Qt.Checked ? "Yes" : "No"
            Binding { target: box; property: "checkState"; value: box.want }
            onClicked: root.host.setEdit(root.def.id, box.want !== Qt.Checked)
        }
    }
    // Genres and labels: what the items have is shown for reference; only what is added or taken away goes out.
    Component {
        id: cStrings
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: root.host.listShown(root.def.id)
                    delegate: Kirigami.Chip {
                        required property string modelData
                        text: modelData
                        checkable: false
                        icon.name: root.le.adds.indexOf(modelData) >= 0 ? "list-add" : ""
                        onRemoved: root.host.listRemove(root.def.id, modelData)
                    }
                }
                Repeater {
                    model: root.le.removes
                    delegate: Kirigami.Chip {
                        required property string modelData
                        text: modelData
                        checkable: false
                        icon.name: "list-remove"
                        opacity: 0.7
                        onRemoved: root.host.listAdd(root.def.id, modelData)
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                TypeaheadField {
                    id: entry
                    Layout.fillWidth: true
                    kind: root.def.id === "labels" ? "labels" : "genres"
                    placeholderText: root.def.id === "labels" ? "Additional labels?" : "Search for genre"
                    onAccepted: add.clicked()
                    onPicked: name => { root.host.listAdd(root.def.id, name); entry.text = ""; }
                }
                Controls.Button {
                    id: add
                    icon.name: "list-add"
                    text: "Add"
                    enabled: entry.text.trim() !== ""
                    onClicked: { root.host.listAdd(root.def.id, entry.text.trim()); entry.text = ""; }
                }
            }
        }
    }
    // Primary artist links and credits: "Add" and "Remove" chips (the artist picker, the remove objects picker).
    Component {
        id: cPerformers
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: root.le.adds
                    delegate: Kirigami.Chip {
                        required property var modelData
                        text: modelData.name
                        checkable: false
                        icon.name: "list-add"
                        onRemoved: root.host.listRemove(root.def.id, modelData)
                    }
                }
                Repeater {
                    model: root.le.removes
                    delegate: Kirigami.Chip {
                        required property var modelData
                        text: modelData.name
                        checkable: false
                        icon.name: "list-remove"
                        onRemoved: root.host.listAdd(root.def.id, modelData)
                    }
                }
            }
            RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Controls.Button { icon.name: "list-add"; text: "Add"; onClicked: root.addPerformer() }
                Controls.Button { icon.name: "list-remove"; text: "Remove"; enabled: (root.u.values || []).length > 0; onClicked: root.removeObjects() }
            }
        }
    }
    Component {
        id: cCredits
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: root.le.adds
                    delegate: Kirigami.Chip {
                        required property var modelData
                        text: modelData.performer.name + " · " + modelData.role
                        checkable: false
                        icon.name: "list-add"
                        onRemoved: root.host.listRemove(root.def.id, modelData)
                    }
                }
                Repeater {
                    model: root.le.removes
                    delegate: Kirigami.Chip {
                        required property var modelData
                        text: modelData.performer.name + " · " + modelData.role
                        checkable: false
                        icon.name: "list-remove"
                        onRemoved: root.host.listAdd(root.def.id, modelData)
                    }
                }
            }
            RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Controls.Button { icon.name: "list-add"; text: "Add"; onClicked: root.addCredit() }
                Controls.Button { icon.name: "list-remove"; text: "Remove"; enabled: (root.u.values || []).length > 0; onClicked: root.removeObjects() }
            }
        }
    }
}
