import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's MUSE intro (settings_dsp.broo, shown when the chosen filter has no panel of its own):
// the heading and two paragraphs. `compact` keeps the heading and the
// first paragraph (the filter list's header on a wide window, where the editor side has the rest).
ColumnLayout {
    id: root
    property bool compact: false
    spacing: Kirigami.Units.smallSpacing

    Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Precision audio control"; wrapMode: Text.Wrap }
    Controls.Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: "MUSE algorithmically alters the audio signal, using tools like EQ, upsampling, and more."
        color: Kirigami.Theme.disabledTextColor
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: !root.compact
        wrapMode: Text.Wrap
        text: "No system is perfect. No room is perfect. No content is perfect. Roon offers a suite of algorithms that can be used to help all of them reach their full potential."
        color: Kirigami.Theme.disabledTextColor
    }
}
