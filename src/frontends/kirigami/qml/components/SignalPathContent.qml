import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's signal path (the popup behind the light, and the card at the bottom of MUSE): the title
// "Signal path: <label>", the hint, then one block per available endpoint: its name, light,
// red "Clipping" and "Processing speed: Nx" (only below 100), and its stages as a vertical chain
// (title, subtitle, a small light per stage). A stage opens its "Learn more" text under it.
// Roon.signalPath: { label, endpoints [{ id, name, available, tone, clipping, processingSpeed,
// stages [{ uid, title, subtitle, tone, learnMore }] }] }.
ColumnLayout {
    id: root
    property bool showTitle: true
    readonly property var sp: Roon.signalPath || ({})
    readonly property var endpoints: (sp.endpoints || []).filter(e => e.available !== false)
    property var collapsedEp: ({})       // endpoint id -> true when folded (only with several endpoints)
    property string openStage: ""        // "<endpoint id>/<stage uid>" whose Learn more text is open

    spacing: Kirigami.Units.smallSpacing

    function speedText(v) {
        return "Processing speed: " + (Math.round(Number(v) * 10) / 10) + "x";
    }

    Kirigami.Heading {
        Layout.fillWidth: true
        visible: root.showTitle
        level: 3
        text: root.sp.label ? "Signal path: " + root.sp.label : "Signal path"
        wrapMode: Text.Wrap
    }
    Controls.Label {
        Layout.fillWidth: true
        text: "Click on any stage of the path to Learn more"
        wrapMode: Text.Wrap
        font: Ui.smallFont
        color: Kirigami.Theme.disabledTextColor
    }
    Controls.Label {
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.largeSpacing
        visible: root.endpoints.length === 0
        text: "Nothing is playing, so there is no signal path yet."
        wrapMode: Text.Wrap
        color: Kirigami.Theme.disabledTextColor
    }

    Repeater {
        model: root.endpoints
        delegate: ColumnLayout {
            id: ep
            required property var modelData
            required property int index
            readonly property bool many: root.endpoints.length > 1
            readonly property bool folded: many && !!root.collapsedEp[modelData.id]
            readonly property bool hasSpeed: modelData.processingSpeed !== null && modelData.processingSpeed !== undefined
                                             && Number(modelData.processingSpeed) < 100
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            spacing: 0

            Controls.ItemDelegate {
                Layout.fillWidth: true
                hoverEnabled: ep.many
                down: ep.many && pressed
                leftPadding: 0
                rightPadding: 0
                onClicked: if (ep.many) {
                    const c = Object.assign({}, root.collapsedEp);
                    c[ep.modelData.id] = !c[ep.modelData.id];
                    root.collapsedEp = c;
                }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon {
                        visible: ep.many
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: ep.folded ? "arrow-right" : "arrow-down"
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            text: ep.modelData.name || "Unnamed"
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: ep.hasSpeed
                            text: root.speedText(ep.modelData.processingSpeed)
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                    Controls.Label {
                        visible: !!ep.modelData.clipping
                        text: "Clipping"
                        font.weight: Font.DemiBold
                        color: Kirigami.Theme.negativeTextColor
                    }
                    SignalDot {
                        size: Kirigami.Units.iconSizes.smallMedium
                        tone: ep.modelData.clipping ? "red" : (ep.modelData.tone || "off")
                        hideOff: true
                        Controls.ToolTip.visible: ClientOptions.tooltips && (epDotHover.hovered && !!ep.modelData.label)
                        Controls.ToolTip.text: ep.modelData.clipping ? "Signal path: Clipping" : "Signal path: " + (ep.modelData.label || "")
                        HoverHandler { id: epDotHover }
                    }
                }
            }

            // Roon's "View product manual" links (popups.broo:4072): the endpoint's product and its Roon Bridge's.
            Repeater {
                model: ep.folded ? [] : [ep.modelData.productManualUrl, ep.modelData.bridgeManualUrl].filter(u => !!u)
                delegate: Controls.Label {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    text: "<a href=\"" + modelData + "\">View product manual</a>"
                    textFormat: Text.StyledText
                    linkColor: Kirigami.Theme.linkColor
                    onLinkActivated: link => Qt.openUrlExternally(link)
                    HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
                }
            }

            Repeater {
                model: ep.folded ? [] : (ep.modelData.stages || [])
                delegate: ColumnLayout {
                    id: st
                    required property var modelData
                    required property int index
                    readonly property string stageKey: ep.modelData.id + "/" + modelData.uid
                    readonly property bool open: root.openStage === stageKey
                    readonly property bool last: index === (ep.modelData.stages || []).length - 1
                    Layout.fillWidth: true
                    spacing: 0

                    Controls.ItemDelegate {
                        id: stRow
                        Layout.fillWidth: true
                        leftPadding: 0
                        rightPadding: 0
                        topPadding: 0
                        bottomPadding: 0
                        highlighted: st.open
                        onClicked: root.openStage = st.open ? "" : st.stageKey
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            // The rail: a ring on the first stage, a dot on the others, joined by a line.
                            Item {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.fillHeight: true
                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 2
                                    color: Kirigami.Theme.disabledTextColor
                                    opacity: 0.45
                                    y: st.index === 0 ? parent.height / 2 : 0
                                    height: (st.last ? parent.height / 2 : parent.height) - (st.index === 0 ? parent.height / 2 : 0) + (st.last ? 0 : 0)
                                    visible: !(st.index === 0 && st.last)
                                }
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: st.index === 0 ? Kirigami.Units.iconSizes.smallMedium : Kirigami.Units.smallSpacing * 2
                                    height: width
                                    radius: width / 2
                                    color: st.index === 0 ? Kirigami.Theme.backgroundColor : Kirigami.Theme.disabledTextColor
                                    border.width: st.index === 0 ? 2 : 0
                                    border.color: Kirigami.Theme.disabledTextColor
                                }
                            }
                            // Roon's leading bubble: the source's format in caps, an output's streaming kind, MQA, the
                            // final output (loomd's `bubble`); other stages have only the rail.
                            Item {
                                readonly property string bubble: st.modelData.bubble || ""
                                readonly property string format: st.index === 0 && bubble === "" ? String(st.modelData.subtitle || "").split(" ")[0].toUpperCase() : ""
                                readonly property var icons: ({
                                    signal_path_meridian: "audio-speakers", signal_path_airplay: "network-wireless", signal_path_devialet: "audio-speakers",
                                    signal_path_sonos: "audio-speakers", signal_path_kef: "audio-speakers", signal_path_songcast_direct: "network-wired",
                                    signal_path_roonspeakers: "audio-card", signal_path_default_output: "audio-speakers"
                                })
                                visible: bubble !== "" || format !== ""
                                Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                                Kirigami.Icon {
                                    anchors.fill: parent
                                    visible: !!parent.icons[parent.bubble]
                                    source: parent.icons[parent.bubble] || ""
                                }
                                Controls.Label {
                                    anchors.centerIn: parent
                                    visible: parent.bubble === "signal_path_mqa" || parent.format !== ""
                                    text: parent.bubble === "signal_path_mqa" ? "MQA" : parent.format
                                    font: Ui.smallFont
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: Kirigami.Units.smallSpacing + 2
                                Layout.bottomMargin: Kirigami.Units.smallSpacing + 2
                                spacing: 0
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: st.modelData.title || ""
                                    wrapMode: Text.Wrap
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    visible: !!st.modelData.subtitle
                                    text: st.modelData.subtitle || ""
                                    wrapMode: Text.Wrap
                                    font: Ui.smallFont
                                    color: Kirigami.Theme.disabledTextColor
                                }
                            }
                            SignalDot {
                                Layout.alignment: Qt.AlignVCenter
                                size: Kirigami.Units.iconSizes.smallMedium
                                tone: st.modelData.tone || "off"
                                hideOff: true
                                Controls.ToolTip.visible: ClientOptions.tooltips && (stDotHover.hovered && !!st.modelData.label)
                                Controls.ToolTip.text: st.modelData.label || ""
                                HoverHandler { id: stDotHover }
                            }
                        }
                    }
                    // Learn more: Roon opens a second popup, here the text opens under the stage.
                    Controls.Label {
                        Layout.fillWidth: true
                        Layout.leftMargin: Kirigami.Units.iconSizes.smallMedium + Kirigami.Units.largeSpacing
                        Layout.bottomMargin: Kirigami.Units.largeSpacing
                        visible: st.open
                        text: st.modelData.learnMore || "No further details for this stage."
                        wrapMode: Text.Wrap
                        font: Ui.smallFont
                    }
                }
            }
        }
    }
}
