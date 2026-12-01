import QtQuick
import Loom

// A Live Radio station's menu and editor. openMenu(row, anchor) shows "Edit station"; the editor
// (Roon's "Edit station": name, description, website, stream URLs) loads the station through
// liveRadioStationEdit, saves with liveRadioStationSave and always ends with liveRadioStationClose.
Item {
    id: root
    visible: false
    property string pendingKey: ""
    property string error: ""
    property var urls: [""]

    function openMenu(row, anchor) {
        root.pendingKey = String(row.key || "");
        menu.openFrom(anchor);
    }
    function edit(key) {
        root.pendingKey = String(key || "");
        Roon.muse("liveRadioStationEdit", { key: root.pendingKey });
    }
    function validUrl(u) { return /^https?:\/\//i.test(u.trim()); }
    function save() {
        const s = Roon.liveRadio.stationEdit || ({});
        const list = root.urls.map(u => u.trim()).filter(u => u !== "");
        if (name.text.trim() === "")
            return;
        if (list.some(u => !root.validUrl(u))) {
            root.error = "Please enter a valid HTTP or HTTPS URL";
            return;
        }
        Roon.muse("liveRadioStationSave", { key: s.key, name: name.text.trim(), description: desc.text.trim(), website: site.text.trim(), urls: list });
        dialog.close();
    }

    DMenu {
        id: menu
        function openFrom(item) {
            const p = item.mapToItem(Overlay.overlay, item.width, item.height);
            x = Math.max(Ui.spacingS, Math.min(p.x - implicitWidth, Overlay.overlay.width - implicitWidth - Ui.spacingS));
            y = Math.min(p.y, Overlay.overlay.height - 120);
            parent = Overlay.overlay;
            open();
        }
        items: [{ text: "Edit station", icon: "edit", action: "edit" }]
        onTriggered: a => root.edit(root.pendingKey)
    }
    Connections {
        target: Roon
        function onLiveRadioChanged() {
            const s = Roon.liveRadio.stationEdit || ({});
            if (s.key && s.key === root.pendingKey && !dialog.visible) {
                name.text = s.name || "";
                desc.text = s.description || "";
                site.text = s.website || "";
                root.urls = (s.urls && s.urls.length) ? s.urls.slice() : [""];
                root.error = "";
                dialog.open();
            }
        }
    }
    DDialog {
        id: dialog
        heading: "Edit station"
        dialogWidth: 480
        onClosed: { Roon.muse("liveRadioStationClose", {}); root.pendingKey = ""; }
        StyledText { text: "Name"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        DTextField { id: name; width: parent.width; error: text.trim() === "" }
        StyledText { text: "Description"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        DTextField { id: desc; width: parent.width }
        StyledText { text: "Website"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        DTextField { id: site; width: parent.width }
        StyledText { text: "Stream URLs"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        Repeater {
            model: root.urls.length
            delegate: Row {
                id: urlRow
                required property int index
                width: dialog.width - Ui.spacingXL * 2
                spacing: Ui.spacingXS
                DTextField {
                    width: parent.width - 44
                    placeholder: "https://"
                    error: root.error !== "" && text.trim() !== "" && !root.validUrl(text)
                    text: root.urls[urlRow.index] || ""
                    onEdited: { const u = root.urls.slice(); u[urlRow.index] = text; root.urls = u; root.error = ""; }
                }
                DIconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "close"
                    tooltip: "Remove URL"
                    enabled: root.urls.length > 1
                    onClicked: { const u = root.urls.slice(); u.splice(urlRow.index, 1); root.urls = u; }
                }
            }
        }
        DButton { variant: "text"; iconName: "add"; text: "Add URL"; onClicked: root.urls = root.urls.concat([""]) }
        StyledText {
            visible: ((Roon.liveRadio.stationEdit || {}).location || (Roon.liveRadio.stationEdit || {}).frequency || "") !== ""
            width: parent.width
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            color: Theme.onSurfaceVariant
            text: { const s = Roon.liveRadio.stationEdit || {}; return [s.location, s.frequency, (s.languages || []).join(", ")].filter(x => x).join(" · "); }
        }
        StyledText { visible: root.error !== ""; width: parent.width; text: root.error; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: dialog.close() },
            DButton { variant: "filled"; text: "Save"; enabled: name.text.trim() !== ""; opacity: enabled ? 1 : 0.38; onClicked: root.save() }
        ]
    }
}
