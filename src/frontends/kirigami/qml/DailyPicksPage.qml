import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Daily Picks, view all (HM-12): "Your Daily Picks (N)", the day the box was made for, a Filter and the box's full
// album grid. navArgs.boxId is the box (Home's "View all"); without it the first box. The box is read from
// Roon.home each time, so a Home that loomd reloaded at midnight shows the new day here too (HM-13).
ViewAllPage {
    id: page
    readonly property var boxes: (Roon.home && Roon.home.dailyPicksBoxes) || []
    readonly property var box: {
        const id = navArgs ? navArgs.boxId : "";
        return boxes.find(b => b.id === id) || (boxes.length > 0 ? boxes[0] : null);
    }
    heading: box ? (box.viewAllTitle || "Your Daily Picks (" + (box.albums || []).length + ")") : "Your Daily Picks"
    // The box's generated_for_date, else the local clock.
    subline: Qt.formatDate(box && box.date ? new Date(box.date + "T12:00:00") : new Date(), "MMMM d")
    albums: box ? (box.albums || []) : []
    function reload() { Roon.loadHome(); }
    Component.onCompleted: if (boxes.length === 0) Roon.loadHome()
}
