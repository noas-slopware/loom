import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's station editor (`dialog_edit_channel` / the create step of `dialog_add_channel`, SV-74 to SV-77): "Edit station" or
// "Add station" (create mode, after the URL step), the fields Name, Description, Website, Broadcast location, Frequency, Band,
// Languages and Stream URL (with a copy button), the Image with "Remove image", and a reset button on every field that puts
// back the value the Core sent. Save sends liveRadioStationSave and waits for the Core: a refusal comes back as
// liveRadio.stationEdit.error (Roon's own words, shown here), success as `saved`.
// openFor(key) edits a station; openCreate() waits for the editor loomd opens after liveRadioStationAdd.
SheetDialog {
    id: root
    property string stationKey: ""
    property bool createMode: false
    property bool waiting: false           // openCreate(): the editor arrives from the Core
    readonly property var ed: (Roon.liveRadio && Roon.liveRadio.stationEdit) || ({})
    readonly property bool ready: createMode ? ed.mode === "create" : (!!ed.key && String(ed.key) === stationKey && ed.mode !== "create")
    readonly property bool saving: ed.saving === true
    readonly property var err: ed.error || null
    property var urls: []
    property var received: ({})
    property string pickedImage: ""        // a local file chosen with the picker
    property bool imageRemoved: false
    property string localError: ""
    readonly property bool hasImage: pickedImage !== "" || (!imageRemoved && !!ed.image)

    function openFor(key) {
        createMode = false;
        waiting = false;
        stationKey = String(key || "");
        clearState();
        if (ready)
            load();
        Roon.muse("liveRadioStationEdit", { key: stationKey });
        open();
    }
    function openCreate() {
        clearState();
        createMode = true;
        waiting = true;
        stationKey = "";
        if (ready)
            load();
        open();
    }
    function clearState() {
        pickedImage = "";
        imageRemoved = false;
        localError = "";
        received = ({});
    }
    function load() {
        received = {
            name: ed.name || "", description: ed.description || "", website: ed.website || "", location: ed.location || "",
            frequency: ed.frequency || "", band: ed.band || "", languages: (ed.languages || []).join(", "), urls: (ed.urls || []).slice()
        };
        nameField.text = received.name;
        descField.text = received.description;
        siteField.text = received.website;
        locField.text = received.location;
        freqField.text = received.frequency;
        bandField.text = received.band;
        langField.text = received.languages;
        urls = received.urls.slice();
        if (urls.length === 0 && createMode)
            urls = [ed.url || ""];
    }
    onReadyChanged: if (ready) load()
    onClosed: Roon.muse("liveRadioStationClose")
    // A Core error is the end of an attempt, not of the dialog.
    function httpOk(u) { return /^https?:\/\/\S+$/i.test(u); }
    function copyUrl(u) {
        clip.text = u;
        clip.selectAll();
        clip.copy();
        if (Router.window)
            Router.window.showPassiveNotification(u !== "" ? "Copied to clipboard" : "Failed to copy to clipboard");
    }
    function save() {
        const clean = root.urls.map(u => String(u).trim()).filter(u => u !== "");
        localError = "";
        if (nameField.text.trim() === "") {
            localError = "Please enter radio station name";
            return;
        }
        if (clean.length === 0) {
            localError = "Please enter a valid URL";
            return;
        }
        if (clean.some(u => !httpOk(u))) {
            localError = "Please enter a valid HTTP or HTTPS URL";
            return;
        }
        const a = {
            key: createMode ? String(ed.key || "") : stationKey,
            name: nameField.text.trim(), description: descField.text.trim(), website: siteField.text.trim(),
            location: locField.text.trim(), frequency: freqField.text.trim(), band: bandField.text.trim(),
            languages: langField.text.split(",").map(x => x.trim()).filter(x => x !== ""), urls: clean
        };
        if (pickedImage !== "")
            a.image = pickedImage;
        else if (imageRemoved)
            a.removeImage = true;
        Roon.muse("liveRadioStationSave", a);
    }
    // Success closes it; the Core's refusal stays on screen.
    onEdChanged: if (ready && ed.saved === true) close()

    title: createMode ? "Add station" : "Edit station"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: createMode ? "Add station" : (ed.saveLabel || "Save")
            icon.name: "document-save"
            enabled: root.ready && !root.saving
            onTriggered: root.save()
        }
    ]

    // One field with its reset button.
    component ResetField: RowLayout {
        id: rf
        property string received
        property alias text: field.text
        property alias inputHints: field.inputMethodHints
        property string resetTip: "Reset"
        Layout.fillWidth: true
        Controls.TextField { id: field; Layout.fillWidth: true; Layout.minimumWidth: Kirigami.Units.gridUnit * 16; enabled: !root.saving }
        Controls.ToolButton {
            icon.name: "document-revert"
            text: rf.resetTip
            display: Controls.AbstractButton.IconOnly
            enabled: field.text !== rf.received && !root.saving
            onClicked: field.text = rf.received
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: "Reset to the received value"
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        TextEdit { id: clip; visible: false }
        FileDialog {
            id: picker
            title: "Image"
            fileMode: FileDialog.OpenFile
            nameFilters: ["Images (*.png *.jpg *.jpeg *.gif *.webp *.bmp)", "All files (*)"]
            onAccepted: {
                root.pickedImage = selectedFile.toString().replace(/^file:\/\//, "");
                root.imageRemoved = false;
            }
        }
        Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: root.opened && !root.ready; running: visible }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: root.ready && (root.localError !== "" || (!!root.err && !!root.err.text))
            type: Kirigami.MessageType.Error
            text: root.localError !== "" ? root.localError : (root.err ? String(root.err.text || "") : "")
        }
        Kirigami.FormLayout {
            visible: root.ready
            Layout.fillWidth: true
            ResetField { id: nameField; Kirigami.FormData.label: "Name:"; received: root.received.name || "" }
            ResetField { id: descField; Kirigami.FormData.label: "Description:"; received: root.received.description || "" }
            ResetField { id: siteField; Kirigami.FormData.label: "Website:"; received: root.received.website || ""; inputHints: Qt.ImhUrlCharactersOnly }
            ResetField { id: locField; Kirigami.FormData.label: "Broadcast location:"; received: root.received.location || "" }
            ResetField { id: freqField; Kirigami.FormData.label: "Frequency:"; received: root.received.frequency || "" }
            ResetField { id: bandField; Kirigami.FormData.label: "Band:"; received: root.received.band || "" }
            ResetField { id: langField; Kirigami.FormData.label: "Languages:"; received: root.received.languages || "" }
            ColumnLayout {
                Kirigami.FormData.label: "Stream URL:"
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
                            Layout.minimumWidth: Kirigami.Units.gridUnit * 16
                            enabled: !root.saving
                            text: root.urls[ur.index] || ""
                            onTextEdited: { const u = root.urls.slice(); u[ur.index] = text; root.urls = u; root.localError = ""; }
                        }
                        Controls.ToolButton {
                            icon.name: "edit-copy"
                            text: "Copy"
                            display: Controls.AbstractButton.IconOnly
                            onClicked: root.copyUrl(String(root.urls[ur.index] || ""))
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: "Copy to clipboard"
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        }
                        Controls.ToolButton {
                            visible: root.urls.length > 1
                            icon.name: "list-remove"
                            text: "Remove URL"
                            display: Controls.AbstractButton.IconOnly
                            enabled: !root.saving
                            onClicked: root.urls = root.urls.filter((x, i) => i !== ur.index)
                        }
                    }
                }
                RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Button { icon.name: "list-add"; text: "Add URL"; enabled: !root.saving; onClicked: root.urls = root.urls.concat([""]) }
                    Controls.ToolButton {
                        icon.name: "document-revert"
                        text: "Reset"
                        display: Controls.AbstractButton.IconOnly
                        enabled: JSON.stringify(root.urls) !== JSON.stringify(root.received.urls || []) && !root.saving
                        onClicked: root.urls = (root.received.urls || []).slice()
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: "Reset to the received value"
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    }
                }
            }
            // The picture: the picked or current one, "Add image" / a picker, "Remove image".
            RowLayout {
                Kirigami.FormData.label: "Image:"
                Kirigami.FormData.labelAlignment: Qt.AlignTop
                spacing: Kirigami.Units.largeSpacing
                Item {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 5
                    Layout.preferredHeight: Layout.preferredWidth
                    CoverImage {
                        anchors.fill: parent
                        visible: root.pickedImage === ""
                        imageKey: root.imageRemoved ? "" : (root.ed.image || "")
                        requestSize: 240
                        fallbackIcon: "radio"
                    }
                    Image {
                        anchors.fill: parent
                        visible: root.pickedImage !== ""
                        source: root.pickedImage !== "" ? "file://" + root.pickedImage : ""
                        sourceSize.width: 240
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                }
                ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Button {
                        icon.name: "insert-image"
                        text: root.hasImage ? "Image" : "Add image"
                        enabled: !root.saving
                        onClicked: picker.open()
                    }
                    Controls.Button {
                        visible: root.hasImage
                        flat: true
                        text: "Remove image"
                        enabled: !root.saving
                        onClicked: { root.pickedImage = ""; root.imageRemoved = true; }
                    }
                }
            }
        }
    }
}
