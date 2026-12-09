import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One cover in a grid or shelf (Roon's layout): rounded cover, title, the artist (each a link
// when `artists` [{key,name}] is given, else the plain `subtitle`), and Roon's album-display line
// (`detail`: album rows already carry it as `format`, "FLAC 48/24 | ∫ 5", per Customize album display).
// Badges in the cover's corner per Settings: explicit (prefs.albumExplicit), TIDAL (albumTidal),
// in library (albumInLibrary), compilation (albumCompilation), and in the top corner Roon's pick badge
// (albumPick, "Show album pick badge") and the profile's star rating (albumRating, "Show album rating"). circle = an artist (PersonAvatar).
// The Play button sits on the cover on hover (desktop) and only when playable is set; touch
// devices open the album by tapping, as Roon's mobile app does.
Item {
    id: root
    property string imageKey
    property string title
    property string subtitle
    property var artists: []
    property string detail
    property string overline            // release date above the title (streaming shelves)
    property int subtitleLines: 1       // the plain subtitle may wrap ("If you like A, B, and C")
    property bool circle: false
    property bool compilation: false
    property bool explicitContent: false
    property bool tidal: false
    property bool inLibrary: false
    property int rating: -1             // Roon's album rating (this profile's, else the editorial one), half stars 0..10 (-1 = none); shown per prefs.albumRating
    property bool ratingMine: true      // the profile's own: accent stars; an editorial rating is drawn in grey, as in Roon's cell
    property bool isPick: false         // Roon's "Pick" badge; shown per prefs.albumPick
    property bool playable: false
    property string fallbackIcon: "media-optical-audio"   // stations: "radio", playlists...
    // Right click / long press opens this item's menu (the one its ⋯ would): the kind ("album",
    // "artist", "playlist", "work"), the item's oid (a cell without one gets no menu: loomd would
    // answer for the open page) and, for an album, its key, which the menu's play entries use.
    property string menuKind
    property string menuOid
    property string menuKey
    property string menuContext: "grid"   // Roon's opener: grid, home, search
    property string menuDismiss           // a recommendation list's Core key: the menu then offers "Dismiss from this list"
    // Selecting (Roon's selection bar): the cover shows a tick, ticked ones an outline. The page decides what a click does.
    property bool selectMode: false
    property bool picked: false
    signal clicked
    signal ctrlClicked
    signal playClicked

    implicitWidth: Kirigami.Units.gridUnit * 10
    implicitHeight: art.height + Kirigami.Units.smallSpacing + texts.implicitHeight

    HoverHandler { id: hover }
    // Under the content: buttons and links on top take their own clicks.
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onPressed: menuTrigger.consumed = false
        onClicked: mouse => {
            if (menuTrigger.consumed)
                return;
            if (mouse.modifiers & Qt.ControlModifier) root.ctrlClicked();
            else root.clicked();
        }
    }
    ContextTrigger {
        id: menuTrigger
        menuKind: root.menuKind
        menuOid: root.menuOid
        menuContext: root.menuContext
        menuHint: ({ title: root.title, subtitle: root.subtitle, image: root.imageKey, round: root.circle, albumKey: root.menuKey, dismissList: root.menuDismiss })
    }

    // The cover or the round avatar, built only for the kind this cell is, and the hover Play button
    // and the corner badges only while they show: a cell is about 25 items instead of 45, and a grid
    // or a shelf has dozens of them.
    Item {
        id: art
        width: parent.width
        height: width
        Loader {
            anchors.fill: parent
            active: !root.circle
            sourceComponent: coverComp
        }
        Loader {
            anchors.fill: parent
            active: root.circle
            sourceComponent: PersonAvatar {
                name: root.title
                imageKey: root.circle ? root.imageKey : ""
            }
        }
        // An artist's tick (the round avatar has no cover component to carry it).
        Loader {
            anchors.fill: parent
            active: root.circle && root.selectMode
            sourceComponent: Item {
                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: root.picked ? Qt.alpha(Kirigami.Theme.highlightColor, 0.18) : "transparent"
                    border.width: root.picked ? 3 : 0
                    border.color: Kirigami.Theme.highlightColor
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Kirigami.Units.smallSpacing * 1.5
                    width: Kirigami.Units.iconSizes.smallMedium + 2
                    height: width
                    radius: width / 2
                    color: root.picked ? Kirigami.Theme.highlightColor : Qt.rgba(0, 0, 0, 0.45)
                    border.width: 2
                    border.color: root.picked ? Kirigami.Theme.highlightColor : "white"
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Kirigami.Units.iconSizes.small
                        height: width
                        visible: root.picked
                        source: "checkmark"
                        color: Kirigami.Theme.highlightedTextColor
                        isMask: true
                    }
                }
            }
        }
    }
    Component {
        id: coverComp
        CoverImage {
            imageKey: root.imageKey
            requestSize: 360
            fallbackIcon: root.fallbackIcon
            radius: Kirigami.Units.cornerRadius * 2
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                color: Kirigami.Theme.textColor
                opacity: hover.hovered ? 0.06 : 0
            }
            // The tick (only while selecting) and the outline of a ticked cover.
            Loader {
                anchors.fill: parent
                active: root.selectMode
                sourceComponent: Item {
                    Rectangle {
                        anchors.fill: parent
                        radius: Kirigami.Units.cornerRadius * 2
                        color: root.picked ? Qt.alpha(Kirigami.Theme.highlightColor, 0.18) : "transparent"
                        border.width: root.picked ? 3 : 0
                        border.color: Kirigami.Theme.highlightColor
                    }
                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Kirigami.Units.smallSpacing * 1.5
                        width: Kirigami.Units.iconSizes.smallMedium + 2
                        height: width
                        radius: width / 2
                        color: root.picked ? Kirigami.Theme.highlightColor : Qt.rgba(0, 0, 0, 0.45)
                        border.width: 2
                        border.color: root.picked ? Kirigami.Theme.highlightColor : "white"
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Kirigami.Units.iconSizes.small
                            height: width
                            visible: root.picked
                            source: "checkmark"
                            color: Kirigami.Theme.highlightedTextColor
                            isMask: true
                        }
                    }
                }
            }
            Loader {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: Kirigami.Units.smallSpacing
                active: hover.hovered && root.playable && !root.selectMode && !Kirigami.Settings.tabletMode && !Kirigami.Settings.isMobile
                sourceComponent: Controls.RoundButton {
                    highlighted: true
                    icon.name: "media-playback-start"
                    text: "Play now"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: root.playClicked()
                }
            }
            Loader {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: Kirigami.Units.smallSpacing
                active: (root.isPick && !!Roon.prefs.albumPick) || (root.rating > 0 && !!Roon.prefs.albumRating)
                sourceComponent: Row {
                    spacing: Kirigami.Units.smallSpacing
                    Badge { visible: root.isPick && !!Roon.prefs.albumPick; label: "Pick"; iconName: "starred-symbolic" }
                    Rectangle {
                        visible: root.rating > 0 && !!Roon.prefs.albumRating
                        height: Kirigami.Units.iconSizes.small + Kirigami.Units.smallSpacing
                        width: stars.implicitWidth + Kirigami.Units.smallSpacing * 2
                        radius: height / 2
                        color: Qt.rgba(0, 0, 0, 0.62)
                        StarRating {
                            id: stars
                            anchors.centerIn: parent
                            readOnly: true
                            value: Math.max(0, root.rating)
                            starSize: Kirigami.Units.iconSizes.small - 4
                            emptyColor: Qt.rgba(1, 1, 1, 0.45)
                            fillColor: root.ratingMine ? Kirigami.Theme.neutralTextColor : Qt.rgba(1, 1, 1, 0.85)   // editorial: grey on the dark pill
                        }
                    }
                }
            }
            Loader {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: Kirigami.Units.smallSpacing
                active: (root.explicitContent && Roon.prefs.albumExplicit !== false)
                    || (root.tidal && Roon.prefs.albumTidal !== false)
                    || (root.inLibrary && Roon.prefs.albumInLibrary !== false)
                    || (root.compilation && !!Roon.prefs.albumCompilation)
                sourceComponent: Row {
                    spacing: Kirigami.Units.smallSpacing
                    Badge { visible: root.explicitContent && Roon.prefs.albumExplicit !== false; label: "E" }
                    Badge { visible: root.tidal && Roon.prefs.albumTidal !== false; label: "TIDAL" }
                    Badge { visible: root.inLibrary && Roon.prefs.albumInLibrary !== false; iconName: "folder-music" }
                    Badge { visible: root.compilation && !!Roon.prefs.albumCompilation; iconName: "group" }
                }
            }
        }
    }

    ColumnLayout {
        id: texts
        anchors.top: art.bottom
        anchors.topMargin: Kirigami.Units.smallSpacing
        width: parent.width
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            visible: root.overline !== ""
            text: root.overline
            elide: Text.ElideRight
            color: Kirigami.Theme.disabledTextColor
            font: Ui.smallFont
        }
        Controls.Label {
            Layout.fillWidth: true
            text: root.title
            elide: Text.ElideRight
            font.weight: Font.DemiBold
            horizontalAlignment: root.circle ? Text.AlignHCenter : Text.AlignLeft
        }
        CreditLine {
            Layout.fillWidth: true
            visible: (root.artists || []).length > 0
            people: root.artists || []
            secondary: true
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            maximumLineCount: 1
            horizontalAlignment: root.circle ? Text.AlignHCenter : Text.AlignLeft
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: (root.artists || []).length === 0 && root.subtitle !== ""
            text: root.subtitle
            elide: Text.ElideRight
            wrapMode: root.subtitleLines > 1 ? Text.Wrap : Text.NoWrap
            maximumLineCount: root.subtitleLines
            color: Kirigami.Theme.disabledTextColor
            horizontalAlignment: root.circle ? Text.AlignHCenter : Text.AlignLeft
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.detail !== ""
            text: root.detail
            elide: Text.ElideRight
            color: Kirigami.Theme.disabledTextColor
            font: Ui.smallFont
            horizontalAlignment: root.circle ? Text.AlignHCenter : Text.AlignLeft
        }
    }

    component Badge: Rectangle {
        property string label
        property string iconName
        height: Kirigami.Units.iconSizes.small + Kirigami.Units.smallSpacing
        width: label !== "" ? Math.max(height, lbl.implicitWidth + Kirigami.Units.smallSpacing * 2 + (iconName !== "" ? Kirigami.Units.iconSizes.small : 0)) : height
        radius: height / 2
        color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.04)
        opacity: 0.94
        border.width: 1
        border.color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.25)
        Controls.Label {
            id: lbl
            anchors.verticalCenter: parent.verticalCenter
            x: parent.iconName !== "" ? parent.height * 0.25 + Kirigami.Units.iconSizes.small : (parent.width - width) / 2
            visible: parent.label !== ""
            text: parent.label
            color: Kirigami.Theme.textColor
            font.pointSize: Ui.smallFont.pointSize
            font.weight: Font.Bold
        }
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            x: parent.label !== "" ? parent.height * 0.25 : (parent.width - width) / 2
            visible: parent.iconName !== ""
            width: Kirigami.Units.iconSizes.small - 2
            height: width
            source: parent.iconName
            color: Kirigami.Theme.textColor
            isMask: true
        }
    }
}
