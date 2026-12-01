// Export to a folder (ED-136): the cover ExportTrack.Spin embeds, as Roon's client makes it.
//  - The image: the album's Image through BrokerImageHelper.GetImageSpec(image, ORIGINAL_SIZE), i.e. its Url with
//    "broker://" on the Core's base URL and __ROON_IMAGE_SIZE__ as "original"; the stated size is the response's
//    Original-Size header when it has one (UriImageSpec.GetOriginalSize), else the Image's OriginalWidth / OriginalHeight.
//  - No stated size, or the decoded bitmap has the stated aspect ratio (within 0.001): the bytes go in untouched.
//  - Otherwise the bitmap is stretched to the stated aspect (Roon's own integer arithmetic) with libimagescaler's
//    scale() (Pillow-SIMD's Lanczos on RGBA) and saved as JPEG the way Imagoo does (libjpeg-turbo, quality 95, RGB,
//    defaults otherwise; RGBA flattened with alpha 0 as black).
//  - Anything failing in between (a format Imagoo can't decode, a 1-channel bitmap Utils.Scale refuses, a target over
//    16384) leaves the track without a cover, as Roon's catch does.
// Decoders as Imagoo's: JPEG (libjpeg-turbo, RGB), PNG (libpng: expand, strip 16, gray to RGB), GIF (giflib, first
// image, RGB), TIFF (libtiff, RGBA), BMP (RGBA), WebP (libwebp, RGBA).
#pragma once

#include "base/Bytes.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace loom::daemon2::media {

struct Bitmap {
    int width = 0, height = 0, channels = 0;   // tightly packed rows (stride = width * channels)
    std::vector<uint8_t> px;
};

// Imagoo Bitmap.FromByteBuffer: nullopt when the data is no image Imagoo decodes.
std::optional<Bitmap> decodeImage(std::string_view data);
// libimagescaler scale() on a 4-channel bitmap: Pillow-SIMD's ImagingResample with the Lanczos filter.
Bitmap resampleRgba(const Bitmap &rgba, int width, int height);
// Imagoo Utils.Scale / Bitmap.Scale: 3 channels go through RGBA and back; 1 channel and targets out of 1..16384 fail.
std::optional<Bitmap> scaleBitmap(const Bitmap &b, int width, int height);
// Imagoo Bitmap.Save(Jpeg): libjpeg-turbo quality 95, baseline, RGB.
std::optional<loom::base::Bytes> encodeJpeg(const Bitmap &b);
// ExportTrack.Spin's image block: the bytes to embed, nullopt for no cover.
std::optional<loom::base::Bytes> exportCover(const loom::base::Bytes &image, std::optional<int> originalWidth,
                                             std::optional<int> originalHeight);
// "Original-Size: <w>x<h>" (UriImageSpec.GetOriginalSize); false when it doesn't parse.
bool parseOriginalSize(const std::string &value, int &width, int &height);

} // namespace loom::daemon2::media
