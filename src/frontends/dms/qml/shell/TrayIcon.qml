import QtQuick
import Qt.labs.platform as Platform
import Loom

// Roon's systray entry (hostlabel__pc_systray_*: "Show Roon", "Roon Server Settings", "Quit", SH-87) with
// Loom's name. A click on the icon shows the window. Nothing in test runs (screenshot, mock, dry run) and
// nothing when the desktop has no tray (the platform theme says so).
Item {
    id: root
    property var win
    visible: false
    Loader {
        active: !Ui.sandboxed && !!root.win
        sourceComponent: Platform.SystemTrayIcon {
            visible: available
            icon.source: "qrc:/loom/icons/codes.noa.Loom.svg"
            tooltip: Roon.arcMode ? "Loom ARC" : "Loom"
            onActivated: reason => { if (reason === Platform.SystemTrayIcon.Trigger) root.showWindow(); }
            menu: Platform.Menu {
                // The tray draws this menu. KDE's platform theme would otherwise show its window at startup.
                visible: false
                Platform.MenuItem { text: "S&how Loom"; onTriggered: root.showWindow() }
                Platform.MenuItem {
                    text: "Roon Server &Settings"
                    onTriggered: { root.showWindow(); root.win.navigate("settings", { tab: "setup" }); }
                }
                Platform.MenuSeparator {}
                Platform.MenuItem { text: "&Quit"; onTriggered: Qt.quit() }
            }
        }
    }
    function showWindow() { root.win.show(); root.win.raise(); root.win.requestActivate(); }
}
