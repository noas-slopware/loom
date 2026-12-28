// The application: launch, events, menus, windows.
#pragma once

#include "Backend.h"
#include "Images.h"
#include "ItemMenu.h"
#include "Window.h"

#include "base/IniSettings.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace loom::macos9 {

class Browser;
class Dialog;
class BlockWindow;
class MuseWindow;
class NowPlayingWindow;
class PlayerWindow;
class QueueWindow;
class RadioNotice;
class ZonesWindow;

class App {
public:
    App();
    ~App();
    static App &get();
    void run();

    Browser *newBrowser();
    Browser *browser();   // the frontmost one, made when there is none
    void open(const std::string &page, const Json &args = Json::object(), bool newWindow = false);
    void showPlayer();
    void showQueue();
    void showZones();
    void showNowPlaying();
    void showMuse();
    void toasts();
    void shareLink(const Json &l);
    void openLink(const std::string &url);   // a share link, from the menu or another application
    void hero();
    void handle(const EventRecord &e);
    void showInfo(const std::string &which);   // "signalPath", "activity", "messages"
    void show(std::unique_ptr<Dialog> d);
    void show(std::unique_ptr<Window> w);   // any other one, until it is closed
    void close(Window *w);
    void goToFolder(const std::string &method, const Json &args);
    base::Guard life() const { return m_life.guard(); }
    void message(const std::string &text);   // in the status line of the browser in front

    // The zone chosen now, {} when there is none.
    Json zone() const { return backend.state.currentZone(); }
    void playPause();
    void sayVolume();
    void volumeStep(bool up);
    void mute();

    base::IniSettings prefs;   // of these windows: columns, places
    Backend backend;
    Images images;
    ItemMenu item;   // of what is chosen in the window in front

private:
    Rect place(const std::string &name, const Rect &otherwise) const;
    void keepPlace(const Window *w);
    void keepPlaces(), restore();
    void clicked(const EventRecord &e);
    std::vector<MenuTitle> menus();
    Entries fileMenu(), editMenu(), viewMenu(), goMenu(), controlsMenu(), zoneMenu(), windowMenu();
    void shortcuts();
    void callUser();
    Entry command(const std::string &text, Command c, char key = 0, UInt8 modifiers = 0, short glyph = 0);

    std::vector<std::unique_ptr<Browser>> m_browsers;
    std::vector<std::unique_ptr<Dialog>> m_dialogs;
    std::vector<std::unique_ptr<Window>> m_others;
    bool m_mismatch = false;
    bool m_behind = false, m_calling = false, m_sayVolume = false;
    NMRec m_call{};
    std::string m_missed;
    std::string m_hero;   // the message that was shown
    std::string m_link;            // the share link that was opened last
    bool m_toFolder = false;
    std::unique_ptr<RadioNotice> m_radio;
    std::unique_ptr<PlayerWindow> m_player;
    std::unique_ptr<QueueWindow> m_queue;
    std::unique_ptr<ZonesWindow> m_zones;
    std::unique_ptr<NowPlayingWindow> m_nowPlaying;
    std::unique_ptr<MuseWindow> m_muse;
    std::map<std::string, std::unique_ptr<Window>> m_infos;
    std::set<std::string> m_toasted;
    base::Lifetime m_life;
};

} // namespace loom::macos9
