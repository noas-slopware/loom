#include "TextField.h"

#include "Text.h"

#include <algorithm>
#include <utility>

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
        if (TextField *f = dynamic_cast<TextField *>(w->focus())) {
            if (f->leaves(c)) {
                w->handle(e);
                return noErr;
            }
            // A simple input method (direct Hangul) posts its text as bytes with key code 0, and a delete before it
            // replaces an unfinished syllable. MLTE would go by the key: an "a" for each.
            const long script = GetScriptManagerVariable(smKeyScript);
            if (!(e.message & keyCodeMask) && (script == smKorean || script == smJapanese || script == smTradChinese || script == smSimpChinese) && f->takeByte(c, ScriptCode(script)))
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
    TXNNewObject(nullptr, w.ref(), &r, options | kTXNDontDrawCaretWhenInactiveMask | kTXNNoKeyboardSyncMask, kTXNTextEditStyleFrameType, kTXNUnicodeTextFile, kTXNUnicodeEncoding, &m_text, &m_frame, nullptr);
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

std::u16string TextField::held() const
{
    Handle h = nullptr;
    if (TXNGetDataEncoded(m_text, kTXNStartOffset, kTXNEndOffset, &h, kTXNUnicodeTextData) != noErr || !h)
        return {};
    HLock(h);
    std::u16string out(reinterpret_cast<const char16_t *>(*h), size_t(GetHandleSize(h)) / 2);
    DisposeHandle(h);
    return out;
}

namespace {

std::string utf8Of(const std::u16string &chars)
{
    const CFStringRef s = CFStringCreateWithCharacters(nullptr, reinterpret_cast<const UniChar *>(chars.data()), CFIndex(chars.size()));
    const CFRange all = CFRangeMake(0, CFStringGetLength(s));
    CFIndex n = 0;
    CFStringGetBytes(s, all, kCFStringEncodingUTF8, '?', false, nullptr, 0, &n);
    std::string out(size_t(n), 0);
    CFStringGetBytes(s, all, kCFStringEncodingUTF8, '?', false, reinterpret_cast<UInt8 *>(out.data()), n, &n);
    CFRelease(s);
    return out;
}

// MLTE keeps the Roman font for text that wasn't typed: the font of the text's own script then.
ScriptCode fontScript(const std::string &text)
{
    ScriptCode script = smRoman;
    for (const TextRun &r : textRuns(text))
        if (!r.emoji && r.script != smRoman)
            script = r.script;
    return script;
}

std::u16string scrapText()
{
    ScrapRef scrap;
    Size size = 0;
    if (GetCurrentScrap(&scrap) != noErr || GetScrapFlavorSize(scrap, kScrapFlavorTypeUnicode, &size) != noErr || size < 2)
        return {};
    std::u16string out(size_t(size) / 2, 0);
    size = Size(out.size() * 2);
    if (GetScrapFlavorData(scrap, kScrapFlavorTypeUnicode, &size, out.data()) != noErr)
        return {};
    return out;
}

} // namespace

std::string TextField::text() const
{
    std::u16string now = held();
    // A character no font here has comes back as "?". What the user didn't touch is as it was given to us: it must not
    // be saved like that.
    if (m_given != m_kept && m_given.size() == m_kept.size()) {
        const size_t most = std::min(now.size(), m_kept.size());
        size_t head = 0, tail = 0;
        while (head < most && now[head] == m_kept[head])
            ++head;
        while (tail < most - head && now[now.size() - 1 - tail] == m_kept[m_kept.size() - 1 - tail])
            ++tail;
        now = m_given.substr(0, head) + now.substr(head, now.size() - head - tail) + m_given.substr(m_given.size() - tail);
    } else if (now == m_kept) {
        now = m_given;
    }
    return utf8Of(now);
}

void TextField::paste()
{
    std::u16string chars = scrapText();
    if (chars.empty()) {
        TXNConvertFromPublicScrap();
        TXNPaste(m_text);
        return;
    }
    // MLTE itself would paste it in the Roman font, and Japanese as "????".
    for (char16_t &c : chars)
        if (c == u'\n' || c == u'\r')
            c = m_lines ? u'\r' : u' ';
    TXNOffset from = 0, to = 0;
    TXNGetSelection(m_text, &from, &to);
    TXNSetData(m_text, kTXNUnicodeTextData, chars.data(), ByteCount(chars.size() * 2), from, to);
    const TXNOffset end = from + TXNOffset(chars.size());
    font(fontScript(utf8Of(chars)), from, end);
    TXNSetSelection(m_text, end, end);
}

void TextField::set(const std::string &text)
{
    // Not m_last: MLTE takes a typed character in a moment after its key, so m_last can still be the text before it.
    if (text == this->text()) {
        m_last = text;
        return;
    }
    const Str s(text);
    std::u16string chars(size_t(CFStringGetLength(s)), 0);
    CFStringGetCharacters(s, CFRangeMake(0, CFIndex(chars.size())), reinterpret_cast<UniChar *>(chars.data()));
    TXNSetData(m_text, kTXNUnicodeTextData, chars.data(), chars.size() * 2, kTXNStartOffset, kTXNEndOffset);
    font(fontScript(text), kTXNStartOffset, kTXNEndOffset);
    m_given = std::move(chars);
    m_kept = held();
    m_last = this->text();
    draw();
}

void TextField::font(ScriptCode script, UInt32 from, UInt32 to)
{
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
    TXNSetTypeAttributes(m_text, 2, a, from, to);
}

bool TextField::takeByte(char c, ScriptCode script)
{
    if (c == kBackspaceCharCode) {
        m_lead = 0;
        TXNOffset from = 0, to = 0;
        TXNGetSelection(m_text, &from, &to);
        if (from == to && from > 0)
            TXNSetSelection(m_text, from - 1, to);
        const Port port(window.port());
        TXNClear(m_text);
        check();
        return true;
    }
    if (!m_lead && static_cast<unsigned char>(c) < ' ')
        return false;
    if (!m_lead && static_cast<unsigned char>(c) >= 0x80) {
        m_lead = c;
        return true;
    }
    const UInt8 both[] = {UInt8(m_lead), UInt8(c)};
    const bool two = std::exchange(m_lead, 0) != 0;
    const CFStringRef s = CFStringCreateWithBytes(nullptr, two ? both : both + 1, two ? 2 : 1, CFStringEncoding(script), false);
    if (!s)
        return true;
    UniChar chars[4];
    const CFIndex n = std::min<CFIndex>(CFStringGetLength(s), 4);
    CFStringGetCharacters(s, CFRangeMake(0, n), chars);
    CFRelease(s);
    const Port port(window.port());
    TXNOffset from = 0, to = 0;
    TXNGetSelection(m_text, &from, &to);
    TXNSetData(m_text, kTXNUnicodeTextData, chars, ByteCount(n * 2), from, to);
    font(script, from, from + UInt32(n));
    TXNSetSelection(m_text, from + UInt32(n), from + UInt32(n));
    check();
    return true;
}

void TextField::selectAll()
{
    TXNSelectAll(m_text);
    if (!m_lines)   // a long text from its start
        TXNShowSelection(m_text, kTXNShowStart);
}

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

bool TextField::leaves(char c) const { return c == kTabCharCode || c == kEscapeCharCode || (!m_lines && (c == kReturnCharCode || c == kEnterCharCode || (c == kDownArrowCharCode && below))); }

bool TextField::key(const EventRecord &e, char c)
{
    if (c == kTabCharCode)
        return tabbed && tabbed(e.modifiers & shiftKey);
    if (!m_lines && (c == kReturnCharCode || c == kEnterCharCode)) {
        check();
        if (entered)
            entered();
        return entered && !passesReturn;
    }
    if (c == kEscapeCharCode)
        return escaped && escaped();
    if (!m_lines && c == kDownArrowCharCode && below && below())
        return true;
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
    case Command::Undo: {   // giving a text its font is a step of its own to MLTE
        const std::u16string before = held();
        for (int i = 0; i < 4 && held() == before && TXNCanUndo(m_text, nullptr); ++i)
            TXNUndo(m_text);
        // It stays scrolled for the longer text: to the start, and back to the caret.
        TXNOffset from = 0, to = 0;
        TXNGetSelection(m_text, &from, &to);
        TXNSetSelection(m_text, kTXNStartOffset, kTXNStartOffset);
        TXNShowSelection(m_text, kTXNShowStart);
        TXNSetSelection(m_text, from, to);
        TXNShowSelection(m_text, kTXNShowEnd);
        break;
    }
    case Command::Cut: TXNCut(m_text); TXNConvertToPublicScrap(); break;
    case Command::Copy: TXNCopy(m_text); TXNConvertToPublicScrap(); break;
    case Command::Clear: TXNClear(m_text); break;
    case Command::Paste: paste(); break;
    case Command::SelectAll: TXNSelectAll(m_text); break;
    default: break;
    }
    check();
}

} // namespace loom::macos9
