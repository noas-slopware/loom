import QtQuick
import Loom
import qs.DCommon.Common

// Screens from the reference that aren't built yet.
Item {
    property string page
    readonly property var titles: ({
        genres: "Genres", liveradio: "Live Radio", listenlater: "Listen Later", tags: "Tags", history: "History",
        tracks: "My Tracks", composers: "My Composers", compositions: "My Compositions", myliveradio: "My Live Radio",
        folders: "Folders", settings: "Settings"
    })
    PageHeader {
        x: (Style.spacingXL + Style.spacingS) + Style.spacingL
        title: titles[page] || page
        subtitle: "Not built yet."
    }
}
