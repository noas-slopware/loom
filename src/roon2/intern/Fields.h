// How the object graph keeps names and members. A library is tens of thousands of objects with the same few hundred
// type and member names, so every name exists once, and an object's members are one block instead of a node each.
#pragma once

#include "Value.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace loom::intern2 {

// A name the Core uses over and over (types, members): one copy for the whole program, never freed, so its text can be
// referred to by address. For the Core's own names only: they are few.
class Name {
public:
    Name() = default;   // ""
    explicit Name(std::string_view text);

    const std::string &str() const;
    operator const std::string &() const { return str(); }
    uint32_t id() const { return m_id; }
    bool empty() const { return m_id == 0; }

    bool ends_with(std::string_view s) const { return str().ends_with(s); }
    size_t find(std::string_view s, size_t at = 0) const { return str().find(s, at); }
    size_t rfind(char c) const { return str().rfind(c); }
    std::string substr(size_t at, size_t n = std::string::npos) const { return str().substr(at, n); }

    friend bool operator==(Name a, Name b) { return a.m_id == b.m_id; }
    friend bool operator==(Name a, std::string_view b) { return a.str() == b; }

private:
    uint32_t m_id = 0;
};

// Member name -> value, in the order they were added. Reads like a map; finding one is a walk over the few that are set.
class FieldMap {
    struct Slot {
        uint32_t tag;   // length and three letters: tells nearly all names apart without reading them
        Name name;
        Value value;
    };

public:
    struct Entry {
        const std::string &first;
        const Value &second;
        const Entry *operator->() const { return this; }
    };
    class const_iterator {
    public:
        explicit const_iterator(const Slot *s) : m_s(s) {}
        Entry operator*() const { return {m_s->name.str(), m_s->value}; }
        Entry operator->() const { return **this; }
        const_iterator &operator++()
        {
            ++m_s;
            return *this;
        }
        bool operator==(const const_iterator &) const = default;

    private:
        const Slot *m_s;
    };
    // A name ready to be added or looked for.
    struct Key {
        uint32_t tag = 0;
        Name name;
        Key() = default;
        explicit Key(std::string_view text) : tag(tagOf(text)), name(text) {}
    };

    const_iterator begin() const { return const_iterator(m_slots.data()); }
    const_iterator end() const { return const_iterator(m_slots.data() + m_slots.size()); }
    size_t size() const { return m_slots.size(); }
    bool empty() const { return m_slots.empty(); }

    const Value *get(std::string_view name) const
    {
        const Slot *s = slot(name);
        return s ? &s->value : nullptr;
    }
    bool contains(std::string_view name) const { return slot(name) != nullptr; }
    const_iterator find(std::string_view name) const
    {
        const Slot *s = slot(name);
        return s ? const_iterator(s) : end();
    }
    Value &operator[](std::string_view name);
    // Added at the end; the caller knows that it isn't there yet.
    void append(const Key &key, Value value) { m_slots.push_back({key.tag, key.name, std::move(value)}); }
    // Takes what `from` collected, in exactly as much memory as it needs. `from` keeps its room for the next object.
    void take(FieldMap &from);

private:
    static uint32_t tagOf(std::string_view s)
    {
        const size_t n = s.size();
        if (n == 0)
            return 0;
        const auto at = [&](size_t i) { return uint32_t(uint8_t(s[i])); };
        return uint32_t(n & 0xff) | at(0) << 8 | at(n / 2) << 16 | at(n - 1) << 24;
    }
    const Slot *slot(std::string_view name) const
    {
        const uint32_t tag = tagOf(name);
        for (const Slot &s : m_slots)
            if (s.tag == tag && s.name.str() == name)
                return &s;
        return nullptr;
    }

    std::vector<Slot> m_slots;
};

} // namespace loom::intern2
