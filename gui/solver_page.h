// =====================================================================
//  solver_page.h - Banker's Solver: type a question, watch the answer
// =====================================================================
#pragma once
#include <QWidget>
#include <QTimer>
#include "solver.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTableWidget;

class SolverPage : public QWidget {
public:
    explicit SolverPage(QWidget* parent = nullptr);

private:
    void loadInput(const SolverInput& in);
    SolverInput readInput() const;
    void resizeTables();
    void updateNeed();
    void solve();
    void showStep(int k);

    QSpinBox *nSpin_, *mSpin_;
    QRadioButton *availRadio_, *totalRadio_;
    QCheckBox* reqCheck_;
    QComboBox* reqProc_;
    QTableWidget *alloc_, *max_, *need_, *avail_, *request_;
    QLabel *availLbl_, *msg_;

    // solution view
    QTableWidget* sol_;
    QLabel *work_, *seqLbl_, *stepLbl_, *answer_;
    QListWidget* steps_;
    QPushButton *prev_, *next_, *play_, *end_;
    QTimer timer_;
    SolverInput solvedIn_;
    SolverResult res_;
    int step_ = -1;
    bool loading_ = false;
};
