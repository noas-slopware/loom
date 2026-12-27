// Emoji as small pixel pictures, for what no Mac OS 9 font has. The art is SerenityOS's, 10 pixels high like Geneva 10.
#pragma once

#include <Carbon.h>

#include <cstdint>

namespace loom::macos9 {

struct Emoji {
    uint32_t codes, pixels;   // where its characters and its 1-5-5-5 pixels start; top bit = ink
    uint8_t length, width, height;
    bool shown;   // a picture without asking (U+FE0F); others are letters and signs first: ©, ♥, 1
};

// Sorted by characters, without U+FE0F.
extern const char32_t emojiCodes[];
extern const uint16_t emojiPixels[];
extern const Emoji emojiTable[];
extern const int emojiCount;

// The longest emoji at text[at]: its UTF-16 length goes to `used`, nullptr when there is none. `any` also takes the
// ones that are normally drawn as text.
const Emoji *findEmoji(const UniChar *text, CFIndex length, CFIndex at, bool any, CFIndex &used);

// How many times bigger than drawn: whole steps only, pixels stay pixels.
int emojiScale(int fontSize);

void drawEmoji(const Emoji &e, short left, short baseline, int scale);

} // namespace loom::macos9
