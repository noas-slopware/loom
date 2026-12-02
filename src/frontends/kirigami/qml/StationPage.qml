import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A Live Radio station (Roon's internetradiodetails.broo, SV-66 to SV-70): the header (picture, name, "frequency band" and
// location, the Explicit and Ad-free badges), Add to library / the station menu, the categories as small buttons, Website,
// Keywords, Description and the Streams (play, format, URL, "Default stream" or "Make default"). Opened with
// Router.window.go("station", {key: <a station row's key>}); radioStationOpen {key} fills Roon.radioStation, which loomd keeps
// current. A failed load shows Roon's own title and text.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property string requestedKey: ""
    readonly property var st: Roon.radioStation || ({})
    // The prop still holds the last station until loomd's loading stub for this one arrives.
    readonly property bool mine: requestedKey === "" || String(st.key || "") === requestedKey
    readonly property bool loading: !mine || st.loading === true
    readonly property bool failed: mine && st.failed === true
    readonly property var streams: st.streams || []
    readonly property var categories: st.categories || []
    readonly property var keywords: st.keywords || []
    readonly property bool compact: root.compact
    title: loading || !st.name ? "Station" : st.name

    function open() {
        const k = navArgs && (navArgs.key || navArgs.oid) ? String(navArgs.key || navArgs.oid) : "";
        requestedKey = k;
        if (k !== "")
            Roon.muse("radioStationOpen", { key: k });
    }
    function reload() { open(); }
    onNavArgsChanged: open()
    Component.onDestruction: Roon.muse("radioStationClose")

    // Long press on the name copies it.
    function copyName() {
        clip.text = st.name || "";
        clip.selectAll();
        clip.copy();
        const ok = clip.text !== "";
        if (Router.window)
            Router.window.showPassiveNotification(ok ? "Copied to clipboard" : "Failed to copy to clipboard");
    }
    TextEdit { id: clip; visible: false }
    StationEditDialog { id: editor }

    // Screenshot / call-check hook ("station@shotOpen@<key>"): open that station, as a row's click does.
    function shotOpen(k) { navArgs = { key: k }; }
    // Screenshot hook ("station@shotEdit"): the editor open on this station.
    function shotEdit() { editor.openFor(String(st.key || "")); }

    readonly property var meta: [st.frequencyBand, st.location].filter(x => !!x)
    readonly property string metaText: {
        const fb = st.frequencyBand || "";
        const loc = st.location || "";
        return [fb, loc].filter(x => x !== "").join(" · ");
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing * 1.5

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Kirigami.Units.gridUnit * 3
            visible: page.loading
            running: visible
        }
        // SV-70: Roon's load failure.
        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit * 3
            visible: page.failed
            icon.name: "network-disconnect"
            text: (page.st.error && page.st.error.title) || "Error loading station"
            explanation: (page.st.error && page.st.error.text) || ""
            helpfulAction: Kirigami.Action { text: "Try again"; icon.name: "view-refresh"; onTriggered: page.open() }
        }

        // ---- header (SV-66, SV-67)
        GridLayout {
            visible: !page.loading && !page.failed
            Layout.fillWidth: true
            columns: page.compact ? 1 : 2
            columnSpacing: Kirigami.Units.gridUnit
            rowSpacing: Kirigami.Units.largeSpacing
            CoverImage {
                Layout.preferredWidth: page.compact ? Kirigami.Units.gridUnit * 10 : Kirigami.Units.gridUnit * 11
                Layout.preferredHeight: Layout.preferredWidth
                Layout.alignment: page.compact ? Qt.AlignHCenter : Qt.AlignTop
                imageKey: page.st.image || ""
                requestSize: 480
                radius: Kirigami.Units.cornerRadius * 2
                shadow: true
                fallbackIcon: "radio"
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 1
                    text: page.st.name || ""
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    horizontalAlignment: page.compact ? Text.AlignHCenter : Text.AlignLeft
                    TapHandler { onLongPressed: page.copyName() }
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: page.metaText !== ""
                    text: page.metaText
                    color: Kirigami.Theme.disabledTextColor
                    wrapMode: Text.Wrap
                    horizontalAlignment: page.compact ? Text.AlignHCenter : Text.AlignLeft
                }
                RowLayout {
                    visible: page.st.explicit === true || page.st.adFree === true
                    Layout.alignment: page.compact ? Qt.AlignHCenter : Qt.AlignLeft
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Chip { visible: page.st.explicit === true; text: "Explicit"; closable: false; checkable: false; icon.name: "dialog-warning-symbolic"; hoverEnabled: false }
                    Kirigami.Chip { visible: page.st.adFree === true; text: "Ad-free"; closable: false; checkable: false; icon.name: "checkmark"; hoverEnabled: false }
                }
                RowLayout {
                    Layout.alignment: page.compact ? Qt.AlignHCenter : Qt.AlignLeft
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Button {
                        visible: page.st.inLibrary !== true
                        highlighted: true
                        icon.name: "bookmark-new"
                        text: "Add to library"
                        onClicked: Roon.muse("stationLibrary", { oid: page.st.oid, add: true })
                    }
                    Controls.Button {
                        visible: page.st.editable === true
                        icon.name: "document-edit"
                        text: "Edit station"
                        onClicked: editor.openFor(String(page.st.key || ""))
                    }
                    Controls.ToolButton {
                        icon.name: "overflow-menu"
                        text: "More"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: if (Router.window)
                            Router.window.openContextMenu("station", String(page.st.oid || ""), { context: "stationPage", key: String(page.st.key || ""), title: page.st.name || "", subtitle: page.st.location || "", image: page.st.image || "" })
                    }
                }
            }
        }

        // ---- categories, Website, Keywords, Description (SV-68)
        ColumnLayout {
            visible: !page.loading && !page.failed
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Flow {
                visible: page.categories.length > 0
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: page.categories
                    delegate: Controls.Button {
                        required property var modelData
                        text: modelData.title || ""
                        onClicked: Router.window.go("radiostations", { category: modelData.key, title: modelData.title })
                    }
                }
            }
            ColumnLayout {
                visible: !!page.st.website
                Layout.fillWidth: true
                spacing: 0
                Kirigami.Heading { level: 4; text: "Website" }
                LinkText {
                    Layout.fillWidth: true
                    text: page.st.website || ""
                    href: page.st.website || ""
                    baseColor: Kirigami.Theme.linkColor
                }
            }
            ColumnLayout {
                visible: page.keywords.length > 0
                Layout.fillWidth: true
                spacing: 0
                Kirigami.Heading { level: 4; text: "Keywords" }
                Controls.Label { Layout.fillWidth: true; text: page.keywords.join(", "); wrapMode: Text.Wrap }
            }
            ColumnLayout {
                visible: !!page.st.description
                Layout.fillWidth: true
                spacing: 0
                Kirigami.Heading { level: 4; text: "Description" }
                Controls.Label { Layout.fillWidth: true; text: page.st.description || ""; wrapMode: Text.Wrap }
            }
        }

        // ---- Streams (SV-69)
        ColumnLayout {
            visible: !page.loading && !page.failed && page.streams.length > 0
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Heading { level: 2; text: "Streams" }
            Repeater {
                model: page.streams
                delegate: Controls.ItemDelegate {
                    id: sr
                    required property var modelData
                    Layout.fillWidth: true
                    hoverEnabled: false
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Controls.RoundButton {
                            enabled: sr.modelData.available !== false
                            highlighted: true
                            icon.name: "media-playback-start"
                            text: "Play " + (sr.modelData.format || "stream")
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: Roon.muse("radioStreamPlay", { oid: sr.modelData.oid })
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label {
                                Layout.fillWidth: true
                                text: sr.modelData.format || ""
                                font.weight: Font.DemiBold
                                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                                color: Kirigami.Theme.highlightColor
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: sr.modelData.url || ""
                                color: Kirigami.Theme.disabledTextColor
                                elide: Text.ElideMiddle
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: sr.modelData.available === false
                                text: sr.modelData.unavailableText || "This stream is unavailable in your country"
                                color: Kirigami.Theme.negativeTextColor
                                wrapMode: Text.Wrap
                            }
                        }
                        Controls.Label {
                            visible: sr.modelData["default"] === true
                            text: "Default stream"
                            font.weight: Font.DemiBold
                        }
                        Controls.Button {
                            visible: sr.modelData["default"] !== true
                            flat: true
                            text: "Make default"
                            onClicked: Roon.muse("radioStreamDefault", { oid: sr.modelData.oid })
                        }
                    }
                }
            }
        }
    }
}
