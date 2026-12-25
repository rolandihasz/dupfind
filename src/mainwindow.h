#pragma once

#include "theme.h"
#include "types.h"

#include <QMainWindow>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QTableView;
class QTabWidget;
class QThread;

namespace dupfind {

class ScanWorker;
class OptionsDialog;
class FileDupModel;
class FolderDupModel;

// Top-level window: controls (start / cancel / options / delete), progress,
// two result tables (duplicate files, same-size folders), and a stats bar.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void openOptions();
    void startScan();
    void cancelScan();

    void onWalkProgress(std::uint64_t files, std::uint64_t bytes, std::uint64_t dirs);
    void onHashProgress(std::uint64_t done, std::uint64_t total);
    void onScanCompleted(const ScanResult &result);
    void onScanFailed(QString message);

    void checkAllFiles();
    void uncheckAllFiles();
    void autoSelectRedundant();
    void checkAllFolders();
    void uncheckAllFolders();

    void deleteChecked();
    void onDeletionFinished(bool ok, QString summary);

    void toggleTheme();   // dark <-> light, applied live
    void exportResults(); // write a CSV / HTML / TXT report of the last scan

private:
    void setupUi();
    void setScanningUi(bool scanning);
    void updateDeleteButton();
    void applyDefaultOptions();
    void applyTheme(); // push palette + stylesheet for the current theme

    // Scan plumbing (worker lives on its own thread).
    QThread    *m_scanThread = nullptr;
    ScanWorker *m_worker     = nullptr;
    bool        m_scanning   = false;

    ScanOptions m_options; // last-used configuration

    // Theme + last scan result (kept so reports can be exported later).
    Theme       m_theme     = Theme::Dark;
    bool        m_hasResult = false;
    ScanResult  m_lastResult;

    // Controls.
    QPushButton  *m_startBtn  = nullptr;
    QPushButton  *m_cancelBtn = nullptr;
    QPushButton  *m_optionsBtn = nullptr;
    QPushButton  *m_deleteBtn = nullptr;
    QComboBox    *m_deleteMode = nullptr;
    QProgressBar *m_walkBar   = nullptr;
    QProgressBar *m_hashBar   = nullptr;
    QLabel       *m_walkLabel = nullptr;
    QLabel       *m_hashLabel = nullptr;
    QLabel       *m_statsLabel = nullptr;
    QPushButton  *m_themeBtn      = nullptr;
    QPushButton  *m_exportBtn     = nullptr;
    QComboBox    *m_strategyCombo = nullptr;
    QLabel       *m_reclaimLabel  = nullptr;

    // Views.
    QTabWidget     *m_tabs        = nullptr;
    QTableView     *m_fileView   = nullptr;
    QTableView     *m_folderView = nullptr;
    FileDupModel   *m_fileModel  = nullptr;
    FolderDupModel *m_folderModel = nullptr;
};

} // namespace dupfind