// "Coming up in 20 seconds": what Roon Radio plays when the queue is about to end, in a small floating window.
#pragma once

#include "Backend.h"

#include <memory>

namespace loom::macos9 {

class RadioNoticeWindow;

class RadioNotice {
public:
    RadioNotice();
    ~RadioNotice();

private:
    void check();
    std::unique_ptr<RadioNoticeWindow> m_window;
    bool m_asked = false;      // for the suggestion
    bool m_dismissed = false;  // until the next time
    base::Lifetime m_life;
};

} // namespace loom::macos9
