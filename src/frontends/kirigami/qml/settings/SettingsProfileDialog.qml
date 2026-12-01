import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `win_create_profile` and `win_edit_profile`, with `dialog_delete_profile`.
// Create: Name, Birthdate (DD, MM, YYYY), Create / Cancel -> createProfile {name, birthDate: "YYYYMMDD"}.
// Edit: Name, Birthdate, the picture with "Add image" / "Remove photo", the "Connected to your profile" panel
// (Last.fm, ListenBrainz) with "Manage Services", a three-dot menu with "Delete profile" (more than one profile),
// Save / Cancel -> editProfile {oid, name, birthDate, imagePath | removeImage}. Errors show as a banner.
SheetDialog {
    id: root
    // The profile row being edited ({oid, id, name, birthDate "YYYYMMDD", image}), or null to create one.
    property var profile: null
    readonly property bool editing: !!profile
    property string error: ""
    // What the picture will become on Save: "" keep, a local file path, or "remove".
    property string pictureChange: ""
    readonly property int profileCount: (Roon.profiles || []).length

    function openCreate() {
        profile = null;
        nameField.text = "";
        dayField.text = "";
        monthField.text = "";
        yearField.text = "";
        pictureChange = "";
        error = "";
        open();
    }
    function openEdit(p) {
        profile = p;
        nameField.text = p.name || "";
        const b = String(p.birthDate || "");
        yearField.text = b.length >= 4 && b.slice(0, 4) !== "0000" ? b.slice(0, 4) : "";
        monthField.text = b.length >= 6 && b.slice(4, 6) !== "00" ? b.slice(4, 6) : "";
        dayField.text = b.length >= 8 && b.slice(6, 8) !== "00" ? b.slice(6, 8) : "";
        pictureChange = "";
        error = "";
        open();
    }
    // Roon's validation messages, in the order its form checks them. Returns "" when the date is fine
    // (an edit may leave the whole date empty to remove it).
    function validate() {
        if (nameField.text.trim() === "")
            return "Please enter a valid name";
        const d = dayField.text.trim(), m = monthField.text.trim(), y = yearField.text.trim();
        if (editing && d === "" && m === "" && y === "")
            return "";
        if (d === "" && m === "" && y === "")
            return "Please enter a valid birth date";
        const di = parseInt(d), mi = parseInt(m), yi = parseInt(y);
        if (!/^\d{1,2}$/.test(d) || di < 1 || di > 31)
            return "Please enter a valid birth day";
        if (!/^\d{1,2}$/.test(m) || mi < 1 || mi > 12)
            return "Please enter a valid birth month";
        if (!/^\d{4}$/.test(y) || yi < 1900 || yi > new Date().getFullYear())
            return "Please enter a valid Birth year";
        const dt = new Date(yi, mi - 1, di);
        if (dt.getMonth() !== mi - 1 || dt > new Date())
            return "Please enter a valid birth date";
        return "";
    }
    function birthString() {
        const d = dayField.text.trim(), m = monthField.text.trim(), y = yearField.text.trim();
        if (d === "" && m === "" && y === "")
            return "";
        return y + m.padStart(2, "0") + d.padStart(2, "0");
    }
    function submit() {
        error = validate();
        if (error !== "")
            return;
        if (editing) {
            const args = { oid: String(profile.oid || ""), name: nameField.text.trim(), birthDate: birthString() };
            if (pictureChange === "remove")
                args.removeImage = true;
            else if (pictureChange !== "")
                args.imagePath = pictureChange;
            Roon.muse("editProfile", args);
        } else {
            Roon.createProfile(nameField.text.trim(), birthString());
        }
        close();
    }
    // Last.fm / ListenBrainz as Roon words them.
    function scrobbleState(id) {
        const s = (Roon.serviceLogins || []).find(x => x.id === id);
        const st = s ? s.status : "";
        return st === "LoginSucceeded" ? "Connected" : st === "LoginFailed" ? "Failed to login" : st === "AttemptingLogin" ? "Connecting..." : "Not connected";
    }

    title: editing ? "Edit profile" : "New profile"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            visible: root.editing && root.profileCount > 1
            text: "Delete profile"
            icon.name: "edit-delete"
            onTriggered: deleteDialog.open()
        },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: root.editing ? "Save" : "Create"; icon.name: root.editing ? "document-save" : "list-add-user"; onTriggered: root.submit() }
    ]
    onOpened: nameField.forceActiveFocus()

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        // The profile's picture (edit only).
        RowLayout {
            visible: root.editing
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            PersonAvatar {
                implicitWidth: Kirigami.Units.gridUnit * 4
                name: nameField.text
                imageKey: root.pictureChange === "" && root.profile ? String(root.profile.image || "") : ""
                visible: root.pictureChange !== "remove"
            }
            Rectangle {
                visible: root.pictureChange === "remove"
                Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                Layout.preferredHeight: Kirigami.Units.gridUnit * 4
                radius: width / 2
                color: Kirigami.Theme.alternateBackgroundColor
                Kirigami.Icon { anchors.centerIn: parent; source: "user"; width: Kirigami.Units.iconSizes.large; height: width }
            }
            ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                Controls.Button { text: "Add image"; icon.name: "insert-image"; onClicked: imageChooser.open() }
                Controls.Button {
                    visible: root.pictureChange !== "remove" && (root.pictureChange !== "" || (!!root.profile && !!root.profile.image))
                    text: "Remove photo"
                    icon.name: "edit-delete"
                    onClicked: root.pictureChange = "remove"
                }
            }
        }

        Controls.Label { text: "Name"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField { id: nameField; Layout.fillWidth: true; onAccepted: root.submit() }

        Controls.Label { text: "Birthdate"; Layout.topMargin: Kirigami.Units.smallSpacing; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.TextField { id: dayField; Layout.preferredWidth: Kirigami.Units.gridUnit * 4; placeholderText: "DD"; maximumLength: 2; inputMethodHints: Qt.ImhDigitsOnly; onAccepted: root.submit() }
            Controls.TextField { id: monthField; Layout.preferredWidth: Kirigami.Units.gridUnit * 4; placeholderText: "MM"; maximumLength: 2; inputMethodHints: Qt.ImhDigitsOnly; onAccepted: root.submit() }
            Controls.TextField { id: yearField; Layout.preferredWidth: Kirigami.Units.gridUnit * 6; placeholderText: "YYYY"; maximumLength: 4; inputMethodHints: Qt.ImhDigitsOnly; onAccepted: root.submit() }
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 22
            wrapMode: Text.Wrap
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
            text: "Your age and birthday are used to improve and personalize music recommendations. Roon never shares your age with anyone."
        }

        // "Connected to your profile": the scrobblers (edit only).
        Controls.Label { visible: root.editing; text: "Connected to your profile"; Layout.topMargin: Kirigami.Units.largeSpacing; font.weight: Font.DemiBold }
        Repeater {
            model: root.editing ? [{ id: "lastfm", name: "Last.fm" }, { id: "listenbrainz", name: "ListenBrainz" }] : []
            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                readonly property string st: root.scrobbleState(modelData.id)
                Controls.Label { Layout.fillWidth: true; text: modelData.name }
                Kirigami.Icon { visible: st === "Connected"; source: "checkmark"; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Kirigami.Units.iconSizes.small }
                Controls.Label { text: st; color: st === "Failed to login" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor }
            }
        }
        Controls.Button {
            visible: root.editing
            flat: true
            text: "Manage Services"
            icon.name: "internet-services"
            onClicked: { root.close(); if (Router.window) Router.window.go("settings", { section: "services" }); }
        }

        Controls.Label {
            visible: root.error !== ""
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 22
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor
            text: root.error
        }
    }

    FileDialog {
        id: imageChooser
        title: "Add image"
        nameFilters: ["Images (*.png *.jpg *.jpeg *.gif *.webp)"]
        onAccepted: root.pictureChange = selectedFile.toString().replace(/^file:\/\//, "")
    }

    // `dialog_delete_profile`.
    SheetDialog {
        id: deleteDialog
        title: root.profile ? root.profile.name : ""
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: deleteDialog.close() },
            Kirigami.Action {
                text: "Permanently Delete"
                icon.name: "edit-delete"
                onTriggered: { deleteDialog.close(); if (root.profile) Roon.deleteProfile(String(root.profile.oid || root.profile.id)); root.close(); }
            }
        ]
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 22
                wrapMode: Text.Wrap
                text: "Deleting this profile will destroy favorites, play history, and other data associated with this profile."
            }
            Controls.Label { text: "This can not be undone."; color: Kirigami.Theme.negativeTextColor; font.weight: Font.DemiBold; Layout.fillWidth: true }
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
                text: "Are you sure you want to <font color=\"" + Kirigami.Theme.negativeTextColor + "\">delete</font> this profile?"
            }
        }
    }
}
