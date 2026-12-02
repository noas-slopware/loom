import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A text box with Roon's autocomplete (edit.broo's place / country / label / genre browsers): typing asks loomd (editPicker {kind, filter})
// and the matches drop down under the box. kind: places | countries | labels | genres.
// textEdited() fires for typing and for a picked suggestion (picked(name) too), so a host can treat both the same way.
Controls.TextField {
    id: root
    property string kind: "places"
    property int maxRows: 6
    // genres: the language the filter matches the genre terms in (the editors' "Localized genre names" switch =
    // GenreFocus.TextFilterLanguage); "" matches the English names.
    property string language: ""
    signal picked(string name)
    // Test hook (the screenshot harness sends key events without text): types this text as the user would.
    property string autoText: ""
    onAutoTextChanged: if (autoText !== "") { text = autoText; textEdited(); forceActiveFocus(); }
    Component.onCompleted: if (autoText !== "") { text = autoText; textEdited(); }

    readonly property string term: text.trim()
    readonly property var matches: {
        const p = Roon.editPicker;
        if (!p || p.kind !== root.kind || String(p.filter || "") !== root.term || root.term === "")
            return [];
        return (p.items || []).filter(i => i.name && i.name.toLowerCase() !== root.term.toLowerCase()).slice(0, root.maxRows);
    }

    onTextEdited: ask.restart()
    onActiveFocusChanged: if (!activeFocus) pop.close()
    onMatchesChanged: if (activeFocus && matches.length > 0) pop.open(); else pop.close()
    Timer {
        id: ask
        interval: 250
        onTriggered: if (root.term !== "") Roon.muse("editPicker", root.language !== "" ? { kind: root.kind, filter: root.term, language: root.language } : { kind: root.kind, filter: root.term })
    }

    Controls.Popup {
        id: pop
        y: root.height
        width: root.width
        padding: 0
        focus: false
        closePolicy: Controls.Popup.CloseOnEscape
        contentItem: ColumnLayout {
            spacing: 0
            Repeater {
                model: root.matches
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    focusPolicy: Qt.NoFocus
                    text: modelData.name
                    leftPadding: Kirigami.Units.largeSpacing + (modelData.level ? modelData.level * Kirigami.Units.gridUnit : 0)
                    onClicked: {
                        root.text = modelData.name;
                        root.textEdited();
                        root.picked(modelData.name);
                        pop.close();
                    }
                }
            }
        }
    }
}
