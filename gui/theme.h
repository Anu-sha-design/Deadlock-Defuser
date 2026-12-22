// =====================================================================
//  theme.h - colours and the Qt style sheet of the GUI
// =====================================================================
#pragma once
#include <QColor>
#include <QString>
#include "engine.h"

namespace theme {
inline const QColor bg("#16171d");
inline const QColor panel("#20222b");
inline const QColor panel2("#2a2d38");
inline const QColor text("#e7e9ee");
inline const QColor dim("#8a90a2");
inline const QColor green("#3ecf8e");
inline const QColor yellow("#f5c542");
inline const QColor red("#ff5c5c");
inline const QColor cyan("#4fc3f7");
inline const QColor blue("#7aa2f7");
inline const QColor magenta("#c792ea");
inline const QColor orange("#ff9e64");

inline QColor tone(Tone t) {
    switch (t) {
        case Tone::GOOD: return green;
        case Tone::WARN: return yellow;
        case Tone::BAD:  return red;
        case Tone::INFO: return blue;
        case Tone::ALT:  return magenta;
        default:         return text;
    }
}

inline QColor stateColor(int s) { return s == 0 ? green : s == 1 ? yellow : red; }

inline QString styleSheet() {
    return QStringLiteral(R"(
QWidget { background: #16171d; color: #e7e9ee; font-size: 13px; }
QFrame#sidebar { background: #101116; border-right: 1px solid #2a2d38; }
QLabel#logo { font-size: 22px; font-weight: 800; color: #ff5c5c; letter-spacing: 1px; }
QLabel#subtitle { color: #8a90a2; font-size: 11px; }
QPushButton { background: #2a2d38; border: 1px solid #353948; border-radius: 7px;
              padding: 7px 14px; color: #e7e9ee; }
QPushButton:hover { background: #343848; border-color: #4fc3f7; }
QPushButton:pressed { background: #1f2129; }
QPushButton:disabled { color: #5a5f70; border-color: #2a2d38; }
QPushButton#nav { text-align: left; padding: 10px 14px; border: none; background: transparent;
                  font-size: 14px; border-radius: 8px; }
QPushButton#nav:hover { background: #20222b; }
QPushButton#nav:checked { background: #2a2d38; color: #4fc3f7; font-weight: 700; }
QPushButton#approve { background: #1f6f4d; border-color: #3ecf8e; font-weight: 700; }
QPushButton#approve:hover { background: #26875d; }
QPushButton#deny { background: #6e2a2a; border-color: #ff5c5c; font-weight: 700; }
QPushButton#deny:hover { background: #873333; }
QPushButton#primary { background: #1d4f73; border-color: #4fc3f7; font-weight: 700; }
QPushButton#primary:hover { background: #24638f; }
QGroupBox { border: 1px solid #2a2d38; border-radius: 10px; margin-top: 16px; padding: 8px;
            background: #20222b; font-weight: 700; color: #4fc3f7; }
QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 6px; }
QGroupBox QWidget { background: #20222b; }
QTableWidget { background: #20222b; gridline-color: #2f3240; border: none;
               selection-background-color: #34405a; }
QHeaderView::section { background: #2a2d38; color: #8a90a2; border: none; padding: 5px;
                       font-weight: 700; }
QListWidget { background: #20222b; border: none; }
QListWidget::item { padding: 5px; border-radius: 6px; }
QListWidget::item:selected { background: #34405a; color: #ffffff; }
QPlainTextEdit, QTextBrowser { background: #101116; border: 1px solid #2a2d38; border-radius: 8px;
                               font-family: monospace; font-size: 12px; }
QProgressBar { background: #101116; border: 1px solid #2a2d38; border-radius: 6px; height: 16px;
               text-align: center; color: #e7e9ee; }
QProgressBar::chunk { background: #7aa2f7; border-radius: 5px; }
QSpinBox, QComboBox { background: #2a2d38; border: 1px solid #353948; border-radius: 6px; padding: 3px 6px; }
QCheckBox, QRadioButton { spacing: 6px; }
QCheckBox::indicator { width: 15px; height: 15px; border: 2px solid #4fc3f7; border-radius: 4px; background: #101116; }
QCheckBox::indicator:checked { background: #ff5c5c; border-color: #ff5c5c; }
QCheckBox::indicator:disabled { border-color: #3a3e4c; }
QRadioButton::indicator { width: 14px; height: 14px; border: 2px solid #4fc3f7; border-radius: 9px; background: #101116; }
QRadioButton::indicator:checked { background: #4fc3f7; }
QSlider::groove:horizontal { height: 6px; background: #2a2d38; border-radius: 3px; }
QSlider::handle:horizontal { background: #4fc3f7; width: 14px; margin: -5px 0; border-radius: 7px; }
QScrollBar:vertical { background: #16171d; width: 10px; }
QScrollBar::handle:vertical { background: #353948; border-radius: 5px; min-height: 24px; }
QToolTip { background: #2a2d38; color: #e7e9ee; border: 1px solid #4fc3f7; }
QDialog { background: #16171d; }
)");
}
}  // namespace theme
