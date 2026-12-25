#pragma once

#include "types.h"

#include <QAbstractItemModel>
#include <QVariant>
#include <QVector>

namespace dupfind {

// Which copy of a duplicate group is treated as the "keeper" (never
// auto-checked for deletion).  The remaining copies are pre-selected as
// redundant.  Users can always override any checkbox by hand.
enum class KeepStrategy {
    Oldest,       // keep the oldest modified file (default)
    Newest,       // keep the newest modified file
    ShortestPath  // keep the file with the shortest path
};

// Flat, checkbox-driven table model over duplicate FILE groups.
//
// One row per duplicate file; groups stay contiguous and are ordered by size.
// The first column is a delete checkbox so the user can hand-pick exactly which
// copies to remove.  "keep" rows (the oldest copy of each group) are never
// auto-checked, so the default state is "delete the redundant copies only".
//
//   col 0  Del      (checkbox)
//   col 1  Group    (group id)
//   col 2  Size     (human readable)
//   col 3  Modified
//   col 4  Role     ("keep" / "copy")
//   col 5  Path
class FileDupModel : public QAbstractItemModel {
    Q_OBJECT
public:
    enum Column {
        ColDelete = 0,
        ColGroup,
        ColSize,
        ColModified,
        ColRole,
        ColPath,
        ColCount
    };

    explicit FileDupModel(QObject *parent = nullptr);

    void setGroups(const QVector<DuplicateGroup> &groups);
    void clear();

    // --- checkbox state -----------------------------------------------------
    Qt::CheckState checkState(int row) const;
    bool setCheckState(int row, Qt::CheckState state);
    void checkAll();
    void uncheckAll();
    void autoSelectRedundant(); // check every copy except the keeper

    // Which copy of each group counts as the keeper (never auto-checked).
    // Changing it re-evaluates every group and re-applies the default
    // selection: keepers unchecked, redundant copies checked.
    void setKeepStrategy(KeepStrategy strategy);
    KeepStrategy keepStrategy() const { return m_strategy; }

    QStringList checkedPaths() const;
    std::uint64_t checkedBytes() const;

    // --- row access ---------------------------------------------------------
    const FileRecord &recordAt(int row) const { return m_rows.at(static_cast<std::size_t>(row)); }
    bool isKeepRow(int row) const { return m_keep.at(static_cast<std::size_t>(row)); }
    int rowCount() const { return static_cast<int>(m_rows.size()); }

    // --- QAbstractItemModel -------------------------------------------------
    QVariant data(const QModelIndex &index, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

protected:
    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

private:
    void applyKeepSelection();          // pick keepers per strategy, apply default checks
    bool preferRow(int a, int b) const; // true if row `a` should be kept over row `b`

    QVector<FileRecord>     m_rows;
    QVector<Qt::CheckState> m_checks;
    QVector<bool>           m_keep;        // the copy we protect from auto-delete
    QVector<int>            m_groupStarts; // first row of each duplicate group
    KeepStrategy            m_strategy = KeepStrategy::Oldest;
};

// Flat, checkbox-driven table model over same-size FOLDER candidates.
//
// Same total size does NOT prove identical contents, so every row starts
// UNCHECKED and the UI labels this view as "candidates".
//
//   col 0  Del        (checkbox)
//   col 1  Group
//   col 2  Total size
//   col 3  Files
//   col 4  Path
class FolderDupModel : public QAbstractItemModel {
    Q_OBJECT
public:
    enum Column {
        ColDelete = 0,
        ColGroup,
        ColTotalSize,
        ColFiles,
        ColPath,
        ColCount
    };

    explicit FolderDupModel(QObject *parent = nullptr);

    void setGroups(const QVector<FolderGroup> &groups);
    void clear();

    Qt::CheckState checkState(int row) const;
    bool setCheckState(int row, Qt::CheckState state);
    void checkAll();
    void uncheckAll();

    QStringList checkedPaths() const;
    std::uint64_t checkedBytes() const;

    int rowCount() const { return static_cast<int>(m_rows.size()); }
    const FolderRecord &recordAt(int row) const { return m_rows.at(static_cast<std::size_t>(row)); }

    QVariant data(const QModelIndex &index, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

protected:
    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

private:
    QVector<FolderRecord>   m_rows;
    QVector<Qt::CheckState> m_checks;
};

} // namespace dupfind