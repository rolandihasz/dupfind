#include "scanner.h"

#include "types.h"
#include "blake3util.h"

#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QRunnable>
#include <QSet>
#include <QThread>
#include <QThreadPool>
#include <QVector>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <functional>
#include <thread>
#include <utility>
#include <vector>

namespace dupfind {
namespace {

// ---------------------------------------------------------------------------
// Directory-tree bookkeeping
// ---------------------------------------------------------------------------
struct DirInfo {
    QString          parent;        // parent dir path (empty for roots)
    std::uint64_t    directSize  = 0; // bytes in files directly inside
    std::uint32_t    directFiles = 0; // files directly inside
    std::uint64_t    subtreeSize  = 0; // recursive size (computed post-walk)
    std::uint32_t    subtreeFiles = 0; // recursive file count (post-walk)
    int              parentIndex  = -1; // index into dirOrder (resolved later)
};

// ---------------------------------------------------------------------------
// Shared state for the parallel walk
// ---------------------------------------------------------------------------
struct WalkState {
    QMutex      mutex;                       // guards queue / dirs / dirOrder
    std::deque<QString> queue;               // directories still to scan
    std::atomic<int>    processing{0};       // workers currently inside a dir
    std::atomic_bool    cancel{false};
    std::atomic_bool    done{false};

    QHash<QString, DirInfo> dirs;            // every directory seen (key=path)
    QVector<QString>        dirOrder;        // creation order (parents first)
    std::vector<std::vector<FileRecord>> perTaskFiles;

    QSet<QString> visitedCanonical;          // cycle guard (followSymlinks only)

    std::atomic<std::uint64_t> dirsScanned{0};
    std::atomic<std::uint64_t> filesScanned{0};
    std::atomic<std::uint64_t> bytesScanned{0};
    std::atomic<std::uint64_t> errors{0};

    const ScanOptions *opts = nullptr;
    std::function<void(std::uint64_t, std::uint64_t, std::uint64_t)> progress;
    std::atomic<std::int64_t> lastEmitMs{0};
};

// True when `a` is a strict ancestor directory of `b`.
bool isAncestorPath(const QString &a, const QString &b)
{
    if (a.size() >= b.size() || !b.startsWith(a))
        return false;
    const QChar c = b.at(a.size());
    return c == QLatin1Char('/') || c == QLatin1Char('\\');
}

// ---------------------------------------------------------------------------
// Scan exactly one directory (called by worker threads)
// ---------------------------------------------------------------------------
void scanOneDir(const QString &dir, WalkState *st,
                std::vector<FileRecord> &localFiles)
{
    const ScanOptions &o = *st->opts;

    QDir qdir(dir);
    QDir::Filters filters = QDir::Dirs | QDir::Files | QDir::Hidden
                          | QDir::System | QDir::NoDotAndDotDot;
    if (!o.followSymlinks)
        filters |= QDir::NoSymLinks;

    const QFileInfoList entries = qdir.entryInfoList(filters);

    std::uint64_t dirDirectSize  = 0;
    std::uint32_t dirDirectFiles = 0;
    QString      childPath;

    for (const QFileInfo &fi : entries) {
        const QString name = fi.fileName();

        if (fi.isDir()) {
            // honour the exclude list (case-insensitive)
            if (!o.excludeDirNames.isEmpty()) {
                bool excluded = false;
                for (const QString &ex : o.excludeDirNames) {
                    if (name.compare(ex, Qt::CaseInsensitive) == 0) {
                        excluded = true;
                        break;
                    }
                }
                if (excluded)
                    continue;
            }

            childPath = QDir::cleanPath(dir + QDir::separator() + name);

            // Cycle guard: only needed when descending symlinked dirs.
            if (o.followSymlinks && fi.isSymLink()) {
                const QString canon = QFileInfo(childPath).canonicalFilePath();
                if (canon.isEmpty())
                    continue; // broken symlink
                QMutexLocker lock(&st->mutex);
                if (st->visitedCanonical.contains(canon))
                    continue;
                st->visitedCanonical.insert(canon);
            }

            // Register + enqueue the child (batched under the lock below).
            {
                QMutexLocker lock(&st->mutex);
                DirInfo &child = st->dirs[childPath];
                child.parent = dir;
                st->dirOrder.append(childPath);
                st->queue.push_back(childPath);
            }
        } else if (fi.isFile()) {
            const std::uint64_t sz = static_cast<std::uint64_t>(fi.size());
            dirDirectSize  += sz;
            dirDirectFiles += 1;
            st->filesScanned.fetch_add(1, std::memory_order_relaxed);
            st->bytesScanned.fetch_add(sz, std::memory_order_relaxed);

            // Only keep files worth considering as duplicates.
            if (sz >= o.minFileSize) {
                FileRecord rec;
                rec.path  = fi.filePath();
                rec.size  = sz;
                rec.mtime = fi.lastModified().toSecsSinceEpoch();
                rec.group = 0;
                localFiles.push_back(std::move(rec));
            }
        }
        // Anything else (sockets, fifos, device nodes) is ignored.
    }

    // Fold this directory's direct contents into its DirInfo (one lock).
    {
        QMutexLocker lock(&st->mutex);
        auto it = st->dirs.find(dir);
        if (it != st->dirs.end()) {
            it.value().directSize  += dirDirectSize;
            it.value().directFiles += dirDirectFiles;
        }
    }

    st->dirsScanned.fetch_add(1, std::memory_order_relaxed);

    // Throttled progress: at most one emission every ~50 ms.
    const std::int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    std::int64_t last = st->lastEmitMs.load(std::memory_order_relaxed);
    if (nowMs - last >= 50 &&
        st->lastEmitMs.compare_exchange_strong(last, nowMs) &&
        st->progress) {
        st->progress(st->filesScanned.load(std::memory_order_relaxed),
                     st->bytesScanned.load(std::memory_order_relaxed),
                     st->dirsScanned.load(std::memory_order_relaxed));
    }
}

// ---------------------------------------------------------------------------
// One walk worker: drain the shared directory queue until cancelled/done
// ---------------------------------------------------------------------------
class WalkTask : public QRunnable {
public:
    WalkTask(WalkState *st, int index) : m_state(st), m_index(index) {}

    void run() override {
        while (!m_state->cancel.load(std::memory_order_relaxed) &&
               !m_state->done.load(std::memory_order_relaxed)) {
            QString dir;
            {
                QMutexLocker lock(&m_state->mutex);
                if (!m_state->queue.empty()) {
                    dir = m_state->queue.front();
                    m_state->queue.pop_front();
                    m_state->processing.fetch_add(1, std::memory_order_relaxed);
                }
            }
            if (dir.isEmpty()) {
                QThread::msleep(2); // idle; wait for work or the done flag
                continue;
            }
            scanOneDir(dir, m_state, m_state->perTaskFiles[std::size_t(m_index)]);
            {
                QMutexLocker lock(&m_state->mutex);
                m_state->processing.fetch_sub(1, std::memory_order_relaxed);
            }
        }
    }

private:
    WalkState *m_state;
    int        m_index;
};

// ---------------------------------------------------------------------------
// Parallel hashing helper
// ---------------------------------------------------------------------------
class HashTask : public QRunnable {
public:
    HashTask(const QVector<FileRecord> *files, const QVector<int> *indices,
             int begin, int end, int prefixBytes,
             std::vector<QByteArray> *out,
             const std::atomic_bool *cancel,
             std::atomic<std::uint64_t> *doneCount, std::uint64_t total,
             std::function<void(std::uint64_t, std::uint64_t)> progress)
        : m_files(files), m_indices(indices), m_begin(begin), m_end(end),
          m_prefixBytes(prefixBytes), m_out(out), m_cancel(cancel),
          m_doneCount(doneCount), m_total(total), m_progress(std::move(progress)) {}

    void run() override {
        for (int p = m_begin; p < m_end; ++p) {
            if (m_cancel->load(std::memory_order_relaxed))
                break;
            const FileRecord &fr = m_files->at(m_indices->at(p));
            QByteArray h;
            if (m_prefixBytes < 0)
                h = Blake3::hashFile(fr.path);
            else
                h = Blake3::hashFilePrefix(fr.path, std::size_t(m_prefixBytes));
            (*m_out)[std::size_t(p)] = std::move(h);

            const std::uint64_t d =
                m_doneCount->fetch_add(1, std::memory_order_relaxed) + 1;
            if ((d % 1024) == 0 || d == m_total)
                m_progress(d, m_total);
        }
    }

private:
    const QVector<FileRecord> *m_files;
    const QVector<int>        *m_indices;
    int                        m_begin, m_end, m_prefixBytes;
    std::vector<QByteArray>   *m_out;
    const std::atomic_bool    *m_cancel;
    std::atomic<std::uint64_t>*m_doneCount;
    std::uint64_t              m_total;
    std::function<void(std::uint64_t, std::uint64_t)> m_progress;
};

// Hash `fileIndices` (into allFiles) in parallel. prefixBytes < 0 => full hash.
void parallelHashFiles(const QVector<FileRecord> &allFiles,
                       const QVector<int> &fileIndices,
                       int prefixBytes,
                       std::vector<QByteArray> &out,
                       QThreadPool &pool,
                       const std::atomic_bool &cancel,
                       std::function<void(std::uint64_t, std::uint64_t)> progress)
{
    const int n = static_cast<int>(fileIndices.size());
    out.resize(static_cast<std::size_t>(n));
    if (n == 0)
        return;

    std::atomic<std::uint64_t> doneCount{0};
    const std::uint64_t total = static_cast<std::uint64_t>(n);

    const int workers = qBound(1, pool.maxThreadCount(), n);
    const int chunk   = (n + workers - 1) / workers;

    for (int s = 0; s < n; s += chunk) {
        const int e = qMin(s + chunk, n);
        auto *task = new HashTask(&allFiles, &fileIndices, s, e, prefixBytes,
                                  &out, &cancel, &doneCount, total, progress);
        task->setAutoDelete(true);
        pool.start(task);
    }
    pool.waitForDone();
}

// ---------------------------------------------------------------------------
// Folder-size aggregation (the "same-size folders" creative extra)
// ---------------------------------------------------------------------------
void computeFolderGroups(QHash<QString, DirInfo> &dirs,
                         const QVector<QString> &dirOrder,
                         QVector<FolderGroup> &outGroups,
                         std::uint64_t &dupFolderCount,
                         std::uint64_t &folderWasted,
                         std::uint64_t minFolderSize)
{
    const int n = static_cast<int>(dirOrder.size());
    if (n == 0)
        return;

    // Resolve parent indices.
    QHash<QString, int> index;
    index.reserve(n);
    for (int i = 0; i < n; ++i)
        index.insert(dirOrder.at(i), i);

    for (int i = 0; i < n; ++i) {
        DirInfo &d = dirs[dirOrder.at(i)];
        auto it = index.find(d.parent);
        d.parentIndex = (it != index.end()) ? it.value() : -1;
    }

    // Bottom-up propagation: children (higher indices) before parents.
    for (int i = n - 1; i >= 0; --i) {
        DirInfo &d = dirs[dirOrder.at(i)];
        d.subtreeSize  += d.directSize;
        d.subtreeFiles += d.directFiles;
        if (d.parentIndex >= 0) {
            DirInfo &p = dirs[dirOrder.at(d.parentIndex)];
            p.subtreeSize  += d.subtreeSize;
            p.subtreeFiles += d.subtreeFiles;
        }
    }

    // Group folders by identical recursive size.
    QHash<std::uint64_t, QVector<int>> bySize;
    for (int i = 0; i < n; ++i) {
        const DirInfo &d = dirs[dirOrder.at(i)];
        if (d.subtreeSize > 0 && d.subtreeSize >= minFolderSize)
            bySize[d.subtreeSize].append(i);
    }

    std::uint32_t gid = 0;
    for (auto it = bySize.constBegin(); it != bySize.constEnd(); ++it) {
        const QVector<int> &idxs = it.value();
        if (idxs.size() < 2)
            continue;

        // Drop ancestors so we don't report a folder against its own wrapper.
        QVector<int> kept;
        kept.reserve(idxs.size());
        for (int a = 0; a < idxs.size(); ++a) {
            bool ancestor = false;
            const QString &pa = dirOrder.at(idxs.at(a));
            for (int b = 0; b < idxs.size(); ++b) {
                if (a == b)
                    continue;
                if (isAncestorPath(pa, dirOrder.at(idxs.at(b)))) {
                    ancestor = true;
                    break;
                }
            }
            if (!ancestor)
                kept.append(idxs.at(a));
        }
        if (kept.size() < 2)
            continue;

        FolderGroup g;
        g.totalSize = it.key();
        for (int i : std::as_const(kept)) {
            FolderRecord r;
            r.path      = dirOrder.at(i);
            r.totalSize = dirs[dirOrder.at(i)].subtreeSize;
            r.fileCount = dirs[dirOrder.at(i)].subtreeFiles;
            r.group     = ++gid;
            g.folders.append(r);
        }
        outGroups.append(std::move(g));
        dupFolderCount += static_cast<std::uint64_t>(kept.size());
        folderWasted   += (static_cast<std::uint64_t>(kept.size()) - 1) * it.key();
    }
}

// ---------------------------------------------------------------------------
// File duplicate detection
// ---------------------------------------------------------------------------
void computeFileDuplicates(const QVector<FileRecord> &allFiles,
                           const ScanOptions &o,
                           QVector<DuplicateGroup> &outGroups,
                           std::uint64_t &candidateFiles,
                           std::uint64_t &duplicateFiles,
                           std::uint64_t &wastedBytes,
                           std::function<void(std::uint64_t, std::uint64_t)> hashProgress,
                           QThreadPool &pool,
                           const std::atomic_bool &cancel)
{
    // 1) Group every file by size.
    QHash<std::uint64_t, QVector<int>> bySize;
    bySize.reserve(static_cast<int>(allFiles.size()));
    for (int i = 0; i < allFiles.size(); ++i)
        bySize[allFiles.at(i).size].append(i);

    // 2) Candidates = files whose size bucket has >= 2 members (and big enough).
    QVector<int> candidates;
    QHash<int, int> candPos; // fileIdx -> position in `candidates`
    candidates.reserve(static_cast<int>(allFiles.size()));
    for (auto it = bySize.constBegin(); it != bySize.constEnd(); ++it) {
        if (it.value().size() >= 2 && it.key() >= o.minFileSize) {
            for (int idx : std::as_const(it.value())) {
                candPos.insert(idx, candidates.size());
                candidates.append(idx);
            }
        }
    }

    candidateFiles = static_cast<std::uint64_t>(candidates.size());
    if (candidates.isEmpty() || cancel.load())
        return;

    // 3) Hash the candidates (prefix fingerprint in Fast mode, full otherwise).
    const int prefixBytes = (o.mode == ScanMode::Thorough) ? -1
                        : static_cast<int>(o.prefixBytes);
    std::vector<QByteArray> hashes(static_cast<std::size_t>(candidates.size()));
    parallelHashFiles(allFiles, candidates, prefixBytes, hashes, pool, cancel,
                      hashProgress);
    if (cancel.load())
        return;

    // 4) Within each size bucket, sub-group by digest.
    const bool needVerify = (o.mode == ScanMode::Fast && o.verifyPrefixHits);
    std::uint32_t gid = 0;

    // Tentative groups (each a list of file indices sharing size+digest).
    QVector<QVector<int>> tentative;
    QVector<std::uint64_t> tentativeSize;

    auto emitGroup = [&](const QVector<int> &idxs, std::uint64_t fileSize) {
        DuplicateGroup g;
        g.id          = ++gid;
        g.fileSize    = fileSize;
        g.wastedBytes = (static_cast<std::uint64_t>(idxs.size()) - 1) * fileSize;
        g.files.reserve(idxs.size());
        for (int idx : std::as_const(idxs)) {
            FileRecord r = allFiles.at(idx);
            r.group = g.id;
            g.files.append(std::move(r));
        }
        outGroups.append(std::move(g));
        duplicateFiles += static_cast<std::uint64_t>(idxs.size());
        wastedBytes    += g.wastedBytes;
    };

    for (auto it = bySize.constBegin(); it != bySize.constEnd(); ++it) {
        const std::uint64_t fileSize = it.key();
        const QVector<int> &idxs = it.value();
        if (idxs.size() < 2 || fileSize < o.minFileSize)
            continue;

        QHash<QString, QVector<int>> byDigest;
        for (int idx : std::as_const(idxs)) {
            auto posIt = candPos.find(idx);
            if (posIt == candPos.end())
                continue; // not a candidate (shouldn't happen)
            const QString hex = QString::fromLatin1(hashes[std::size_t(posIt.value())].toHex());
            byDigest[hex].append(idx);
        }

        for (auto dh = byDigest.constBegin(); dh != byDigest.constEnd(); ++dh) {
            if (dh.value().size() < 2)
                continue;
            if (needVerify) {
                tentative.append(dh.value());
                tentativeSize.append(fileSize);
            } else {
                emitGroup(dh.value(), fileSize);
            }
        }
    }

    // 5) Fast mode + verification: confirm prefix hits with a full hash.
    if (needVerify && !tentative.isEmpty() && !cancel.load()) {
        QVector<int> verifyFiles;
        QHash<int, int> verifyPos;
        for (const QVector<int> &g : std::as_const(tentative)) {
            for (int idx : std::as_const(g)) {
                if (!verifyPos.contains(idx)) {
                    verifyPos.insert(idx, verifyFiles.size());
                    verifyFiles.append(idx);
                }
            }
        }

        std::vector<QByteArray> verifyHashes(static_cast<std::size_t>(verifyFiles.size()));
        parallelHashFiles(allFiles, verifyFiles, -1, verifyHashes, pool, cancel,
                          hashProgress);
        if (cancel.load())
            return;

        for (int t = 0; t < tentative.size(); ++t) {
            const QVector<int> &g = tentative.at(t);
            const std::uint64_t fileSize = tentativeSize.at(t);

            QHash<QString, QVector<int>> sub;
            for (int idx : std::as_const(g)) {
                const int p = verifyPos.value(idx, -1);
                if (p < 0)
                    continue;
                const QString hex =
                    QString::fromLatin1(verifyHashes[std::size_t(p)].toHex());
                sub[hex].append(idx);
            }
            for (auto sh = sub.constBegin(); sh != sub.constEnd(); ++sh) {
                if (sh.value().size() >= 2)
                    emitGroup(sh.value(), fileSize);
            }
        }
    }
}

} // namespace

// ---------------------------------------------------------------------------
// ScanWorker
// ---------------------------------------------------------------------------
ScanWorker::ScanWorker(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<ScanResult>("dupfind::ScanResult");
    qRegisterMetaType<ScanOptions>("dupfind::ScanOptions");
    qRegisterMetaType<DuplicateGroup>("dupfind::DuplicateGroup");
    qRegisterMetaType<FolderGroup>("dupfind::FolderGroup");
}

ScanWorker::~ScanWorker() = default;

void ScanWorker::setOptions(const ScanOptions &options)
{
    m_options = options;
}

void ScanWorker::cancel()
{
    m_cancel.store(true, std::memory_order_relaxed);
}

void ScanWorker::startScan()
{
    ScanResult result;
    const ScanOptions o = m_options; // snapshot; safe against later setOptions

    // --- validate & normalise roots -----------------------------------------
    QStringList validRoots;
    QStringList badRoots;
    for (const QString &r : std::as_const(o.roots)) {
        if (r.isEmpty())
            continue;
        QDir rd(r);
        if (rd.exists())
            validRoots.append(QDir::cleanPath(r));
        else
            badRoots.append(r);
    }
    if (validRoots.isEmpty()) {
        emit scanFailed(QStringLiteral("No valid scan roots were provided."));
        return;
    }

    // --- parallel walk -------------------------------------------------------
    WalkState st;
    st.opts = &o;
    st.progress = [this](std::uint64_t f, std::uint64_t b, std::uint64_t d) {
        emit walkProgress(f, b, d);
    };

    {
        QMutexLocker lock(&st.mutex);
        for (const QString &root : std::as_const(validRoots)) {
            DirInfo &d = st.dirs[root];
            d.parent.clear();
            st.dirOrder.append(root);
            st.queue.push_back(root);
        }
    }

    const int hw = static_cast<int>(std::thread::hardware_concurrency());
    const int workers = qMax(1, o.threadCount > 0 ? o.threadCount : (hw > 0 ? hw : 4));
    st.perTaskFiles.resize(static_cast<std::size_t>(workers));

    QThreadPool pool;
    pool.setMaxThreadCount(workers);

    for (int i = 0; i < workers; ++i) {
        auto *task = new WalkTask(&st, i);
        task->setAutoDelete(true);
        pool.start(task);
    }

    // Wait for the queue to drain (quiescent state under the lock).
    while (!m_cancel.load(std::memory_order_relaxed)) {
        {
            QMutexLocker lock(&st.mutex);
            if (st.queue.empty() && st.processing.load(std::memory_order_relaxed) == 0) {
                st.done.store(true, std::memory_order_relaxed);
                break;
            }
        }
        QThread::msleep(10);
    }
    if (m_cancel.load(std::memory_order_relaxed)) {
        st.cancel.store(true, std::memory_order_relaxed);
        st.done.store(true, std::memory_order_relaxed);
    }
    pool.waitForDone();

    // Merge per-worker file lists.
    QVector<FileRecord> allFiles;
    allFiles.reserve(static_cast<int>(st.filesScanned.load(std::memory_order_relaxed)));
    for (auto &bucket : st.perTaskFiles) {
        for (auto &rec : bucket)
            allFiles.append(std::move(rec));
    }

    result.stats.dirsScanned  = st.dirsScanned.load();
    result.stats.filesScanned = st.filesScanned.load();
    result.stats.bytesScanned = st.bytesScanned.load();
    result.stats.errorCount   = st.errors.load();

    if (!badRoots.isEmpty()) {
        result.message += QStringLiteral("Skipped missing roots: ")
                        + badRoots.join(QStringLiteral(", ")) + QStringLiteral("\n");
    }

    if (m_cancel.load(std::memory_order_relaxed)) {
        result.cancelled = true;
        result.message += QStringLiteral("Scan cancelled.");
        emit scanCompleted(result);
        return;
    }

    // --- folder-size duplicate candidates ------------------------------------
    if (o.scanFolders) {
        computeFolderGroups(st.dirs, st.dirOrder, result.folderGroups,
                            result.stats.duplicateFolders,
                            result.stats.folderWastedBytes,
                            o.minFolderSize);
    }

    // --- file duplicates -----------------------------------------------------
    computeFileDuplicates(allFiles, o, result.fileGroups,
                          result.stats.candidateFiles,
                          result.stats.duplicateFiles,
                          result.stats.wastedBytes,
                          [this](std::uint64_t done, std::uint64_t total) {
                              emit hashProgress(done, total);
                          },
                          pool, m_cancel);

    result.message += QStringLiteral("Scan complete: %1 files, %2 duplicate files, %3 wasted bytes.")
                          .arg(result.stats.filesScanned)
                          .arg(result.stats.duplicateFiles)
                          .arg(result.stats.wastedBytes);

    emit scanCompleted(result);
}

} // namespace dupfind