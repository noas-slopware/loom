import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The Bio page's facts column (Roon's `artistmetadata`), from Roon.nowPlayingArtist: "Born" / "Formed", "Died" /
// "Disbanded", "Also known as", "Around the web" (Official website, Facebook, Twitter, Wikipedia, Instagram and
// the like) and the people the artist is tied to (members, "Member of", studied with, relatives).
ColumnLayout {
    id: root
    property var ar: ({})
    readonly property bool group: !!ar.isGroup
    readonly property var siteNames: [
        ["wikipedia.org", "Wikipedia", "accessories-dictionary"], ["youtube.com", "YouTube", "video-x-generic"],
        ["youtu.be", "YouTube", "video-x-generic"], ["nicovideo.jp", "niconico", "video-x-generic"],
        ["tiktok.com", "TikTok", "video-x-generic"], ["x.com", "Twitter", "user-group-properties"],
        ["twitter.com", "Twitter", "user-group-properties"], ["instagram.com", "Instagram", "user-group-properties"],
        ["facebook.com", "Facebook", "user-group-properties"], ["bsky.app", "Bluesky", "user-group-properties"],
        ["soundcloud.com", "SoundCloud", "folder-music"], ["bandcamp.com", "Bandcamp", "folder-music"]
    ]
    function people(list) { return (list || []).map(p => typeof p === "string" ? { name: p } : p); }
    spacing: Kirigami.Units.largeSpacing

    Fact { label: root.group ? "Formed" : "Born"; value: [root.ar.born || "", root.ar.from || ""].filter(x => x).join(" · ") }
    Fact { label: root.group ? "Disbanded" : "Died"; value: [root.ar.died || "", root.ar.diedPlace || ""].filter(x => x).join(" · ") }
    Fact { label: "Also known as"; value: root.ar.aka || "" }
    PeopleFact { label: "Members"; list: root.group ? root.ar.members : [] }
    PeopleFact { label: "Member of"; list: root.ar.memberOf }
    Repeater {
        model: root.ar.relatives || []
        delegate: PeopleFact { required property var modelData; label: modelData.heading || modelData.field || ""; list: modelData.people }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: (root.ar.links || []).length > 0
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { text: "Around the web"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.ar.links || []
                delegate: Kirigami.Chip {
                    required property string modelData
                    readonly property string host: modelData.replace(/^https?:\/\/(www\.)?/, "").split("/")[0].toLowerCase()
                    readonly property var site: root.siteNames.find(s => host === s[0] || host.endsWith("." + s[0])) || [host, "Official website", "globe"]
                    text: site[1]
                    icon.name: site[2]
                    closable: false
                    onClicked: Qt.openUrlExternally(modelData)
                }
            }
        }
    }

    component Fact: ColumnLayout {
        property string label
        property string value
        visible: value !== ""
        Layout.fillWidth: true
        spacing: 0
        Controls.Label { text: parent.label; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Controls.Label { Layout.fillWidth: true; text: parent.value; wrapMode: Text.Wrap }
    }
    component PeopleFact: ColumnLayout {
        property string label
        property var list: []
        visible: (list || []).length > 0
        Layout.fillWidth: true
        spacing: 0
        Controls.Label { text: parent.label; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        LinkLine {
            Layout.fillWidth: true
            links: root.people(parent.list)
            color: Kirigami.Theme.textColor
        }
    }
}
