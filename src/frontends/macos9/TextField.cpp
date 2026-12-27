#include "TextField.h"

#include "Text.h"

#include <vector>

namespace loom::macos9 {

namespace {

AEEventHandlerUPP g_typed;   // MLTE's own
long g_typedRef;

// What is typed comes to MLTE straight from the Text Services Manager, not as a key event to the window. These keys are
// for the window, and only once the input method has no use for them: Return that ends a conversion doesn't come here.
pascal OSErr typed(const AppleEvent *event, AppleEvent *reply, long)
{
    EventRecord e;
    DescType type;
    Size size = 0;
    Window *w = Window::front();
    if (w && !AEGetParamPtr(event, keyAETSMEventRecord, typeLowLevelEventRecord, &type, &e, sizeof e, &size) && size == sizeof e && (e.what == keyDown || e.what == autoKey)) {
        const char c = char(e.message & charCodeMask);
        if (const TextField *f = dynamic_cast<TextField *>(w->focus()); f && f->leaves(c)) {
            w->handle(e);
            return noErr;
        }
    }
    return InvokeAEEventHandlerUPP(event, reply, g_typedRef, g_typed);
}

// MLTE for as long as the application runs.
void startTextension()
{
    static const bool started = [] {
        TXNMacOSPreferredFontDescription f = {UInt32(0), 10 << 16, kTXNDefaultFontStyle, kTXNSystemDefaultEncoding};
        TXNInitTextension(&f, 1, 0);
        if (!AEGetEventHandler(kTextServiceClass, kUnicodeNotFromInputMethod, &g_typed, &g_typedRef, false))
            AEInstallEventHandler(kTextServiceClass, kUnicodeNotFromInputMethod, NewAEEventHandlerUPP(typed), 0, false);
        return true;
    }();
    (void)started;
}

} // namespace

TextField::TextField(Window &w, bool lines) : View(w), m_lines(lines)
{
    startTextension();
    Rect r = box(0, 0, 60, 16);
    const TXNFrameOptions options = lines ? kTXNWantVScrollBarMask | kTXNAlwaysWrapAtViewEdgeMask : kTXNSingleLineOnlyMask;
    TXNNewObject(nullptr, w.ref(), &r, options | kTXNDontDrawCaretWhenInactiveMask, kTXNTextEditStyleFrameType, kTXNUnicodeTextFile, kTXNUnicodeEncoding, &m_text, &m_frame, nullptr);
    TXNBackground white;
    white.bgType = kTXNBackgroundTypeRGB;
    white.bg.color = {0xFFFF, 0xFFFF, 0xFFFF};
    TXNSetBackground(m_text, &white);
    m_caret.setInterval(int(GetCaretTime() * 1000 / 60));
    m_caret.setCallback([this] {
        const Port port(window.port());
        TXNIdle(m_text);
        check();   // an input method finishes its text without a key event for us
    });
}

TextField::~TextField() { TXNDeleteObject(m_text); }

void TextField::placed()
{
    const Rect r = inset(frame, 3, 3);
    if (shown() && !EmptyRect(&r))
        TXNSetFrameBounds(m_text, r.top, r.left, r.bottom, r.right, m_frame);
    TXNShowSelection(m_text, kTXNShowStart);   // it was filled when it had no width yet, and scrolled for that
}

void TextField::paint()
{
    const Rect r = inset(frame, 2, 2);
    NormalizeThemeDrawingState();   // white, not the window's background
    EraseRect(&r);
    DrawThemeEditTextFrame(&r, window.active() ? kThemeStateActive : kThemeStateInactive);
    TXNDraw(m_text, nullptr);
}

std::string TextField::text() const
{
    Handle h = nullptr;
    if (TXNGetDataEncoded(m_text, kTXNStartOffset, kTXNEndOffset, &h, kTXNUnicodeTextData) != noErr || !h)
        return {};
    HLock(h);
    const CFStringRef s = CFStringCreateWithCharacters(nullptr, reinterpret_cast<const UniChar *>(*h), GetHandleSize(h) / 2);
    DisposeHandle(h);
    const CFRange all = CFRangeMake(0, CFStringGetLength(s));
    CFIndex n = 0;
    CFStringGetBytes(s, all, kCFStringEncodingUTF8, '?', false, nullptr, 0, &n);
    std::string out(size_t(n), 0);
    CFStringGetBytes(s, all, kCFStringEncodingUTF8, '?', false, reinterpret_cast<UInt8 *>(out.data()), n, &n);
    CFRelease(s);
    return out;
}

void TextField::set(const std::string &text)
{
    if (text == m_last)
        return;
    const Str s(text);
    std::vector<UniChar> chars(size_t(CFStringGetLength(s)));
    CFStringGetCharacters(s, CFRangeMake(0, CFIndex(chars.size())), chars.data());
    TXNSetData(m_text, kTXNUnicodeTextData, chars.data(), chars.size() * 2, kTXNStartOffset, kTXNEndOffset);
    // MLTE keeps the Roman font for text that wasn't typed: the font of the text's own script then.
    ScriptCode script = smRoman;
    for (const TextRun &r : textRuns(text))
        if (!r.emoji && r.script != smRoman)
            script = r.script;
    Str255 name;
    SInt16 size, font;
    Style face;
    GetThemeFont(kThemeViewsFont, script, name, &size, &face);
    GetFNum(name, &font);
    TXNTypeAttributes a[2];
    a[0].tag = kTXNQDFontFamilyIDAttribute;
    a[0].size = kTXNQDFontFamilyIDAttributeSize;
    a[0].data.dataValue = UInt32(font);
    a[1].tag = kTXNQDFontSizeAttribute;
    a[1].size = kTXNQDFontSizeAttributeSize;
    a[1].data.dataValue = UInt32(size) << 16;
    TXNSetTypeAttributes(m_text, 2, a, kTXNStartOffset, kTXNEndOffset);
    m_last = text;
    draw();
}

void TextField::selectAll() { TXNSelectAll(m_text); }

void TextField::check()
{
    std::string now = text();
    if (now == m_last)
        return;
    m_last = std::move(now);
    if (changed)
        changed();
}

bool TextField::click(const EventRecord &e, Point)
{
    TXNClick(m_text, &e);
    return true;
}

bool TextField::leaves(char c) const { return c == kTabCharCode || c == kEscapeCharCode || (!m_lines && (c == kReturnCharCode || c == kEnterCharCode)); }

bool TextField::key(const EventRecord &e, char c)
{
    if (c == kTabCharCode)
        return false;
    if (!m_lines && (c == kReturnCharCode || c == kEnterCharCode)) {
        check();
        if (entered)
            entered();
        return entered != nullptr;
    }
    if (c == kEscapeCharCode)
        return false;
    TXNKeyDown(m_text, &e);
    check();
    return true;
}

void TextField::focused(bool on)
{
    m_focused = on;
    const Port port(window.port());
    TXNFocus(m_text, on);
    TXNActivate(m_text, m_frame, on && window.active() ? kScrollBarsAlwaysActive : kScrollBarsSyncWithFocus);
    on && window.active() ? m_caret.start() : m_caret.stop();
    if (!on && left)
        left();
}

void TextField::secret(bool on)
{
    TXNEchoMode(m_text, 0x2022, CreateTextEncoding(kTextEncodingUnicodeDefault, kTextEncodingDefaultVariant, kTextEncodingDefaultFormat), on);
}

void TextField::activated(bool)
{
    if (m_focused)
        focused(true);
}

bool TextField::can(Command c) const
{
    switch (c) {
    case Command::Undo: return TXNCanUndo(m_text, nullptr);
    case Command::Cut:
    case Command::Copy:
    case Command::Clear: return !TXNIsSelectionEmpty(m_text);
    case Command::Paste: return TXNIsScrapPastable();
    case Command::SelectAll: return TXNDataSize(m_text) > 0;
    default: return false;
    }
}

void TextField::run(Command c)
{
    const Port port(window.port());
    switch (c) {
    case Command::Undo: TXNUndo(m_text); break;
    case Command::Cut: TXNCut(m_text); TXNConvertToPublicScrap(); break;
    case Command::Copy: TXNCopy(m_text); TXNConvertToPublicScrap(); break;
    case Command::Clear: TXNClear(m_text); break;
    case Command::Paste: TXNConvertFromPublicScrap(); TXNPaste(m_text); break;
    case Command::SelectAll: TXNSelectAll(m_text); break;
    default: break;
    }
    check();
}

} // namespace loom::macos9
