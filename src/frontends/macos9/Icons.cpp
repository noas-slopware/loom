#include "Icons.h"

#include <cstdint>

namespace loom::macos9 {

namespace {

// Sixteen rows of sixteen. '.' is nothing, the letters are the colours below.
const char *const kArt[] = {
    // Home
    "................" ".......##......." "......#RR#..##.." ".....#RRRR#.#n#." "....#RRRRRR##n#." "...#RRRRRRRR#n#." "..#RRRRRRRRRR##." ".#RRRRRRRRRRRR#."
    "###wwwwwwwwww###" "..#wwwwwwwwww#.." "..#wBBwwwnnww#.." "..#wBBwwwnnww#.." "..#wwwwwwnnww#.." "..#wwwwwwnnww#.." "..############.." "................",
    // Genre
    "................" ".######..######." ".#RRRR#..#BBBB#." ".#RRRR#..#BBBB#." ".#RRRR#..#BBBB#." ".#RRRR#..#BBBB#." ".######..######." "................"
    "................" ".######..######." ".#YYYY#..#GGGG#." ".#YYYY#..#GGGG#." ".#YYYY#..#GGGG#." ".#YYYY#..#GGGG#." ".######..######." "................",
    // Service
    "................" "................" "......####......" "....##wwww##...." "...#wwwwwwww#..." "..#wwwwwwwwww##." ".#wwwwwwwwwwwww#" ".#wwwwwwwwwwwww#"
    "..#############." "................" "...#...#...#...." "...B...B...B...." "..BBB.BBB.BBB..." "...B...B...B...." "................" "................",
    // Radio
    "..........##...." "........##......" "......##........" "....##.........." ".##############." ".#nnnnnnnnnnnn#." ".#n###nnwwwwwn#." ".#n#g##nw#wwwn#."
    ".#ng#g#nnnnnnn#." ".#n#g##nYnYnYn#." ".#n###nnnnnnnn#." ".#nnnnnnnnnnnn#." ".##############." "..##........##.." "................" "................",
    // Clock
    "................" ".....######....." "...##wwwwww##..." "..#wwwww#www#..." "..#wwwww#wwww#.." ".#wwwwww#wwwww#." ".#wwwwww#wwwww#." ".#wwwwww#wwwww#."
    ".#wwwwww####ww#." ".#wwwwwwwwwwww#." ".#wwwwwwwwwwww#." "..#wwwwwwwwww#.." "...#wwwwwwww#..." "....##wwww##...." "......####......" "................",
    // Tag
    "................" "................" "......########.." ".....#YYYYYYY#.." "....#YYYYY##Y#.." "...#YYYYYY##Y#.." "..#YYYYYYYYYY#.." ".#YYYYYYYYYYY#.."
    "..#YYYYYYYYY#..." "...#YYYYYYY#...." "....#YYYYY#....." ".....#YYY#......" "......#Y#......." ".......#........" "................" "................",
    // History
    "................" "..###########..." "..#wwwwwwwww##.." "..#w#######w#w#." "..#wwwwwwwww###." "..#w######wwww#." "..#wwwwwwwwwww#." "..#w#########w#."
    "..#wwwwwwwwwww#." "..#w######wwww#." "..#wwwwwwwwwww#." "..#w#########w#." "..#wwwwwwwwwww#." "..#############." "................" "................",
    // Album
    "................" "............##.." ".##########gg#.." ".#BBBBBBBB#ggg#." ".#BBBBBBBB#ggg#." ".#BBYYYBBB#gggg#" ".#BYYYYYBB#gggg#" ".#BYYYYYBB#g#gg#"
    ".#BYYYYYBB#g#gg#" ".#BBYYYBBB#gggg#" ".#BBBBBBBB#gggg#" ".#BBBBBBBB#ggg#." ".#BBBBBBBB#ggg#." ".##########gg#.." "............##.." "................",
    // Artist
    "................" ".....#####......" "....#nnnnn#....." "...#nnnnnnn#...." "...#nsssssn#...." "...#s#sss#s#...." "...#sssssss#...." "....#ss#ss#....."
    ".....#sss#......" "....##sss##....." "...#BBBsBBB#...." "..#BBBBBBBBB#..." ".#BBBBBBBBBBB#.." ".#BBBBBBBBBBB#.." ".#############.." "................",
    // Track
    "................" "......#########." "......#########." "......##.....##." "......#.......#." "......#.......#." "......#.......#." "......#.......#."
    "......#.......#." "...####....####." "..#####...#####." ".######..######." ".#####...#####.." "..###.....###..." "................" "................",
    // Composer
    "................" "...........##..." "..........#ww#.." ".........#www#.." "........#wwww#.." ".......#wwww#..." "......#wwww#...." ".....#wwww#....."
    "....#www##......" "....#w#........." "...##.....####.." "...#.....######." "..#.....########" ".........######." "................" "................",
    // Work
    "................" ".##############." ".#wwwwwwwwwwww#." ".#############w#" ".#wwww#wwwwwww#." ".#ww#w#wwww#ww#." ".#w#wwwwwww#ww#." ".############w#."
    ".#wwwwwwwwwwww#." ".#############w#" ".#ww#wwww#wwww#." ".#ww#wwww#wwww#." ".#############w#" ".#wwwwwwwwwwww#." ".##############." "................",
    // MyRadio
    "................" ".B..B......B..B." "B..B........B..B" "B..B...##...B..B" "B..B..#RR#..B..B" "B..B..#RR#..B..B" "B..B...##...B..B" ".B..B..##..B..B."
    ".......##......." "......#gg#......" "......#gg#......" ".....#gggg#....." ".....#gggg#....." "....########...." "................" "................",
    // Folder
    "................" "................" "...#####........" "..#VVVVV#......." ".###############" ".#VVVVVVVVVVVVV#" ".#VvvvvvvvvvvvV#" ".#VvvvvvvvvvvvV#"
    ".#VvvvvvvvvvvvV#" ".#VvvvvvvvvvvvV#" ".#VvvvvvvvvvvvV#" ".#VvvvvvvvvvvvV#" ".#VVVVVVVVVVVVV#" ".###############" "................" "................",
    // Playlist
    "................" ".##########....." ".#wwwwwwww#....." ".#w######w#....." ".#wwwwwwww#....." ".#w######w######" ".#wwwwwwww#....#" ".#w###wwww#....#"
    ".#wwwwwwww#....#" ".#w###wwww#.####" ".#wwwwwwww######" ".#wwww#########." ".##########.##.." "................" "................" "................",
    // SmartPlaylist
    "................" ".##########....." ".#wwwwwwww#.Y..." ".#w######w#YYY.." ".#wwwwwwww#.Y..." ".#w######w#....." ".#wwwwwwww#.##.." ".#w###wwww##YY#."
    ".#wwwwwwww#YYYY#" ".#w###wwww#YYYY#" ".#wwwwwwww##YY#." ".#wwwwwwww#.##.." ".##########....." "................" "................" "................",
};

uint16_t colour(char c)   // 1-5-5-5
{
    switch (c) {
    case '#': return 0x0000;
    case 'w': return 0x7FFF;
    case 'g': return 0x5EF7;
    case 'n': return 0x4E4B;   // brown
    case 's': return 0x7F19;   // skin
    case 'R': return 0x7D8C;
    case 'B': return 0x4E7F;
    case 'Y': return 0x7F6A;
    case 'G': return 0x4F2F;
    case 'V': return 0x4E7E;   // the Finder's folders
    case 'v': return 0x633F;
    default: return 0x7FFF;
    }
}

struct Picture {
    uint16_t pixels[256];
    unsigned char mask[32];
    GWorldPtr world = nullptr;
};

} // namespace

void drawIcon(Icon icon, int left, int top)
{
    static Picture pictures[sizeof kArt / sizeof *kArt];
    Picture &p = pictures[size_t(icon)];
    const Rect from = box(0, 0, 16, 16), to = box(left, top, 16, 16);
    if (!p.world) {
        const char *art = kArt[size_t(icon)];
        for (int i = 0; i < 256; ++i) {
            p.pixels[i] = colour(art[i]);
            if (art[i] != '.')
                p.mask[i / 8] |= static_cast<unsigned char>(0x80 >> i % 8);
        }
        if (NewGWorldFromPtr(&p.world, k16BE555PixelFormat, &from, nullptr, nullptr, 0, reinterpret_cast<Ptr>(p.pixels), 32) != noErr)
            return;
        LockPixels(GetGWorldPixMap(p.world));
    }
    BitMap mask;
    mask.baseAddr = reinterpret_cast<Ptr>(p.mask);
    mask.rowBytes = 2;
    mask.bounds = from;
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    RGBColor fore, back;
    GetForeColor(&fore);
    GetBackColor(&back);
    ForeColor(blackColor);
    BackColor(whiteColor);
    CopyMask(reinterpret_cast<BitMap *>(*GetGWorldPixMap(p.world)), &mask, GetPortBitMapForCopyBits(port), &from, &from, &to);
    RGBForeColor(&fore);
    RGBBackColor(&back);
}

} // namespace loom::macos9
