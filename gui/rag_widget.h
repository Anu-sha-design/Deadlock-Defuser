// =====================================================================
//  rag_widget.h - Resource Allocation Graph drawn with QPainter
// =====================================================================
#pragma once
#include <QWidget>
#include "rag.h"

class RagWidget : public QWidget {
public:
    explicit RagWidget(QWidget* parent = nullptr);
    void setModel(const RagModel& m);
    void setHideAnswer(bool h) { hide_ = h; update(); }   // Detective mode step 1
    void setPulse(double p) { pulse_ = p; update(); }      // animation phase 0..1

protected:
    void paintEvent(QPaintEvent*) override;

private:
    RagModel m_;
    bool hide_ = false;
    double pulse_ = 0;
};
