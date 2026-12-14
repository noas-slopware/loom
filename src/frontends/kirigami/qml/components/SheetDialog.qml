import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import LoomKirigami

// Kirigami.Dialog that becomes a bottom sheet on phone widths (the window under 600 px, the same
// line the shell uses for "compact"): full width, docked to the bottom edge, at most 85 % of the
// window high. On a wide window it is the plain centred dialog, capped at 90 % of the window high.
Kirigami.Dialog {
    id: root
    readonly property Item overlay: Controls.Overlay.overlay
    readonly property bool sheet: overlay !== null && overlay.width < 600
    // Content made of FormCard delegates (the dialog's padding 0) starts its text at FormCard's horizontal padding
    // (largeSpacing + smallSpacing): the header's title and close button move to that edge, as in Kirigami Addons'
    // FormCardDialog, so the title lines up with the rows under it.
    property bool formContent: false
    Binding { target: root.header; property: "leftPadding"; value: Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing; when: root.formContent && root.header !== null; restoreMode: Binding.RestoreBindingOrValue }
    Binding { target: root.header; property: "rightPadding"; value: Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing; when: root.formContent && root.header !== null; restoreMode: Binding.RestoreBindingOrValue }

    Binding { target: root; property: "maximumHeight"; value: root.overlay ? root.overlay.height * 0.85 : 600; when: root.sheet; restoreMode: Binding.RestoreBinding }
    // A wide window: the content scrolls inside the window; without a cap a long dialog's footer ran past the bottom edge.
    Binding { target: root; property: "maximumHeight"; value: root.overlay ? Math.round(root.overlay.height * 0.9) : 700; when: !root.sheet; restoreMode: Binding.RestoreBinding }
    Binding { target: root; property: "width"; value: root.overlay ? root.overlay.width : 0; when: root.sheet; restoreMode: Binding.RestoreBindingOrValue }
    Binding { target: root; property: "x"; value: root.parent && root.overlay ? root.parent.mapFromItem(root.overlay, 0, 0).x : 0; when: root.sheet; restoreMode: Binding.RestoreBinding }
    Binding {
        target: root; property: "y"; when: root.sheet; restoreMode: Binding.RestoreBinding
        value: root.parent && root.overlay ? root.parent.mapFromItem(root.overlay, 0, root.overlay.height - root.height).y : 0
    }

    // Kirigami sizes the dialog from the content item's implicit height. A plain wrapper around a
    // ColumnLayout can keep implicit height 0, and Device Setup fills that column only after the
    // Core answers. The first fit then keeps the header and footer, and the fields stay clipped.
    function liveContentHeight() {
        const scroll = contentItem;
        const flick = scroll ? scroll.contentItem : null;
        const wrap = flick ? flick.contentItem : null;
        if (!wrap)
            return 0;
        let h = wrap.implicitHeight || 0;
        const kids = wrap.children || [];
        for (let i = 0; i < kids.length; ++i) {
            const kid = kids[i];
            if (!kid)
                continue;
            h = Math.max(h, kid.implicitHeight || 0, kid.height || 0);
        }
        return h;
    }
    // A sheet is as high as its content, up to 85 % of the window; a wide window caps at 90 %
    // and re-centers vertically when async content finishes loading.
    function fit() {
        const cap = overlay ? Math.round(overlay.height * (sheet ? 0.85 : 0.9)) : 700;
        const head = header && header.visible ? header.height : 0;
        const foot = footer && footer.visible ? footer.height : 0;
        const chrome = head + foot + topPadding + bottomPadding
            + (head > 0 ? spacing : 0) + (foot > 0 ? spacing : 0);
        const live = liveContentHeight();
        // Once the column has a real height, size from that. implicitHeight can stay
        // at the empty first layout, and a previous preferredHeight must not keep a
        // later, shorter dialog stuck tall.
        const wanted = live > 0 ? chrome + live : implicitHeight;
        const next = Math.min(wanted, cap);
        // Kirigami sizes this dialog from preferredHeight. A plain height assignment
        // is replaced on the next layout pass, which is why Device Setup stayed at
        // the header-and-footer height after its fields had already loaded.
        if (Math.abs(preferredHeight - next) > 1)
            preferredHeight = next;
        if (Math.abs(height - next) > 1)
            height = next;
        if (!sheet && parent && overlay && visible)
            y = parent.mapFromItem(overlay, 0, Math.max(0, Math.round((overlay.height - height) / 2))).y;
    }
    onImplicitHeightChanged: fit()
    onAboutToShow: fit()
    onOpenedChanged: if (opened) fit()
    onSheetChanged: fit()
    // Content that arrives after the first fit does not always change implicitHeight.
    Timer {
        interval: 100
        repeat: true
        running: root.visible
        onTriggered: root.fit()
    }

    // The footer's actions (Kirigami.Dialog's customFooterActions stays empty: its footer object outlives a replacement
    // and would keep rebuilding buttons for them).
    property list<T.Action> footerActions
    // Kirigami.Dialog's footer, with one change: the custom action buttons are made once per action and hidden or shown
    // with it, each inside a plain Item. Kirigami's own footer rebuilds every footer button whenever an action turns
    // visible or hidden (its model is the visible actions) or the action list changes, and the Breeze style's button
    // background then reads the parent of a button already taken out of the button box: "ButtonBackground.qml:19:
    // TypeError: Cannot call method 'hasOwnProperty' of null" on phones (the editors' Revert, Bookmarks, the onboarding
    // wizard, MUSE preset rename, playlist and backup edit, ...). Inside its Item a button never loses its parent.
    footer: T.Control {
        id: footerBar
        readonly property bool hasActions: {
            for (const a of root.footerActions)
                if (!(a instanceof Kirigami.Action) || a.visible)
                    return true;
            return false;
        }
        // Nothing in the footer: a rounded bottom buffer only, as Kirigami does.
        readonly property bool bufferMode: !root.footerLeadingComponent && !root.footerTrailingComponent && !footerBar.hasActions && !standardBox.visible
        implicitHeight: bufferMode ? Math.round(Kirigami.Units.smallSpacing / 2) : implicitContentHeight + topPadding + bottomPadding
        implicitWidth: footerRow.implicitWidth + leftPadding + rightPadding
        padding: !bufferMode ? Kirigami.Units.largeSpacing : 0

        contentItem: RowLayout {
            id: footerRow
            spacing: standardBox.spacing
            enabled: root.opened   // as Kirigami: no clicks during the open / close transitions
            Loader { sourceComponent: root.footerLeadingComponent }
            Item { Layout.fillWidth: true }
            Repeater {
                model: root.footerActions
                delegate: Item {
                    id: slot
                    required property T.Action modelData
                    visible: !(modelData instanceof Kirigami.Action) || modelData.visible
                    implicitWidth: button.implicitWidth
                    implicitHeight: button.implicitHeight
                    // a Button, not a ToolButton: a disabled ToolButton looks the same as an enabled one (Kirigami's note)
                    Controls.Button {
                        id: button
                        anchors.fill: parent
                        flat: root.flatFooterButtons
                        action: slot.modelData
                    }
                }
            }
            Controls.DialogButtonBox {
                id: standardBox
                standardButtons: root.standardButtons
                visible: count > 0
                padding: 0
                position: Controls.DialogButtonBox.Footer
                background: null
                onAccepted: root.accept()
                onRejected: root.reject()
                onApplied: root.applied()
                onDiscarded: root.discarded()
                onHelpRequested: root.helpRequested()
                onReset: root.reset()
            }
            Loader { sourceComponent: root.footerTrailingComponent }
        }

        background: Item {
            Kirigami.Separator {
                width: parent.width
                anchors.top: parent.top
                visible: {
                    const c = root.contentItem;
                    if (c instanceof T.Pane || c instanceof Flickable)
                        return c.height < ((c as T.Pane)?.contentHeight ?? (c as Flickable)?.contentHeight);
                    return false;
                }
            }
        }
    }
}
