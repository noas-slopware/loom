import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's artist facts (DT-54, `artistmetadata`): "Born" (or "Formed" for a group) with the date, " (aged N)" and the place,
// "Died" (or "Disbanded"), "Also known as", the relatives lists ("Married to", "Grandchild of", "Grandparent of", "Parent of",
// "Child of", "Sibling of", "Relative of", "Studied with", "Member of", "Members of <name>") and "Around the web".
Flow {
    id: facts
    property var ar: ({})
    readonly property var relatives: ar.relatives || []
    readonly property var links: ar.links || []
    spacing: Kirigami.Units.gridUnit * 1.5
    visible: !!(ar.born || ar.from || ar.died || ar.aka || relatives.length || (ar.memberOf || []).length || (ar.members || []).length || links.length)

    readonly property var siteNames: [
        ["wikipedia.org", "Wikipedia", "accessories-dictionary"], ["youtube.com", "YouTube", "video-x-generic"],
        ["youtu.be", "YouTube", "video-x-generic"], ["nicovideo.jp", "niconico", "video-x-generic"],
        ["tiktok.com", "TikTok", "video-x-generic"], ["x.com", "Twitter", "user-group-properties"],
        ["twitter.com", "Twitter", "user-group-properties"], ["instagram.com", "Instagram", "user-group-properties"],
        ["facebook.com", "Facebook", "user-group-properties"], ["bsky.app", "Bluesky", "user-group-properties"],
        ["soundcloud.com", "SoundCloud", "folder-music"], ["bandcamp.com", "Bandcamp", "folder-music"],
        ["spotify.com", "Spotify", "folder-music"], ["apple.com", "Apple Music", "folder-music"],
        ["qobuz.com", "Qobuz", "folder-music"], ["tidal.com", "TIDAL", "folder-music"],
        ["discogs.com", "Discogs", "media-optical"], ["musicbrainz.org", "MusicBrainz", "media-optical"],
        ["allmusic.com", "AllMusic", "media-optical"], ["pixiv.net", "pixiv", "applications-graphics"],
        ["linktr.ee", "Linktree", "globe"]]

    // " (aged N)" of a person who is alive: the born text when it holds a whole date.
    function agedText() {
        if (ar.isGroup || ar.died || !ar.born)
            return "";
        const t = Date.parse(String(ar.born));
        if (isNaN(t) || !/\d{1,2}\s+\w+\s+\d{4}/.test(String(ar.born)))
            return "";
        const b = new Date(t), now = new Date();
        let age = now.getFullYear() - b.getFullYear();
        if (now.getMonth() < b.getMonth() || (now.getMonth() === b.getMonth() && now.getDate() < b.getDate()))
            age--;
        return age > 0 ? " (aged " + age + ")" : "";
    }

    component Fact: ColumnLayout {
        property string label
        property string value
        visible: value !== ""
        spacing: 0
        Controls.Label { text: parent.label; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Controls.Label { Layout.maximumWidth: Kirigami.Units.gridUnit * 20; text: parent.value; wrapMode: Text.Wrap }
    }

    Fact { label: facts.ar.isGroup ? "Formed" : "Born"; value: [(facts.ar.born || "") + facts.agedText(), facts.ar.from || ""].filter(x => x).join(" · ") }
    Fact { label: facts.ar.isGroup ? "Disbanded" : "Died"; value: [facts.ar.died || "", facts.ar.diedPlace || ""].filter(x => x).join(" · ") }
    Fact { label: "Also known as"; value: facts.ar.aka || "" }
    Repeater {
        model: facts.relatives.length > 0 ? facts.relatives
               : [{ heading: "Member of", people: facts.ar.memberOf || [] }, { heading: "Members of " + (facts.ar.name || ""), people: facts.ar.isGroup ? (facts.ar.members || []) : [] }]
        delegate: ColumnLayout {
            id: relItem
            required property var modelData
            visible: (modelData.people || []).length > 0
            width: Math.min(implicitWidth, Kirigami.Units.gridUnit * 24, facts.width)
            spacing: 0
            Controls.Label { text: relItem.modelData.heading || ""; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            LinkLine {
                Layout.fillWidth: true
                links: (relItem.modelData.people || []).map(p => typeof p === "string" ? { name: p } : p)
                color: Kirigami.Theme.textColor
            }
        }
    }
    ColumnLayout {
        visible: facts.links.length > 0
        width: Math.min(implicitWidth, Kirigami.Units.gridUnit * 24, facts.width)
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { text: "Around the web"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Flow {
            Layout.preferredWidth: Math.min(Kirigami.Units.gridUnit * 36, facts.width)
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: facts.links
                delegate: Kirigami.Chip {
                    required property string modelData
                    readonly property string host: modelData.replace(/^https?:\/\/(www\.)?/, "").split("/")[0].toLowerCase()
                    readonly property var site: facts.siteNames.find(s => host === s[0] || host.endsWith("." + s[0])) || [host, host, "globe"]
                    text: site[1]
                    icon.name: site[2]
                    closable: false
                    onClicked: Qt.openUrlExternally(modelData)
                }
            }
        }
    }
}
