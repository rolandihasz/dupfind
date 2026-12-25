#include "theme.h"

namespace dupfind {

// ---------------------------------------------------------------------------
// Dark theme — a deep, GitHub/Fluent-inspired palette with a single confident
// blue accent.  Rounded corners, subtle borders, clear hover & focus states.
// ---------------------------------------------------------------------------
static const char *darkSheet = R"QSS(
/* ---- buttons ---------------------------------------------------------- */
QPushButton {
    background-color: #21262D;
    color: #E6EDF3;
    border: 1px solid #30363D;
    border-radius: 8px;
    padding: 7px 16px;
    font-weight: 500;
}
QPushButton:hover {
    background-color: #2A333B;
    border-color: #4C9AFF;
}
QPushButton:pressed {
    background-color: #161B22;
}
QPushButton:focus {
    border: 1px solid #4C9AFF;
}
QPushButton:disabled {
    color: #566073;
    background-color: #161B22;
    border-color: #21262D;
}

/* Primary action (Scan) — filled accent pill. */
QPushButton#primaryBtn {
    background-color: #2D7DF6;
    color: #FFFFFF;
    border: none;
    border-radius: 8px;
    padding: 8px 20px;
    font-weight: 600;
}
QPushButton#primaryBtn:hover {
    background-color: #4C9AFF;
}
QPushButton#primaryBtn:pressed {
    background-color: #1A66D6;
}
QPushButton#primaryBtn:disabled {
    background-color: #1B3A5C;
    color: #7E8798;
}

/* Destructive action (Delete) — quiet by default, red on hover. */
QPushButton#dangerBtn {
    background-color: transparent;
    color: #F0837A;
    border: 1px solid #4A2A28;
    border-radius: 8px;
    padding: 7px 16px;
}
QPushButton#dangerBtn:hover {
    background-color: #3A1D1B;
    border-color: #F0554A;
    color: #FF8A80;
}
QPushButton#dangerBtn:disabled {
    color: #6E4A47;
    border-color: #2A1A19;
    background-color: transparent;
}

/* Theme switch in the header. */
QPushButton#themeBtn {
    background-color: transparent;
    color: #9DA7B2;
    border: 1px solid #30363D;
    border-radius: 8px;
    padding: 6px 14px;
}
QPushButton#themeBtn:hover {
    background-color: #21262D;
    border-color: #4C9AFF;
    color: #E6EDF3;
}

/* ---- combo boxes / line edits ----------------------------------------- */
QComboBox {
    background-color: #161B22;
    color: #E6EDF3;
    border: 1px solid #30363D;
    border-radius: 8px;
    padding: 6px 10px;
    min-height: 22px;
}
QComboBox:hover {
    border-color: #4C9AFF;
}
QComboBox::drop-down {
    border: none;
    width: 22px;
}
QComboBox QAbstractItemView {
    background-color: #161B22;
    border: 1px solid #30363D;
    selection-background-color: #2D7DF6;
    selection-color: #FFFFFF;
}
QLineEdit {
    background-color: #161B22;
    color: #E6EDF3;
    border: 1px solid #30363D;
    border-radius: 8px;
    padding: 6px 10px;
    selection-background-color: #2D7DF6;
}
QLineEdit:focus {
    border-color: #4C9AFF;
}

/* ---- tabs (modern underline pills) ------------------------------------ */
QTabWidget::pane {
    border: 1px solid #21262D;
    border-radius: 10px;
    background-color: #0E1116;
    top: -2px;
}
QTabBar::tab {
    background: transparent;
    color: #9DA7B2;
    padding: 8px 18px;
    margin-right: 6px;
    border-bottom: 2px solid transparent;
}
QTabBar::tab:hover {
    color: #E6EDF3;
}
QTabBar::tab:selected {
    color: #E6EDF3;
    border-bottom: 2px solid #2D7DF6;
    font-weight: 600;
}

/* ---- tables ----------------------------------------------------------- */
/* Row colours come from the view palette; the sheet adds frame & headers. */
QTableView {
    border: 1px solid #21262D;
    border-radius: 10px;
    outline: 0;
}
QHeaderView::section {
    background-color: #161B22;
    color: #9DA7B2;
    padding: 8px 10px;
    border: none;
    border-bottom: 1px solid #21262D;
    font-weight: 600;
}
QTableView::item {
    padding: 3px 4px;
}

/* ---- progress --------------------------------------------------------- */
QProgressBar {
    background-color: #141A22;
    border: 1px solid #21262D;
    border-radius: 6px;
    text-align: center;
    color: #9DA7B2;
    min-height: 18px;
}
QProgressBar::chunk {
    background-color: #2D7DF6;
    border-radius: 5px;
}

/* ---- header brand + badges -------------------------------------------- */
QLabel#appTitle {
    color: #E6EDF3;
    font-size: 20px;
    font-weight: 700;
}
QLabel#appSubtitle {
    color: #9DA7B2;
    font-size: 12px;
}
QLabel#reclaimBadge {
    color: #E6EDF3;
    background-color: #161B22;
    border: 1px solid #2D333B;
    border-radius: 14px;
    padding: 6px 14px;
    font-weight: 600;
}
QLabel#summaryCard {
    color: #C9D1D9;
    background-color: #161B22;
    border: 1px solid #21262D;
    border-radius: 10px;
    padding: 12px 16px;
}

/* ---- toolbar container ------------------------------------------------ */
QWidget#toolbarBar {
    background-color: #11161C;
    border: 1px solid #21262D;
    border-radius: 10px;
}

/* ---- status bar ------------------------------------------------------- */
QStatusBar {
    background-color: #0E1116;
    color: #9DA7B2;
)QSS";

// ---------------------------------------------------------------------------
// Light theme — the same structure on a clean, near-white palette.
// ---------------------------------------------------------------------------
static const char *lightSheet = R"QSS(
/* ---- buttons ---------------------------------------------------------- */
QPushButton {
    background-color: #FFFFFF;
    color: #1A2733;
    border: 1px solid #D0D7DE;
    border-radius: 8px;
    padding: 7px 16px;
    font-weight: 500;
}
QPushButton:hover {
    background-color: #F3F6FA;
    border-color: #2D7DF6;
}
QPushButton:pressed {
    background-color: #EAEFF4;
}
QPushButton:focus {
    border: 1px solid #2D7DF6;
}
QPushButton:disabled {
    color: #8C97AD;
    background-color: #F6F8FA;
    border-color: #E2E6EA;
}

/* Primary action (Scan) — filled accent pill. */
QPushButton#primaryBtn {
    background-color: #2D7DF6;
    color: #FFFFFF;
    border: none;
    border-radius: 8px;
    padding: 8px 20px;
    font-weight: 600;
}
QPushButton#primaryBtn:hover {
    background-color: #1A66D6;
}
QPushButton#primaryBtn:pressed {
    background-color: #14539F;
}
QPushButton#primaryBtn:disabled {
    background-color: #A8C7F2;
    color: #FFFFFF;
}

/* Destructive action (Delete) — quiet by default, red on hover. */
QPushButton#dangerBtn {
    background-color: transparent;
    color: #CF222E;
    border: 1px solid #EAEFF4;
    border-radius: 8px;
    padding: 7px 16px;
}
QPushButton#dangerBtn:hover {
    background-color: #FBEAE9;
    border-color: #DA363C;
    color: #DA363C;
}
QPushButton#dangerBtn:disabled {
    color: #B4BCC6;
    border-color: #EEF2F6;
    background-color: transparent;
}

/* Theme switch in the header. */
QPushButton#themeBtn {
    background-color: transparent;
    color: #5B6B7B;
    border: 1px solid #D0D7DE;
    border-radius: 8px;
    padding: 6px 14px;
}
QPushButton#themeBtn:hover {
    background-color: #F3F6FA;
    border-color: #2D7DF6;
    color: #1A2733;
}

/* ---- combo boxes / line edits ----------------------------------------- */
QComboBox {
    background-color: #FFFFFF;
    color: #1A2733;
    border: 1px solid #D0D7DE;
    border-radius: 8px;
    padding: 6px 10px;
    min-height: 22px;
}
QComboBox:hover {
    border-color: #2D7DF6;
}
QComboBox::drop-down {
    border: none;
    width: 22px;
}
QComboBox QAbstractItemView {
    background-color: #FFFFFF;
    border: 1px solid #D0D7DE;
    selection-background-color: #2D7DF6;
    selection-color: #FFFFFF;
}
QLineEdit {
    background-color: #FFFFFF;
    color: #1A2733;
    border: 1px solid #D0D7DE;
    border-radius: 8px;
    padding: 6px 10px;
    selection-background-color: #2D7DF6;
}
QLineEdit:focus {
    border-color: #2D7DF6;
}

/* ---- tabs (modern underline pills) ------------------------------------ */
QTabWidget::pane {
    border: 1px solid #D0D7DE;
    border-radius: 10px;
    background-color: #F4F6F8;
    top: -2px;
}
QTabBar::tab {
    background: transparent;
    color: #5B6B7B;
    padding: 8px 18px;
    margin-right: 6px;
    border-bottom: 2px solid transparent;
}
QTabBar::tab:hover {
    color: #1A2733;
}
QTabBar::tab:selected {
    color: #1A2733;
    border-bottom: 2px solid #2D7DF6;
    font-weight: 600;
}

/* ---- tables ----------------------------------------------------------- */
QTableView {
    border: 1px solid #D0D7DE;
    border-radius: 10px;
    outline: 0;
}
QHeaderView::section {
    background-color: #F3F6FA;
    color: #5B6B7B;
    padding: 8px 10px;
    border: none;
    border-bottom: 1px solid #D0D7DE;
    font-weight: 600;
}
QTableView::item {
    padding: 3px 4px;
}

/* ---- progress --------------------------------------------------------- */
QProgressBar {
    background-color: #EAEFF4;
    border: 1px solid #D0D7DE;
    border-radius: 6px;
    text-align: center;
    color: #5B6B7B;
    min-height: 18px;
}
QProgressBar::chunk {
    background-color: #2D7DF6;
    border-radius: 5px;
}

/* ---- header brand + badges -------------------------------------------- */
QLabel#appTitle {
    color: #1A2733;
    font-size: 20px;
    font-weight: 700;
}
QLabel#appSubtitle {
    color: #5B6B7B;
    font-size: 12px;
}
QLabel#reclaimBadge {
    color: #1A2733;
    background-color: #FFFFFF;
    border: 1px solid #D0D7DE;
    border-radius: 14px;
    padding: 6px 14px;
    font-weight: 600;
}
QLabel#summaryCard {
    color: #243040;
    background-color: #FFFFFF;
    border: 1px solid #D0D7DE;
    border-radius: 10px;
    padding: 12px 16px;
}

/* ---- toolbar container ------------------------------------------------ */
QWidget#toolbarBar {
    background-color: #FFFFFF;
    border: 1px solid #D0D7DE;
    border-radius: 10px;
}

/* ---- status bar ------------------------------------------------------- */
QStatusBar {
    background-color: #F4F6F8;
    color: #5B6B7B;
)QSS";

QString themeStyleSheet(Theme theme)
{
    return theme == Theme::Dark ? QString::fromUtf8(darkSheet)
                                : QString::fromUtf8(lightSheet);
}

} // namespace dupfind