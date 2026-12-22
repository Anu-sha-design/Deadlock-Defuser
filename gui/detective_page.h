// =====================================================================
//  detective_page.h - deadlock detection & recovery puzzles (GUI)
// =====================================================================
#pragma once
#include <QWidget>
#include <functional>
#include "detective.h"

class QLabel;
class QListWidget;
class QPushButton;
class QTableWidget;
class RagWidget;

class DetectivePage : public QWidget {
public:
    explicit DetectivePage(QWidget* parent = nullptr);
    void startCases();
    std::function<void()> onDone;

private:
    void newCase();
    void refresh();
    void submit();

    Puzzle p_;
    unsigned seed_ = 1;
    int round_ = 0, score_ = 0, phase_ = 1;
    std::array<bool, MAXAPPS> marked_{}, victims_{};
    QLabel *title_, *phaseLbl_, *res_, *fb_;
    QTableWidget* table_;
    QListWidget* trace_;
    RagWidget* rag_;
    QPushButton* submit_;
};
