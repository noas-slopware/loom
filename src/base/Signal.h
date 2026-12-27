// Qt-signal replacements: Lifetime (a QPointer<self> for lambdas) and Signal<Args...> (several
// subscribers, called in connect order, safe against disconnects and destruction while emitting).
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace loom::base {

// What a lambda captures instead of `this` checks: `if (!g) return;`.
class Guard {
public:
    Guard() = default;
    explicit Guard(std::weak_ptr<const void> w) : m_w(std::move(w)) {}
    bool alive() const { return !m_w.expired(); }
    explicit operator bool() const { return alive(); }
    // True for a Guard taken from a Lifetime (alive or not), false for a default-constructed one.
    bool isSet() const
    {
        const std::weak_ptr<const void> empty;
        return m_w.owner_before(empty) || empty.owner_before(m_w);
    }

private:
    std::weak_ptr<const void> m_w;
};

// Owned by an object; every Guard it handed out expires when the Lifetime dies or reset() runs.
// Declare it as the LAST member (destroyed first), or call reset() at the top of the destructor,
// so callbacks fired while the other members tear down already see the owner as gone.
class Lifetime {
public:
    Lifetime() : m_token(std::make_shared<char>(0)) {}
    Lifetime(const Lifetime &) : Lifetime() {}            // a copy is a new owner
    Lifetime &operator=(const Lifetime &) { return *this; }
    Guard guard() const { return Guard(std::weak_ptr<const void>(m_token)); }
    void reset() { m_token = std::make_shared<char>(0); }

private:
    std::shared_ptr<char> m_token;
};

// RAII disconnect.
class ScopedConnection {
public:
    ScopedConnection() = default;
    ScopedConnection(Guard signalAlive, std::function<void()> disconnect)
        : m_alive(std::move(signalAlive)), m_disconnect(std::move(disconnect)) {}
    ScopedConnection(ScopedConnection &&o) noexcept { *this = std::move(o); }
    ScopedConnection &operator=(ScopedConnection &&o) noexcept
    {
        if (this != &o) {
            disconnect();
            m_alive = std::move(o.m_alive);
            m_disconnect = std::exchange(o.m_disconnect, {});
        }
        return *this;
    }
    ScopedConnection(const ScopedConnection &) = delete;
    ScopedConnection &operator=(const ScopedConnection &) = delete;
    ~ScopedConnection() { disconnect(); }
    void disconnect()
    {
        if (m_disconnect && m_alive)
            m_disconnect();
        m_disconnect = {};
    }

private:
    Guard m_alive;
    std::function<void()> m_disconnect;
};

template <typename... Args>
class Signal {
public:
    using Slot = std::function<void(Args...)>;

    Signal() = default;
    Signal(const Signal &) = delete;
    Signal &operator=(const Signal &) = delete;

    uint64_t connect(Slot fn)
    {
        const uint64_t id = ++m_nextId;
        ownSlots().push_back({id, std::make_shared<Entry>(Entry{std::move(fn), true})});
        return id;
    }
    // Skipped (and dropped) once `receiver` is gone.
    uint64_t connect(const Lifetime &receiver, Slot fn)
    {
        return connect([g = receiver.guard(), fn = std::move(fn)](Args... args) {
            if (g)
                fn(args...);
        });
    }
    ScopedConnection scoped(Slot fn)
    {
        const uint64_t id = connect(std::move(fn));
        return ScopedConnection(m_life.guard(), [this, id] { disconnect(id); });
    }
    void disconnect(uint64_t id)
    {
        for (size_t i = 0; i < size(); ++i) {
            if ((*m_slots)[i].id == id) {
                (*m_slots)[i].entry->connected = false;
                std::vector<Item> &slots = ownSlots();
                slots.erase(slots.begin() + std::ptrdiff_t(i));
                return;
            }
        }
    }
    void disconnectAll()
    {
        if (m_slots)
            for (const Item &s : *m_slots)
                s.entry->connected = false;
        m_slots.reset();
    }
    size_t size() const { return m_slots ? m_slots->size() : 0; }

    void emit(Args... args)
    {
        if (size() == 0)
            return;
        const Guard self = m_life.guard();
        const auto snapshot = m_slots;   // slots connected while emitting wait for the next emit
        for (const Item &s : *snapshot) {
            if (!s.entry->connected)
                continue;
            s.entry->fn(args...);
            if (!self)
                return;   // the emitter died in a slot
        }
    }
    void operator()(Args... args) { emit(args...); }

private:
    struct Entry {
        Slot fn;
        bool connected;
    };
    struct Item {
        uint64_t id;
        std::shared_ptr<Entry> entry;
    };
    // The list to change: a copy of its own when an emit is walking the current one. Emitting is what happens all the
    // time (once per object of the library), connecting isn't, so emitting copies nothing.
    std::vector<Item> &ownSlots()
    {
        if (!m_slots)
            m_slots = std::make_shared<std::vector<Item>>();
        else if (m_slots.use_count() > 1)
            m_slots = std::make_shared<std::vector<Item>>(*m_slots);
        return *m_slots;
    }
    std::shared_ptr<std::vector<Item>> m_slots;
    uint64_t m_nextId = 0;
    Lifetime m_life;
};

} // namespace loom::base
