import QtQuick
import qs.DCommon.Widgets

// A click hides the button's tooltip until the pointer leaves: it would sit over a menu the button opened.
Connections {
    required property StyledButton button
    target: button
    function onClicked() {
        for (const c of button.children)
            for (const l of c instanceof StateLayer ? c.data : [])
                l.item?.dismiss?.();
    }
}
