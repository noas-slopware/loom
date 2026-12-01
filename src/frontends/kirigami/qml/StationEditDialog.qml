import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Edit station": name, description, website and the stream URLs of a Live Radio station
// (liveRadio.stationEdit, from liveRadioStationEdit {key}); Save sends liveRadioStationSave. Stream
// URLs must be http or https. Where it is, how it is tuned and its languages are Roon's and read-only.
Kirigami.Dialog {
    id: root
    property string stationKey: ""
    readonly property var ed: (Roon.liveRadio && Roon.liveRadio.stationEdit) || ({})
    readonly property bool ready: !!ed.key && String(ed.key) === stationKey
    property var urls: []
    property string urlError: ""

    function openFor(key) {
        stationKey = String(key || "");
        urlError = "";
        Roon.muse("liveRadioStationEdit", { key: stationKey });
        open();
    }
    onEdChanged: if (ready) {
        nameField.text = ed.name || "";
        descField.text = ed.description || "";
        siteField.text = ed.website || "";
        urls = (ed.urls || []).slice();
    }
    onClosed: Roon.muse("liveRadioStationClose")
    function httpOk(u) { return /^https?:\/\/\S+$/i.test(u); }
    function save() {
        const clean = root.urls.map(u => String(u).trim()).filter(u => u !== "");
        if (clean.some(u => !httpOk(u))) {
            urlError = "Please enter a valid HTTP or HTTPS URL";
            return;
        }
        Roon.muse("liveRadioStationSave", { key: stationKey, name: nameField.text.trim(), description: descField.text.trim(), website: siteField.text.trim(), urls: clean });
        close();
    }

    title: "Edit station"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Save"; icon.name: "document-save"; enabled: root.ready && nameField.text.trim() !== ""; onTriggered: root.save() }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: !root.ready; running: visible }
        Kirigami.FormLayout {
            visible: root.ready
            Layout.fillWidth: true
            Controls.TextField { id: nameField; Kirigami.FormData.label: "Name:"; Layout.fillWidth: true }
            Controls.TextField { id: descField; Kirigami.FormData.label: "Description:"; Layout.fillWidth: true }
            Controls.TextField { id: siteField; Kirigami.FormData.label: "Website:"; Layout.fillWidth: true; inputMethodHints: Qt.ImhUrlCharactersOnly }
            Controls.Label {
                Kirigami.FormData.label: "Location:"
                visible: !!root.ed.location
                text: [root.ed.location, root.ed.frequency ? root.ed.frequency + (root.ed.band ? " " + root.ed.band : "") : ""].filter(x => !!x).join(" · ")
            }
            Controls.Label {
                Kirigami.FormData.label: "Languages:"
                visible: (root.ed.languages || []).length > 0
                text: (root.ed.languages || []).join(", ")
            }
            ColumnLayout {
                Kirigami.FormData.label: "Stream URLs:"
                Kirigami.FormData.labelAlignment: Qt.AlignTop
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: root.urls.length
                    delegate: RowLayout {
                        id: ur
                        required property int index
                        Layout.fillWidth: true
                        Controls.TextField {
                            Layout.fillWidth: true
                            text: root.urls[ur.index] || ""
                            onTextEdited: { const u = root.urls.slice(); u[ur.index] = text; root.urls = u; root.urlError = ""; }
                        }
                        Controls.ToolButton {
                            icon.name: "list-remove"
                            text: "Remove URL"
                            display: Controls.AbstractButton.IconOnly
                            onClicked: root.urls = root.urls.filter((x, i) => i !== ur.index)
                        }
                    }
                }
                Controls.Button { icon.name: "list-add"; text: "Add URL"; onClicked: root.urls = root.urls.concat([""]) }
                Controls.Label { visible: root.urlError !== ""; text: root.urlError; color: Kirigami.Theme.negativeTextColor }
            }
        }
    }
}
