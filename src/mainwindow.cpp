#include "mainwindow.h"

#include "scanner.h"
#include "resultmodel.h"
#include "deleter.h"
#include "optionsdialog.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRunnable>
#include <QTableView>
#include <QTabWidget>
#include <QThread>
#include <QThreadPool>
#include <QVBoxLayout>

#include <utility>

namespace dupfind {
namespace {

QString num(std::uint64_t v)
{
    return QString::number(v);
}

// 1024-based, human readable byte size.
QString formatSize(std::uint64_t bytes)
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

} // namespace

// ---------------------------------------------------------------------------
// Background deletion job (runs on the global thread pool).
// ---------------------------------------------------------------------------

class DeleteJob : public QObject {
    Q_OBJECT
public:
    DeleteJob(QStringList paths, DeleteMode mode)
        : m_paths(std::move(paths)), m_mode(mode) {}

    void run()
    {
        const DeleteResult res = Deleter::removePaths(m_paths, m_mode);

        QString summary;
        summary += QStringLiteral("%1 removed, %2 failed.").arg(res.removedCount).arg(res.failedCount);
        if (!res.note.isEmpty())
            summary += QStringLiteral("\nNote: ") + res.note;
        if (!res.detail.isEmpty())
            summary += QStringLiteral("\nDetails:\n") + res.detail;

        emit finished(res.ok, summary);
    }

signals:
    void finished(bool ok, QString summary);

private:
    QStringList m_paths;
    DeleteMode  m_mode;
};

class DeleteTask : public QRunnable {
public:
    explicit DeleteTask(DeleteJob *job) : m_job(job) {}
    void run() override { m_job->run(); }
private:
    DeleteJob *m_job = nullptr;
};

// ---------------------------------------------------------------------------
// MainWindow
// ---------------------------------------------------------------------------

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    applyDefaultOptions();
    setupUi();

    // Scan worker lives on its own thread; the GUI only talks to it through
    // queued signals/slots and an atomic cancel flag.
    m_scanThread = new QThread(this);
    m_worker = new ScanWorker;
    m_worker->moveToThread(m_scanThread);
    m_scanThread->start();

    connect(m_worker, &ScanWorker::walkProgress,  this, &MainWindow::onWalkProgress);
    connect(m_worker, &ScanWorker::hashProgress,  this, &MainWindow::onHashProgress);
    connect(m_worker, &ScanWorker::scanCompleted, this, &MainWindow::onScanCompleted);
    connect(m_worker, &ScanWorker::scanFailed,    this, &MainWindow::onScanFailed);

    connect(m_scanThread, &QThread::finished, m_worker, &QObject::deleteLater);

    setWindowTitle(tr("DupFind — duplicate file finder"));
    resize(1180, 680);
}

MainWindow::~MainWindow()
{
    if (m_scanning)
        m_worker->cancel(); // atomic, safe from the GUI thread
    m_scanThread->quit();
    m_scanThread->wait();
}

void MainWindow::applyDefaultOptions()
{
    // ScanOptions already carries sensible defaults; prefill a useful exclusion
    // list and leave the roots empty (the user picks them in Options).
    m_options.excludeDirNames = {
        QStringLiteral(".git"),  QStringLiteral("node_modules"),
        QStringLiteral("__pycache__"), QStringLiteral(".cache"),
        QStringLiteral("$RECYCLE.BIN"), QStringLiteral("System Volume Information"),
        QStringLiteral("lost+found"), QStringLiteral(".Trash"),
        QStringLiteral(".Trash-1000"), QStringLiteral("Trashes")
    };
    m_options.mode = ScanMode::Fast;
    m_options.threadCount = 0; // auto
}

void MainWindow::setupUi()
{
    // --- top control bar ----------------------------------------------------
    auto *bar = new QWidget;
    auto *barLayout = new QHBoxLayout(bar);

    m_startBtn   = new QPushButton(tr("Start scan"));
    m_cancelBtn  = new QPushButton(tr("Cancel"));
    m_optionsBtn = new QPushButton(tr("Options…"));

    m_deleteMode = new QComboBox;
    m_deleteMode->addItem(tr("Move to Recycle Bin / Trash"), int(DeleteMode::Trash));
    m_deleteMode->addItem(tr("Delete permanently"),          int(DeleteMode::Permanent));

    m_deleteBtn = new QPushButton(tr("Delete checked"));

    barLayout->addWidget(m_startBtn);
    barLayout->addWidget(m_cancelBtn);
    barLayout->addWidget(m_optionsBtn);
    barLayout->addStretch();
    barLayout->addWidget(new QLabel(tr("Delete mode:")));
    barLayout->addWidget(m_deleteMode);
    barLayout->addWidget(m_deleteBtn);

    // --- progress area ------------------------------------------------------
    auto *prog = new QWidget;
    auto *progLayout = new QGridLayout(prog);

    m_walkLabel = new QLabel;
    m_walkBar   = new QProgressBar;
    m_walkBar->setRange(0, 0); // indeterminate while walking
    m_walkBar->setMaximumWidth(320);
    m_walkBar->setVisible(false);

    m_hashLabel = new QLabel;
    m_hashBar   = new QProgressBar;
    m_hashBar->setRange(0, 100);
    m_hashBar->setValue(0);
    m_hashBar->setMaximumWidth(320);
    m_hashBar->setVisible(false);

    progLayout->addWidget(m_walkLabel, 0, 0);
    progLayout->addWidget(m_walkBar,   0, 1);
    progLayout->addWidget(m_hashLabel, 1, 0);
    progLayout->addWidget(m_hashBar,   1, 1);
    progLayout->setColumnStretch(0, 1);

    // --- results tabs -------------------------------------------------------
    m_tabs = new QTabWidget;

    // Duplicate files tab.
    m_fileModel = new FileDupModel;
    m_fileView  = new QTableView;
    m_fileView->setModel(m_fileModel);
    m_fileView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_fileView->setSortingEnabled(false);
    m_fileView->horizontalHeader()->setStretchLastSection(true);
    m_fileView->verticalHeader()->setVisible(false);
    m_fileView->setAlternatingRowColors(true);
    m_fileView->setColumnWidth(FileDupModel::ColDelete,   44);
    m_fileView->setColumnWidth(FileDupModel::ColGroup,    64);
    m_fileView->setColumnWidth(FileDupModel::ColSize,     90);
    m_fileView->setColumnWidth(FileDupModel::ColModified, 120);
    m_fileView->setColumnWidth(FileDupModel::ColRole,     60);

    auto *fileBtnRow = new QWidget;
    auto *fileBtnLayout = new QHBoxLayout(fileBtnRow);
    auto *fileCheckAll   = new QPushButton(tr("Check all"));
    auto *fileUncheckAll = new QPushButton(tr("Uncheck all"));
    auto *fileAuto       = new QPushButton(tr("Auto-select redundant copies"));
    fileBtnLayout->addWidget(fileCheckAll);
    fileBtnLayout->addWidget(fileUncheckAll);
    fileBtnLayout->addWidget(fileAuto);
    fileBtnLayout->addStretch();

    auto *fileInfo = new QLabel(tr(
        "Redundant copies are pre-checked for deletion; the oldest copy of each "
        "group is marked \"keep\" and left unchecked. Untick anything you want to "
        "keep, or tick extra rows to remove more."));
    fileInfo->setWordWrap(true);

    auto *fileTab = new QWidget;
    auto *fileTabLayout = new QVBoxLayout(fileTab);
    fileTabLayout->addWidget(m_fileView);
    fileTabLayout->addWidget(fileBtnRow);
    fileTabLayout->addWidget(fileInfo);
    m_tabs->addTab(fileTab, tr("Duplicate files"));

    // Same-size folders tab.
    m_folderModel = new FolderDupModel;
    m_folderView  = new QTableView;
    m_folderView->setModel(m_folderModel);
    m_folderView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_folderView->setSortingEnabled(false);
    m_folderView->horizontalHeader()->setStretchLastSection(true);
    m_folderView->verticalHeader()->setVisible(false);
    m_folderView->setAlternatingRowColors(true);
    m_folderView->setColumnWidth(FolderDupModel::ColDelete,    44);
    m_folderView->setColumnWidth(FolderDupModel::ColGroup,     64);
    m_folderView->setColumnWidth(FolderDupModel::ColTotalSize, 110);
    m_folderView->setColumnWidth(FolderDupModel::ColFiles,     70);

    auto *folderBtnRow = new QWidget;
    auto *folderBtnLayout = new QHBoxLayout(folderBtnRow);
    auto *folderCheckAll   = new QPushButton(tr("Check all"));
    auto *folderUncheckAll = new QPushButton(tr("Uncheck all"));
    folderBtnLayout->addWidget(folderCheckAll);
    folderBtnLayout->addWidget(folderUncheckAll);
    folderBtnLayout->addStretch();

    auto *folderInfo = new QLabel(tr(
        "These folders share the same total size — they are candidates, NOT "
        "confirmed duplicates (their contents may differ). Nothing is pre-checked; "
        "review each group before ticking."));
    folderInfo->setWordWrap(true);

    auto *folderTab = new QWidget;
    auto *folderTabLayout = new QVBoxLayout(folderTab);
    folderTabLayout->addWidget(m_folderView);
    folderTabLayout->addWidget(folderBtnRow);
    folderTabLayout->addWidget(folderInfo);
    m_tabs->addTab(folderTab, tr("Same-size folders"));

    // --- stats bar ----------------------------------------------------------
    m_statsLabel = new QLabel;
    m_statsLabel->setText(tr("Choose scan roots in Options, then press Start scan."));
    m_statsLabel->setWordWrap(true);

    // --- assemble -----------------------------------------------------------
    auto *central = new QWidget;
    auto *centralLayout = new QVBoxLayout(central);
    centralLayout->addWidget(bar);
    centralLayout->addWidget(prog);
    centralLayout->addWidget(m_tabs);
    centralLayout->addWidget(m_statsLabel);
    setCentralWidget(central);

    // --- wire buttons -------------------------------------------------------
    connect(m_startBtn,   &QPushButton::clicked, this, &MainWindow::startScan);
    connect(m_cancelBtn,  &QPushButton::clicked, this, &MainWindow::cancelScan);
    connect(m_optionsBtn, &QPushButton::clicked, this, &MainWindow::openOptions);
    connect(m_deleteBtn,  &QPushButton::clicked, this, &MainWindow::deleteChecked);
    connect(fileCheckAll,   &QPushButton::clicked, this, &MainWindow::checkAllFiles);
    connect(fileUncheckAll, &QPushButton::clicked, this, &MainWindow::uncheckAllFiles);
    connect(fileAuto,       &QPushButton::clicked, this, &MainWindow::autoSelectRedundant);
    connect(folderCheckAll,   &QPushButton::clicked, this, &MainWindow::checkAllFolders);
    connect(folderUncheckAll, &QPushButton::clicked, this, &MainWindow::uncheckAllFolders);

    // --- initial state ------------------------------------------------------
    m_cancelBtn->setEnabled(false);
    m_deleteBtn->setEnabled(false);
}

void MainWindow::openOptions()
{
    OptionsDialog dlg(this);
    dlg.setOptions(m_options);
    if (dlg.exec() == QDialog::Accepted)
        m_options = dlg.options();
}

void MainWindow::startScan()
{
    if (m_scanning)
        return;

    // No roots configured yet -> ask for them first.
    if (m_options.roots.isEmpty()) {
        openOptions();
        if (m_options.roots.isEmpty())
            return;
    }

    setScanningUi(true);

    // Hand the options to the worker on its own thread, then queue the scan.
    QMetaObject::invokeMethod(m_worker, "setOptions", Qt::QueuedConnection,
                              Q_ARG(ScanOptions, m_options));
    QMetaObject::invokeMethod(m_worker, "startScan", Qt::QueuedConnection);
}

void MainWindow::cancelScan()
{
    m_worker->cancel(); // atomic flag; the worker notices and unwinds
    m_cancelBtn->setEnabled(false);
    m_walkLabel->setText(tr("Cancelling…"));
}

void MainWindow::onWalkProgress(std::uint64_t files, std::uint64_t bytes, std::uint64_t dirs)
{
    m_walkLabel->setText(tr("Walking… %1 files, %2, %3 folders")
                             .arg(num(files)).arg(formatSize(bytes)).arg(num(dirs)));
}

void MainWindow::onHashProgress(std::uint64_t done, std::uint64_t total)
{
    // The directory walk is finished once hashing begins.
    m_walkBar->setVisible(false);

    const int pct = (total > 0) ? static_cast<int>(100 * done / total) : 0;
    m_hashBar->setValue(pct);
    m_hashLabel->setText(tr("Hashing… %1 / %2 files").arg(num(done)).arg(num(total)));
}

void MainWindow::onScanCompleted(const ScanResult &result)
{
    m_fileModel->setGroups(result.fileGroups);
    m_folderModel->setGroups(result.folderGroups);

    QString stats;
    stats += tr("Files scanned: %1 (%2)   •   Folders: %3")
                .arg(num(result.stats.filesScanned)).arg(formatSize(result.stats.bytesScanned))
                .arg(num(result.stats.dirsScanned));
    stats += tr("\nDuplicate files: %1 in %2 groups — %3 wasted")
                .arg(num(result.stats.duplicateFiles)).arg(result.fileGroups.size())
                .arg(formatSize(result.stats.wastedBytes));
    stats += tr("\nSame-size folder groups: %1 — up to %2 potentially wasted")
                .arg(result.folderGroups.size()).arg(formatSize(result.stats.folderWastedBytes));
    if (result.stats.candidateFiles > 0)
        stats += tr("\nCandidates hashed: %1").arg(num(result.stats.candidateFiles));
    if (result.stats.errorCount > 0)
        stats += tr("\nRead errors: %1").arg(num(result.stats.errorCount));

    m_statsLabel->setText(stats);

    setScanningUi(false);

    if (result.cancelled)
        m_statsLabel->setText(stats + tr("\n(Scan cancelled — showing partial results.)"));
    if (!result.message.isEmpty())
        m_statsLabel->setText(m_statsLabel->text() + tr("\nNotes:\n") + result.message);

    m_tabs->setCurrentIndex(0);
    updateDeleteButton();
}

void MainWindow::onScanFailed(QString message)
{
    setScanningUi(false);
    QMessageBox::critical(this, tr("Scan failed"), message);
}

void MainWindow::checkAllFiles()      { m_fileModel->checkAll();      updateDeleteButton(); }
void MainWindow::uncheckAllFiles()    { m_fileModel->uncheckAll();    updateDeleteButton(); }
void MainWindow::autoSelectRedundant(){ m_fileModel->autoSelectRedundant(); updateDeleteButton(); }
void MainWindow::checkAllFolders()    { m_folderModel->checkAll();    updateDeleteButton(); }
void MainWindow::uncheckAllFolders()  { m_folderModel->uncheckAll();  updateDeleteButton(); }

void MainWindow::deleteChecked()
{
    const QStringList files   = m_fileModel->checkedPaths();
    const QStringList folders = m_folderModel->checkedPaths();

    if (files.isEmpty() && folders.isEmpty()) {
        QMessageBox::information(this, tr("Delete"), tr("Nothing is marked for deletion."));
        return;
    }

    // Count checked files that are "keep" rows (the oldest copy of a group).
    int keepChecked = 0;
    for (int r = 0; r < m_fileModel->rowCount(); ++r) {
        if (m_fileModel->checkState(r) == Qt::Checked && m_fileModel->isKeepRow(r))
            ++keepChecked;
    }

    const auto mode = static_cast<DeleteMode>(m_deleteMode->currentData().toInt());

    QString text = tr("You are about to remove:\n"
                      "%1 file(s)  (%2)\n"
                      "%3 folder(s)\n\n"
                      "Mode: %4")
        .arg(files.size()).arg(formatSize(m_fileModel->checkedBytes()))
        .arg(folders.size()).arg(Deleter::modeLabel(mode));

    if (!folders.isEmpty())
        text += tr("\n\nNote: same-size folders are *candidates*, not confirmed "
                   "duplicates — their contents may differ.");
    if (keepChecked > 0)
        text += tr("\n\nNote: %1 marked file(s) are the oldest copy of their group "
                   "(normally kept).").arg(keepChecked);

    // Preview the first few paths so the user can sanity-check.
    QStringList preview;
    for (int i = 0; i < qMin(5, files.size());   ++i) preview << files.at(i);
    for (int i = 0; i < qMin(3, folders.size()); ++i) preview << folders.at(i);
    if (!preview.isEmpty())
        text += tr("\n\nFirst items:\n") + preview.join(QLatin1Char('\n'));

    const int ret = QMessageBox::warning(this, tr("Confirm deletion"), text,
                                         QMessageBox::Yes | QMessageBox::No,
                                         QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;

    // Run the removal off the GUI thread.
    QStringList all;
    all += files;
    all += folders;

    auto *job = new DeleteJob(all, mode);
    // Capture the job pointer instead of relying on sender(): sender() is not
    // reliable across a queued connection.  The job deletes itself once the
    // completion has been handled on the GUI thread.
    connect(job, &DeleteJob::finished, this,
            [this, job](bool ok, QString summary) {
                onDeletionFinished(ok, summary);
                job->deleteLater();
            },
            Qt::QueuedConnection);
    auto *task = new DeleteTask(job);
    task->setAutoDelete(true);
    QThreadPool::globalInstance()->start(task);

    m_deleteBtn->setEnabled(false); // prevent a double-delete while this runs
}

void MainWindow::onDeletionFinished(bool ok, QString summary)
{
    if (ok) {
        // The marked items are gone; clear stale checkboxes.
        m_fileModel->uncheckAll();
        m_folderModel->uncheckAll();
    }
    updateDeleteButton();

    if (ok)
        QMessageBox::information(this, tr("Deletion complete"), summary);
    else
        QMessageBox::warning(this, tr("Deletion had problems"), summary);
}

void MainWindow::setScanningUi(bool scanning)
{
    m_scanning = scanning;
    m_startBtn->setEnabled(!scanning);
    m_optionsBtn->setEnabled(!scanning);
    m_cancelBtn->setEnabled(scanning);

    m_walkBar->setVisible(scanning);
    m_hashBar->setVisible(scanning);
    if (!scanning) {
        m_walkBar->setValue(0);
        m_hashBar->setValue(0);
        m_walkLabel->setText(tr("Idle."));
        m_hashLabel->setText(QString());
    } else {
        m_walkLabel->setText(tr("Starting…"));
        m_hashLabel->setText(QString());
        m_hashBar->setValue(0);
    }

    updateDeleteButton();
}

void MainWindow::updateDeleteButton()
{
    const bool hasChecked = !m_fileModel->checkedPaths().isEmpty()
                         || !m_folderModel->checkedPaths().isEmpty();
    m_deleteBtn->setEnabled(!m_scanning && hasChecked);
}

} // namespace dupfind

#include "mainwindow.moc"