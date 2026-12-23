import QtQuick
import QtQuick.Layouts
import LoomKirigami

// The person a page is about: portrait, eyebrow and the name as big as it fits.
ColumnLayout {
    id: root
    required property YearStyle st
    property var who: ({})
    spacing: st.px(6)

    YearFace {
        st: root.st
        name: root.who.name || ""
        imageKey: root.who.image || ""
        Layout.preferredWidth: root.st.px(root.st.wide ? 190 : root.st.card ? 130 : 116)
        Layout.preferredHeight: Layout.preferredWidth
        Layout.bottomMargin: root.st.px(12)
    }
    YearText { st: root.st; runs: root.who.eyebrow || ""; size: root.st.small; strong: true; color: root.st.accent }
    YearText { st: root.st; runs: root.who.name || ""; size: root.st.fit(root.st.wide ? 72 : 46, root.who.name, 14); strong: true }
}
