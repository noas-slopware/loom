import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

TablePage {
    rows: Roon.library("works"); noun: "compositions"; placeholderIcon: "library_music"; sortPage: "works"
    // Roon's classical switch (workbrowser_classical_toggle; "Show Only classical compositions" is Roon's casing).
    readonly property bool classicalOnly: !!(Roon.browserViews.works && Roon.browserViews.works.classical)
    title: classicalOnly ? "My Classical Compositions" : "My Compositions"
    titleExtra: Component {
        LoomButton {
            variant: "text"; buttonHeight: Style.buttonHeightXS
            text: Roon.browserViews.works && Roon.browserViews.works.classical ? "Show all compositions" : "Show Only classical compositions"
            onClicked: Roon.setBrowserView("works", Object.assign({}, Roon.browserViews.works || {}, { classical: !(Roon.browserViews.works && Roon.browserViews.works.classical) }))
        }
    }
    browserPage: "works"
    selectRole: "oid"; selSurface: "works"; selKind: "work"; selPage: "works"; selContext: "grid"
    // [N5b]: Composition ascending by default. filterKey: Roon's per-column search (view.columns).
    columns: [
        { role: "title", title: "Composition", sort: "title", flex: 3, art: true, heart: true, filterKey: "title" },
        { role: "subtitle", title: "Composer", sort: "composer", flex: 2, filterKey: "composer" },
        { role: "date", title: "Date", sort: "date", width: 104, tnum: true },
        { role: "period", title: "Period", sort: "period", flex: 1, filterKey: "period" },
        { role: "form", title: "Form", sort: "form", flex: 1, filterKey: "form" },
        { role: "instrumentation", title: "Instrumentation", sort: "instrumentation", flex: 1.5, filterKey: "instrumentation" },
        { role: "trailing", title: "Recordings", sort: "recordings", width: 120, tnum: true }
    ]
    onActivated: row => win.openWork(row.key)
    onHeartClicked: row => Roon.itemAction("work", String(row.oid || ""), row.favorite ? "unfavorite" : "favorite")
    showMore: true
    onMoreRequested: (row, anchor) => Ui.itemMenu("work", row.oid || "", anchor, { context: "grid", title: row.title || "", subtitle: row.subtitle || "", image: row.image || "" })
}
