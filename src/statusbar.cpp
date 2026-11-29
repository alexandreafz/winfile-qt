#include "statusbar.h"

#include "theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QWindow>
#include <QStyle>

StatusBar::StatusBar(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("status"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMouseTracking(true);
    setFont(Theme::instance()->uiFont());
}

QSize StatusBar::sizeHint() const
{
    return QSize(400, fontMetrics().height() + 8);
}

void StatusBar::setTexts(const QString &left, const QString &middle, const QString &right)
{
    m_parts[0] = left;
    m_parts[1] = middle;
    m_parts[2] = right;
    m_simple.clear();
    update();
}

void StatusBar::setSimple(const QString &text)
{
    m_simple = text;
    update();
}

void StatusBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Sys::btnFace());
    p.setPen(Sys::btnText());
    const int top = 2, h = height() - 2;
    const int inch = logicalDpiX() > 0 ? 96 : 96;
    const int part0 = inch * 9 / 4 + inch * 7 / 8;          // 300
    const int part1 = part0 + inch * 5 / 2 + inch * 7 / 8;  // 624
    const int grip = height();
    auto panel = [&](int x0, int x1, const QString &t) {
        if (x1 <= x0)
            return;
        QRect r(x0, top, x1 - x0, h - top);
        Theme::drawSunken(p, r.adjusted(0, 0, -1, -1));
        p.setPen(Sys::btnText());
        p.drawText(r.adjusted(3, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft, t);
    };
    if (!m_simple.isEmpty()) {
        panel(0, width() - grip, m_simple);
    } else {
        panel(0, qMin(part0, width()) - 2, m_parts[0]);
        panel(part0, qMin(part1, width() - grip) - 2, m_parts[1]);
        panel(part1, width() - grip, m_parts[2]);
    }
    // alça de redimensionamento (diagonais claras/escuras do Win95)
    const int gx = width() - 1, gy = height() - 1;
    for (int k = 1; k < 12; k += 4) {
        p.setPen(Sys::btnHighlight());
        p.drawLine(gx - k, gy, gx, gy - k);
        p.setPen(Sys::btnShadow());
        p.drawLine(gx - k - 1, gy, gx, gy - k - 1);
        p.drawLine(gx - k - 2, gy, gx, gy - k - 2);
    }
}

void StatusBar::mousePressEvent(QMouseEvent *e)
{
    // a alça redimensiona a janela principal
    if (e->button() == Qt::LeftButton && e->pos().x() >= width() - height() && window()->windowHandle())
        window()->windowHandle()->startSystemResize(Qt::BottomEdge | Qt::RightEdge);
}

void StatusBar::mouseMoveEvent(QMouseEvent *e)
{
    setCursor(e->pos().x() >= width() - height() ? Qt::SizeFDiagCursor : Qt::ArrowCursor);
}
