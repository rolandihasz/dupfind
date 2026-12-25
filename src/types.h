#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>
#include <QMetaType>

#include <cstdint>

namespace dupfind {

// ---- Scan configuration ----------------------------------------------------

// Fast     : group by size, fingerprint a short prefix, (optionally verify).
// Thorough : group by size, then full-BLAKE3 every candidate file.
enum class ScanMode {
    Fast,
    Thorough
};

struct ScanOptions {
    QStringList     roots;             // folders and/or drive roots to scan
    ScanMode        mode          = ScanMode::Fast;
    std::uint64_t   minFileSize   = 0;        // ignore files smaller than this
    std::uint64_t   prefixBytes   = 64 * 1024;// bytes fingerprinted in Fast mode
    bool            verifyPrefixHits = true;  // confirm Fast hits with full hash
    bool            followSymlinks = false;   // descend into symlinked dirs
    bool            scanFolders   = true;     // also group folders by total size
    std::uint64_t   minFolderSize = 1ull << 20; // ignore tiny folder groups
    QStringList     excludeDirNames;          // dir names to skip (e.g. ".git")
    int             threadCount   = 0;        // 0 = hardware_concurrency
};

// ---- Records ---------------------------------------------------------------

struct FileRecord {
    QString        path;
    std::uint64_t  size  = 0;
    std::int64_t   mtime = 0;   // modification time, seconds since epoch
    std::uint32_t  group = 0;   // duplicate-group id (0 = not a duplicate)
};

struct FolderRecord {
    QString        path;
    std::uint64_t  totalSize = 0; // recursive size of this folder
    std::uint32_t  fileCount = 0; // number of files inside (recursive)
    std::uint32_t  group     = 0; // folder-duplicate-group id (0 = unique)
};

struct DuplicateGroup {
    std::uint32_t       id = 0;
    std::uint64_t       fileSize     = 0;
    std::uint64_t       wastedBytes  = 0;   // (count - 1) * fileSize
    QVector<FileRecord> files;              // byte-identical files
};

struct FolderGroup {
    std::uint64_t           totalSize = 0;
    QVector<FolderRecord>   folders;        // folders with identical total size
};

struct ScanStats {
    std::uint64_t filesScanned     = 0;
    std::uint64_t bytesScanned     = 0;
    std::uint64_t dirsScanned      = 0;
    std::uint64_t candidateFiles   = 0;  // files actually hashed
    std::uint64_t errorCount       = 0;
    std::uint64_t duplicateFiles   = 0;  // files that are part of a dup group
    std::uint64_t wastedBytes      = 0;  // total reclaimable bytes (files)
    std::uint64_t duplicateFolders = 0;
    std::uint64_t folderWastedBytes = 0;
};

// Everything a finished scan produces, shipped to the GUI in one go.
struct ScanResult {
    QVector<DuplicateGroup> fileGroups;
    QVector<FolderGroup>    folderGroups;
    ScanStats               stats;
    bool                    cancelled = false;
    QString                 message;    // non-fatal warnings / summary
};

} // namespace dupfind

Q_DECLARE_METATYPE(dupfind::ScanResult)
Q_DECLARE_METATYPE(dupfind::ScanOptions)
Q_DECLARE_METATYPE(dupfind::DuplicateGroup)
Q_DECLARE_METATYPE(dupfind::FolderGroup)
Q_DECLARE_METATYPE(dupfind::FileRecord)
Q_DECLARE_METATYPE(dupfind::FolderRecord)