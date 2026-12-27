// The daemon's props: one store for what the Qt daemon kept three times (RoonController's
// members, RoonControllerIpc's exportProperties() and DaemonServer's hookProp + m_lastProps).
//
// set() compares with the current value (QVariant == semantics: numbers compare by value, so 1
// and 1.0 are equal; nlohmann's operator== does the same), stores, and on a change emits
// changed(name) at once and arms the batch timer. The timer is a 0 ms single shot, like
// DaemonServer's m_propTimer: every change made before control returns to the loop goes out as
// one `props` event (flushed). A flush sends each prop whose value differs from the one last
// flushed (or snapshotted); a prop changed and changed back within one batch sends nothing. The value
// last flushed is kept only for props that changed since: for all others it is the current one.
#pragma once

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace loom::daemon2 {

using loom::base::Json;

class PropStore {
public:
    explicit PropStore(loom::base::Loop &loop = loom::base::Loop::instance());
    PropStore(const PropStore &) = delete;
    PropStore &operator=(const PropStore &) = delete;

    // The value, or null when the prop was never set.
    const Json &get(std::string_view name) const;
    bool contains(std::string_view name) const { return m_values.find(name) != m_values.end(); }
    // Every prop: the `props` object of a snapshot.
    Json all() const;
    // Some of them, copied.
    Json some(const std::vector<std::string> &names) const;

    // True when the value changed.
    bool set(const std::string &name, Json value);
    // set() for some keys of an object: the others stay as they are.
    bool merge(const std::string &name, Json keys);
    // Initial values: stored and taken as already sent (no changed(), no flush).
    void seed(const Json &object);
    // DaemonServer's setSetting: forget what was last sent for `name`, so the next flush sends
    // it even when it did not change (a client that guessed ahead gets corrected).
    void resend(const std::string &name);

    // What changed since the last flush, now (what the timer does); empty when nothing differs.
    std::vector<std::string> takeChanges();
    bool flushPending() const { return m_timer.isActive(); }

    // Synchronously after a set() that changed the value.
    loom::base::Signal<const std::string &> changed;
    // After every set(), changed or not (Qt setters that notify unconditionally).
    loom::base::Signal<const std::string &> written;
    // The batch: the names of everything that differs from the last flush, sorted. Never empty.
    loom::base::Signal<const std::vector<std::string> &> flushed;

private:
    void schedule();
    void announce(const std::string &name, bool change);
    void flush();
    void sendAnyway(const std::string &name);
    // A value that isn't needed any more: a big one is freed in turns (a composer's page has some 100,000 pieces).
    void drop(Json value);
    void dropSome();

    std::map<std::string, Json, std::less<>> m_values;
    std::map<std::string, std::optional<Json>> m_dirty;   // since the last flush, with the value sent then; none: send in any case
    loom::base::Timer m_timer;
    std::vector<Json> m_dropped;
    loom::base::Timer m_dropTimer;
    loom::base::Lifetime m_life;
};

} // namespace loom::daemon2
