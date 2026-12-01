#include "Xlsx2.h"
#include "RowExtras2.h"

#include "daemon2/PropStore.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>

namespace loom::daemon2::live {

namespace {

std::string xmlEscaped(const std::string &s)
{
    std::string out;
    out.reserve(s.size());
    for (const char c : s) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        default:
            // XML 1.0 has no other control characters than tab, newline and carriage return.
            if (static_cast<unsigned char>(c) < 0x20 && c != '\t' && c != '\n' && c != '\r')
                break;
            out += c;
        }
    }
    return out;
}

// "A", "B", ... "Z", "AA", ...
std::string columnName(size_t i)
{
    std::string s;
    ++i;
    while (i > 0) {
        s.insert(s.begin(), char('A' + (i - 1) % 26));
        i = (i - 1) / 26;
    }
    return s;
}

void le16(std::string &o, uint16_t v)
{
    o += char(v & 0xff);
    o += char(v >> 8);
}

void le32(std::string &o, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        o += char((v >> (8 * i)) & 0xff);
}

struct Part {
    std::string name, data;
};

// A ZIP of stored (uncompressed) entries.
std::string storedZip(const std::vector<Part> &parts)
{
    std::string out, central;
    for (const Part &p : parts) {
        const uint32_t crc = crc32Of(p.data);
        const uint32_t offset = uint32_t(out.size());
        // Local file header: version 2.0, flags 0 (UTF-8 names are ASCII here), method 0 (stored), time/date 1980-01-01.
        le32(out, 0x04034b50);
        le16(out, 20); le16(out, 0); le16(out, 0); le16(out, 0); le16(out, 0x21);
        le32(out, crc); le32(out, uint32_t(p.data.size())); le32(out, uint32_t(p.data.size()));
        le16(out, uint16_t(p.name.size())); le16(out, 0);
        out += p.name;
        out += p.data;
        le32(central, 0x02014b50);
        le16(central, 20); le16(central, 20); le16(central, 0); le16(central, 0); le16(central, 0); le16(central, 0x21);
        le32(central, crc); le32(central, uint32_t(p.data.size())); le32(central, uint32_t(p.data.size()));
        le16(central, uint16_t(p.name.size())); le16(central, 0); le16(central, 0); le16(central, 0); le16(central, 0);
        le32(central, 0); le32(central, offset);
        central += p.name;
    }
    const uint32_t cdOffset = uint32_t(out.size());
    out += central;
    le32(out, 0x06054b50);
    le16(out, 0); le16(out, 0); le16(out, uint16_t(parts.size())); le16(out, uint16_t(parts.size()));
    le32(out, uint32_t(central.size())); le32(out, cdOffset); le16(out, 0);
    return out;
}

} // namespace

uint32_t crc32Of(const std::string &bytes)
{
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (const char ch : bytes)
        c = table[(c ^ uint8_t(ch)) & 0xff] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

std::string xlsxWorkbook(const XlsxSheet &sheet)
{
    const std::string head = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    std::vector<Part> parts;
    parts.push_back({"[Content_Types].xml", head +
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
        "</Types>"});
    parts.push_back({"_rels/.rels", head +
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
        "</Relationships>"});
    parts.push_back({"xl/workbook.xml", head +
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets><sheet name=\"" + xmlEscaped(sheet.name) + "\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>"});
    parts.push_back({"xl/_rels/workbook.xml.rels", head +
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
        "</Relationships>"});
    std::string ws = head + "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">";
    if (!sheet.columnWidths.empty()) {
        ws += "<cols>";
        for (size_t i = 0; i < sheet.columnWidths.size(); ++i)
            ws += std::format("<col min=\"{0}\" max=\"{0}\" width=\"{1}\" customWidth=\"1\"/>", i + 1, sheet.columnWidths[i]);
        ws += "</cols>";
    }
    ws += "<sheetData>";
    for (size_t r = 0; r < sheet.rows.size(); ++r) {
        ws += std::format("<row r=\"{}\">", r + 1);
        for (size_t c = 0; c < sheet.rows[r].size(); ++c)
            ws += std::format("<c r=\"{}{}\" t=\"inlineStr\"><is><t xml:space=\"preserve\">{}</t></is></c>", columnName(c), r + 1,
                              xmlEscaped(sheet.rows[r][c]));
        ws += "</row>";
    }
    ws += "</sheetData></worksheet>";
    parts.push_back({"xl/worksheets/sheet1.xml", ws});
    return storedZip(parts);
}

void exportSkippedFilesXlsx(loom::daemon2::PropStore &props, const loom::base::Json &skipped, const loom::base::Json &args)
{
    using loom::base::Json;
    using loom::base::jstr;
    const std::string dirArg = jstr(loom::base::jget(args, "dir"));
    const std::string dir = dirArg.empty() ? desktopDirectory() : dirArg;
    std::vector<const Json *> rows;
    const Json &indexes = loom::base::jget(args, "indexes");
    if (indexes.is_array()) {
        for (const Json &i : indexes)
            if (i.is_number_integer() && skipped.is_array() && i.get<int64_t>() >= 0 && size_t(i.get<int64_t>()) < skipped.size())
                rows.push_back(&skipped[size_t(i.get<int64_t>())]);
    } else if (skipped.is_array()) {
        for (const Json &r : skipped)
            rows.push_back(&r);
    }
    // SkippedFiles.method_export: sheet "Skipped Files", the header row, widths name/10 (ClosedXML's Width), then one row per
    // file: Reason, FileSize.ToString(), CreationTime.ToString(), ModificationTime.ToString(), the location's DisplayPath (else
    // its Name), RelativePath.
    XlsxSheet sheet;
    sheet.name = "Skipped Files";
    sheet.columnWidths = {17, 7, 15, 15, 30, 100};
    sheet.rows.push_back({"Reason", "Size", "Created", "Modified", "StorageLocation", "Path"});
    for (const Json *r : rows) {
        const Json &size = loom::base::jget(*r, "size");
        sheet.rows.push_back({jstr(*r, "reason"), size.is_number() ? std::to_string(size.get<int64_t>()) : std::string(),
                              jstr(*r, "createdText"), jstr(*r, "modifiedText"), jstr(*r, "storageLocation"), jstr(*r, "path")});
    }
    // DateTime.Now.Ticks (local time) names the file; fix_excel_extension(".xlsx") keeps ".xlsx".
    const auto now = std::chrono::system_clock::now();
    const int64_t us = std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_r(&t, &local);
    const int64_t ticks = (us + int64_t(local.tm_gmtoff) * 1000000) * 10 + 621355968000000000LL;
    const std::string path = (std::filesystem::path(dir) / std::format("SkippedFiles-{}.xlsx", ticks)).string();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::string bytes = xlsxWorkbook(sheet);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), std::streamsize(bytes.size()));
    const bool ok = out.good();
    out.close();
    Json state{{"format", "excel"}, {"kind", "skippedFiles"}, {"loading", false}, {"count", int(rows.size())},
               {"status", ok ? "Success" : "UnexpectedError"}, {"failed", !ok}};
    if (ok)
        state["path"] = path;
    props.set("spreadsheetExport", state);
}

} // namespace loom::daemon2::live
