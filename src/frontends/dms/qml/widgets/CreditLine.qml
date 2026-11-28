import QtQuick
import Loom

// "Composed by A, B": a LinkLine of people. people: [{ key, name }]; a click emits
// openArtist(key). label "" = names only.
LinkLine {
    property var people: []
    signal openArtist(string key)
    links: people
    onActivated: key => openArtist(key)
}
