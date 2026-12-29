import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import qs.DCommon.Settings

Rectangle {
    width: 900
    height: 900
    color: Style.hostSurface

    Component.onCompleted: {
        Style.settings = loomTheme.shellSettings;
        Style.theme = loomTheme;
    }
    function unevenHeights() {
        const out = [];
        for (const pair of [latin, cjk]) pair.forceLayout();
        for (let i = 0; i < latin.children.length; ++i)
            if (latin.children[i].height !== cjk.children[i].height)
                out.push(latin.children[i] + " " + latin.children[i].height + " vs " + cjk.children[i].height);
        return out.join(", ");
    }
    function openMenu() {
        dropdown.showDropdownMenu();
        return dropdown.menuVisible;
    }

    Column {
        anchors.fill: parent
        anchors.margins: Style.spacingXL
        spacing: Style.spacingL

        Row {
            spacing: Style.spacingM
            DButton { text: "Play now"; iconName: "play_arrow" }
            DButton { text: "Shuffle"; iconName: "shuffle"; variant: "tonal" }
            DButton { text: "Cancel"; variant: "text" }
            DIconButton { iconName: "favorite"; variant: "tonal" }
            DSplitButton { text: "Play"; iconName: "play_arrow" }
            DFab { iconName: "search" }
        }
        DButtonGroup { model: ["Queue", "Lyrics", "Credits"]; currentIndex: 1 }
        DFilterChips { width: parent.width; model: ["Albums", "Artists", "Tracks"] }
        Row {
            spacing: Style.spacingM
            DTextField { width: 280; placeholderText: "Search" }
            DToggle { checked: true }
            DCircularWavyProgress { }
        }
        DSlider { width: 400; value: 40; startIcon: "volume_up" }
        M3WaveProgress { width: 400; height: 24; value: 0.5; isPlaying: true }
        DDropdown { id: dropdown; width: 500; text: "Theme"; options: ["Light", "Dark", "Follow DMS"]; currentValue: "Light" }
        SettingsCard {
            width: 600
            SettingsToggleRow { text: "Show signal path"; checked: true }
        }
        Row {
            id: latin
            spacing: Style.spacingM
            DButton { text: "Play now"; iconName: "play_arrow" }
            DMenuItem { text: "Start radio"; width: 160 }
            DSplitButton { text: "Queue"; iconName: "queue_music"; variant: "tonal" }
        }
        Row {
            id: cjk
            spacing: Style.spacingM
            DButton { text: "지금 재생"; iconName: "play_arrow" }
            DMenuItem { text: "라디오 시작"; width: 160 }
            DSplitButton { text: "대기열"; iconName: "queue_music"; variant: "tonal" }
        }
    }
}
