// =====================================================================
//  rag_widget.cpp - draws applications (circles), resources (boxes with
//  one dot per instance) and curved arrows; the deadlock cycle glows red.
// =====================================================================
#include "rag_widget.h"
#include "theme.h"
#include <QPainter>
#include <QFontMetricsF>
#include <QPainterPath>
#include <cmath>

RagWidget::RagWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(300, 240);
}

void RagWidget::setModel(const RagModel& m) {
    m_ = m;
    update();
}

static void arrowHead(QPainter& p, QPointF tip, QPointF from, const QColor& c, double size) {
    QLineF l(tip, from);
    double ang = std::atan2(-l.dy(), l.dx());
    QPointF a = tip + QPointF(std::cos(ang + 0.45) * size, -std::sin(ang + 0.45) * size);
    QPointF b = tip + QPointF(std::cos(ang - 0.45) * size, -std::sin(ang - 0.45) * size);
    QPolygonF poly;
    poly << tip << a << b;
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPolygon(poly);
}

void RagWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), theme::panel);
    const double W = width(), H = height();

    // ---- title (status goes to a second line when the widget is narrow) ----
    QFont f = font();
    f.setBold(true);
    f.setPixelSize(15);
    p.setFont(f);
    bool showDead = m_.deadlock && !hide_;
    QString status = hide_ ? "answer hidden until you submit"
                           : (showDead ? "DEADLOCK: circular wait in red" : "no cycle: no deadlock");
    QFontMetricsF tfm(f);
    bool twoLines = tfm.horizontalAdvance("Resource Allocation Graph") + tfm.horizontalAdvance(status) + 40 > W;
    p.setPen(theme::cyan);
    p.drawText(QRectF(12, 6, W - 24, 22), Qt::AlignLeft | Qt::AlignVCenter, "Resource Allocation Graph");
    p.setPen(showDead ? theme::red : (hide_ ? theme::dim : theme::green));
    p.drawText(QRectF(12, twoLines ? 26 : 6, W - 24, 22), (twoLines ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter,
               status);
    if (m_.n == 0) return;

    // ---- geometry ----
    const double top = twoLines ? 62 : 44, bottom = H - 40;
    const double appX = W * 0.16 + 10, resX = W - std::min(170.0, W * 0.34) / 2 - 12;
    const double r = std::min(26.0, (bottom - top) / (m_.n * 2.6));
    QPointF appPos[MAXAPPS], resPos[NRES];
    for (int i = 0; i < m_.n; ++i)
        appPos[i] = QPointF(appX, top + (bottom - top) * (i + 0.5) / m_.n);
    const double boxW = std::min(170.0, W * 0.34), boxH = std::min(58.0, (bottom - top) / 4.0);
    for (int j = 0; j < NRES; ++j)
        resPos[j] = QPointF(resX, top + (bottom - top) * (j + 0.5) / NRES);

    // ---- edges (normal first, cycle on top) ----
    QFont small = font();
    small.setPixelSize(12);
    small.setBold(true);
    for (int pass = 0; pass < 2; ++pass) {
        for (const RagEdge& e : m_.edges) {
            bool hot = e.hot && !hide_;
            if (hot != (pass == 1)) continue;
            QColor c = hot ? theme::red : (e.request ? theme::yellow : theme::green);
            if (hot) c = c.lighter(100 + (int)(40 * std::sin(pulse_ * 6.283)));
            QPointF a = appPos[e.app], b = resPos[e.res];
            // request edges leave from the upper half, allocation edges from the lower half
            double off = e.request ? -r * 0.45 : r * 0.45;
            QPointF pa(a.x() + r, a.y() + off);
            QPointF pb(b.x() - boxW / 2, b.y() + (e.request ? -boxH * 0.2 : boxH * 0.2));
            double bend = e.request ? -18 : 18;
            QPointF c1(pa.x() + (pb.x() - pa.x()) * 0.4, pa.y() + bend);
            QPointF c2(pa.x() + (pb.x() - pa.x()) * 0.6, pb.y() + bend);
            QPainterPath path;
            if (e.request) { path.moveTo(pa); path.cubicTo(c1, c2, pb); }
            else           { path.moveTo(pb); path.cubicTo(c2, c1, pa); }
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(c, hot ? 3.2 : 1.8, Qt::SolidLine, Qt::RoundCap));
            p.drawPath(path);
            QPointF tip = e.request ? pb : pa;
            QPointF before = path.pointAtPercent(0.94);
            arrowHead(p, tip, before, c, hot ? 13 : 10);
            // count label on the curve
            QPointF lp = path.pointAtPercent(e.request ? 0.62 : 0.38);
            QRectF lr(lp.x() - 11, lp.y() - 9, 22, 18);
            p.setPen(Qt::NoPen);
            p.setBrush(theme::panel2);
            p.drawRoundedRect(lr, 6, 6);
            p.setPen(c);
            p.setFont(small);
            p.drawText(lr, Qt::AlignCenter, QString::number(e.count));
        }
    }

    // ---- application nodes ----
    QFont nf = font();
    nf.setBold(true);
    for (int i = 0; i < m_.n; ++i) {
        bool dead = m_.dead[i] && !hide_;
        QColor fill = dead ? QColor("#4a1f24") : (m_.done[i] ? QColor("#1f2a3a") : QColor("#1c3140"));
        QColor ring = dead ? theme::red : (m_.done[i] ? theme::blue : theme::cyan);
        p.setPen(QPen(ring, dead ? 3 : 2));
        p.setBrush(fill);
        p.drawEllipse(appPos[i], r, r);
        p.setFont(nf);
        p.setPen(theme::text);
        p.drawText(QRectF(appPos[i].x() - r, appPos[i].y() - r, 2 * r, 2 * r), Qt::AlignCenter,
                   "P" + QString::number(i));
        p.setFont(small);
        p.setPen(dead ? theme::red : theme::dim);
        p.drawText(QRectF(appPos[i].x() - 70, appPos[i].y() + r + 1, 140, 16),
                   Qt::AlignHCenter | Qt::AlignTop, QString::fromStdString(m_.names[i]));
    }

    // ---- resource nodes: one dot per instance (filled = in use) ----
    for (int j = 0; j < NRES; ++j) {
        QRectF box(resPos[j].x() - boxW / 2, resPos[j].y() - boxH / 2, boxW, boxH);
        p.setPen(QPen(theme::magenta, 2));
        p.setBrush(QColor("#2b2238"));
        p.drawRoundedRect(box, 8, 8);
        p.setFont(nf);
        p.setPen(theme::magenta);
        p.drawText(box.adjusted(8, 3, -8, 0), Qt::AlignLeft | Qt::AlignTop, RES_NAMES[j]);
        p.setFont(small);
        p.setPen(theme::dim);
        p.drawText(box.adjusted(8, 4, -8, 0), Qt::AlignRight | Qt::AlignTop,
                   QString("%1/%2 free").arg(m_.available[j]).arg(m_.total[j]));
        int tot = m_.total[j], used = tot - m_.available[j];
        double dot = std::min(9.0, (boxW - 16) / std::max(1, tot) - 3);
        double startX = box.left() + 8;
        for (int k = 0; k < tot; ++k) {
            QPointF c(startX + k * (dot + 3) + dot / 2, box.bottom() - 10);
            p.setPen(QPen(theme::magenta, 1));
            p.setBrush(k < used ? theme::magenta : Qt::transparent);
            p.drawEllipse(c, dot / 2, dot / 2);
        }
    }

    // ---- legend ----
    p.setFont(small);
    double ly = H - 22;
    auto legend = [&](double x, const QColor& c, const QString& t) {
        p.setPen(QPen(c, 3));
        p.drawLine(QPointF(x, ly), QPointF(x + 22, ly));
        p.setPen(theme::dim);
        p.drawText(QPointF(x + 28, ly + 4), t);
    };
    // place the three legend entries one after another (fits narrow widgets)
    QFontMetricsF fm(small);
    double lx = 12;
    const QString items[3] = {"waits for", "holds", "circular wait"};
    const QColor cols[3] = {theme::yellow, theme::green, theme::red};
    for (int k = 0; k < 3; ++k) {
        legend(lx, cols[k], items[k]);
        lx += 28 + fm.horizontalAdvance(items[k]) + 22;
    }
}
