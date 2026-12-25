#pragma once

#include "types.h"

#include <QString>

namespace dupfind {

// Output format for an exported duplicate report.
enum class ReportFormat {
    Csv,   // flat table of duplicate files (spreadsheet friendly)
    Html,  // styled, self-contained report (files + folders + summary)
    Txt    // plain-text report
};

struct ExportResult {
    bool    ok          = false;
    QString message;      // human readable error / success note
    int     rowsWritten = 0; // number of data rows written
};

// Writes a report of a finished scan to `filePath`.  Pure file I/O — safe to
// call from the GUI thread (reports are small).
class Exporter {
public:
    static ExportResult writeReport(const ScanResult &result, ReportFormat format,
                                    const QString &filePath);

    // A timestamped default file name for the given format, e.g.
    // "dupfind-report-20261225-153001.csv".
    static QString suggestedFileName(ReportFormat format);
};

} // namespace dupfind