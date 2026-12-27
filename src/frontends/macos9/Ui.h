// Small things every view uses: strings, rectangles, the port, theme fonts and metrics.
#pragma once

#include <Carbon.h>

#include <string>
#include <string_view>

namespace loom::macos9 {

// A CFString of UTF-8 text, for as long as this lives.
class Str {
public:
    explicit Str(std::string_view s) : m_ref(CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8 *>(s.data()), CFIndex(s.size()), kCFStringEncodingUTF8, false))
    {
        if (!m_ref)
            m_ref = CFStringCreateWithCharacters(nullptr, nullptr, 0);
    }
    ~Str() { CFRelease(m_ref); }
    Str(const Str &) = delete;
    Str &operator=(const Str &) = delete;
    operator CFStringRef() const { return m_ref; }

private:
    CFStringRef m_ref;
};

inline Rect rect(int left, int top, int right, int bottom) { return {short(top), short(left), short(bottom), short(right)}; }
inline Rect box(int left, int top, int width, int height) { return rect(left, top, left + width, top + height); }
inline Rect inset(Rect r, int dx, int dy) { return rect(r.left + dx, r.top + dy, r.right - dx, r.bottom - dy); }
inline int widthOf(const Rect &r) { return r.right - r.left; }
inline int heightOf(const Rect &r) { return r.bottom - r.top; }

inline int metric(ThemeMetric m)
{
    SInt32 v = 0;
    GetThemeMetric(m, &v);
    return int(v);
}

// Draws in this port until the end of the block, then everything is as it was.
class Port {
public:
    explicit Port(CGrafPtr port)
    {
        GetGWorld(&m_port, &m_device);
        SetGWorld(port, nullptr);
        GetThemeDrawingState(&m_state);
    }
    ~Port()
    {
        SetThemeDrawingState(m_state, true);
        SetGWorld(m_port, m_device);
    }
    Port(const Port &) = delete;
    Port &operator=(const Port &) = delete;

private:
    CGrafPtr m_port;
    GDHandle m_device;
    ThemeDrawingState m_state = nullptr;
};

// Nothing is drawn outside `r` (and outside what was allowed before) until the end of the block.
class Clip {
public:
    explicit Clip(const Rect &r) : m_old(NewRgn())
    {
        GetClip(m_old);
        const RgnHandle now = NewRgn();
        RectRgn(now, &r);
        SectRgn(now, m_old, now);
        SetClip(now);
        DisposeRgn(now);
    }
    ~Clip()
    {
        SetClip(m_old);
        DisposeRgn(m_old);
    }
    Clip(const Clip &) = delete;
    Clip &operator=(const Clip &) = delete;

private:
    RgnHandle m_old;
};

} // namespace loom::macos9
