#pragma once

#include "types.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QRadioButton;
class QSpinBox;
class QTableWidget;

namespace dupfind {

// Configuration UI for a scan.  Presents the ScanOptions struct as a form:
// scan roots (folders and/or whole drives), scan mode, size thresholds,
// exclusion list, and worker-thread count.
class OptionsDialog : public QDialog {
    Q_OBJECT
public:
    explicit OptionsDialog(QWidget *parent = nullptr);

    void setOptions(const ScanOptions &opts); // prefill the form
    ScanOptions options() const;              // read the form back

private slots:
    void addFolder();
    void addVolume();
    void removeSelectedRoots();

private:
    void refreshVolumes();
    void appendRoot(const QString &path, const QString &kind);

    QTableWidget *m_rootTable = nullptr;
    QComboBox    *m_volumeCombo = nullptr;

    QRadioButton *m_modeFast = nullptr;
    QRadioButton *m_modeThorough = nullptr;

    QSpinBox  *m_minFileSizeSpin = nullptr;
    QComboBox *m_minFileSizeUnit = nullptr;

    QSpinBox  *m_prefixSpin = nullptr;
    QCheckBox *m_verifyHits = nullptr;

    QCheckBox *m_followSymlinks = nullptr;
    QCheckBox *m_scanFolders = nullptr;

    QSpinBox  *m_minFolderSpin = nullptr;
    QComboBox *m_minFolderUnit = nullptr;

    QLineEdit *m_excludes = nullptr;
    QSpinBox  *m_threadsSpin = nullptr;
};

} // namespace dupfind