// Agent J (BACKEND-GAPS-FE): Roon's small formatters and the skipped files workbook. Included by tst_daemon2.cpp.
#include "daemon2/live/RowExtras2.h"
#include "daemon2/live/Xlsx2.h"

TEST_CASE(gapFormattersJ)
{
    using namespace loom::daemon2::live;
    // format_file_size (init.broo)
    CHECK_EQ(formatFileSize(999), std::string("999 bytes"));
    CHECK_EQ(formatFileSize(1001), std::string("2 KB"));
    CHECK_EQ(formatFileSize(12345678), std::string("12.3 MB"));
    CHECK_EQ(formatFileSize(int64_t(3) * 1000 * 1000 * 1000), std::string("3 GB"));
    // format_background_work_time
    CHECK_EQ(formatBackgroundWorkHour(0), std::string("12 AM"));
    CHECK_EQ(formatBackgroundWorkHour(3), std::string("3 AM"));
    CHECK_EQ(formatBackgroundWorkHour(12), std::string("12 PM"));
    CHECK_EQ(formatBackgroundWorkHour(18), std::string("6 PM"));
    // format_last_seen
    const int64_t now = int64_t(1800000000) * 1000;
    CHECK_EQ(formatLastSeen(now - 2000, now), std::string("Just now"));
    CHECK_EQ(formatLastSeen(now - 1000 * 1000, now), std::string("16 minutes ago"));
    CHECK_EQ(formatLastSeen(now - 3600 * 1000, now), std::string("1 hour ago"));
    CHECK_EQ(formatLastSeen(now - int64_t(400) * 86400 * 1000, now), std::string());
    // Roon's location / share banners
    CHECK_EQ(storageLocationErrorText("AlreadyExists"), std::string("This folder has already been added."));
    CHECK_EQ(addShareErrorText("NotAvailable"), std::string("Could not connect to share: Host not found"));
    CHECK_EQ(addShareErrorText("Weird"), std::string("There was an Unexpected error: Weird"));
    // MUSE device line
    CHECK_EQ(museEndpointDevice("HQPlayer", nullptr), std::string("HQPlayer"));
    CHECK_EQ(museEndpointDevice("Local", nullptr), std::string());
    // CRC-32 check value and a workbook that is a ZIP with the sheet in it.
    CHECK_EQ(crc32Of("123456789"), 0xCBF43926u);
    XlsxSheet sheet{"Skipped Files", {17, 7}, {{"Reason", "Size"}, {"Corrupt & <odd>", "12"}}};
    const std::string x = xlsxWorkbook(sheet);
    CHECK(x.starts_with("PK\x03\x04"));
    CHECK(x.find("Corrupt &amp; &lt;odd&gt;") != std::string::npos);
    CHECK(x.find("xl/worksheets/sheet1.xml") != std::string::npos);
}
