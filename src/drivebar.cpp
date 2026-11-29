#include "drivebar.h"

#include "bitmaps.h"
#include "drives.h"
#include "fileops.h"
#include "theme.h"

#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>

DriveBar::DriveBar(QWidget *parent) : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(Drives::instance(), &Drives::changed, this, [this] {
        updateGeometry();
        update();
    });
    connect(Theme::instance(), &Theme::changed, this, [this] {
        updateGeometry();
        update();
    });
}

int DriveBar::cellWidth(int i) const
{
    // dxDrive = dxDriveBitmap + largura do rótulo + 4*dyBorderx2 (wfinit.c)
    const QFontMetrics fm(Theme::m().font);
    const QString &label = Drives::instance()->list()[i].label;
    return dxDriveBitmap + dyBorder * 6 + fm.horizontalAdvance(label) + 4 * dyBorderx2 + fm.averageCharWidth();
}

QVector<QRect> DriveBar::layoutRects(int width) const
{
    QVector<QRect> out;
    const int dy = Theme::m().dyDrive;
    int x = 0, y = dyBorder;
    const int n = Drives::instance()->list().size();
    for (int i = 0; i < n; ++i) {
        const int w = cellWidth(i);
        if (x > 0 && x + w > width) {
            x = 0;
            y += dy;
        }
        out.append(QRect(x, y, w, dy));
        x += w;
    }
    return out;
}

int DriveBar::heightForWidth(int w) const
{
    const QVector<QRect> r = layoutRects(w);
    const int rows = r.isEmpty() ? 1 : (r.last().bottom() + 1 - dyBorder) / Theme::m().dyDrive;
    return Theme::m().dyDrive * qMax(1, rows) + 2 * dyBorder;
}

QSize DriveBar::sizeHint() const
{
    return QSize(400, heightForWidth(width() > 0 ? width() : 400));
}

void DriveBar::setCurrent(int index)
{
    m_current = index;
    m_focus = index;
    update();
}

void DriveBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Sys::btnFace());
    // borda (WS_BORDER) — as laterais ficam fora da área visível, como no original
    p.fillRect(0, 0, width(), dyBorder, Sys::frame());
    p.fillRect(0, height() - dyBorder, width(), dyBorder, Sys::frame());

    const Metrics &m = Theme::m();
    p.setFont(m.font);
    const QFontMetrics fm(m.font);
    const auto &list = Drives::instance()->list();
    const QVector<QRect> rects = layoutRects(width());
    const bool focus = hasFocus();
    for (int i = 0; i < rects.size(); ++i) {
        QRect rc = rects[i];
        QColor text = Sys::btnText();
        if (i == m_current) {
            if (focus && i == m_focus) {
                text = Sys::highlightText();
                p.fillRect(rc, Sys::highlight());
            } else {
                p.setPen(Sys::highlight());
                p.setBrush(Qt::NoBrush);
                p.drawRect(rc.adjusted(dyBorder, dyBorder, -1 - dyBorder, -1 - dyBorder));
            }
        }
        if (focus && i == m_focus)
            Theme::drawFocusRect(p, rc);
        if (i == m_drop) {
            p.setPen(Sys::windowText());
            p.setBrush(Qt::NoBrush);
            p.drawRect(rc.adjusted(dyBorder, dyBorder, -1 - dyBorder, -1 - dyBorder));
        }
        p.setPen(text);
        p.drawText(rc.x() + dxDriveBitmap + dyBorder * 6 + 2, rc.y() + (m.dyDrive - m.dyText) / 2 + fm.ascent(), list[i].label);
        p.drawPixmap(rc.x() + 4 * dyBorder, rc.y() + (m.dyDrive - dyDriveBitmap) / 2, Bitmaps::drive(list[i].kind));
    }
}

int DriveBar::driveAt(const QPoint &pt) const
{
    const QVector<QRect> rects = layoutRects(width());
    for (int i = 0; i < rects.size(); ++i)
        if (rects[i].contains(pt))
            return i;
    return -1;
}

void DriveBar::mousePressEvent(QMouseEvent *e)
{
    const int i = driveAt(e->pos());
    if (i < 0 || e->button() != Qt::LeftButton)
        return;
    m_focus = i;
    update();
    emit driveActivated(i);
}

void DriveBar::mouseDoubleClickEvent(QMouseEvent *e)
{
    const int i = driveAt(e->pos());
    if (i >= 0)
        emit driveOpenNew(i);
}

void DriveBar::keyPressEvent(QKeyEvent *e)
{
    const int n = Drives::instance()->list().size();
    switch (e->key()) {
    case Qt::Key_Left:
    case Qt::Key_Up:
        m_focus = (m_focus - 1 + n) % n;
        update();
        return;
    case Qt::Key_Right:
    case Qt::Key_Down:
        m_focus = (m_focus + 1) % n;
        update();
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        emit driveActivated(m_focus);
        return;
    default:
        break;
    }
    // letra: primeira unidade com aquele rótulo
    const QString t = e->text();
    if (!t.isEmpty() && t[0].isPrint()) {
        const auto &list = Drives::instance()->list();
        for (int k = 1; k <= n; ++k) {
            const int i = (m_focus + k) % n;
            if (list[i].label.startsWith(t, Qt::CaseInsensitive)) {
                m_focus = i;
                update();
                emit driveActivated(i);
                return;
            }
        }
    }
    QWidget::keyPressEvent(e);
}

void DriveBar::focusInEvent(QFocusEvent *)
{
    m_focus = m_current;
    update();
}

void DriveBar::focusOutEvent(QFocusEvent *)
{
    update();
}

void DriveBar::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void DriveBar::dragMoveEvent(QDragMoveEvent *e)
{
    const int i = driveAt(e->position().toPoint());
    if (i != m_drop) {
        m_drop = i;
        update();
    }
    if (i < 0) {
        e->ignore();
        return;
    }
    FileOps::acceptDrag(e, Drives::instance()->list()[i].root);
}

void DriveBar::dragLeaveEvent(QDragLeaveEvent *)
{
    m_drop = -1;
    update();
}

void DriveBar::dropEvent(QDropEvent *e)
{
    const int i = m_drop;
    m_drop = -1;
    update();
    if (i < 0)
        return;
    const QString target = Drives::instance()->list()[i].root;
    const QStringList paths = FileOps::pathsFromMime(e->mimeData());
    const Qt::DropAction act = FileOps::dropActionFor(e, paths, target);
    e->setDropAction(act);
    e->accept();
    emit dropRequested(paths, target, act);
}
