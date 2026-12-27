// The application: launch, events, menus, windows.
#pragma once

#include "Backend.h"
#include "Images.h"
#include "Window.h"

#include <memory>
#include <string>
#include <vector>

namespace loom::macos9 {

class Browser;
class PlayerWindow;
class QueueWindow;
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
    void close(Window *w);
    void message(const std::string &text);   // in the status line of the browser in front

    // The zone chosen now, {} when there is none.
    Json zone() const { return backend.state.currentZone(); }
    void playPause();
    void volumeStep(bool up);
    void mute();

    Backend backend;
    Images images;

private:
    void handle(const EventRecord &e);
    void clicked(const EventRecord &e);
    std::vector<MenuTitle> menus();
    Entries fileMenu(), editMenu(), viewMenu(), goMenu(), controlsMenu(), zoneMenu(), windowMenu();
    Entry command(const std::string &text, Command c, char key = 0, UInt8 modifiers = 0, short glyph = 0);

    std::vector<std::unique_ptr<Browser>> m_browsers;
    std::unique_ptr<PlayerWindow> m_player;
    std::unique_ptr<QueueWindow> m_queue;
    std::unique_ptr<ZonesWindow> m_zones;
    base::Lifetime m_life;
};

} // namespace loom::macos9
