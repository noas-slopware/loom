import QtQuick
import QtQuick.Layouts
import LoomKirigami

// A text of a page, from a string or {t, s} runs: wrapped, never cut off, gone when empty.
Text {
    id: root
    required property YearStyle st
    property var runs: ""
    property int size: st.body
    property bool strong: false
    text: size >= st.px(24) ? st.html(runs).replace(/(\w)-(?=\w)/g, "$1\u2011") : st.html(runs)   // a headline never breaks inside "mid-nineties"
    textFormat: Text.StyledText
    visible: text !== ""
    color: st.fg
    font.pixelSize: size
    font.weight: strong ? Font.Bold : Font.Normal
    lineHeight: size >= st.px(24) ? 0.86 : 0.98   // Noto Sans' own line is 1.36 em, too loose for headlines
    wrapMode: Text.Wrap
    Layout.fillWidth: true
    Accessible.role: Accessible.StaticText
    Accessible.name: st.plain(runs)
}
