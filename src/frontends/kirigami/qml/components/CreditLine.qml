import QtQuick
import LoomKirigami

// "Composed by A, B": a LinkLine of people (each opens their artist page).
// people: [{ key, name }]; label "" = names only.
LinkLine {
    property var people: []
    kind: "artist"
    links: people
}
