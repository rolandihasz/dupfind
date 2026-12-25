#pragma once

#include <QString>
#include <QStringList>

namespace dupfind {

// How checked items are removed.
enum class DeleteMode {
    Trash,     // Windows: Recycle Bin; Linux: freedesktop Trash.  Reversible.
    Permanent  // No undo.  Use with care.
};

struct DeleteResult {
    bool    ok = false;         // everything requested was removed
    int     removedCount = 0;
    int     failedCount = 0;
    QString detail;             // per-item failure reasons, if any
    QString note;               // e.g. "trash unavailable -> deleted permanently"
};

// Remove files and/or whole directory trees.
//
// * Trash mode batches by drive root on Windows (the Recycle Bin API is
//   per-root) and uses the freedesktop Trash spec on Linux, falling back to
//   permanent deletion (with a note) only when no trash location exists.
// * Permanent mode removes files and recurses into directories; symlinks are
//   unlinked, never followed.
//
// All paths are expected to be absolute (as produced by the scanner).
class Deleter {
public:
    static DeleteResult removePaths(const QStringList &paths, DeleteMode mode);

    // Human label for a mode, for dialogs.
    static QString modeLabel(DeleteMode mode);
};

} // namespace dupfind