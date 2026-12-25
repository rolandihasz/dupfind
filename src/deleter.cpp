#include "deleter.h"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QString>
#include <QUrl>

#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shlobj.h>
#include <cstring>
#include <string>
#endif

namespace dupfind {
namespace {

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

// Remove a single file.  Reports a reason on failure.
bool removeFile(const QString &path, QString *err)
{
    if (QFile::remove(path))
        return true;
    if (err)
        *err = QStringLiteral("remove failed: %1").arg(path);
    return false;
}

// Recursively delete a directory tree.  Symlinks are unlinked, never followed,
// so a link to a big directory cannot cause the target's contents to be lost.
bool removeTree(const QString &path, QString *err)
{
    QDir dir(path);
    if (!dir.exists()) {
        if (err)
            *err = QStringLiteral("missing: %1").arg(path);
        return false;
    }

    const QFileInfoList entries = dir.entryInfoList(
        QDir::Dirs | QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);

    for (const QFileInfo &fi : entries) {
        const QString child = dir.filePath(fi.fileName());
        if (fi.isSymLink()) {
            if (!removeFile(child, err))
                return false;
        } else if (fi.isDir()) {
            if (!removeTree(child, err))
                return false;
        } else {
            if (!removeFile(child, err))
                return false;
        }
    }

    if (!dir.rmdir(path)) {
        if (err)
            *err = QStringLiteral("rmdir failed: %1").arg(path);
        return false;
    }
    return true;
}

// Remove a path whether it is a file or a directory.
bool removeEither(const QString &path, QString *err)
{
    const QFileInfo fi(path);
    return fi.isDir() ? removeTree(path, err) : removeFile(path, err);
}

// Recursively copy a tree (used when a rename would cross devices).
bool copyTree(const QString &src, const QString &dst, QString *err)
{
    if (!QDir().mkpath(dst)) {
        if (err)
            *err = QStringLiteral("cannot create %1").arg(dst);
        return false;
    }

    QDir s(src);
    const QFileInfoList entries = s.entryInfoList(
        QDir::Dirs | QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);

    for (const QFileInfo &fi : entries) {
        const QString from = s.filePath(fi.fileName());
        const QString to   = QDir(dst).filePath(fi.fileName());

        if (fi.isSymLink()) {
            // Best effort: move the link; if that fails (cross-device), copy
            // the target's contents so the data is not lost.
            if (QFile::rename(from, to))
                continue;
            const QString target = fi.symLinkTarget();
            if (target.isEmpty()) {
                // Broken link: just drop it.
                if (!removeFile(from, err))
                    return false;
                continue;
            }
            const QFileInfo tf(target);
            if (tf.isDir()) {
                if (!copyTree(target, to, err))
                    return false;
            } else if (!QFile::copy(target, to)) {
                if (err)
                    *err = QStringLiteral("copy failed: %1").arg(target);
                return false;
            }
        } else if (fi.isDir()) {
            if (!copyTree(from, to, err))
                return false;
        } else {
            if (!QFile::copy(from, to)) {
                if (err)
                    *err = QStringLiteral("copy failed: %1").arg(from);
                return false;
            }
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Windows: Recycle Bin
// ---------------------------------------------------------------------------
#ifdef Q_OS_WIN

QString windowsErrorText(unsigned long code)
{
    wchar_t *raw = nullptr;
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_ALLOCATE_BUFFER |
                       FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, code, 0, reinterpret_cast<LPWSTR>(&raw), 0, nullptr);
    QString text = (raw != nullptr) ? QString::fromWCharArray(raw) : QString();
    if (raw != nullptr)
        LocalFree(raw);
    return text.trimmed();
}

// Root of a Windows path: a drive-letter root ("C:/") or a UNC share root
// ("//server/share/").  Empty for anything else (relative paths).
QString windowsRootOf(const QString &path)
{
    if (path.size() >= 2 && path.at(1) == QLatin1Char(':'))
        return path.left(2) + QLatin1String("/");
    if (path.startsWith(QLatin1String("\\\\"))) {
        const int s1 = path.indexOf(QLatin1Char('\\'), 2);
        const int s2 = (s1 < 0) ? -1 : path.indexOf(QLatin1Char('\\'), s1 + 1);
        return (s2 < 0) ? path : path.left(s2 + 1);
    }
    return QString();
}

// Delete a batch of paths (same drive root) into the Recycle Bin.
bool windowsTrashBatch(const QStringList &paths, QString *err)
{
    // SHFileOperation wants a double-null-terminated list of paths.
    std::wstring ws;
    ws.reserve(64);
    for (const QString &p : paths) {
        ws.append(p.toStdWString());
        ws.push_back(L'\0');
    }
    ws.push_back(L'\0'); // final terminator (c_str() adds one more; harmless)

    SHFILEOPSTRUCTW op;
    std::memset(&op, 0, sizeof(op));
    op.hwnd   = nullptr;
    op.wFunc  = FO_DELETE;
    op.pFrom  = ws.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;

    const int res = SHFileOperationW(&op);
    if (res == 0 && !op.fAnyOperationsAborted)
        return true;

    QString detail = QStringLiteral("Recycle Bin delete failed (code %1)").arg(res);
    const QString sys = windowsErrorText(static_cast<unsigned long>(res));
    if (!sys.isEmpty())
        detail += QStringLiteral(" — ") + sys;
    if (op.fAnyOperationsAborted)
        detail += QStringLiteral(" (aborted; some items may remain)");
    if (err)
        *err = detail;
    return false;
}

#endif // Q_OS_WIN

// ---------------------------------------------------------------------------
// Linux: freedesktop Trash
// ---------------------------------------------------------------------------
#ifndef Q_OS_WIN

QString trashBaseDir()
{
    const QByteArray xdg = qgetenv("XDG_DATA_HOME");
    QString base;
    if (!xdg.isEmpty()) {
        base = QString::fromLocal8Bit(xdg) + QLatin1String("/Trash");
    } else {
        const QByteArray home = qgetenv("HOME");
        if (home.isEmpty())
            return QString();
        base = QString::fromLocal8Bit(home) + QLatin1String("/.local/share/Trash");
    }
    return base;
}

// Percent-encode a path for a .trashinfo "Path=" entry (keep '/').
QString trashInfoEscape(const QString &path)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(path.toUtf8(), "/"));
}

// Move one item into the Trash, writing its .trashinfo.  Returns false (with a
// reason) if the move is impossible; the caller decides on a fallback.
bool trashMove(const QString &src, QString *err)
{
    const QString base = trashBaseDir();
    if (base.isEmpty()) {
        if (err)
            *err = QStringLiteral("no trash location (HOME / XDG_DATA_HOME unset)");
        return false;
    }

    const QString filesDirPath = base + QLatin1String("/files");
    const QString infoDirPath  = base + QLatin1String("/info");
    if (!QDir().mkpath(filesDirPath) || !QDir().mkpath(infoDirPath)) {
        if (err)
            *err = QStringLiteral("cannot create trash directories");
        return false;
    }

    QString name = QFileInfo(src).fileName();
    if (name.isEmpty())
        name = QStringLiteral("item");

    // Unique target name inside files/.
    QString target = filesDirPath + QLatin1Char('/') + name;
    int suffix = 1;
    while (QFile::exists(target) ||
           QFile::exists(infoDirPath + QLatin1Char('/') + name + QLatin1Char('.')
                         + QString::number(suffix) + QStringLiteral(".trashinfo"))) {
        target = filesDirPath + QLatin1Char('/') + name + QLatin1Char('.') + QString::number(suffix);
        ++suffix;
    }

    // Move; fall back to copy+remove when the rename crosses devices.
    if (!QFile::rename(src, target)) {
        const QFileInfo fi(src);
        if (fi.isDir()) {
            if (!copyTree(src, target, err))
                return false;
            if (!removeTree(src, err))
                return false;
        } else if (fi.isSymLink()) {
            const QString linkTarget = fi.symLinkTarget();
            if (linkTarget.isEmpty()) {
                if (err)
                    *err = QStringLiteral("broken symlink: %1").arg(src);
                return false;
            }
            const QFileInfo tf(linkTarget);
            if (tf.isDir()) {
                if (!copyTree(linkTarget, target, err))
                    return false;
            } else if (!QFile::copy(linkTarget, target)) {
                if (err)
                    *err = QStringLiteral("copy failed: %1").arg(linkTarget);
                return false;
            }
            if (!removeFile(src, err))
                return false;
        } else {
            if (!QFile::copy(src, target)) {
                if (err)
                    *err = QStringLiteral("copy failed: %1").arg(src);
                return false;
            }
            if (!removeFile(src, err))
                return false;
        }
    }

    // Write the .trashinfo record.
    const QString infoPath = infoDirPath + QLatin1Char('/')
                             + QFileInfo(target).fileName() + QStringLiteral(".trashinfo");
    QString info;
    info += QStringLiteral("[Trash Info]\n");
    info += QStringLiteral("Path=") + trashInfoEscape(src) + QStringLiteral("\n");
    info += QStringLiteral("DeletionDate=")
            + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-ddThh:mm:ss"))
            + QStringLiteral("\n");

    QFile infoFile(infoPath);
    if (!infoFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (err)
            *err = QStringLiteral("cannot write .trashinfo for %1").arg(target);
        return false; // moved, but untracked: report so the user can inspect
    }
    infoFile.write(info.toUtf8());
    infoFile.close();
    return true;
}

#endif // !Q_OS_WIN

} // namespace

// ---------------------------------------------------------------------------
// Deleter
// ---------------------------------------------------------------------------

DeleteResult Deleter::removePaths(const QStringList &paths, DeleteMode mode)
{
    DeleteResult res;

    // Split into "really there" vs missing (a broken symlink still counts as
    // present, so its link can be removed).
    QStringList present;
    for (const QString &p : paths) {
        const QFileInfo fi(p);
        if (fi.exists() || fi.isSymLink())
            present << p;
        else {
            ++res.failedCount;
            res.detail += QStringLiteral("not found: %1\n").arg(p);
        }
    }
    if (present.isEmpty()) {
        res.ok = (res.failedCount == 0);
        return res;
    }

    if (mode == DeleteMode::Trash) {
#ifdef Q_OS_WIN
        // The Recycle Bin API works per drive root, so batch by root.
        QHash<QString, QStringList> batches;
        for (const QString &p : std::as_const(present)) {
            const QString root = windowsRootOf(p);
            if (root.isEmpty()) {
                ++res.failedCount;
                res.detail += QStringLiteral("no drive root for: %1\n").arg(p);
                continue;
            }
            batches[root].append(p);
        }
        for (auto it = batches.constBegin(); it != batches.constEnd(); ++it) {
            const QStringList &batch = it.value();
            QString err;
            if (windowsTrashBatch(batch, &err)) {
                res.removedCount += static_cast<int>(batch.size());
            } else {
                res.failedCount += static_cast<int>(batch.size());
                res.detail += err + QLatin1Char('\n');
            }
        }
#else
        const QString base = trashBaseDir();
        const bool trashReady = !base.isEmpty()
                && QDir().mkpath(base + QLatin1String("/files"))
                && QDir().mkpath(base + QLatin1String("/info"));
        for (const QString &p : std::as_const(present)) {
            QString err;
            bool ok = false;
            if (trashReady) {
                ok = trashMove(p, &err);
                if (!ok) {
                    ++res.failedCount;
                    res.detail += err + QLatin1Char('\n');
                }
            } else {
                // No trash available: fall back to permanent, but say so.
                res.note = QStringLiteral("Trash unavailable — items were deleted permanently.");
                ok = removeEither(p, &err);
                if (!ok) {
                    ++res.failedCount;
                    res.detail += err + QLatin1Char('\n');
                }
            }
            if (ok)
                ++res.removedCount;
        }
#endif
    } else {
        // Permanent.
        for (const QString &p : std::as_const(present)) {
            QString err;
            if (removeEither(p, &err))
                ++res.removedCount;
            else {
                ++res.failedCount;
                res.detail += err + QLatin1Char('\n');
            }
        }
    }

    res.ok = (res.failedCount == 0);
    return res;
}

QString Deleter::modeLabel(DeleteMode mode)
{
    switch (mode) {
    case DeleteMode::Trash:
        return QStringLiteral("Move to Recycle Bin / Trash (recommended, reversible)");
    case DeleteMode::Permanent:
        return QStringLiteral("Delete permanently (NO undo — be careful)");
    }
    return {};
}

} // namespace dupfind