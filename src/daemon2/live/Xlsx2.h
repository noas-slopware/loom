// A one-sheet .xlsx (Office Open XML in a stored ZIP), text cells only: what Roon's client writes with ClosedXML for the
// skipped files export (SkippedFiles.method_export). No compression and no library: the parts are small XML.
#pragma once

#include "base/Json.h"

#include <cstdint>
#include <string>
#include <vector>

namespace loom::daemon2::live {

struct XlsxSheet {
    std::string name;                               // the worksheet's name
    std::vector<double> columnWidths;               // per column, in characters (ClosedXML's Column(n).Width)
    std::vector<std::vector<std::string>> rows;     // text cells, row by row
};

// The workbook's bytes.
std::string xlsxWorkbook(const XlsxSheet &sheet);

// CRC-32 (IEEE 802.3), as ZIP stores it.
uint32_t crc32Of(const std::string &bytes);

} // namespace loom::daemon2::live

namespace loom::daemon2 {
class PropStore;
}

namespace loom::daemon2::live {

// call skippedFilesExport {indexes?, dir?} (ST-136): the "Export to Excel" of Roon's Skipped files page
// (SkippedFiles.method_export): the rows of libraryMaintenance.skipped (`indexes` in the order the page shows them, else all)
// written as "SkippedFiles-<ticks>.xlsx" on the desktop (or `dir`); prop spreadsheetExport {kind: "skippedFiles", ...}.
void exportSkippedFilesXlsx(loom::daemon2::PropStore &props, const loom::base::Json &skipped, const loom::base::Json &args);

} // namespace loom::daemon2::live
