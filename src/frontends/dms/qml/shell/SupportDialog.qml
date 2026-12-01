import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's support dialog (dialog_settings_help, settings.broo:4420-4460): "How can we help?", a search
// of Roon's help site, and the two links (help center, community).
DDialog {
    id: root
    heading: "How can we help?"
    dialogWidth: 480
    onOpened: query.focusAndSelect()
    function search() {
        const q = query.text.trim();
        if (q === "") return;
        Ui.openExternal("http://go.roonlabs.com/Roon/searchsupport/" + encodeURIComponent(q));
        close();
    }
    DTextField { id: query; width: parent.width; placeholder: "Search"; onAccepted: root.search() }
    Repeater {
        model: [
            { icon: "help_center", title: "Roon help center", text: "Find help and learn more about Roon", url: "https://go.roonlabs.com/Roon/HelpCenter" },
            { icon: "forum", title: "Roon community", text: "Get help from our support team and community of experts", url: "https://go.roonlabs.com/Roon/CommunitySupport" }
        ]
        delegate: ListRow {
            required property var modelData
            required property int index
            width: parent.width
            height: 72
            first: index === 0
            last: index === 1
            onClicked: { Ui.openExternal(modelData.url); root.close(); }
            DIcon { id: ic; anchors.verticalCenter: parent.verticalCenter; name: modelData.icon; color: Theme.primary }
            Column {
                anchors.left: ic.right; anchors.leftMargin: Ui.spacingM
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: modelData.title; font.weight: Ui.fontWeightMedium }
                StyledText { width: parent.width; text: modelData.text; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            }
        }
    }
    buttons: [ DButton { variant: "text"; text: "Close"; onClicked: root.close() } ]
}
