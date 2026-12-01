import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "EditUtil.js" as U

// Roon's date helper (edit.broo:1595-1629): boxes "YYYY" "MM" "DD" captioned Year, Month, Day. With `withTime` (the import date)
// also Hour, Minute, Second. `text` is "YYYY[-MM[-DD]]" or "YYYY-MM-DDTHH:MM:SS"; edited(value) when the user types.
Flow {
    id: root
    property string text: ""
    property bool withTime: false
    readonly property bool valid: withTime ? (text === "" || U.dateTimeOk(text)) : U.dateOk(text)
    signal edited(string value)

    property var parts: U.parseDate("")
    readonly property var cells: withTime
        ? [{ cap: "Year", ph: "YYYY", n: 4 }, { cap: "Month", ph: "MM", n: 2 }, { cap: "Day", ph: "DD", n: 2 },
           { cap: "Hour", ph: "HH", n: 2 }, { cap: "Minute", ph: "MM", n: 2 }, { cap: "Second", ph: "SS", n: 2 }]
        : [{ cap: "Year", ph: "YYYY", n: 4 }, { cap: "Month", ph: "MM", n: 2 }, { cap: "Day", ph: "DD", n: 2 }]

    spacing: Kirigami.Units.largeSpacing
    onTextChanged: if (U.composeDate(parts, withTime) !== text) parts = U.parseDate(text)
    Component.onCompleted: parts = U.parseDate(text)

    Repeater {
        model: root.cells
        delegate: ColumnLayout {
            id: cell
            required property int index
            required property var modelData
            spacing: 0
            Controls.TextField {
                id: box
                Layout.preferredWidth: Kirigami.Units.gridUnit * (cell.modelData.n === 4 ? 4.2 : 3)
                enabled: root.enabled
                text: root.parts[cell.index]
                placeholderText: cell.modelData.ph
                maximumLength: cell.modelData.n
                inputMethodHints: Qt.ImhDigitsOnly
                validator: RegularExpressionValidator { regularExpression: /^\d*$/ }
                horizontalAlignment: Text.AlignHCenter
                color: root.valid ? Kirigami.Theme.textColor : Kirigami.Theme.negativeTextColor
                onTextEdited: {
                    const p = root.parts.slice();
                    p[cell.index] = text;
                    root.parts = p;
                    root.edited(U.composeDate(p, root.withTime));
                }
            }
            Controls.Label {
                Layout.alignment: Qt.AlignHCenter
                text: cell.modelData.cap
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
}
