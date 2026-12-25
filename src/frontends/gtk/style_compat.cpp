#include "style.h"

#include <gtk/gtk.h>

#include <cstdlib>
#include <cstring>

namespace loom::gtk {

namespace {

// libadwaita draws its own widgets with its own stylesheet, and GTK_THEME (or any gtk-theme-name other than Adwaita) makes it
// load nothing of it: the widgets libadwaita added after a third-party theme was written (the sidebar, toggle groups, bottom
// sheets, dialogs, shortcut labels) and the nodes whose structure changed since (button contents) then have no rules at all.
// These are libadwaita 1.10's own structural rules for them (spacing, padding, radius, sizes and the minimum of the widget's
// own look), with its theme variables replaced by the named colours every GTK theme defines, so they work on top of any theme.
// The theme keeps its colours, fonts and everything it styles itself. Loaded only while the theme is not Adwaita (gtk-theme-name is "Adwaita-empty" when libadwaita runs its own sheet).
constexpr const char *kCompatCss = R"css(
/* window buttons: a wider gap makes a phone's header wider than its screen */
headerbar windowcontrols { border-spacing: 3px; }

/* button contents (icon and label of a button) */
buttoncontent > box { border-spacing: 6px; }
buttoncontent > box > label:dir(ltr) { padding-right: 2px; }
buttoncontent > box > label:dir(rtl) { padding-left: 2px; }
.arrow-button > box > buttoncontent > box > label:dir(ltr), splitbutton > button > buttoncontent > box > label:dir(ltr) { padding-right: 0; }
.arrow-button > box > buttoncontent > box > label:dir(rtl), splitbutton > button > buttoncontent > box > label:dir(rtl) { padding-left: 0; }

/* AdwStatusPage: its title and description moved one box deeper */
statuspage > scrolledwindow > viewport > box > clamp > box { border-spacing: 36px; }
statuspage > scrolledwindow > viewport > box > clamp > box > box { border-spacing: 12px; }
statuspage > scrolledwindow > viewport > box > clamp > box > box > .title { font-weight: 800; font-size: 181%; }
statuspage.compact > scrolledwindow > viewport > box > clamp > box { border-spacing: 24px; }
statuspage.compact > scrolledwindow > viewport > box > clamp > box > box > .title, statuspage.spinner > scrolledwindow > viewport > box > clamp > box > box > .title { font-weight: 800; font-size: 136%; }
statuspage.spinner > scrolledwindow > viewport > box { margin: 24px 12px; border-spacing: 24px; }
statuspage.spinner > scrolledwindow > viewport > box > clamp > box { border-spacing: 24px; }
statuspage.spinner > scrolledwindow > viewport > box > clamp > box > .icon { -gtk-icon-size: 64px; }

/* AdwSidebar */
sidebar > scrolledwindow .prefix { margin: 6px; margin-bottom: 0; }
sidebar > scrolledwindow .suffix { margin: 6px; margin-top: 0; }
sidebar .navigation-sidebar { padding-top: 6px; padding-bottom: 4px; background-color: transparent; color: inherit; }
sidebar .navigation-sidebar > row { border-radius: 9px; min-height: 36px; padding: 0; margin: 0 6px 2px 6px; }
sidebar .navigation-sidebar > row > box { padding: 3px 14px; min-height: 36px; border-spacing: 12px; }
sidebar .navigation-sidebar > row > box > .icon:disabled { opacity: 0.5; }
sidebar .navigation-sidebar > separator, sidebar .navigation-sidebar > .header > separator { margin: 6px; }
sidebar .navigation-sidebar > .header > box { margin: 6px; }
sidebar .navigation-sidebar > .header > box > .heading { margin: 6px; }
sidebar .navigation-sidebar > .header.first > box, sidebar .navigation-sidebar > .header.first:not(.has-suffix) > box > .heading { margin-top: 0; }

/* AdwToggleGroup */
toggle-group { background-color: alpha(currentColor, 0.10); border-radius: 9px; padding: 3px; box-shadow: inset 0 0 0 1px alpha(currentColor, 0.15); }
toggle-group:disabled { opacity: 0.5; }
toggle-group > toggle { border-radius: 6px; font-weight: bold; min-width: 34px; min-height: 28px; padding: 0; background: none; border: none; box-shadow: none; }
toggle-group > toggle.text-button { min-width: 24px; padding-left: 8px; padding-right: 8px; }
toggle-group > toggle.image-text-button { min-width: 16px; padding-left: 8px; padding-right: 8px; }
toggle-group > toggle.image-text-button > buttoncontent > box > label { padding: 0; }
toggle-group > toggle:focus:focus-visible { outline: 2px solid alpha(@accent_color, 0.5); outline-offset: 0; }
toggle-group > toggle:hover { background-color: alpha(currentColor, 0.07); }
toggle-group > toggle:active, toggle-group > toggle.keyboard-activating { background-color: alpha(currentColor, 0.16); }
toggle-group > toggle:checked { background-color: @card_bg_color; color: @card_fg_color; box-shadow: inset 0 0 0 1px alpha(currentColor, 0.15), 0 1px 3px 1px alpha(black, 0.07), 0 2px 6px 2px alpha(black, 0.03); }
toggle-group > separator { margin: 3px 1px; }
toggle-group > separator.hidden { opacity: 0; }
toggle-group.round { border-radius: 17px; }
toggle-group.round toggle { border-radius: 14px; }
toggle-group.round toggle.text-button, toggle-group.round toggle.image-text-button { padding-left: 12px; padding-right: 12px; }
toggle-group.flat { padding: 0; background: none; box-shadow: none; }
toggle-group.flat > toggle:checked { background-color: alpha(currentColor, 0.10); color: inherit; box-shadow: none; }
toggle-group.flat > toggle:checked:hover { background-color: alpha(currentColor, 0.13); }

/* AdwInlineViewSwitcher (the tabs of a page) */
inline-view-switcher > toggle-group.icons > toggle { min-width: 34px; }
inline-view-switcher > toggle-group.labels > toggle { min-width: 24px; }
inline-view-switcher > toggle-group.labels > toggle > widget > indicatorbin { padding-left: 8px; padding-right: 8px; }
inline-view-switcher > toggle-group.labels > toggle > widget > indicatorbin > label { padding: 0 6px; }
inline-view-switcher > toggle-group.labels > toggle > widget > indicatorbin > indicator, inline-view-switcher > toggle-group.labels > toggle > widget > indicatorbin > mask { transform: translateY(2px); }
inline-view-switcher > toggle-group.both > toggle { min-width: 16px; }
inline-view-switcher > toggle-group.both > toggle > widget > box { padding-left: 12px; padding-right: 12px; border-spacing: 6px; }

/* AdwBottomSheet (the player bar) */
bottom-sheet > dimming { background-color: alpha(black, 0.30); }
bottom-sheet > sheet { box-shadow: 0 0 14px 2px alpha(black, 0.03), 0 0 5px 2px alpha(black, 0.10), 0 0 0 1px alpha(black, 0.05); }
bottom-sheet > sheet.bottom-bar { box-shadow: 0 0 0 1px alpha(black, 0.10), 0 2px 8px 2px alpha(black, 0.07), 0 3px 20px 10px alpha(black, 0.05); }
bottom-sheet > sheet.bottom-bar.hidden { box-shadow: none; }
bottom-sheet > sheet > stack > widget > drag-handle { background-color: alpha(currentColor, 0.25); min-width: 54px; min-height: 6px; margin: 15px; border-radius: 99px; }
bottom-sheet > sheet > stack > button { border-radius: 0; padding: 0; min-width: 0; min-height: 0; font-weight: inherit; background: none; box-shadow: none; border: none; }
bottom-sheet > sheet > stack > button:hover { background-color: alpha(currentColor, 0.04); }
bottom-sheet > sheet > stack > button.keyboard-activating, bottom-sheet > sheet > stack > button:active { background-color: alpha(currentColor, 0.08); }
bottom-sheet > sheet > stack > button.inert:hover, bottom-sheet > sheet > stack > button.inert:active { background: none; }
bottom-sheet > sheet > stack > button:focus:focus-visible { outline: 2px solid alpha(@accent_color, 0.5); outline-offset: 0; }
bottom-sheet > sheet.has-drag-handle toolbarview .top-bar > windowhandle { min-height: 36px; }
bottom-sheet > sheet.has-drag-handle toolbarview toolbarview .top-bar > windowhandle { min-height: 0; }

/* AdwDialog (the floating card and the bottom-sheet form on a phone) */
dialog-host > dialog.background { background: none; }
dialog-host > dialog.background sheet { background-color: @window_bg_color; color: @window_fg_color; }
dialog-host > dialog.view, dialog-host > dialog.osd { background: none; }
dialog.bottom-sheet:not(.narrow) sheet { margin-left: 30px; margin-right: 30px; }
dialog-host > dialog.alert sheet { background-color: @dialog_bg_color; color: @dialog_fg_color; border-radius: 18px; outline: none; }
dialog.alert .message-area { padding-top: 32px; padding-bottom: 9px; border-spacing: 24px; }
dialog.alert .message-area.has-heading.has-body { border-spacing: 10px; }
dialog.alert .message-area.has-heading.has-body > .child { margin-top: 8px; }
dialog.alert .message-area > .heading-bin, dialog.alert .message-area > .body, dialog.alert .message-area > .child { padding-left: 24px; padding-right: 24px; }
dialog.alert.short .message-area > .heading-bin, dialog.alert.short .message-area > .body, dialog.alert.short .message-area > .child { padding-left: 18px; padding-right: 18px; }
dialog.alert.short .message-area.has-heading.has-body { border-spacing: 6px; }
dialog-host > dialog.alert sheet .body-scrolled-window scrollbar.vertical { padding-top: 6px; }
dialog-host > dialog.alert sheet .body-scrolled-window > viewport { border-top-left-radius: 18px; border-top-right-radius: 18px; }
dialog.alert .response-area { padding: 24px; padding-top: 12px; border-spacing: 12px; }
dialog.alert .response-area > button { min-height: 24px; min-width: 60px; padding: 10px 20px; border-radius: 12px; }
dialog.alert.short .message-area { padding-top: 24px; border-spacing: 18px; }
dialog.alert.short .response-area { padding: 18px; padding-top: 9px; }
dialog.alert.short .response-area > button { min-width: 0; padding: 8px 16px; }

/* AdwShortcutsDialog */
dialog.shortcuts preferencespage > scrolledwindow > viewport > clamp > box { border-spacing: 18px; }
dialog.shortcuts .navigation-box { margin-top: -12px; }
dialog.shortcuts .navigation-box > button { border-radius: 99px; padding: 3px 12px; }
dialog.shortcuts .shortcut-row { padding: 9px 12px; min-height: 36px; }
dialog.shortcuts .shortcut-row .title-box { border-spacing: 3px; }
shortcut-label { border-radius: 6px; }
shortcut-label, shortcut-label > box { border-spacing: 6px; }
shortcut-label .keycap { background-color: alpha(currentColor, 0.10); box-shadow: inset 0 -2px alpha(black, 0.12), 0 0 0 1px alpha(currentColor, 0.15); border-radius: 6px; padding: 6px; min-width: 20px; }
shortcut-label > .dimmed, shortcut-label > .dim-label, shortcut-label > label.separator { opacity: 0.55; }
)css";

GtkCssProvider *g_compat = nullptr;
bool g_compatOn = false;

void syncCompat()
{
    // GTK_THEME wins over the setting, and with it set, to whatever theme, libadwaita leaves its own stylesheet out.
    const char *forced = std::getenv("GTK_THEME");
    bool need = forced && *forced;
    if (!need) {
        gchar *name = nullptr;
        g_object_get(gtk_settings_get_default(), "gtk-theme-name", &name, nullptr);
        need = name && *name && std::strcmp(name, "Adwaita") != 0 && std::strcmp(name, "Adwaita-empty") != 0;   // libadwaita renames Adwaita to Adwaita-empty and loads its own stylesheet; any other theme replaces it
        g_free(name);
    }
    if (need == g_compatOn)
        return;
    g_compatOn = need;
    if (need)
        gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(g_compat), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION - 1);
    else
        gtk_style_context_remove_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(g_compat));
}
} // namespace

void loadCompatStyle()
{
    g_compat = gtk_css_provider_new();
    g_signal_connect(g_compat, "parsing-error", G_CALLBACK(+[](GtkCssProvider *, GtkCssSection *section, GError *error, gpointer) {
        gchar *where = gtk_css_section_to_string(section);
        g_warning("loom-gtk compat CSS: %s: %s", where, error->message);
        g_free(where);
    }), nullptr);
    gtk_css_provider_load_from_string(g_compat, kCompatCss);
    g_signal_connect(gtk_settings_get_default(), "notify::gtk-theme-name", G_CALLBACK(+[](GObject *, GParamSpec *, gpointer) { syncCompat(); }), nullptr);
    syncCompat();
}

} // namespace loom::gtk
