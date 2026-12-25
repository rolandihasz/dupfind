#include "resultmodel.h"

#include <QDateTime>
#include <QVariant>

namespace dupfind {
namespace {

// 1024-based, human readable byte size.
QString formatBytes(std::uint64_t bytes)
{
    static const char *const units[] = { "B", "KiB", "MiB", "GiB", "TiB" };
    double v = static_cast<double>(bytes);
    int u = 0;
    while (v >= 1024.0 && u < 4) {
        v /= 1024.0;
        ++u;
    }
    return QString::number(v, 'f', u == 0 ? 0 : 1) + QLatin1Char(' ') + QLatin1String(units[u]);
}

// "yyyy-MM-dd hh:mm", or empty for a missing/zero timestamp.
QString formatTime(std::int64_t secs)
{
    if (secs <= 0)
        return QString();
    return QDateTime::fromSecsSinceEpoch(secs).toString(QStringLiteral("yyyy-MM-dd hh:mm"));
}

} // namespace

// ---------------------------------------------------------------------------
// FileDupModel
// ---------------------------------------------------------------------------

FileDupModel::FileDupModel(QObject *parent)
    : QAbstractItemModel(parent)
{
}

void FileDupModel::setGroups(const QVector<DuplicateGroup> &groups)
{
    beginResetModel();
    m_rows.clear();
    m_checks.clear();
    m_keep.clear();

    // Remember where each group starts so keeper selection can walk groups.
    m_groupStarts.clear();

    for (const DuplicateGroup &g : groups) {
        m_groupStarts.append(m_rows.size());
        for (int i = 0; i < g.files.size(); ++i)
            m_rows.append(g.files.at(static_cast<std::size_t>(i)));
    }

    // Default selection: keepers unchecked, redundant copies pre-checked.
    applyKeepSelection();
    endResetModel();
}

// True if row `a` should be kept in preference to row `b` under the current
// strategy.  Ties are broken by shortest path, then lexicographic order —
// deterministic and easy to explain to the user.
bool FileDupModel::preferRow(int a, int b) const
{
    const FileRecord &ra = m_rows.at(static_cast<std::size_t>(a));
    const FileRecord &rb = m_rows.at(static_cast<std::size_t>(b));

    switch (m_strategy) {
    case KeepStrategy::Oldest:
        if (ra.mtime != rb.mtime)
            return ra.mtime < rb.mtime;
        break;
    case KeepStrategy::Newest:
        if (ra.mtime != rb.mtime)
            return ra.mtime > rb.mtime;
        break;
    case KeepStrategy::ShortestPath:
        break; // decided by path alone
    }

    // Tie-breakers: shorter path first, then lexicographic.
    if (ra.path.size() != rb.path.size())
        return ra.path.size() < rb.path.size();
    return ra.path < rb.path;
}

void FileDupModel::setKeepStrategy(KeepStrategy strategy)
{
    if (strategy == m_strategy || m_rows.isEmpty())
        return;
    m_strategy = strategy;

    // Re-evaluate every group's keeper and re-apply the default selection.
    // A full model reset is the simplest correct repaint; hand-picked checkbox
    // states are intentionally dropped when the strategy changes.
    beginResetModel();
    applyKeepSelection();
    endResetModel();
}

// Pick the keeper of every duplicate group according to the current strategy
// and apply the default check state: keepers stay unchecked, redundant copies
// are pre-checked for deletion.  Emits no signals — setGroups() and
// setKeepStrategy() both run inside a model reset.
void FileDupModel::applyKeepSelection()
{
    const int n = static_cast<int>(m_rows.size());
    m_keep.assign(static_cast<std::size_t>(n), false);
    m_checks.assign(static_cast<std::size_t>(n), Qt::Unchecked);

    const int groupCount = static_cast<int>(m_groupStarts.size());
    for (int g = 0; g < groupCount; ++g) {
        const int start = m_groupStarts.at(static_cast<std::size_t>(g));
        const int end   = (g + 1 < groupCount)
                            ? m_groupStarts.at(static_cast<std::size_t>(g + 1))
                            : n;
        if (end <= start)
            continue;

        int keeper = start;
        for (int i = start + 1; i < end; ++i) {
            if (preferRow(i, keeper))
                keeper = i;
        }
        m_keep[static_cast<std::size_t>(keeper)] = true;
    }

    // Default: redundant copies pre-checked for deletion, the keeper not.
    for (int r = 0; r < n; ++r) {
        if (!m_keep.at(static_cast<std::size_t>(r)))
            m_checks[static_cast<std::size_t>(r)] = Qt::Checked;
    }
}

void FileDupModel::clear()
{
    beginResetModel();
    m_rows.clear();
    m_checks.clear();
    m_keep.clear();
    m_groupStarts.clear();
    endResetModel();
}

Qt::CheckState FileDupModel::checkState(int row) const
{
    if (row < 0 || row >= static_cast<int>(m_rows.size()))
        return Qt::Unchecked;
    return m_checks.at(static_cast<std::size_t>(row));
}

bool FileDupModel::setCheckState(int row, Qt::CheckState state)
{
    if (row < 0 || row >= static_cast<int>(m_rows.size()))
        return false;
    auto &slot = m_checks[static_cast<std::size_t>(row)];
    if (slot == state)
        return false;
    slot = state;
    emit dataChanged(index(row, ColDelete), index(row, ColDelete), { Qt::CheckStateRole });
    return true;
}

// Called by the view when the user clicks a checkbox.  Without this override
// the checkbox column would render but never toggle.
bool FileDupModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (role == Qt::CheckStateRole && index.column() == ColDelete) {
        const int row = index.row();
        if (row < 0 || row >= static_cast<int>(m_rows.size()))
            return false;
        const Qt::CheckState state = static_cast<Qt::CheckState>(value.toInt());
        if (state != Qt::Checked && state != Qt::Unchecked)
            return false;
        auto &slot = m_checks[static_cast<std::size_t>(row)];
        if (slot == state)
            return false;
        slot = state;
        emit dataChanged(index, index, { Qt::CheckStateRole });
        return true;
    }
    return false;
}

void FileDupModel::checkAll()
{
    if (m_rows.isEmpty())
        return;
    for (auto &c : m_checks)
        c = Qt::Checked;
    emit dataChanged(index(0, 0), index(m_rows.size() - 1, ColCount - 1), { Qt::CheckStateRole });
}

void FileDupModel::uncheckAll()
{
    if (m_rows.isEmpty())
        return;
    for (auto &c : m_checks)
        c = Qt::Unchecked;
    emit dataChanged(index(0, 0), index(m_rows.size() - 1, ColCount - 1), { Qt::CheckStateRole });
}

void FileDupModel::autoSelectRedundant()
{
    if (m_rows.isEmpty())
        return;
    for (int r = 0; r < m_rows.size(); ++r)
        m_checks[static_cast<std::size_t>(r)] =
            m_keep[static_cast<std::size_t>(r)] ? Qt::Unchecked : Qt::Checked;
    emit dataChanged(index(0, 0), index(m_rows.size() - 1, ColCount - 1), { Qt::CheckStateRole });
}

QStringList FileDupModel::checkedPaths() const
{
    QStringList out;
    out.reserve(m_rows.size());
    for (int r = 0; r < m_rows.size(); ++r)
        if (m_checks.at(static_cast<std::size_t>(r)) == Qt::Checked)
            out << m_rows.at(static_cast<std::size_t>(r)).path;
    return out;
}

std::uint64_t FileDupModel::checkedBytes() const
{
    std::uint64_t sum = 0;
    for (int r = 0; r < m_rows.size(); ++r)
        if (m_checks.at(static_cast<std::size_t>(r)) == Qt::Checked)
            sum += m_rows.at(static_cast<std::size_t>(r)).size;
    return sum;
}

QVariant FileDupModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};
    const int row = index.row();
    const int col = index.column();
    if (row < 0 || row >= static_cast<int>(m_rows.size()))
        return {};
    const FileRecord &r = m_rows.at(static_cast<std::size_t>(row));

    switch (role) {
    case Qt::DisplayRole:
        switch (col) {
        case ColGroup:    return QString::number(r.group);
        case ColSize:     return formatBytes(r.size);
        case ColModified: return formatTime(r.mtime);
        case ColRole:     return isKeepRow(row) ? QStringLiteral("keep") : QStringLiteral("copy");
        case ColPath:     return r.path;
        default:          return {};
        }
        // fallthrough not reached
    case Qt::CheckStateRole:
        if (col == ColDelete)
            return QVariant(static_cast<int>(m_checks.at(static_cast<std::size_t>(row))));
        return {};
    case Qt::ToolTipRole:
        if (col == ColPath)
            return r.path;
        return {};
    default:
        return {};
    }
}

Qt::ItemFlags FileDupModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return {};
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable;
}

QVariant FileDupModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return {};
    if (orientation == Qt::Horizontal) {
        switch (section) {
        case ColDelete:   return QStringLiteral("Del");
        case ColGroup:    return QStringLiteral("Group");
        case ColSize:     return QStringLiteral("Size");
        case ColModified: return QStringLiteral("Modified");
        case ColRole:     return QStringLiteral("Role");
        case ColPath:     return QStringLiteral("Path");
        default:          return {};
        }
    }
    if (orientation == Qt::Vertical)
        return section + 1;
    return {};
}

QModelIndex FileDupModel::index(int row, int column, const QModelIndex &parent) const
{
    if (!hasIndex(row, column, parent))
        return {};
    return createIndex(row, column);
}

QModelIndex FileDupModel::parent(const QModelIndex &) const
{
    return {}; // flat model
}

int FileDupModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

int FileDupModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

// ---------------------------------------------------------------------------
// FolderDupModel
// ---------------------------------------------------------------------------

FolderDupModel::FolderDupModel(QObject *parent)
    : QAbstractItemModel(parent)
{
}

void FolderDupModel::setGroups(const QVector<FolderGroup> &groups)
{
    beginResetModel();
    m_rows.clear();
    m_checks.clear();

    for (const FolderGroup &g : groups) {
        for (const FolderRecord &f : g.folders) {
            m_rows.append(f);
            // Candidates only: start unchecked so nothing is deleted by accident.
            m_checks.append(Qt::Unchecked);
        }
    }
    endResetModel();
}

void FolderDupModel::clear()
{
    beginResetModel();
    m_rows.clear();
    m_checks.clear();
    endResetModel();
}

Qt::CheckState FolderDupModel::checkState(int row) const
{
    if (row < 0 || row >= static_cast<int>(m_rows.size()))
        return Qt::Unchecked;
    return m_checks.at(static_cast<std::size_t>(row));
}

bool FolderDupModel::setCheckState(int row, Qt::CheckState state)
{
    if (row < 0 || row >= static_cast<int>(m_rows.size()))
        return false;
    auto &slot = m_checks[static_cast<std::size_t>(row)];
    if (slot == state)
        return false;
    slot = state;
    emit dataChanged(index(row, ColDelete), index(row, ColDelete), { Qt::CheckStateRole });
    return true;
}

// Called by the view when the user clicks a checkbox.  Without this override
// the checkbox column would render but never toggle.
bool FolderDupModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (role == Qt::CheckStateRole && index.column() == ColDelete) {
        const int row = index.row();
        if (row < 0 || row >= static_cast<int>(m_rows.size()))
            return false;
        const Qt::CheckState state = static_cast<Qt::CheckState>(value.toInt());
        if (state != Qt::Checked && state != Qt::Unchecked)
            return false;
        auto &slot = m_checks[static_cast<std::size_t>(row)];
        if (slot == state)
            return false;
        slot = state;
        emit dataChanged(index, index, { Qt::CheckStateRole });
        return true;
    }
    return false;
}

void FolderDupModel::checkAll()
{
    if (m_rows.isEmpty())
        return;
    for (auto &c : m_checks)
        c = Qt::Checked;
    emit dataChanged(index(0, 0), index(m_rows.size() - 1, ColCount - 1), { Qt::CheckStateRole });
}

void FolderDupModel::uncheckAll()
{
    if (m_rows.isEmpty())
        return;
    for (auto &c : m_checks)
        c = Qt::Unchecked;
    emit dataChanged(index(0, 0), index(m_rows.size() - 1, ColCount - 1), { Qt::CheckStateRole });
}

QStringList FolderDupModel::checkedPaths() const
{
    QStringList out;
    out.reserve(m_rows.size());
    for (int r = 0; r < m_rows.size(); ++r)
        if (m_checks.at(static_cast<std::size_t>(r)) == Qt::Checked)
            out << m_rows.at(static_cast<std::size_t>(r)).path;
    return out;
}

std::uint64_t FolderDupModel::checkedBytes() const
{
    std::uint64_t sum = 0;
    for (int r = 0; r < m_rows.size(); ++r)
        if (m_checks.at(static_cast<std::size_t>(r)) == Qt::Checked)
            sum += m_rows.at(static_cast<std::size_t>(r)).totalSize;
    return sum;
}

QVariant FolderDupModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};
    const int row = index.row();
    const int col = index.column();
    if (row < 0 || row >= static_cast<int>(m_rows.size()))
        return {};
    const FolderRecord &r = m_rows.at(static_cast<std::size_t>(row));

    switch (role) {
    case Qt::DisplayRole:
        switch (col) {
        case ColGroup:     return QString::number(r.group);
        case ColTotalSize: return formatBytes(r.totalSize);
        case ColFiles:     return QString::number(r.fileCount);
        case ColPath:      return r.path;
        default:           return {};
        }
    case Qt::CheckStateRole:
        if (col == ColDelete)
            return QVariant(static_cast<int>(m_checks.at(static_cast<std::size_t>(row))));
        return {};
    case Qt::ToolTipRole:
        if (col == ColPath)
            return r.path;
        return {};
    default:
        return {};
    }
}

Qt::ItemFlags FolderDupModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return {};
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable;
}

QVariant FolderDupModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return {};
    if (orientation == Qt::Horizontal) {
        switch (section) {
        case ColDelete:   return QStringLiteral("Del");
        case ColGroup:    return QStringLiteral("Group");
        case ColTotalSize:return QStringLiteral("Total size");
        case ColFiles:    return QStringLiteral("Files");
        case ColPath:     return QStringLiteral("Path");
        default:          return {};
        }
    }
    if (orientation == Qt::Vertical)
        return section + 1;
    return {};
}

QModelIndex FolderDupModel::index(int row, int column, const QModelIndex &parent) const
{
    if (!hasIndex(row, column, parent))
        return {};
    return createIndex(row, column);
}

QModelIndex FolderDupModel::parent(const QModelIndex &) const
{
    return {}; // flat model
}

int FolderDupModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

int FolderDupModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

} // namespace dupfind