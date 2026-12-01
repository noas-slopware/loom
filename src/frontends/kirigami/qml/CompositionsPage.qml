import QtQuick
import LoomKirigami

// My Compositions (survey N5b, LB-64, LB-67): Composition (cover + title), Composer, Date, Period, Form, Instrumentation.
// The title says "My Classical Compositions" with the classical switch on; the Composition, Composer, Period, Form and
// Instrumentation headers carry the search glyph for that column's text filter.
TablePage {
    listName: "works"
    sortPage: "works"
    noun: "compositions"
    singular: "composition"
    menuKind: "work"
    columnFilters: true
    placeholderIcon: "view-media-playlist"
    emptyText: "You don't have any compositions in your library"
    columns: [
        { id: "title", role: "title", title: "Composition", sort: "title", flex: 3, art: true, fixed: true, filter: "title" },
        { id: "composer", role: "subtitle", title: "Composer", sort: "composer", flex: 2, filter: "composer" },
        { id: "date", role: "date", title: "Date", sort: "date", width: 6.5, tnum: true },
        { id: "period", role: "period", title: "Period", sort: "period", flex: 1, filter: "period" },
        { id: "form", role: "form", title: "Form", sort: "form", flex: 1, filter: "form" },
        { id: "instrumentation", role: "instrumentation", title: "Instrumentation", sort: "instrumentation", flex: 1.5, filter: "instrumentation" },
        { id: "recordings", role: "trailing", title: "Recordings", sort: "recordings", width: 7, off: true }
    ]
}
