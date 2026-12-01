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
        m_slots.push_back({id, std::make_shared<Entry>(Entry{std::move(fn), true})});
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
        for (auto it = m_slots.begin(); it != m_slots.end(); ++it) {
            if (it->id == id) {
                it->entry->connected = false;
                m_slots.erase(it);
                return;
            }
        }
    }
    void disconnectAll()
    {
        for (auto &s : m_slots)
            s.entry->connected = false;
        m_slots.clear();
    }
    size_t size() const { return m_slots.size(); }

    void emit(Args... args)
    {
        if (m_slots.empty())
            return;
        const Guard self = m_life.guard();
        const auto snapshot = m_slots;   // slots connected while emitting wait for the next emit
        for (const auto &s : snapshot) {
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
    std::vector<Item> m_slots;
    uint64_t m_nextId = 0;
    Lifetime m_life;
};

} // namespace loom::base
