import QtQuick
import LoomKirigami

// My Compositions (survey N5b): Composition (cover + title), Composer, Date, Period, Form, Instrumentation.
TablePage {
    listName: "works"
    sortPage: "works"
    noun: "compositions"
    menuKind: "work"
    filterable: true
    placeholderIcon: "view-media-playlist"
    emptyText: "No compositions found."
    columns: [
        { id: "title", role: "title", title: "Composition", sort: "title", flex: 3, art: true, fixed: true },
        { id: "composer", role: "subtitle", title: "Composer", sort: "composer", flex: 2 },
        { id: "date", role: "date", title: "Date", sort: "date", width: 6.5, tnum: true },
        { id: "period", role: "period", title: "Period", sort: "period", flex: 1 },
        { id: "form", role: "form", title: "Form", sort: "form", flex: 1 },
        { id: "instrumentation", role: "instrumentation", title: "Instrumentation", sort: "instrumentation", flex: 1.5 },
        { id: "recordings", role: "trailing", title: "Recordings", sort: "", width: 7, off: true }
    ]
}
