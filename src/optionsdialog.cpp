#include "optionsdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStorageInfo>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <utility>

namespace dupfind {
namespace {

// Byte-size unit multipliers, matching the combo-box order below.
constexpr std::uint64_t kUnitMults[4] = {
    1,
    1024ull,
    1024ull * 1024,
    1024ull * 1024 * 1024
};

// Choose the largest unit that keeps the value >= 1 (or Bytes when tiny).
void setByteWidget(QSpinBox *spin, QComboBox *unit, std::uint64_t bytes)
{
    int u = 3;
    while (u > 0 && bytes < kUnitMults[u])
        --u;
    spin->setValue(static_cast<int>(bytes / kUnitMults[u]));
    unit->setCurrentIndex(u);
}

} // namespace

OptionsDialog::OptionsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Scan options"));
    setModal(true);

    auto *grid = new QGridLayout;

    // --- Scan roots ---------------------------------------------------------
    auto *rootsGroup = new QGroupBox(tr("Scan roots"));
    auto *rootsLayout = new QGridLayout;

    m_rootTable = new QTableWidget;
    m_rootTable->setColumnCount(2);
    m_rootTable->setHorizontalHeaderLabels({ tr("Path"), tr("Type") });
    m_rootTable->horizontalHeader()->setStretchLastSection(true);
    m_rootTable->verticalHeader()->setVisible(false);
    m_rootTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_rootTable->setMinimumHeight(180);

    auto *addFolderBtn = new QPushButton(tr("Add folder…"));
    auto *addVolBtn    = new QPushButton(tr("Add drive…"));
    auto *removeBtn    = new QPushButton(tr("Remove selected"));

    // Wire the root-management buttons; without these connects the slots never run.
    connect(addFolderBtn, &QPushButton::clicked, this, &OptionsDialog::addFolder);
    connect(addVolBtn,    &QPushButton::clicked, this, &OptionsDialog::addVolume);
    connect(removeBtn,    &QPushButton::clicked, this, &OptionsDialog::removeSelectedRoots);

    m_volumeCombo = new QComboBox;
    refreshVolumes();

    auto *volLabel = new QLabel(tr("Detected drives / mounts:"));

    rootsLayout->addWidget(m_rootTable, 0, 0, 1, 3);
    rootsLayout->addWidget(addFolderBtn, 1, 0);
    rootsLayout->addWidget(addVolBtn,    1, 1);
    rootsLayout->addWidget(removeBtn,    1, 2);
    rootsLayout->addWidget(volLabel,     2, 0);
    rootsLayout->addWidget(m_volumeCombo, 2, 1, 1, 2);
    rootsGroup->setLayout(rootsLayout);

    grid->addWidget(rootsGroup, 0, 0);

    // --- Scan mode ----------------------------------------------------------
    auto *modeGroup = new QGroupBox(tr("Scan mode"));
    auto *modeLayout = new QGridLayout;

    m_modeFast = new QRadioButton(tr("Fast"));
    m_modeFast->setChecked(true);
    m_modeFast->setToolTip(tr("Group by size, fingerprint a small prefix of each "
                              "candidate, then verify only the hits with a full "
                              "BLAKE3 hash.  Very fast on terabytes."));

    m_modeThorough = new QRadioButton(tr("Thorough"));
    m_modeThorough->setToolTip(tr("Full-hash every file that passes the size and "
                                  "minimum-size filters.  Slower, but exact even "
                                  "when files share a prefix."));

    modeLayout->addWidget(m_modeFast, 0, 0);
    modeLayout->addWidget(m_modeThorough, 0, 1);
    modeGroup->setLayout(modeLayout);

    grid->addWidget(modeGroup, 1, 0);

    // --- Size thresholds ----------------------------------------------------
    auto *sizeGroup = new QGroupBox(tr("Size thresholds"));
    auto *sizeLayout = new QGridLayout;

    auto *minFileLabel = new QLabel(tr("Minimum file size"));
    m_minFileSizeSpin = new QSpinBox;
    m_minFileSizeSpin->setRange(0, 1000000000);
    m_minFileSizeSpin->setValue(0);
    m_minFileSizeUnit = new QComboBox;
    m_minFileSizeUnit->addItems({ tr("Bytes"), tr("KiB"), tr("MiB"), tr("GiB") });

    auto *minFolderLabel = new QLabel(tr("Minimum folder size (for folder grouping)"));
    m_minFolderSpin = new QSpinBox;
    m_minFolderSpin->setRange(0, 1000000000);
    m_minFolderSpin->setValue(1);
    m_minFolderUnit = new QComboBox;
    m_minFolderUnit->addItems({ tr("Bytes"), tr("KiB"), tr("MiB"), tr("GiB") });
    m_minFolderUnit->setCurrentIndex(2); // 1 MiB default

    sizeLayout->addWidget(minFileLabel,   0, 0);
    sizeLayout->addWidget(m_minFileSizeSpin, 0, 1);
    sizeLayout->addWidget(m_minFileSizeUnit,  0, 2);
    sizeLayout->addWidget(minFolderLabel, 1, 0, 1, 2);
    sizeLayout->addWidget(m_minFolderSpin,   1, 2);
    sizeLayout->addWidget(m_minFolderUnit,   1, 3);
    sizeGroup->setLayout(sizeLayout);

    grid->addWidget(sizeGroup, 2, 0);

    // --- Fast-mode tuning ---------------------------------------------------
    auto *fastGroup = new QGroupBox(tr("Fast-mode tuning"));
    auto *fastLayout = new QGridLayout;

    auto *prefixLabel = new QLabel(tr("Fingerprint prefix"));
    m_prefixSpin = new QSpinBox;
    m_prefixSpin->setRange(1, 65536); // KiB
    m_prefixSpin->setValue(64);
    m_prefixSpin->setSuffix(tr(" KiB"));
    m_prefixSpin->setToolTip(tr("Bytes read from each candidate to build the "
                                "fingerprint before the full-hash verify pass."));

    m_verifyHits = new QCheckBox(tr("Verify Fast-mode hits with a full hash"));
    m_verifyHits->setChecked(true);
    m_verifyHits->setToolTip(tr("Recommended.  Without it, two files of the same "
                                "size sharing a prefix would be reported as "
                                "duplicates even if they differ later."));

    fastLayout->addWidget(prefixLabel, 0, 0);
    fastLayout->addWidget(m_prefixSpin, 0, 1);
    fastLayout->addWidget(m_verifyHits, 1, 0, 1, 2);
    fastGroup->setLayout(fastLayout);

    grid->addWidget(fastGroup, 3, 0);

    // --- Behaviour ----------------------------------------------------------
    auto *behaviourGroup = new QGroupBox(tr("Behaviour"));
    auto *behaviourLayout = new QGridLayout;

    m_followSymlinks = new QCheckBox(tr("Follow symbolic links (with cycle guard)"));
    m_scanFolders = new QCheckBox(tr("Also group folders by total size"));
    m_scanFolders->setChecked(true);

    auto *exclLabel = new QLabel(tr("Exclude folder names (comma separated)"));
    m_excludes = new QLineEdit;
    m_excludes->setText(QStringLiteral(".git, node_modules, __pycache__, .cache, "
                                       "$RECYCLE.BIN, System Volume Information, "
                                       "lost+found, .Trash, .Trash-1000, Trashes"));

    auto *threadsLabel = new QLabel(tr("Worker threads (0 = auto)"));
    m_threadsSpin = new QSpinBox;
    m_threadsSpin->setRange(0, 256);
    m_threadsSpin->setValue(0);

    behaviourLayout->addWidget(m_followSymlinks, 0, 0, 1, 2);
    behaviourLayout->addWidget(m_scanFolders,    1, 0, 1, 2);
    behaviourLayout->addWidget(exclLabel,        2, 0);
    behaviourLayout->addWidget(m_excludes,       2, 1, 1, 2);
    behaviourLayout->addWidget(threadsLabel,     3, 0);
    behaviourLayout->addWidget(m_threadsSpin,    3, 1);
    behaviourGroup->setLayout(behaviourLayout);

    grid->addWidget(behaviourGroup, 4, 0);

    // --- Buttons ------------------------------------------------------------
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *okBtn = new QPushButton(tr("OK"));
    auto *cancelBtn = new QPushButton(tr("Cancel"));
    okBtn->setDefault(true);
    buttons->addWidget(okBtn);
    buttons->addWidget(cancelBtn);

    connect(okBtn, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    auto *outer = new QVBoxLayout;
    outer->addLayout(grid);
    outer->addLayout(buttons);
    setLayout(outer);

    resize(720, 560);
}

void OptionsDialog::refreshVolumes()
{
    m_volumeCombo->clear();
    const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
    for (const QStorageInfo &v : std::as_const(volumes)) {
        if (v.isReady() && !v.rootPath().isEmpty())
            m_volumeCombo->addItem(v.rootPath(), v.displayName());
    }
}

void OptionsDialog::appendRoot(const QString &path, const QString &kind)
{
    // Skip exact duplicates.
    for (int r = 0; r < m_rootTable->rowCount(); ++r) {
        auto *item = m_rootTable->item(r, 0);
        if (item && item->text() == path)
            return;
    }
    const int row = m_rootTable->rowCount();
    m_rootTable->insertRow(row);
    m_rootTable->setItem(row, 0, new QTableWidgetItem(path));
    m_rootTable->setItem(row, 1, new QTableWidgetItem(kind));
}

void OptionsDialog::addFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Add scan folder"));
    if (!dir.isEmpty())
        appendRoot(dir, QStringLiteral("Folder"));
}

void OptionsDialog::addVolume()
{
    if (m_volumeCombo->currentIndex() < 0)
        return;
    appendRoot(m_volumeCombo->currentText(), QStringLiteral("Drive/Volume"));
}

void OptionsDialog::removeSelectedRoots()
{
    QItemSelectionModel *sel = m_rootTable->selectionModel();
    if (!sel)
        return;
    const QModelIndexList rows = sel->selectedRows();
    for (int i = rows.size() - 1; i >= 0; --i)
        m_rootTable->removeRow(rows.at(i).row());
}

void OptionsDialog::setOptions(const ScanOptions &opts)
{
    // Roots.
    m_rootTable->setRowCount(0);
    for (const QString &r : std::as_const(opts.roots)) {
        QString kind = QStringLiteral("Folder");
        if (r.size() >= 2 && r.at(1) == QLatin1Char(':'))
            kind = QStringLiteral("Drive");
        else if (r.startsWith(QLatin1String("\\\\")))
            kind = QStringLiteral("Drive");
        else if (r == QLatin1String("/") ||
                 (r.size() > 1 && r.at(1) == QLatin1Char('/')))
            kind = QStringLiteral("Mount");
        appendRoot(r, kind);
    }
    refreshVolumes();

    // Mode.
    m_modeFast->setChecked(opts.mode == ScanMode::Fast);
    m_modeThorough->setChecked(opts.mode == ScanMode::Thorough);

    // Sizes.
    setByteWidget(m_minFileSizeSpin, m_minFileSizeUnit, opts.minFileSize);
    m_prefixSpin->setValue(static_cast<int>(opts.prefixBytes / 1024));
    setByteWidget(m_minFolderSpin, m_minFolderUnit, opts.minFolderSize);

    // Toggles.
    m_verifyHits->setChecked(opts.verifyPrefixHits);
    m_followSymlinks->setChecked(opts.followSymlinks);
    m_scanFolders->setChecked(opts.scanFolders);

    // Excludes + threads.
    m_excludes->setText(opts.excludeDirNames.join(QStringLiteral(", ")));
    m_threadsSpin->setValue(opts.threadCount);
}

ScanOptions OptionsDialog::options() const
{
    ScanOptions o;

    // Roots.
    for (int r = 0; r < m_rootTable->rowCount(); ++r) {
        auto *item = m_rootTable->item(r, 0);
        if (item && !item->text().isEmpty())
            o.roots << item->text();
    }

    // Mode.
    o.mode = m_modeThorough->isChecked() ? ScanMode::Thorough : ScanMode::Fast;

    // Sizes.
    const int fileUnitIdx = m_minFileSizeUnit->currentIndex();
    const int folderUnitIdx = m_minFolderUnit->currentIndex();
    o.minFileSize  = std::uint64_t(m_minFileSizeSpin->value()) * kUnitMults[fileUnitIdx];
    o.minFolderSize = std::uint64_t(m_minFolderSpin->value()) * kUnitMults[folderUnitIdx];
    o.prefixBytes  = std::uint64_t(m_prefixSpin->value()) * 1024;

    // Toggles.
    o.verifyPrefixHits = m_verifyHits->isChecked();
    o.followSymlinks   = m_followSymlinks->isChecked();
    o.scanFolders      = m_scanFolders->isChecked();

    // Excludes.
    const QStringList parts = m_excludes->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &s : std::as_const(parts)) {
        const QString trimmed = s.trimmed();
        if (!trimmed.isEmpty())
            o.excludeDirNames << trimmed;
    }

    // Threads.
    o.threadCount = m_threadsSpin->value();

    return o;
}

} // namespace dupfind