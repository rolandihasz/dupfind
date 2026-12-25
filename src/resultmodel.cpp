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

    for (const DuplicateGroup &g : groups) {
        // The keeper = oldest mtime; ties broken by shortest path, then
        // lexicographic order.  Deterministic and easy to explain to the user.
        int keeper = 0;
        for (int i = 1; i < g.files.size(); ++i) {
            const FileRecord &f   = g.files.at(static_cast<std::size_t>(i));
            const FileRecord &cur = g.files.at(static_cast<std::size_t>(keeper));
            if (f.mtime < cur.mtime ||
                (f.mtime == cur.mtime &&
                 (f.path.size() < cur.path.size() ||
                  (f.path.size() == cur.path.size() && f.path < cur.path))))
                keeper = i;
        }

        for (int i = 0; i < g.files.size(); ++i) {
            m_rows.append(g.files.at(static_cast<std::size_t>(i)));
            const bool isKeeper = (i == keeper);
            m_keep.append(isKeeper);
            // Default: redundant copies pre-checked for deletion, keeper not.
            m_checks.append(isKeeper ? Qt::Unchecked : Qt::Checked);
        }
    }
    endResetModel();
}

void FileDupModel::clear()
{
    beginResetModel();
    m_rows.clear();
    m_checks.clear();
    m_keep.clear();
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