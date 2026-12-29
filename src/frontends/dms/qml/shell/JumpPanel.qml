import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Roon's type to jump (setup_jumpto_keys / handle_jumpto_key / jumpto_feedback_panel, browser.broo:254-363) on the
// browser pages: a printable key without modifiers starts the jump text (upper-cased, at most 10 characters),
// Backspace edits it, Enter or Esc closes the panel; the panel shows the text with a cursor, a shrinking countdown,
// and the alpha nav strip (the letters that can follow, "No suggestions available"). browserJump {page, text} finds the
// row, browserAlphaNav {page, prefix} the strip; a sort that can't jump shows Roon's "Can't jump" alert.
Rectangle {
    id: root
    property string page: ""            // the browser: albums, artists, composers, tracks, works, history, folder
    property var target: null           // the page item (jumpToIndex)
    property string text: ""
    property real countdown: 1
    readonly property bool active: text !== ""
    signal cannotJump(string title, string message)
    function key(ev) {
        if (page === "" || (ev.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) return false;
        if (ev.key === Qt.Key_Escape || ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) {
            if (!active) return false;
            close();
            return ev.key === Qt.Key_Escape;
        }
        if (ev.key === Qt.Key_Backspace) {
            if (!active) return false;
            text = text.slice(0, -1);
            if (text === "") { close(); return true; }
            send();
            return true;
        }
        const t = ev.text || "";
        if (t.length !== 1 || t === " " || t < " " || t === "/") return false;
        if (text.length >= 10) return true;
        text += t.toUpperCase();
        send();
        return true;
    }
    function type(s) { for (const c of s) { text += c.toUpperCase(); } send(); }
    function send() {
        countdown = 1;
        tick.restart();
        Roon.muse("browserJump", { page: page, text: text });
        Roon.muse("browserAlphaNav", { page: page, prefix: text });
    }
    function close() { text = ""; tick.stop(); }
    // Roon's jumpto_feedbackcount: 50 ticks of a repeating timer, then the panel goes.
    Timer { id: tick; interval: 100; repeat: true; onTriggered: { root.countdown -= 0.02; if (root.countdown <= 0) root.close(); } }
    Connections {
        target: Roon
        function onBrowserJumpChanged() {
            const j = Roon.browserJump || {};
            if (!root.active || j.page !== root.page) return;
            if (j.status === "cannotJump") { root.cannotJump(j.title || "Can't jump", j.message || "You can't quick jump using this sort method."); root.close(); return; }
            if (j.index >= 0 && root.target && root.target.jumpToIndex) root.target.jumpToIndex(j.index);
        }
    }
    readonly property var nav: Roon.browserAlphaNav || ({})
    visible: active
    width: Math.min(360, (parent ? parent.width : 400) - Style.spacingXL * 2)
    height: col.height + Style.spacingL * 2
    radius: Style.cornerRadiusL
    color: Style.inverseSurface
    Column {
        id: col
        x: Style.spacingL; y: Style.spacingL
        width: parent.width - Style.spacingL * 2
        spacing: Style.spacingS
        Row {
            spacing: 2
            LineText { text: root.text; font.pixelSize: Style.fontSizeXXLarge; font.weight: Style.fontWeightMedium; color: Style.inverseOnSurface }
            Rectangle {
                width: 2; height: Style.fontSizeXXLarge * 1.2
                color: Theme.inversePrimary
                SequentialAnimation on opacity { running: root.active; loops: Animation.Infinite; NumberAnimation { to: 0; duration: 400 } NumberAnimation { to: 1; duration: 400 } }
            }
        }
        // The countdown bar.
        Rectangle {
            width: parent.width * root.countdown
            height: 3
            radius: 1.5
            color: Theme.inversePrimary
        }
        // The alpha nav strip: the letters that can follow.
        Flow {
            width: parent.width
            spacing: Style.spacingXS
            visible: root.nav.page === root.page && String(root.nav.prefix || "").toLowerCase() === root.text.toLowerCase()
            Repeater {
                model: (root.nav.chars || []).slice(0, 26)
                delegate: Rectangle {
                    required property var modelData
                    width: Math.max(28, ch.implicitWidth + Style.spacingS * 2); height: 28
                    radius: Style.cornerRadiusXS
                    color: Style.withAlpha(Style.inverseOnSurface, chArea.containsMouse ? 0.24 : 0.12)
                    LineText { id: ch; anchors.centerIn: parent; text: String(modelData.char || "").toUpperCase(); color: Style.inverseOnSurface }
                    MouseArea { id: chArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.type(String(modelData.char || "")) }
                }
            }
            LineText { visible: !!root.nav.empty; text: root.nav.empty || ""; color: Style.inverseOnSurface; font.pixelSize: Style.fontSizeSmall }
        }
    }
}
