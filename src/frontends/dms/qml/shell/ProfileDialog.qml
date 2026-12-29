import QtQuick
import QtQuick.Dialogs
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's win_create_profile and win_edit_profile: "Name", "Birthdate" as three small fields (DD, MM, YYYY)
// with Roon's validation lines; editing adds the picture ("Add image", "Remove photo"), the "Connected to your
// profile" panel (Last.fm, ListenBrainz) with "Manage Services", and the ⋮ menu's "Delete profile"
// (dialog_delete_profile). Create is createProfile {name, birthDate: "YYYYMMDD"}; Save is editProfile with
// only what changed.
LoomDialog {
    id: root
    property var profile: null          // null: create
    readonly property bool editing: !!profile
    property string errorText: ""
    property string imagePath: ""
    property bool removeImage: false
    signal manageServices
    heading: editing ? "Edit profile" : "Create profile"
    dialogWidth: 460

    function openCreate() { profile = null; reset(); open(); }
    function openEdit(p) { profile = p; reset(); open(); }
    function reset() {
        errorText = ""; imagePath = ""; removeImage = false;
        nameField.text = profile ? profile.name || "" : "";
        const b = profile ? String(profile.birthDate || "") : "";
        yearField.text = b.length >= 4 && b.slice(0, 4) !== "0000" ? b.slice(0, 4) : "";
        monthField.text = b.length >= 6 && b.slice(4, 6) !== "00" ? b.slice(4, 6) : "";
        dayField.text = b.length >= 8 && b.slice(6, 8) !== "00" ? b.slice(6, 8) : "";
    }
    function pad(s, n) { s = String(s); while (s.length < n) s = "0" + s; return s; }
    // Roon's checks and texts; an empty birth date is allowed.
    function birth() {
        const d = dayField.text.trim(), m = monthField.text.trim(), y = yearField.text.trim();
        if (d === "" && m === "" && y === "") return "";
        if (y !== "" && (!/^\d{4}$/.test(y) || +y < 1900 || +y > new Date().getFullYear())) { errorText = "Please enter a valid Birth year"; return null; }
        if (m !== "" && (!/^\d{1,2}$/.test(m) || +m < 1 || +m > 12)) { errorText = "Please enter a valid birth month"; return null; }
        if (d !== "" && (!/^\d{1,2}$/.test(d) || +d < 1 || +d > 31)) { errorText = "Please enter a valid birth day"; return null; }
        if (y === "") { errorText = "Please enter a valid birth date"; return null; }
        return y + pad(m === "" ? 0 : m, 2) + pad(d === "" ? 0 : d, 2);
    }
    function save() {
        errorText = "";
        const n = nameField.text.trim();
        if (n === "") { errorText = "Please enter a valid name"; return; }
        const b = birth();
        if (b === null) return;
        if (!editing) {
            Roon.createProfile(n, b);
        } else {
            const args = { oid: String(profile.oid) };
            if (n !== profile.name) args.name = n;
            if (b !== String(profile.birthDate || "")) args.birthDate = b;
            if (imagePath !== "") args.imagePath = imagePath;
            else if (removeImage) args.removeImage = true;
            Roon.muse("editProfile", args);
        }
        close();
    }
    function localPath(url) { let p = url.toString(); if (p.startsWith("file://")) p = decodeURIComponent(p.substring(7)); return p; }
    // Last.fm and ListenBrainz on this profile, with Roon's state words.
    readonly property var scrobblers: (Roon.serviceLogins || []).filter(s => s.id === "lastfm" || s.id === "listenbrainz")
    function stateText(s) {
        if (s.status === "LoginSucceeded") return "Connected";
        if (s.status === "AttemptingLogin") return "Connecting...";
        if (s.status === "LoginFailed") return "Failed to login";
        return "Not connected";
    }

    // The picture (edit only).
    Row {
        visible: root.editing
        spacing: Style.spacingL
        Rectangle {
            width: 72; height: 72; radius: 36
            color: Style.secondaryContainer
            clip: true
            Image {
                anchors.fill: parent
                visible: status === Image.Ready
                fillMode: Image.PreserveAspectCrop
                source: root.imagePath !== "" ? "file://" + root.imagePath : !root.removeImage && root.profile && root.profile.image ? Ui.imageSource(Roon.artUrl(root.profile.image, 144)) : ""
            }
            LineText { anchors.centerIn: parent; visible: !root.profile || !root.profile.image || root.removeImage; text: Ui.initials(nameField.text); font.pixelSize: Style.fontSizeXLarge; color: Style.onSecondaryContainer }
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            LoomButton { variant: "text"; text: "Add image"; buttonHeight: Style.buttonHeightXS; onClicked: imageChooser.open() }
            LoomButton { visible: root.imagePath !== "" || (!!root.profile && !!root.profile.image && !root.removeImage); variant: "text"; text: "Remove photo"; buttonHeight: Style.buttonHeightXS; onClicked: { root.imagePath = ""; root.removeImage = true; } }
        }
    }
    LoomTextField { id: nameField; width: parent.width; labelText: "Name"; onAccepted: root.save(); onEdited: root.errorText = "" }
    LineText { text: "Birthdate"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
    Row {
        spacing: Style.spacingS
        LoomTextField { id: dayField; width: 64; placeholderText: "DD"; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly; onEdited: root.errorText = "" }
        LoomTextField { id: monthField; width: 64; placeholderText: "MM"; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly; onEdited: root.errorText = "" }
        LoomTextField { id: yearField; width: 96; placeholderText: "YYYY"; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly; onEdited: root.errorText = ""; onAccepted: root.save() }
    }
    LineText {
        width: parent.width
        text: "Your age and birthday are used to improve and personalize music recommendations. Roon never shares your age with anyone."
        color: Style.onSurfaceVariant
        font.pixelSize: Style.fontSizeSmall
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    // "Connected to your profile" (edit only).
    Column {
        visible: root.editing && root.scrobblers.length > 0
        width: parent.width
        spacing: 2
        LineText { text: "Connected to your profile"; font.weight: Style.fontWeightMedium; color: Style.primary; bottomPadding: Style.spacingXS }
        Repeater {
            model: root.scrobblers
            delegate: ListRow {
                required property var modelData
                required property int index
                width: parent.width
                height: 48
                interactive: false
                first: index === 0
                last: index === root.scrobblers.length - 1
                LineText { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: modelData.name }
                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Style.spacingXS
                    DIcon { visible: modelData.status === "LoginSucceeded"; name: "check"; size: Style.iconSizeMedium; color: Style.primary; anchors.verticalCenter: parent.verticalCenter }
                    LineText { text: root.stateText(modelData); color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                }
            }
        }
        LinkText { text: "Manage Services"; color: Style.primary; topPadding: Style.spacingXS; onActivated: { root.close(); root.manageServices(); } }
    }
    LineText { visible: root.errorText !== ""; width: parent.width; text: root.errorText; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }

    buttons: [
        LoomIconButton {
            id: moreBtn
            visible: root.editing && (Roon.profiles || []).length > 1
            iconName: "more_vert"
            tooltipText: "More"
            onClicked: profileMenu.open()
            ActionMenu {
                id: profileMenu
                y: parent.height + 2
                items: [{ text: "Delete profile", icon: "delete", action: "delete" }]
                onTriggered: a => deleteDialog.get().open()
            }
        },
        Item { width: moreBtn.visible ? Math.max(0, root.availableWidth - moreBtn.width - cancelBtn.width - saveBtn.width - Style.spacingS * 3) : 0; height: 1 },
        LoomButton { id: cancelBtn; variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton { id: saveBtn; variant: "filled"; text: root.editing ? "Save" : "Create"; onClicked: root.save() }
    ]

    FileDialog {
        id: imageChooser
        title: "Add image"
        nameFilters: ["Images (*.jpg *.jpeg *.png *.gif *.webp)"]
        onAccepted: { root.imagePath = root.localPath(selectedFile); root.removeImage = false; }
    }
    // Roon's dialog_delete_profile.
    Lazy {
        id: deleteDialog
        LoomDialog {
            id: deleteDialog
            heading: root.profile ? root.profile.name || "" : ""
            LineText { width: parent.width; text: "Deleting this profile will destroy favorites, play history, and other data associated with this profile."; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Style.onSurfaceVariant }
            LineText { width: parent.width; text: "This can not be undone."; color: Style.error; font.weight: Style.fontWeightMedium }
            LineText { width: parent.width; textFormat: Text.StyledText; text: 'Are you sure you want to <font color="' + Style.error + '">delete</font> this profile?'; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: deleteDialog.close() },
                LoomButton { variant: "filled"; text: "Permanently Delete"; onClicked: { deleteDialog.close(); Roon.deleteProfile(String(root.profile.oid)); root.close(); } }
            ]
        }
    }
}
