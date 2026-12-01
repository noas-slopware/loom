import QtQuick
import Loom

// Roon's scroll bubble (dynamiclist.broo: the label beside the scroll bar while the list moves): the section of the top
// row, from loomd's browserSections {page} (the running query's sections: alpha letters, or dates in the date face for the
// date sorts). An M3 badge at the pane's right edge, following the scroll position.
Rectangle {
    id: root
    property string page: ""
    property var flick: null
    readonly property var s: Roon.browserSections || ({})
    readonly property var sections: s.page === page ? (s.sections || []) : []
    property string label: ""
    function topIndex() {
        if (!flick || !flick.indexAt) return -1;
        return flick.indexAt(20, flick.contentY + 20);
    }
    function update() {
        const i = topIndex();
        if (i < 0 || sections.length === 0) return;
        let found = sections[0];
        for (const sec of sections) { if (sec.start <= i) found = sec; else break; }
        label = found.shortLabel || found.label || "";
    }
    // Any scroll (wheel, drag, the scroll bar) shows it; it goes 1.5 s after the list stops.
    Connections {
        target: root.flick
        ignoreUnknownSignals: true
        function onContentYChanged() { root.update(); root.shown = true; hideTimer.restart(); }
    }
    property bool shown: false
    Timer { id: hideTimer; interval: 1500; onTriggered: root.shown = false }
    visible: shown && label !== "" && sections.length > 1
    width: Math.max(48, txt.implicitWidth + Ui.spacingL * 2)
    height: 48
    radius: Theme.radius("l")
    color: Theme.primaryContainer
    y: !flick ? 0 : Math.max(0, Math.min(parent.height - height, (flick.contentY - flick.originY) / Math.max(1, flick.contentHeight - flick.height) * (parent.height - height)))
    StyledText {
        id: txt
        anchors.centerIn: parent
        text: root.label
        color: Theme.onPrimaryContainer
        font.pixelSize: root.s.dateBubble ? Ui.fontSizeLarge : Ui.fontSizeXLarge
        font.family: root.s.dateBubble ? Theme.displayFontFamily : Theme.fontFamily
        font.weight: Ui.fontWeightMedium
    }
}
