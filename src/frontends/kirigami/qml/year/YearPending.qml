import QtQuick

// Counts a picture into its page's `loading` for as long as it is on its way, so a share card is drawn with all of them.
QtObject {
    id: root
    required property YearStyle st
    property int status: Image.Null
    readonly property bool busy: status === Image.Loading
    property bool counted: false
    function count() {
        if (busy === counted)
            return;
        counted = busy;
        st.loading += busy ? 1 : -1;
    }
    onBusyChanged: count()
    Component.onCompleted: count()
    Component.onDestruction: if (counted && st) st.loading -= 1
}
