#include "exporter.h"

#include <QDateTime>
#include <QFile>
#include <QTextStream>

namespace dupfind {
namespace {

// "yyyy-MM-dd HH:mm:ss", or a dash for a missing/zero timestamp.
QString isoTime(std::int64_t secs)
{
    if (secs <= 0)
        return QStringLiteral("—");
    return QDateTime::fromSecsSinceEpoch(secs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

// CSV: wrap in quotes and double any embedded quote.
QString csvField(const QString &s)
{
    QString out = s;
    out.replace(QLatin1Char('"'), QLatin1String("\"\""));
    return QStringLiteral("\"%1\"").arg(out);
}

// HTML-escape the four characters that matter in text content / attributes.
QString htmlEscape(const QString &s)
{
    QString out;
    out.reserve(s.size());
    for (const QChar c : s) {
        switch (c.toLatin1()) {
        case '&':  out += QLatin1String("&amp;");  break;
        case '<':  out += QLatin1String("&lt;");   break;
        case '>':  out += QLatin1String("&gt;");   break;
        case '"':  out += QLatin1String("&quot;"); break;
        default:   out += c;                       break;
        }
    }
    return out;
}

int writeCsv(const ScanResult &result, QTextStream &out)
{
    int rows = 0;
    out << QStringLiteral("# DupFind report — generated %1\n")
           .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")));
    out << QStringLiteral("# Files scanned: %1 (%2)  |  duplicate files: %3  |  reclaimable: %4 bytes\n")
           .arg(result.stats.filesScanned).arg(result.stats.bytesScanned)
           .arg(result.stats.duplicateFiles).arg(result.stats.wastedBytes);
    out << QStringLiteral("group,size_bytes,modified,path\n");

    for (const DuplicateGroup &g : result.fileGroups) {
        for (const FileRecord &f : g.files) {
            out << g.id << ',' << f.size << ',' << csvField(isoTime(f.mtime)) << ','
                << csvField(f.path) << '\n';
            ++rows;
        }
    }
    return rows;
}

int writeTxt(const ScanResult &result, QTextStream &out)
{
    int rows = 0;
    out << "DupFind duplicate report\n";
    out << "Generated: " << QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) << "\n";
    out << "------------------------------------------------------------\n";
    out << "Files scanned      : " << result.stats.filesScanned      << "\n";
    out << "Data scanned       : " << result.stats.bytesScanned      << " bytes\n";
    out << "Folders scanned    : " << result.stats.dirsScanned       << "\n";
    out << "Duplicate files    : " << result.stats.duplicateFiles    << " in "
        << result.fileGroups.size() << " groups\n";
    out << "Reclaimable (files): " << result.stats.wastedBytes << " bytes\n";
    out << "Folder candidates  : " << result.folderGroups.size() << " groups (up to "
        << result.stats.folderWastedBytes << " bytes)\n";
    if (result.stats.errorCount > 0)
        out << "Read errors        : " << result.stats.errorCount << "\n";
    out << "\n";

    out << "DUPLICATE FILES\n";
    out << "==============\n";
    for (const DuplicateGroup &g : result.fileGroups) {
        out << "\nGroup " << g.id << "  (" << g.fileSize << " bytes each, "
            << g.files.size() << " copies, " << g.wastedBytes << " bytes reclaimable)\n";
        for (const FileRecord &f : g.files) {
            out << "  " << isoTime(f.mtime) << "  " << f.path << "\n";
            ++rows;
        }
    }

    if (!result.folderGroups.isEmpty()) {
        out << "\nSAME-SIZE FOLDER CANDIDATES (review before deleting)\n";
        out << "=====================================================\n";
        for (const FolderGroup &fg : result.folderGroups) {
            out << "\nGroup — total size " << fg.totalSize << " bytes, "
                << fg.folders.size() << " folders\n";
            for (const FolderRecord &fr : fg.folders) {
                out << "  " << fr.fileCount << " files  " << fr.path << "\n";
                ++rows;
            }
        }
    }

    if (!result.message.isEmpty()) {
        out << "\nNOTES\n-----\n" << result.message << "\n";
    }
    return rows;
}

int writeHtml(const ScanResult &result, QTextStream &out)
{
    int rows = 0;
    const QString generated =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));

    out << "<!doctype html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n";
    out << "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n";
    out << "<title>DupFind report</title>\n";
    out << "<style>\n";
    out << ":root{--bg:#0e1116;--panel:#161b22;--line:#21262d;--text:#e6edf3;"
           "--muted:#9da7b2;--accent:#2d7df6;}\n";
    out << "*{box-sizing:border-box}\n";
    out << "body{margin:0;background:var(--bg);color:var(--text);"
           "font-family:'Segoe UI',system-ui,-apple-system,sans-serif;font-size:14px;}\n";
    out << ".wrap{max-width:1080px;margin:0 auto;padding:32px 20px;}\n";
    out << "h1{font-size:26px;margin:0 0 4px;}\n";
    out << ".sub{color:var(--muted);margin:0 0 24px;}\n";
    out << ".cards{display:flex;flex-wrap:wrap;gap:12px;margin-bottom:28px;}\n";
    out << ".card{background:var(--panel);border:1px solid var(--line);border-radius:12px;"
           "padding:14px 18px;min-width:150px;}\n";
    out << ".card .num{font-size:22px;font-weight:700;}\n";
    out << ".card .lbl{color:var(--muted);font-size:12px;margin-top:2px;}\n";
    out << ".accent{color:var(--accent);}\n";
    out << "h2{font-size:16px;margin:24px 0 10px;}\n";
    out << "table{width:100%;border-collapse:collapse;background:var(--panel);"
           "border:1px solid var(--line);border-radius:12px;overflow:hidden;}\n";
    out << "th,td{padding:8px 12px;border-bottom:1px solid var(--line);text-align:left;}\n";
    out << "th{background:#1c2330;color:var(--muted);font-weight:600;font-size:12px;}\n";
    out << "td{font-size:13px;}\n";
    out << "tr:last-child td{border-bottom:none;}\n";
    out << ".path{font-family:ui-monospace,Consolas,monospace;word-break:break-all;}\n";
    out << ".foot{color:var(--muted);font-size:12px;margin-top:28px;}\n";
    out << "</style>\n</head>\n<body>\n<div class=\"wrap\">\n";

    out << "<h1>DupFind report</h1>\n";
    out << "<p class=\"sub\">Generated " << htmlEscape(generated) << " — free &amp; open source "
           "duplicate finder</p>\n";

    // Summary cards.
    out << "<div class=\"cards\">\n";
    out << "<div class=\"card\"><div class=\"num\">" << result.stats.filesScanned << "</div>"
           "<div class=\"lbl\">files scanned</div></div>\n";
    out << "<div class=\"card\"><div class=\"num accent\">" << result.stats.duplicateFiles
        << "</div><div class=\"lbl\">duplicate files</div></div>\n";
    out << "<div class=\"card\"><div class=\"num accent\">" << result.fileGroups.size()
        << "</div><div class=\"lbl\">duplicate groups</div></div>\n";
    out << "<div class=\"card\"><div class=\"num accent\">" << result.stats.wastedBytes
        << "</div><div class=\"lbl\">bytes reclaimable</div></div>\n";
    out << "<div class=\"card\"><div class=\"num\">" << result.folderGroups.size()
        << "</div><div class=\"lbl\">folder candidates</div></div>\n";
    out << "</div>\n";

    // Duplicate files table.
    out << "<h2>Duplicate files</h2>\n";
    if (result.fileGroups.isEmpty()) {
        out << "<p class=\"sub\">No duplicate files were found.</p>\n";
    } else {
        out << "<table>\n<thead><tr><th>Group</th><th>Size</th><th>Modified</th>"
               "<th>Path</th></tr></thead>\n<tbody>\n";
        for (const DuplicateGroup &g : result.fileGroups) {
            for (const FileRecord &f : g.files) {
                out << "<tr><td>" << g.id << "</td><td>" << f.size << "</td><td>"
                    << htmlEscape(isoTime(f.mtime)) << "</td><td class=\"path\">"
                    << htmlEscape(f.path) << "</td></tr>\n";
                ++rows;
            }
        }
        out << "</tbody>\n</table>\n";
    }

    // Same-size folder candidates.
    out << "<h2>Same-size folder candidates <span class=\"sub\">(review before deleting)</span></h2>\n";
    if (result.folderGroups.isEmpty()) {
        out << "<p class=\"sub\">No same-size folder groups.</p>\n";
    } else {
        out << "<table>\n<thead><tr><th>Group</th><th>Total size</th><th>Files</th>"
               "<th>Path</th></tr></thead>\n<tbody>\n";
        for (const FolderGroup &fg : result.folderGroups) {
            for (const FolderRecord &fr : fg.folders) {
                out << "<tr><td>" << fr.group << "</td><td>" << fr.totalSize << "</td><td>"
                    << fr.fileCount << "</td><td class=\"path\">" << htmlEscape(fr.path)
                    << "</td></tr>\n";
                ++rows;
            }
        }
        out << "</tbody>\n</table>\n";
    }

    if (!result.message.isEmpty()) {
        out << "<h2>Notes</h2>\n<p class=\"sub\">" << htmlEscape(result.message) << "</p>\n";
    }

    out << "<p class=\"foot\">DupFind — BLAKE3-powered duplicate finder. "
           "Same size + same hash means same content.</p>\n";
    out << "</div>\n</body>\n</html>\n";
    return rows;
}

} // namespace

ExportResult Exporter::writeReport(const ScanResult &result, ReportFormat format,
                                   const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        ExportResult r;
        r.ok = false;
        r.message = QStringLiteral("Could not open %1 for writing: %2")
                        .arg(filePath, file.errorString());
        return r;
    }

    QTextStream out(&file); // Qt 6 defaults to UTF-8.
    int rows = 0;
    switch (format) {
    case ReportFormat::Csv:  rows = writeCsv(result, out); break;
    case ReportFormat::Html: rows = writeHtml(result, out); break;
    case ReportFormat::Txt:  rows = writeTxt(result, out); break;
    }
    out.flush();
    file.close();

    ExportResult r;
    r.ok = true;
    r.rowsWritten = rows;
    r.message = QStringLiteral("Wrote %1 row(s) to %2").arg(rows).arg(filePath);
    return r;
}

QString Exporter::suggestedFileName(ReportFormat format)
{
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    switch (format) {
    case ReportFormat::Csv:  return QStringLiteral("dupfind-report-%1.csv").arg(stamp);
    case ReportFormat::Html: return QStringLiteral("dupfind-report-%1.html").arg(stamp);
    case ReportFormat::Txt:  return QStringLiteral("dupfind-report-%1.txt").arg(stamp);
    }
    return QStringLiteral("dupfind-report-%1.txt").arg(stamp);
}

} // namespace dupfind