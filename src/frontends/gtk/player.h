// The player: the mini player (AdwBottomSheet's bottom bar) and Now Playing (the sheet):
// transport, seek, zones, volume and their dialogs, Queue / Lyrics / Credits / text pages.
#pragma once

#include "app.h"

#include <string>

namespace loom::gtk {

class Player {
public:
    explicit Player(App &app);
    GtkWidget *bottomBar() const { return m_bar; }
    GtkWidget *sheet() const { return m_sheet; }
    GtkWidget *wideOnly() const { return m_wideOnly; }   // hidden on narrow windows
    GtkWidget *narrowDot() const { return m_narrowDot; }   // shown on narrow windows only
    // Now Playing's tab: "queue", "lyrics", "credits", "composition", "review", "bio", or
    // "nowplaying" (narrow: the player itself).
    void select(const std::string &page);
    void sheetOpened(bool open);
    void nudgeVolume(int dir);
    void toggleMute();
    void popupZones();
    void popupVolume();
    GtkWidget *zonePopover() const { return GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(m_zoneBtn))); }
    GtkWidget *volumePopover() const { return GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(m_volBtn))); }

private:
    App &m_app;
    GtkWidget *m_bar = nullptr;
    GtkWidget *m_sheet = nullptr;
    GtkWidget *m_wideOnly = nullptr;
    GtkWidget *m_narrowDot = nullptr;
    GtkWidget *m_zoneBtn = nullptr, *m_volBtn = nullptr;
    GtkWidget *m_details = nullptr;   // AdwViewStack
    GtkWidget *m_modes = nullptr;     // narrow: player | details
    GtkWidget *m_detailsToggle = nullptr;
    bool m_open = false;
};

// Zone and volume controls (each call makes a new button with its own popover).
GtkWidget *zoneButton(bool showName);
GtkWidget *volumeButton(bool showLabel);
// Roon's zone dialogs.
void openZoneSettings();
// Zone settings, the part below name / crossfade / leveling: the zone icon and per device Auto standby, Volume limits,
// Device Setup (zoneSetup prop, setup transaction).
void addZoneSetupGroups(GtkWidget *preferencesPage);
void openVolumeLimitsFor(const std::string &endpointOid);
void openTransfer();
void openSleepTimer();
void openDisplays();
// The Displays groups (one expander per display, the Web display URL) in a preferences page: the dialog and Settings > Displays.
void buildDisplaysPage(GtkWidget *preferencesPage, bool showType);   // showType: Settings > Displays names the kind (Chromecast, RoonOS, Web display)
void openDsp();
// Now Playing "Customize": the pages in order, the Now playing background, "Show track format".
void openNpCustomize();

} // namespace loom::gtk
