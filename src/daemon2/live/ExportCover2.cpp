#include "ExportCover2.h"

#include "base/Job.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <memory>

#include <gif_lib.h>
#include <jpeglib.h>
#include <png.h>
#include <tiffio.h>
#include <webp/decode.h>

namespace loom::daemon2::media {

using loom::base::Bytes;

namespace {

// ---- decoders ---------------------------------------------------------------------------------------------------------

struct JpegError {
    jpeg_error_mgr mgr;
    std::jmp_buf jump;
};
void jpegFail(j_common_ptr c) { std::longjmp(reinterpret_cast<JpegError *>(c->err)->jump, 1); }
void jpegQuiet(j_common_ptr, int) {}
void jpegNoMessage(j_common_ptr) {}
void jpegProgress(j_common_ptr) { loom::base::jobBreathe(); }   // every few rows, on every pass

// JpegDecoder.Decode with 3 channels wanted (Bitmap.__FromData: preferRGBA false): RGB rows.
std::optional<Bitmap> decodeJpeg(std::string_view data)
{
    jpeg_decompress_struct c{};
    JpegError err{};
    c.err = jpeg_std_error(&err.mgr);
    err.mgr.error_exit = jpegFail;
    err.mgr.emit_message = jpegQuiet;
    err.mgr.output_message = jpegNoMessage;
    jpeg_progress_mgr progress{};
    progress.progress_monitor = jpegProgress;
    const std::unique_ptr<jpeg_decompress_struct, void (*)(j_decompress_ptr)> done(&c, jpeg_destroy_decompress);
    Bitmap b;
    if (setjmp(err.jump))
        return std::nullopt;
    jpeg_create_decompress(&c);
    c.progress = &progress;
    jpeg_mem_src(&c, reinterpret_cast<const unsigned char *>(data.data()), static_cast<unsigned long>(data.size()));
    jpeg_read_header(&c, TRUE);
    c.out_color_space = JCS_RGB;
    jpeg_start_decompress(&c);
    b.width = int(c.output_width);
    b.height = int(c.output_height);
    b.channels = 3;
    b.px.resize(size_t(b.width) * size_t(b.height) * 3);
    while (c.output_scanline < c.output_height) {
        JSAMPROW row = b.px.data() + size_t(c.output_scanline) * size_t(b.width) * 3;
        jpeg_read_scanlines(&c, &row, 1);
    }
    jpeg_finish_decompress(&c);
    return b;
}

struct PngReader {
    std::string_view data;
    size_t at = 0;
};
void pngRead(png_structp p, png_bytep out, png_size_t n)
{
    loom::base::jobBreathe();
    auto *r = static_cast<PngReader *>(png_get_io_ptr(p));
    if (r->at + n > r->data.size())
        png_error(p, "short");
    std::memcpy(out, r->data.data() + r->at, n);
    r->at += n;
}
void pngWarn(png_structp, png_const_charp) {}

// sls_png_decode_header / _data: png_set_expand, png_set_strip_16, png_set_gray_to_rgb, then 3 or 4 channels.
std::optional<Bitmap> decodePng(std::string_view data)
{
    png_structp p = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, pngWarn);
    if (!p)
        return std::nullopt;
    png_infop info = png_create_info_struct(p);
    if (!info) {
        png_destroy_read_struct(&p, nullptr, nullptr);
        return std::nullopt;
    }
    PngReader reader{data, 0};
    Bitmap b;
    std::vector<png_bytep> rows;
    if (setjmp(png_jmpbuf(p))) {
        png_destroy_read_struct(&p, &info, nullptr);
        return std::nullopt;
    }
    png_set_read_fn(p, &reader, pngRead);
    png_read_info(p, info);
    png_set_expand(p);
    png_set_strip_16(p);
    png_set_gray_to_rgb(p);
    png_set_interlace_handling(p);
    png_read_update_info(p, info);
    b.width = int(png_get_image_width(p, info));
    b.height = int(png_get_image_height(p, info));
    b.channels = int(png_get_channels(p, info));
    if (b.channels != 3 && b.channels != 4)
        png_error(p, "channels");
    b.px.resize(size_t(b.width) * size_t(b.height) * size_t(b.channels));
    rows.resize(size_t(b.height));
    for (int y = 0; y < b.height; ++y)
        rows[size_t(y)] = b.px.data() + size_t(y) * size_t(b.width) * size_t(b.channels);
    png_read_image(p, rows.data());
    png_read_end(p, nullptr);
    png_destroy_read_struct(&p, &info, nullptr);
    return b;
}

struct GifReader {
    std::string_view data;
    size_t at = 0;
};
int gifRead(GifFileType *g, GifByteType *out, int n)
{
    loom::base::jobBreathe();
    auto *r = static_cast<GifReader *>(g->UserData);
    const size_t take = std::min(size_t(std::max(n, 0)), r->data.size() - r->at);
    std::memcpy(out, r->data.data() + r->at, take);
    r->at += take;
    return int(take);
}

// gif_decode: the first image on the logical screen, 3 channels.
std::optional<Bitmap> decodeGif(std::string_view data)
{
    GifReader reader{data, 0};
    int error = 0;
    GifFileType *g = DGifOpen(&reader, gifRead, &error);
    if (!g)
        return std::nullopt;
    std::optional<Bitmap> out;
    if (DGifSlurp(g) == GIF_OK && g->ImageCount > 0 && g->SWidth > 0 && g->SHeight > 0) {
        const SavedImage &im = g->SavedImages[0];
        const ColorMapObject *map = im.ImageDesc.ColorMap ? im.ImageDesc.ColorMap : g->SColorMap;
        if (map) {
            Bitmap b;
            b.width = g->SWidth;
            b.height = g->SHeight;
            b.channels = 3;
            b.px.assign(size_t(b.width) * size_t(b.height) * 3, 0);
            const GifColorType bg = g->SColorMap && g->SBackGroundColor < g->SColorMap->ColorCount ? g->SColorMap->Colors[g->SBackGroundColor]
                                                                                                    : GifColorType{0, 0, 0};
            for (size_t i = 0; i < b.px.size(); i += 3) {
                b.px[i] = bg.Red;
                b.px[i + 1] = bg.Green;
                b.px[i + 2] = bg.Blue;
            }
            const GifImageDesc &d = im.ImageDesc;
            for (int y = 0; y < d.Height; ++y)
                for (int x = 0; x < d.Width; ++x) {
                    const int cx = d.Left + x, cy = d.Top + y;
                    if (cx < 0 || cy < 0 || cx >= b.width || cy >= b.height)
                        continue;
                    const int idx = im.RasterBits[size_t(y) * size_t(d.Width) + size_t(x)];
                    if (idx >= map->ColorCount)
                        continue;
                    uint8_t *o = b.px.data() + (size_t(cy) * size_t(b.width) + size_t(cx)) * 3;
                    o[0] = map->Colors[idx].Red;
                    o[1] = map->Colors[idx].Green;
                    o[2] = map->Colors[idx].Blue;
                }
            out = std::move(b);
        }
    }
    DGifCloseFile(g, &error);
    return out;
}

struct TiffMem {
    std::string_view data;
    toff_t at = 0;
};
tmsize_t tiffRead(thandle_t h, void *buf, tmsize_t n)
{
    loom::base::jobBreathe();
    auto *m = static_cast<TiffMem *>(h);
    const toff_t left = m->at < m->data.size() ? m->data.size() - m->at : 0;
    const tmsize_t take = tmsize_t(std::min<toff_t>(toff_t(n), left));
    std::memcpy(buf, m->data.data() + m->at, size_t(take));
    m->at += toff_t(take);
    return take;
}
tmsize_t tiffWrite(thandle_t, void *, tmsize_t) { return 0; }
toff_t tiffSeek(thandle_t h, toff_t off, int whence)
{
    auto *m = static_cast<TiffMem *>(h);
    if (whence == SEEK_SET)
        m->at = off;
    else if (whence == SEEK_CUR)
        m->at += off;
    else
        m->at = m->data.size() + off;
    return m->at;
}
int tiffClose(thandle_t) { return 0; }
toff_t tiffSize(thandle_t h) { return static_cast<TiffMem *>(h)->data.size(); }
int tiffMap(thandle_t, void **, toff_t *) { return 0; }
void tiffUnmap(thandle_t, void *, toff_t) {}
void tiffQuiet(const char *, const char *, va_list) {}

// tiff_decode: RGBA, top row first.
std::optional<Bitmap> decodeTiff(std::string_view data)
{
    TIFFSetErrorHandler(tiffQuiet);
    TIFFSetWarningHandler(tiffQuiet);
    TiffMem mem{data, 0};
    TIFF *t = TIFFClientOpen("cover", "rm", &mem, tiffRead, tiffWrite, tiffSeek, tiffClose, tiffSize, tiffMap, tiffUnmap);
    if (!t)
        return std::nullopt;
    uint32_t w = 0, h = 0;
    TIFFGetField(t, TIFFTAG_IMAGEWIDTH, &w);
    TIFFGetField(t, TIFFTAG_IMAGELENGTH, &h);
    std::optional<Bitmap> out;
    if (w > 0 && h > 0 && uint64_t(w) * h < (1ull << 28)) {
        std::vector<uint32_t> raster(size_t(w) * h);
        if (TIFFReadRGBAImageOriented(t, w, h, raster.data(), ORIENTATION_TOPLEFT, 0)) {
            Bitmap b;
            b.width = int(w);
            b.height = int(h);
            b.channels = 4;
            b.px.resize(raster.size() * 4);
            for (size_t i = 0; i < raster.size(); ++i) {
                b.px[i * 4] = uint8_t(TIFFGetR(raster[i]));
                b.px[i * 4 + 1] = uint8_t(TIFFGetG(raster[i]));
                b.px[i * 4 + 2] = uint8_t(TIFFGetB(raster[i]));
                b.px[i * 4 + 3] = uint8_t(TIFFGetA(raster[i]));
            }
            out = std::move(b);
        }
    }
    TIFFClose(t);
    return out;
}

uint32_t le32At(std::string_view d, size_t p)
{
    return uint32_t(uint8_t(d[p])) | (uint32_t(uint8_t(d[p + 1])) << 8) | (uint32_t(uint8_t(d[p + 2])) << 16) | (uint32_t(uint8_t(d[p + 3])) << 24);
}
uint16_t le16At(std::string_view d, size_t p) { return uint16_t(uint8_t(d[p]) | (uint8_t(d[p + 1]) << 8)); }

// bmp_decode: RGBA. Uncompressed 24 / 32 bits and 1 / 4 / 8-bit palettes, bottom-up or top-down rows; 32-bit BI_BITFIELDS
// through its masks, its alpha mask kept (verified against bmp_decode: BI_RGB's fourth byte is ignored, alpha 255).
std::optional<Bitmap> decodeBmp(std::string_view d)
{
    if (d.size() < 26)
        return std::nullopt;
    const uint32_t offset = le32At(d, 10), header = le32At(d, 14);
    int width = 0, height = 0, bpp = 0;
    uint32_t compression = 0, colors = 0;
    if (header == 12) {
        width = le16At(d, 18);
        height = int16_t(le16At(d, 20));
        bpp = le16At(d, 24);
    } else if (header >= 40 && d.size() >= 54) {
        width = int32_t(le32At(d, 18));
        height = int32_t(le32At(d, 22));
        bpp = le16At(d, 28);
        compression = le32At(d, 30);
        colors = le32At(d, 46);
    } else {
        return std::nullopt;
    }
    const bool topDown = height < 0;
    height = std::abs(height);
    if (width <= 0 || height <= 0 || (compression != 0 && !(compression == 3 && bpp == 32)))
        return std::nullopt;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32)
        return std::nullopt;
    const size_t stride = ((size_t(width) * size_t(bpp) + 31) / 32) * 4;
    if (offset + stride * size_t(height) > d.size())
        return std::nullopt;
    uint32_t masks[4] = {0x00ff0000u, 0x0000ff00u, 0x000000ffu, 0};
    if (compression == 3) {
        if (d.size() < 66)
            return std::nullopt;
        masks[0] = le32At(d, 54);
        masks[1] = le32At(d, 58);
        masks[2] = le32At(d, 62);
        masks[3] = header >= 56 && d.size() >= 70 ? le32At(d, 66) : 0;
    }
    auto channel = [](uint32_t v, uint32_t mask) -> uint8_t {
        if (!mask)
            return 255;
        const int shift = std::countr_zero(mask);
        const uint32_t m = mask >> shift, x = (v & mask) >> shift;
        return m == 255 ? uint8_t(x) : uint8_t(x * 255 / m);
    };
    const size_t palAt = 14 + header, palEntry = header == 12 ? 3 : 4;
    const size_t palCount = bpp <= 8 ? (colors ? colors : (1u << bpp)) : 0;
    if (palAt + palCount * palEntry > d.size())
        return std::nullopt;
    Bitmap b;
    b.width = width;
    b.height = height;
    b.channels = 4;
    b.px.resize(size_t(width) * size_t(height) * 4);
    for (int y = 0; y < height; ++y) {
        const size_t row = offset + size_t(topDown ? y : height - 1 - y) * stride;
        uint8_t *o = b.px.data() + size_t(y) * size_t(width) * 4;
        for (int x = 0; x < width; ++x, o += 4) {
            o[3] = 255;
            if (bpp == 32 && compression == 3) {
                const uint32_t v = le32At(d, row + size_t(x) * 4);
                o[0] = channel(v, masks[0]);
                o[1] = channel(v, masks[1]);
                o[2] = channel(v, masks[2]);
                o[3] = channel(v, masks[3]);
            } else if (bpp >= 24) {
                const size_t p = row + size_t(x) * size_t(bpp / 8);
                o[0] = uint8_t(d[p + 2]);
                o[1] = uint8_t(d[p + 1]);
                o[2] = uint8_t(d[p]);
            } else {
                const size_t bit = size_t(x) * size_t(bpp);
                const int v = (uint8_t(d[row + bit / 8]) >> (8 - bpp - int(bit % 8))) & ((1 << bpp) - 1);
                if (size_t(v) >= palCount)
                    return std::nullopt;
                const size_t p = palAt + size_t(v) * palEntry;
                o[0] = uint8_t(d[p + 2]);
                o[1] = uint8_t(d[p + 1]);
                o[2] = uint8_t(d[p]);
            }
        }
    }
    return b;
}

std::optional<Bitmap> decodeWebp(std::string_view data)
{
    const auto *const bytes = reinterpret_cast<const uint8_t *>(data.data());
    Bitmap b;
    if (!WebPGetInfo(bytes, data.size(), &b.width, &b.height))
        return std::nullopt;
    b.channels = 4;
    b.px.resize(size_t(b.width) * size_t(b.height) * 4);
    const std::unique_ptr<WebPIDecoder, void (*)(WebPIDecoder *)> decoder(WebPINewRGB(MODE_RGBA, b.px.data(), b.px.size(), b.width * 4), WebPIDelete);
    VP8StatusCode status = decoder ? VP8_STATUS_SUSPENDED : VP8_STATUS_OUT_OF_MEMORY;
    for (size_t have = 0; status == VP8_STATUS_SUSPENDED && have < data.size();) {
        have = std::min(have + 8192, data.size());
        status = WebPIUpdate(decoder.get(), bytes, have);
        loom::base::jobBreathe();
    }
    if (status != VP8_STATUS_OK)
        return std::nullopt;
    return b;
}

// ---- Lanczos (Pillow-SIMD's Resample.c, 8 bits per channel) -------------------------------------------------------------

constexpr int kPrecisionBits = 32 - 8 - 2;
constexpr int kMaxCoefsPrecision = 16 - 1;

double sincFilter(double x)
{
    if (x == 0.0)
        return 1.0;
    x = x * M_PI;
    return std::sin(x) / x;
}
double lanczosFilter(double x)
{
    // truncated sinc: -3 <= x < 3
    if (-3.0 <= x && x < 3.0)
        return sincFilter(x) * sincFilter(x / 3);
    return 0.0;
}

struct Coeffs {
    int ksize = 0, precision = 0;
    std::vector<int> bounds;   // xmin, count per output pixel
    std::vector<int> k;        // INT16 values
};

// precompute_coeffs + normalize_coeffs_8bpc (Pillow-SIMD: the coefficients as INT16 with the largest precision that
// keeps them under 2^15).
Coeffs coeffs(int inSize, double in0, double in1, int outSize)
{
    const double support0 = 3.0;
    const double scale = (in1 - in0) / outSize;
    const double filterscale = scale < 1.0 ? 1.0 : scale;
    const double support = support0 * filterscale;
    Coeffs c;
    c.ksize = int(std::ceil(support)) * 2 + 1;
    std::vector<double> pre(size_t(outSize) * size_t(c.ksize), 0.0);
    c.bounds.resize(size_t(outSize) * 2);
    for (int xx = 0; xx < outSize; ++xx) {
        const double center = in0 + (xx + 0.5) * scale;
        double ww = 0.0;
        const double ss = 1.0 / filterscale;
        int xmin = int(center - support + 0.5);
        if (xmin < 0)
            xmin = 0;
        int xmax = int(center + support + 0.5);
        if (xmax > inSize)
            xmax = inSize;
        xmax -= xmin;
        double *k = &pre[size_t(xx) * size_t(c.ksize)];
        int x = 0;
        for (; x < xmax; ++x) {
            const double w = lanczosFilter((x + xmin - center + 0.5) * ss);
            k[x] = w;
            ww += w;
        }
        for (x = 0; x < xmax; ++x)
            if (ww != 0.0)
                k[x] /= ww;
        for (; x < c.ksize; ++x)
            k[x] = 0;
        c.bounds[size_t(xx) * 2] = xmin;
        c.bounds[size_t(xx) * 2 + 1] = xmax;
    }
    double maxkk = pre.empty() ? 0.0 : pre[0];
    for (double v : pre)
        maxkk = std::max(maxkk, v);
    int precision = 0;
    for (; precision < kPrecisionBits; ++precision) {
        const int next = int(0.5 + maxkk * (1 << (precision + 1)));
        if (next >= (1 << kMaxCoefsPrecision))
            break;
    }
    c.precision = precision;
    c.k.resize(pre.size());
    for (size_t i = 0; i < pre.size(); ++i)
        c.k[i] = int16_t(pre[i] < 0 ? int(-0.5 + pre[i] * (1 << precision)) : int(0.5 + pre[i] * (1 << precision)));
    return c;
}

// Sums of 8-bit pixels times 16-bit coefficients, as Pillow keeps them: the whole sum fits 32 bits, a part of it may wrap.
uint8_t clip8(uint32_t v, int precision)
{
    const int32_t r = int32_t(v) >> precision;
    return uint8_t(r < 0 ? 0 : r > 255 ? 255 : r);
}

// ImagingResampleInner with the box (0, 0, w, h): the horizontal pass over the rows the vertical pass needs, then the
// vertical one, on RGBA. An RGB bitmap goes in and comes out as if it had been RGBA in between (alpha 255 in; on the way
// out ConvertRGBAToRGB(premultiply: true): c * a * 257 + 257 >> 16). The input is let go as soon as it has been read.
Bitmap resample(Bitmap in, int xsize, int ysize)
{
    const bool rgb = in.channels == 3, needH = xsize != in.width, needV = ysize != in.height;
    if (!needH && !needV && !rgb)
        return in;
    Coeffs cv = coeffs(in.height, 0.0, in.height, ysize);
    Bitmap t;
    if (needH || rgb) {
        const Coeffs ch = needH ? coeffs(in.width, 0.0, in.width, xsize) : Coeffs();
        const int yfirst = cv.bounds[0];
        const int ylast = cv.bounds[size_t(ysize) * 2 - 2] + cv.bounds[size_t(ysize) * 2 - 1];
        for (int i = 0; i < ysize; ++i)
            cv.bounds[size_t(i) * 2] -= yfirst;
        t.width = xsize;
        t.height = ylast - yfirst;
        t.channels = 4;
        t.px.resize(size_t(t.width) * size_t(t.height) * 4);
        std::vector<uint8_t> wide(rgb ? size_t(in.width) * 4 : 0);
        for (int yy = 0; yy < t.height; ++yy) {
            loom::base::jobBreathe();
            const uint8_t *row = in.px.data() + size_t(yy + yfirst) * size_t(in.width) * size_t(in.channels);
            uint8_t *o = t.px.data() + size_t(yy) * size_t(xsize) * 4;
            if (rgb) {
                uint8_t *w = needH ? wide.data() : o;
                for (int x = 0; x < in.width; ++x, w += 4, row += 3) {
                    w[0] = row[0];
                    w[1] = row[1];
                    w[2] = row[2];
                    w[3] = 255;
                }
                if (!needH)
                    continue;
                row = wide.data();
            }
            for (int xx = 0; xx < xsize; ++xx) {
                const int xmin = ch.bounds[size_t(xx) * 2], xmax = ch.bounds[size_t(xx) * 2 + 1];
                const int *k = &ch.k[size_t(xx) * size_t(ch.ksize)];
                const uint8_t *p = row + size_t(xmin) * 4;
                const uint32_t half = uint32_t(1) << (ch.precision - 1);
                uint32_t r = half, g = half, bl = half, al = half;
                for (int x = 0; x < xmax; ++x, p += 4) {
                    const uint32_t c = uint32_t(k[x]);
                    r += p[0] * c;
                    g += p[1] * c;
                    bl += p[2] * c;
                    al += p[3] * c;
                }
                o[0] = clip8(r, ch.precision);
                o[1] = clip8(g, ch.precision);
                o[2] = clip8(bl, ch.precision);
                o[3] = clip8(al, ch.precision);
                o += 4;
            }
        }
        in = Bitmap();
    } else {
        t = std::move(in);
    }
    if (!needV && !rgb)
        return t;
    Bitmap out;
    out.width = xsize;
    out.height = ysize;
    out.channels = rgb ? 3 : 4;
    out.px.resize(size_t(xsize) * size_t(ysize) * size_t(out.channels));
    const size_t stride = size_t(xsize) * 4;
    std::vector<uint32_t> sums(needV ? stride : 0);
    std::vector<uint8_t> line(rgb && needV ? stride : 0);
    for (int yy = 0; yy < ysize; ++yy) {
        loom::base::jobBreathe();
        uint8_t *o = out.px.data() + size_t(yy) * size_t(xsize) * size_t(out.channels);
        const uint8_t *from = t.px.data() + size_t(yy) * stride;
        if (needV) {
            const int ymin = cv.bounds[size_t(yy) * 2], ymax = cv.bounds[size_t(yy) * 2 + 1];
            const int *k = &cv.k[size_t(yy) * size_t(cv.ksize)];
            std::fill(sums.begin(), sums.end(), uint32_t(1) << (cv.precision - 1));
            for (int y = 0; y < ymax; ++y) {   // row by row: the way the memory lies
                const uint8_t *p = t.px.data() + size_t(y + ymin) * stride;
                const uint32_t c = uint32_t(k[y]);
                for (size_t x = 0; x < stride; ++x)
                    sums[x] += p[x] * c;
            }
            uint8_t *l = rgb ? line.data() : o;
            for (size_t x = 0; x < stride; ++x)
                l[x] = clip8(sums[x], cv.precision);
            from = l;
        }
        if (rgb)
            for (int x = 0; x < xsize; ++x, o += 3, from += 4)
                for (int c = 0; c < 3; ++c)
                    o[c] = uint8_t((uint32_t(from[c]) * from[3] * 257 + 257) >> 16);
    }
    return out;
}

// libjpegdds write_jpeg on tightly packed RGB rows.
std::optional<Bytes> writeJpegRgb(const uint8_t *pixels, int width, int height)
{
    jpeg_compress_struct c{};
    JpegError err{};
    c.err = jpeg_std_error(&err.mgr);
    err.mgr.error_exit = jpegFail;
    err.mgr.emit_message = jpegQuiet;
    err.mgr.output_message = jpegNoMessage;
    unsigned char *mem = nullptr;
    unsigned long memSize = 0;
    if (setjmp(err.jump)) {
        jpeg_destroy_compress(&c);
        std::free(mem);
        return std::nullopt;
    }
    jpeg_progress_mgr progress{};
    progress.progress_monitor = jpegProgress;
    jpeg_create_compress(&c);
    c.progress = &progress;
    jpeg_mem_dest(&c, &mem, &memSize);
    // libjpegdds write_jpeg: 3 components, JCS_RGB, jpeg_set_defaults, jpeg_set_quality(95, TRUE).
    c.image_width = JDIMENSION(width);
    c.image_height = JDIMENSION(height);
    c.input_components = 3;
    c.in_color_space = JCS_RGB;
    jpeg_set_defaults(&c);
    jpeg_set_quality(&c, 95, TRUE);
    jpeg_start_compress(&c, TRUE);
    while (c.next_scanline < c.image_height) {
        JSAMPROW row = const_cast<uint8_t *>(pixels) + size_t(c.next_scanline) * size_t(width) * 3;
        jpeg_write_scanlines(&c, &row, 1);
    }
    jpeg_finish_compress(&c);
    jpeg_destroy_compress(&c);
    Bytes out(std::string(reinterpret_cast<const char *>(mem), memSize));
    std::free(mem);
    return out;
}

} // namespace

Bitmap resampleRgba(Bitmap rgba, int width, int height) { return resample(std::move(rgba), width, height); }

std::optional<Bitmap> decodeImage(std::string_view d)
{
    auto u = [&](size_t i) { return i < d.size() ? uint8_t(d[i]) : uint8_t(0); };
    if (d.size() >= 26 && u(0) == 137 && d.substr(1, 7) == "PNG\r\n\x1a\n")
        return decodePng(d);
    if (d.size() >= 11 && d.substr(0, 4) == "GIF8" && (u(4) == '7' || u(4) == '9') && u(5) == 'a')
        return decodeGif(d);
    if (d.size() >= 4 && ((u(0) == 'I' && u(1) == 'I' && u(2) == 42 && u(3) == 0) || (u(0) == 'M' && u(1) == 'M' && u(2) == 0 && u(3) == 42)))
        return decodeTiff(d);
    if (d.size() > 6 && u(0) == 0xff && u(1) == 0xd8)
        return decodeJpeg(d);
    if (d.size() > 18 && u(0) == 'B' && u(1) == 'M')
        return decodeBmp(d);
    if (d.size() >= 12 && d.substr(0, 4) == "RIFF" && d.substr(8, 4) == "WEBP")
        return decodeWebp(d);
    return std::nullopt;
}

std::optional<Bitmap> scaleBitmap(Bitmap b, int width, int height)
{
    if (b.channels != 3 && b.channels != 4)
        return std::nullopt;   // ArgumentException("invalid channels")
    if (width < 1 || height < 1 || width > 16384 || height > 16384)
        return std::nullopt;   // CheckScaleDestination
    return resample(std::move(b), width, height);
}

std::optional<Bytes> encodeJpeg(const Bitmap &b)
{
    // Bitmap.Save(Jpeg): RGBA -> RGB (premultiply: false: alpha 0 is black, else the colour as is), grey -> RGB.
    std::vector<uint8_t> rgb;
    if (b.channels == 4 || b.channels == 1) {
        rgb.resize(size_t(b.width) * size_t(b.height) * 3);
        for (size_t i = 0, j = 0; i < rgb.size(); i += 3, j += size_t(b.channels)) {
            if (b.channels == 1) {
                rgb[i] = rgb[i + 1] = rgb[i + 2] = b.px[j];
            } else if (b.px[j + 3] == 0) {
                rgb[i] = rgb[i + 1] = rgb[i + 2] = 0;
            } else {
                rgb[i] = b.px[j];
                rgb[i + 1] = b.px[j + 1];
                rgb[i + 2] = b.px[j + 2];
            }
        }
    } else if (b.channels != 3) {
        return std::nullopt;
    }
    return writeJpegRgb(b.channels == 3 ? b.px.data() : rgb.data(), b.width, b.height);
}

std::optional<Bytes> exportCover(const Bytes &image, std::optional<int> originalWidth, std::optional<int> originalHeight)
{
    if (!originalWidth || !originalHeight)
        return image;
    std::optional<Bitmap> bitmap = decodeImage(std::string_view(image.data(), image.size()));
    if (!bitmap || bitmap->width <= 0 || bitmap->height <= 0)
        return std::nullopt;   // Bitmap.FromByteBuffer threw or gave null: Roon's catch drops the cover
    const double num = double(*originalWidth) / double(*originalHeight);
    const double num2 = double(bitmap->width) / double(bitmap->height);
    if (std::abs(num - num2) <= 0.001)
        return image;
    int num3, num4;
    if (num < 1.0) {
        num3 = int(double(bitmap->width) * num);
        num4 = int(double(num3) / num);
    } else {
        num3 = int(double(bitmap->height) * num);
        num4 = int(double(num3) / num);
    }
    const std::optional<Bitmap> scaled = scaleBitmap(std::move(*bitmap), num3, num4);
    if (!scaled)
        return std::nullopt;
    return encodeJpeg(*scaled);
}

bool parseOriginalSize(const std::string &value, int &width, int &height)
{
    // text.Trim().Split('x'): exactly two parts, both integers.
    size_t a = 0, b = value.size();
    while (a < b && std::isspace(uint8_t(value[a])))
        ++a;
    while (b > a && std::isspace(uint8_t(value[b - 1])))
        --b;
    const std::string t = value.substr(a, b - a);
    const size_t x = t.find('x');
    if (x == std::string::npos || t.find('x', x + 1) != std::string::npos)
        return false;
    try {
        size_t used = 0;
        width = std::stoi(t.substr(0, x), &used);
        if (used != x)
            return false;
        height = std::stoi(t.substr(x + 1), &used);
        return used == t.size() - x - 1;
    } catch (...) {
        return false;
    }
}

} // namespace loom::daemon2::media
