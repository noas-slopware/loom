// The first page of a PDF as a JPEG, drawn by poppler's pdftoppm: what Roon's own viewer leaves on the Core for a document
// nobody has opened before (Library::SetAuxFilePreview).
#pragma once

#include <functional>
#include <string>

namespace loom::base {
class Loop;
}

namespace loom::daemon2 {

// Fetches `url` and draws its first page with the program `pdftoppm`, on a thread of its own. `done` gets the picture on the
// loop, "" when the document can't be fetched or drawn.
void firstPageJpeg(loom::base::Loop &loop, const std::string &pdftoppm, const std::string &url,
                   std::function<void(const std::string &jpeg)> done);

} // namespace loom::daemon2
