import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// The scroll bar of a browser list (LB-123, dynamiclist.broo scrollhandle): it shows on hover, drag or wheel, drag is
// proportional, and while it is dragged a bubble beside it names the section the top row is in (the alpha letter, or the
// date for the date sorts) and a ruler of the section labels runs along the bar. The sections come from loomd
// (browserSections {page}: [{label, shortLabel, count, start}], dateBubble), asked again after a sort or a view change.
//   Controls.ScrollBar.vertical: SectionScrollBar { page: "albums"; view: grid }
Controls.ScrollBar {
    id: bar
    property string page: ""
    property Item view: null
    readonly property var info: (Roon.browserSections && Roon.browserSections.page === page) ? Roon.browserSections : ({})
    readonly property var sections: info.sections || []
    readonly property bool dateBubble: !!info.dateBubble
    readonly property int total: view && view.count ? view.count : 0
    property int topIndex: 0
    readonly property string label: {
        let found = "";
        for (let i = 0; i < sections.length; i++) {
            if (sections[i].start <= topIndex)
                found = sections[i].label;
            else
                break;
        }
        return found;
    }
    readonly property bool dragging: pressed

    policy: Controls.ScrollBar.AsNeeded
    interactive: true

    function refresh() {
        if (page !== "")
            Roon.muse("browserSections", { page: page });
    }
    function track() {
        if (!view)
            return;
        const header = view.headerItem ? view.headerItem.height : 0;
        const y = Math.max(view.contentY, header > 0 ? header : 0) + Kirigami.Units.smallSpacing;
        const i = view.indexAt(view.width / 4, y);
        topIndex = i >= 0 ? i : 0;
    }

    Component.onCompleted: refresh()
    Connections {
        target: bar.view
        function onContentYChanged() { if (bar.pressed || bar.active) bar.track(); }
        function onCountChanged() { askLater.restart(); }
    }
    Connections {
        target: Roon
        function onSortsChanged() { askLater.restart(); }
    }
    Timer { id: askLater; interval: 400; onTriggered: bar.refresh() }

    // The bubble with the section label, beside the handle while the bar is in use.
    Rectangle {
        id: bubble
        visible: (bar.pressed || bar.active) && bar.label !== ""
        x: -width - Kirigami.Units.smallSpacing
        y: Math.max(0, Math.min(bar.height - height, (bar.position + bar.size / 2) * bar.height - height / 2))
        width: Math.max(height, bubbleText.implicitWidth + Kirigami.Units.largeSpacing * 2)
        height: Kirigami.Units.gridUnit * 2.2
        radius: height / 2
        color: Kirigami.Theme.highlightColor
        Controls.Label {
            id: bubbleText
            anchors.centerIn: parent
            text: bar.label
            color: Kirigami.Theme.highlightedTextColor
            font.weight: Font.Bold
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * (bar.dateBubble ? 0.95 : 1.25)
        }
    }

    // The ruler: each section's short label at its place along the bar, drawn while it is dragged.
    Repeater {
        model: bar.pressed && bar.total > 0 && bar.sections.length > 1 ? bar.sections : []
        delegate: Controls.Label {
            required property var modelData
            required property int index
            // Thin the labels out when there are more of them than room.
            readonly property int step: Math.max(1, Math.ceil(bar.sections.length * (implicitHeight + 2) / Math.max(1, bar.height)))
            visible: index % step === 0
            x: -width - Kirigami.Units.gridUnit * 3.5
            y: bar.height * modelData.start / bar.total
            text: modelData.shortLabel || modelData.label
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
        }
    }
}
