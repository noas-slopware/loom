// What the story and its page builders share.
#pragma once

#include "yearonrecord.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace loom::gtk::yor {

// One page of the story while it is built.
struct Ctx {
    JsonObject *page = nullptr;
    double W = 0, H = 0;   // room for the content
    bool narrow = false;
    int year = 0;
    const Palette *pal = nullptr;   // lives as long as the page; its colours change when the cover arrives
    std::vector<std::pair<GtkWidget *, std::string>> *rich = nullptr;    // labels whose markup has "@accent@" for the page's colour
    std::vector<GtkWidget *> *drawn = nullptr;                           // figures to redraw when the colours change
    std::vector<std::function<void()>> *sync = nullptr;                  // buttons that follow the prop's playlist / play / listenLater
};

GtkWidget *buildPage(Ctx &c);          // nullptr for an unknown kind
bool knownKind(const std::string &kind);

// Pieces the closing page and the states use too.
GtkWidget *para(const std::string &text, double px, int weight = 500, const char *cls = nullptr, float xalign = 0);
GtkWidget *bigText(const std::string &text, double width, int lines, double maxPx, double minPx, int weight = 800, const char *cls = nullptr, float xalign = 0);
GtkWidget *pillButton(const std::string &text, const char *icon, const char *name, bool filled, std::function<void()> fn);
void setPill(GtkWidget *button, const std::string &text, const char *icon);

// The music behind the story (yearonrecord_sound.cpp).
GtkWidget *soundControl();                            // hidden while there is none
void soundStart();                                    // asks loomd for it
void soundClosing(GtkWidget *control, bool last);     // the closing page is in front, or not any more
bool soundToggle(GtkWidget *control);                 // play / pause; false when there is none

} // namespace loom::gtk::yor
