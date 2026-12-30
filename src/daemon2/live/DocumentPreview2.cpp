#include "DocumentPreview2.h"

#include "HttpFetch2.h"

#include "base/Loop.h"
#include "base/Paths.h"
#include "base/System.h"

#include <cstdlib>
#include <filesystem>
#include <thread>
#include <utility>

namespace loom::daemon2 {

#ifdef LOOM_OS9
// Nothing draws PDFs there, so there is no pdftoppm to come here with.
void firstPageJpeg(loom::base::Loop &, const std::string &, const std::string &, std::function<void(const std::string &)>) {}
#else
namespace {

constexpr const char *kLongSide = "900";   // pixels: a preview is shown as a cover

std::string drawn(const std::string &pdftoppm, const std::string &url)
{
    const auto r = net::httpFetch("GET", url);
    if (!r || r->status != 200 || !r->body.starts_with("%PDF"))
        return {};
    std::string dir = loom::base::paths::tempDir() + "/loom-preview-XXXXXX";
    if (!mkdtemp(dir.data()))
        return {};
    const std::string pdf = dir + "/document.pdf", page = dir + "/page";
    std::string jpeg;
    if (loom::base::writeFileAtomic(pdf, r->body, 0600)
        && loom::base::runProgram(pdftoppm, {"-q", "-jpeg", "-f", "1", "-l", "1", "-singlefile", "-scale-to", kLongSide, pdf, page}))
        if (const auto bytes = loom::base::readFile(page + ".jpg"))
            jpeg = std::string(*bytes);
    std::error_code ec;
    for (const std::string &file : {pdf, page + ".jpg", dir})
        std::filesystem::remove(file, ec);
    return jpeg;
}

} // namespace

void firstPageJpeg(loom::base::Loop &loop, const std::string &pdftoppm, const std::string &url,
                   std::function<void(const std::string &)> done)
{
    std::thread([&loop, pdftoppm, url, done = std::move(done)]() mutable {
        loop.post([jpeg = drawn(pdftoppm, url), done = std::move(done)] { done(jpeg); });
    }).detach();
}
#endif

} // namespace loom::daemon2
