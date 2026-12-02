import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's type-to-jump (SH-13, LB-09; browser.broo setup_jumpto_keys / jumpto_feedback_panel). A page owns one:
//   JumpPanel { id: jump; page: "albums"; view: grid }   (and on the view: Keys.onPressed: ev => ev.accepted = jump.handleKey(ev))
// and the panel does the rest. A printable key with no modifier (not Space) on the list starts the jump text
// (at most 10 characters, upper case), Backspace takes a character off, Enter closes it (and is not eaten
// otherwise), Esc closes it. The panel shows the text with a blinking cursor, a countdown bar that shrinks to
// nothing and closes it, and the alpha_nav strip of letters that can follow. Every change asks loomd
// (browserJump / browserAlphaNav) and scrolls the list to the row loomd answers with. When the sort cannot
// jump, loomd answers "cannotJump" and an alert says why.
Item {
    id: root
    property string page: ""
    property Item view: null              // the GridView / ListView to scroll (positionViewAtIndex)
    property string text: ""
    property bool shown: false
    property bool awaiting: false         // a browserJump is on its way for `text`
    readonly property var jump: Roon.browserJump || ({})
    readonly property var nav: Roon.browserAlphaNav || ({})
    readonly property int ticks: 50       // Roon's jumpto_feedbackcount
    property int remaining: 0
    readonly property bool navFresh: nav.page === page && String(nav.prefix || "").toLowerCase() === text.toLowerCase()
    readonly property var chars: navFresh ? (nav.chars || []) : []
    readonly property string noSuggestions: navFresh && chars.length === 0 ? (nav.empty || "No suggestions available") : ""
    readonly property alias popup: panel

    width: 0
    height: 0

    function close() {
        shown = false;
        awaiting = false;
        text = "";
        countdown.stop();
    }
    function ask() {
        if (text === "") {
            close();
            return;
        }
        awaiting = true;
        remaining = ticks;
        countdown.restart();
        Roon.muse("browserJump", { page: root.page, text: root.text });
        Roon.muse("browserAlphaNav", { page: root.page, prefix: root.text.toLowerCase() });
    }
    function add(ch) {
        if (text.length >= 10)
            return;
        text = text + ch.toUpperCase();
        shown = true;
        ask();
    }
    function backspace() {
        text = text.slice(0, -1);
        if (text === "")
            close();
        else
            ask();
    }
    // The page's Keys.onPressed hands every key here; true when the panel used it.
    function handleKey(ev) {
        const mods = ev.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier);
        if (mods)
            return false;
        if (shown) {
            if (ev.key === Qt.Key_Backspace) { backspace(); return true; }
            if (ev.key === Qt.Key_Escape) { close(); return true; }
            if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) { close(); return false; }
            if (ev.key === Qt.Key_Space) { close(); return true; }
        }
        if (ev.text.length === 1 && ev.key !== Qt.Key_Space && ev.text.charCodeAt(0) > 32 && ev.text !== "/") {
            add(ev.text);
            return true;
        }
        return false;
    }
    // Screenshot hook: type "KA" and apply whatever loomd (the mock snapshot) answered.
    function shotType(t) {
        text = String(t || "KA").toUpperCase();
        shown = true;
        ask();
    }

    function react() {
        if (!awaiting || jump.page !== page || String(jump.text || "").toUpperCase() !== text.toUpperCase())
            return;
        awaiting = false;
        if (jump.status === "cannotJump") {
            cannot.title = jump.title || "Can't jump";
            cannot.subtitle = jump.message || "You can't quick jump using this sort method.";
            close();
            cannot.open();
        } else if (jump.index >= 0 && view) {
            view.positionViewAtIndex(jump.index, 0);   // Beginning, for a GridView and a ListView
        }
    }
    Connections {
        target: Roon
        function onBrowserJumpChanged() { root.react(); }
    }

    Timer {
        id: countdown
        interval: 60
        repeat: true
        onTriggered: {
            root.remaining--;
            if (root.remaining <= 0)
                root.close();
        }
    }

    Kirigami.PromptDialog {
        id: cannot
        standardButtons: Kirigami.Dialog.Ok
    }

    Controls.Popup {
        id: panel
        parent: Controls.Overlay.overlay
        visible: root.shown
        closePolicy: Controls.Popup.NoAutoClose
        modal: false
        focus: false
        x: Math.round((parent.width - width) / 2)
        y: parent.height - height - Kirigami.Units.gridUnit * 5
        width: Math.min(parent.width - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 22)
        padding: Kirigami.Units.largeSpacing
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Kirigami.Units.shortDuration } }
        exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Kirigami.Units.shortDuration } }
        background: Rectangle {
            radius: Kirigami.Units.cornerRadius * 2
            color: Kirigami.Theme.backgroundColor
            border.width: 1
            border.color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.2)
        }
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            RowLayout {
                Layout.fillWidth: true
                Controls.Label {
                    id: typed
                    text: root.text
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.8
                    font.weight: Font.DemiBold
                    color: Kirigami.Theme.textColor
                }
                Rectangle {
                    id: cursor
                    Layout.preferredWidth: 2
                    Layout.preferredHeight: typed.implicitHeight * 0.8
                    color: Kirigami.Theme.highlightColor
                    SequentialAnimation on opacity {
                        running: root.shown
                        loops: Animation.Infinite
                        NumberAnimation { to: 0; duration: 450 }
                        NumberAnimation { to: 1; duration: 450 }
                    }
                }
                Item { Layout.fillWidth: true }
                Controls.ToolButton {
                    icon.name: "edit-clear-locationbar-rtl"
                    text: "Backspace"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: "Backspace"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: root.backspace()
                }
                Controls.ToolButton {
                    icon.name: "window-close-symbolic"
                    text: "Close"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: "Close (Esc)"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: root.close()
                }
            }
            // The alpha_nav strip: the letters that can follow, each a jump of its own.
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                visible: root.chars.length > 0
                Repeater {
                    model: root.chars
                    delegate: Controls.Button {
                        required property var modelData
                        text: String(modelData.char || "").toUpperCase()
                        flat: true
                        implicitWidth: Kirigami.Units.gridUnit * 2
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: modelData.count + (modelData.count === 1 ? " item" : " items")
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: root.add(modelData.char)
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: root.noSuggestions !== ""
                text: root.noSuggestions
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.Label {
                Layout.fillWidth: true
                text: "BACKSPACE edits, ENTER or ESC closes."
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
            // Roon's shrinking countdown bar.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 3
                radius: 1.5
                color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.12)
                Rectangle {
                    height: parent.height
                    radius: parent.radius
                    width: parent.width * Math.max(0, Math.min(1, root.remaining / root.ticks))
                    color: Kirigami.Theme.highlightColor
                    Behavior on width { NumberAnimation { duration: 60 } }
                }
            }
        }
    }
}
