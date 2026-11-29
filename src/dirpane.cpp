#include "dirpane.h"

#include "bitmaps.h"
#include "modicons.h"
#include "fileops.h"
#include "theme.h"

#include <QApplication>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>

DirPane::DirPane(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFrameStyle(QFrame::Box | QFrame::Plain);
    setLineWidth(1);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    QPalette p = palette();
    p.setColor(QPalette::WindowText, Sys::frame());
    setPalette(p);
    connect(Theme::instance(), &Theme::changed, this, [this] {
        QPalette pal = palette();
        pal.setColor(QPalette::WindowText, Sys::frame());
        setPalette(pal);
        computeLayout();
        viewport()->update();
    });
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, viewport(), qOverload<>(&QWidget::update));
    connect(verticalScrollBar(), &QScrollBar::valueChanged, viewport(), qOverload<>(&QWidget::update));
}

QString DirPane::displayName(const FileEntry &e) const
{
    if (e.isUp)
        return QString();
    return m_search ? e.path : e.name;
}

void DirPane::setEntries(const QVector<FileEntry> &entries, const QString &dir, const QString &error)
{
    // preserva seleção e posição quando é a mesma pasta (atualização)
    QStringList keep;
    QString caretName;
    const bool same = dir == m_dir;
    if (same) {
        keep = selectedPaths(true);
        caretName = this->caretName();
    }
    const int vpos = verticalScrollBar()->value();
    const int hpos = horizontalScrollBar()->value();

    m_entries = entries;
    m_dir = dir;
    m_error = error;
    m_sel = QVector<bool>(m_entries.size(), false);
    m_caret = 0;
    m_anchor = 0;
    if (same) {
        for (int i = 0; i < m_entries.size(); ++i) {
            if (keep.contains(m_entries[i].path))
                m_sel[i] = true;
            if (m_entries[i].name == caretName)
                m_caret = i;
        }
    } else if (!m_entries.isEmpty()) {
        // o primeiro item real fica selecionado, como no winfile
        m_sel[0] = true;
    }
    computeLayout();
    if (same) {
        verticalScrollBar()->setValue(vpos);
        horizontalScrollBar()->setValue(hpos);
    } else {
        verticalScrollBar()->setValue(0);
        horizontalScrollBar()->setValue(0);
    }
    viewport()->update();
    emit selectionChanged();
}

void DirPane::setViewFlags(int flags)
{
    m_view = flags;
    computeLayout();
    viewport()->update();
}

void DirPane::computeLayout()
{
    const Metrics &m = Theme::m();
    const QFontMetrics fm(m.font);
    m_nameWidth = 0;
    for (const FileEntry &e : m_entries)
        m_nameWidth = qMax(m_nameWidth, fm.horizontalAdvance(displayName(e)));

    m_tabs.clear();
    int i = m_nameWidth;
    if (m_view & VIEW_SIZE) {
        i += fm.horizontalAdvance(QStringLiteral("999.999.999.999")) + m.dxText;
        m_tabs << i;
    }
    if (m_view & VIEW_DATE) {
        i += fm.horizontalAdvance(QStringLiteral("30/12/9999")) + 2 * m.dxText;
        m_tabs << i;
    }
    if (m_view & VIEW_TIME) {
        // o original media "12:59:59 PM"; com 24 h a coluna ficaria colada na data
        i += fm.horizontalAdvance(QStringLiteral("12:59:59 PM")) + m.dxText;
        m_tabs << i;
    }
    if (m_view & VIEW_FLAGS) {
        i += fm.horizontalAdvance(QStringLiteral("rwxrwxrwx")) + m.dxText;
        m_tabs << i;
    }
    m_extent = i + dxFolder + 4 * dyBorderx2;
    m_colWidth = m_nameWidth + dxFolder + 4 * dyBorderx2 + m.dxText;
    updateScrollBars();
}

int DirPane::rowsPerColumn() const
{
    return qMax(1, viewport()->height() / Theme::m().dyFileName);
}

void DirPane::updateScrollBars()
{
    const int n = m_entries.size();
    if (multiColumn()) {
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        const int rows = rowsPerColumn();
        const int cols = (n + rows - 1) / rows;
        const int visibleCols = qMax(1, viewport()->width() / qMax(1, m_colWidth));
        horizontalScrollBar()->setRange(0, qMax(0, cols - visibleCols));
        horizontalScrollBar()->setPageStep(visibleCols);
        horizontalScrollBar()->setSingleStep(1);
        verticalScrollBar()->setRange(0, 0);
    } else {
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        const int rows = rowsPerColumn();
        verticalScrollBar()->setRange(0, qMax(0, n - rows));
        verticalScrollBar()->setPageStep(rows);
        verticalScrollBar()->setSingleStep(1);
        horizontalScrollBar()->setRange(0, qMax(0, m_extent - viewport()->width()));
        horizontalScrollBar()->setPageStep(viewport()->width());
        horizontalScrollBar()->setSingleStep(Theme::m().dxText);
    }
}

void DirPane::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    updateScrollBars();
}

QRect DirPane::itemRect(int i) const
{
    const int dy = Theme::m().dyFileName;
    if (multiColumn()) {
        const int rows = rowsPerColumn();
        const int col = i / rows - horizontalScrollBar()->value();
        return QRect(col * m_colWidth, (i % rows) * dy, m_colWidth, dy);
    }
    const int top = (i - verticalScrollBar()->value()) * dy;
    const int x = -horizontalScrollBar()->value();
    return QRect(x, top, qMax(viewport()->width() + horizontalScrollBar()->value(), m_extent), dy);
}

int DirPane::indexAt(const QPoint &pos) const
{
    const int dy = Theme::m().dyFileName;
    int i;
    if (multiColumn()) {
        const int rows = rowsPerColumn();
        if (pos.y() >= rows * dy || m_colWidth <= 0)
            return -1;
        const int col = pos.x() / m_colWidth + horizontalScrollBar()->value();
        i = col * rows + pos.y() / dy;
    } else {
        i = verticalScrollBar()->value() + pos.y() / dy;
    }
    if (pos.y() < 0 || i < 0 || i >= m_entries.size())
        return -1;
    return i;
}

void DirPane::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    const Metrics &m = Theme::m();
    p.fillRect(viewport()->rect(), Sys::window());
    p.setFont(m.font);
    const QFontMetrics fm(m.font);
    const int dy = m.dyFileName;

    if (!m_error.isEmpty()) {
        p.setPen(Sys::windowText());
        p.drawText(0, fm.ascent(), m_error);
        return;
    }

    const bool focus = hasFocus();
    const QRect vr = viewport()->rect();
    for (int i = 0; i < m_entries.size(); ++i) {
        const QRect rc = itemRect(i);
        if (!rc.intersects(vr)) {
            if (!multiColumn() && rc.top() > vr.bottom())
                break;
            continue;
        }
        const FileEntry &e = m_entries[i];
        const bool sel = m_sel[i];
        if (sel && focus) {
            p.fillRect(rc, Sys::highlight());
            p.setPen(Sys::highlightText());
        } else {
            p.setPen(Sys::windowText());
        }
        int x = rc.left() + 1;
        const int y = rc.top() + dy / 2;
        if (ModernIcons::enabled())
            p.drawPixmap(x + dyBorder, y - dyFolder / 2, ModernIcons::forEntry(e, devicePixelRatioF()));
        else
            p.drawPixmap(x + dyBorder, y - dyFolder / 2, Bitmaps::file(e.bitmap, sel && focus));
        x += dxFolder + dyBorderx2 + dyBorder;
        const int ty = y - m.dyText / 2 + fm.ascent();
        p.drawText(x, ty, displayName(e));

        if (!multiColumn() && !e.isUp) {
            QStringList fields;
            if (m_view & VIEW_SIZE) {
                if (e.isDir)
                    fields << (e.isLink ? QStringLiteral("<SYMLINKD>") : QStringLiteral("<DIR>"));
                else if (e.isLink)
                    fields << QStringLiteral("<SYMLINK>");
                else
                    fields << FsUtil::groupDigits(e.size);
            }
            if (m_view & VIEW_DATE)
                fields << FsUtil::dateText(e.mtime);
            if (m_view & VIEW_TIME)
                fields << FsUtil::timeText(e.mtime);
            if (m_view & VIEW_FLAGS)
                fields << FsUtil::attrText(e);
            for (int k = 0; k < fields.size() && k < m_tabs.size(); ++k) {
                const int right = x + m_tabs[k];
                p.drawText(right - fm.horizontalAdvance(fields[k]), ty, fields[k]);
            }
        }

        if (sel && !focus) {
            QRect fr = rc;
            if (!multiColumn())
                fr.setRight(qMax(rc.right(), rc.left() + m_extent) - dyBorder);
            fr.setLeft(fr.left() + dyBorder);
            if (i > 0 && m_sel[i - 1] && !multiColumn())
                fr.setTop(fr.top() - dyBorder);
            p.setPen(Sys::highlight());
            p.setBrush(Qt::NoBrush);
            p.drawRect(fr.adjusted(0, 0, -1, -1));
        }
        if (i == m_caret && focus)
            Theme::drawFocusRect(p, rc);
        if (i == m_dropIndex) {
            p.setPen(Sys::windowText());
            p.setBrush(Qt::NoBrush);
            QRect dr = rc;
            dr.setWidth(dxFolder + fm.horizontalAdvance(displayName(e)) + 8);
            p.drawRect(dr.adjusted(0, 0, -1, -1));
        }
    }
}

QStringList DirPane::selectedPaths(bool includeUp) const
{
    QStringList out;
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_sel.value(i) && (includeUp || !m_entries[i].isUp))
            out << m_entries[i].path;
    return out;
}

int DirPane::selectedCount() const
{
    int n = 0;
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_sel.value(i) && !m_entries[i].isUp)
            ++n;
    return n;
}

qint64 DirPane::selectedSize() const
{
    qint64 s = 0;
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_sel.value(i) && !m_entries[i].isUp && !m_entries[i].isDir)
            s += m_entries[i].size;
    return s;
}

const FileEntry *DirPane::caretEntry() const
{
    return m_caret >= 0 && m_caret < m_entries.size() ? &m_entries[m_caret] : nullptr;
}

QString DirPane::caretName() const
{
    const FileEntry *e = caretEntry();
    return e ? e->name : QString();
}

void DirPane::selectAll(bool on)
{
    for (int i = 0; i < m_sel.size(); ++i)
        m_sel[i] = on && !m_entries[i].isUp;
    viewport()->update();
    emit selectionChanged();
}

void DirPane::selectPattern(const QString &pattern, bool on)
{
    int first = -1;
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].isUp)
            continue;
        if (FsUtil::matchesPattern(m_entries[i].name, pattern)) {
            m_sel[i] = on;
            if (first < 0)
                first = i;
        }
    }
    if (first >= 0) {
        m_caret = first;
        ensureVisible(first);
    }
    viewport()->update();
    emit selectionChanged();
}

void DirPane::selectByName(const QString &name)
{
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].name == name) {
            m_sel.fill(false);
            m_sel[i] = true;
            m_caret = m_anchor = i;
            ensureVisible(i);
            viewport()->update();
            emit selectionChanged();
            return;
        }
}

void DirPane::ensureVisible(int i)
{
    if (i < 0)
        return;
    if (multiColumn()) {
        const int rows = rowsPerColumn();
        const int col = i / rows;
        const int visibleCols = qMax(1, viewport()->width() / qMax(1, m_colWidth));
        if (col < horizontalScrollBar()->value())
            horizontalScrollBar()->setValue(col);
        else if (col >= horizontalScrollBar()->value() + visibleCols)
            horizontalScrollBar()->setValue(col - visibleCols + 1);
    } else {
        const int rows = rowsPerColumn();
        if (i < verticalScrollBar()->value())
            verticalScrollBar()->setValue(i);
        else if (i >= verticalScrollBar()->value() + rows)
            verticalScrollBar()->setValue(i - rows + 1);
    }
}

void DirPane::moveCaret(int i, Qt::KeyboardModifiers mods)
{
    if (m_entries.isEmpty())
        return;
    i = qBound(0, i, int(m_entries.size()) - 1);
    m_caret = i;
    if (mods & Qt::ShiftModifier) {
        if (!(mods & Qt::ControlModifier))
            m_sel.fill(false);
        const int a = qMin(m_anchor, i), b = qMax(m_anchor, i);
        for (int k = a; k <= b; ++k)
            m_sel[k] = true;
    } else if (!(mods & Qt::ControlModifier)) {
        m_sel.fill(false);
        m_sel[i] = true;
        m_anchor = i;
    }
    ensureVisible(i);
    viewport()->update();
    emit selectionChanged();
}

void DirPane::mousePressEvent(QMouseEvent *e)
{
    setFocus(Qt::MouseFocusReason);
    emit focusChanged();  // marca este painel como o ativo mesmo se o foco não chegar
    const int i = indexAt(e->pos());
    m_pressIndex = i;
    m_pressPos = e->pos();
    m_pressSelected = false;
    if (i < 0) {
        return;
    }
    const auto mods = e->modifiers();
    if (e->button() == Qt::RightButton) {
        if (!m_sel[i]) {
            m_sel.fill(false);
            m_sel[i] = true;
            m_anchor = i;
        }
        m_caret = i;
        viewport()->update();
        emit selectionChanged();
        return;
    }
    if (mods & Qt::ControlModifier && !(mods & Qt::ShiftModifier)) {
        m_sel[i] = !m_sel[i];
        m_caret = m_anchor = i;
    } else if (mods & Qt::ShiftModifier) {
        moveCaret(i, mods);
        return;
    } else if (m_sel[i]) {
        // pode ser o início de um arrasto de vários itens
        m_pressSelected = true;
        m_caret = i;
    } else {
        m_sel.fill(false);
        m_sel[i] = true;
        m_caret = m_anchor = i;
    }
    viewport()->update();
    emit selectionChanged();
}

void DirPane::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton) || m_pressIndex < 0)
        return;
    if ((e->pos() - m_pressPos).manhattanLength() < QApplication::startDragDistance())
        return;
    const QStringList paths = selectedPaths(false);
    m_pressIndex = -1;
    m_pressSelected = false;
    if (!paths.isEmpty())
        FileOps::startDrag(this, paths);
}

void DirPane::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_pressSelected && m_pressIndex >= 0 && e->button() == Qt::LeftButton) {
        m_sel.fill(false);
        m_sel[m_pressIndex] = true;
        m_anchor = m_pressIndex;
        viewport()->update();
        emit selectionChanged();
    }
    m_pressSelected = false;
    m_pressIndex = -1;
}

void DirPane::mouseDoubleClickEvent(QMouseEvent *e)
{
    const int i = indexAt(e->pos());
    if (i >= 0 && e->button() == Qt::LeftButton)
        emit activated(i);
}

void DirPane::keyPressEvent(QKeyEvent *e)
{
    const auto mods = e->modifiers();
    const int rows = rowsPerColumn();
    const int n = m_entries.size();
    switch (e->key()) {
    case Qt::Key_Up: moveCaret(m_caret - 1, mods); return;
    case Qt::Key_Down: moveCaret(m_caret + 1, mods); return;
    case Qt::Key_Left:
        if (multiColumn()) moveCaret(m_caret - rows, mods);
        else horizontalScrollBar()->triggerAction(QAbstractSlider::SliderSingleStepSub);
        return;
    case Qt::Key_Right:
        if (multiColumn()) moveCaret(qMin(m_caret + rows, n - 1), mods);
        else horizontalScrollBar()->triggerAction(QAbstractSlider::SliderSingleStepAdd);
        return;
    case Qt::Key_PageUp: moveCaret(m_caret - (multiColumn() ? rows * qMax(1, viewport()->width() / qMax(1, m_colWidth)) : rows - 1), mods); return;
    case Qt::Key_PageDown: moveCaret(m_caret + (multiColumn() ? rows * qMax(1, viewport()->width() / qMax(1, m_colWidth)) : rows - 1), mods); return;
    case Qt::Key_Home: moveCaret(0, mods); return;
    case Qt::Key_End: moveCaret(n - 1, mods); return;
    case Qt::Key_Space:
        if (m_caret >= 0 && m_caret < n) {
            if (mods & Qt::ControlModifier || mods == Qt::NoModifier) {
                m_sel[m_caret] = !m_sel[m_caret];
                m_anchor = m_caret;
                viewport()->update();
                emit selectionChanged();
            }
        }
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (!(mods & Qt::AltModifier) && m_caret >= 0 && m_caret < n) {
            emit activated(m_caret);
            return;
        }
        break;
    case Qt::Key_Backspace:
        emit goUp();
        return;
    case Qt::Key_Slash:
        if (mods & Qt::ControlModifier) { selectAll(true); return; }
        break;
    case Qt::Key_Backslash:
        if (mods & Qt::ControlModifier) { selectAll(false); return; }
        break;
    default:
        break;
    }
    const QString t = e->text();
    if (!t.isEmpty() && t[0].isPrint() && !(mods & (Qt::ControlModifier | Qt::AltModifier)) && n) {
        const QChar c = t[0].toLower();
        for (int k = 1; k <= n; ++k) {
            const int i = (m_caret + k) % n;
            if (!m_entries[i].name.isEmpty() && !m_entries[i].isUp && m_entries[i].name[0].toLower() == c) {
                moveCaret(i, Qt::NoModifier);
                break;
            }
        }
        return;
    }
    QAbstractScrollArea::keyPressEvent(e);
}

void DirPane::focusInEvent(QFocusEvent *e)
{
    QAbstractScrollArea::focusInEvent(e);
    viewport()->update();
    emit focusChanged();
}

void DirPane::focusOutEvent(QFocusEvent *e)
{
    QAbstractScrollArea::focusOutEvent(e);
    viewport()->update();
}

void DirPane::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void DirPane::dragMoveEvent(QDragMoveEvent *e)
{
    const int i = indexAt(e->position().toPoint());
    const int target = (i >= 0 && m_entries[i].isDir && !m_sel[i]) ? i : -1;
    if (target != m_dropIndex) {
        m_dropIndex = target;
        viewport()->update();
    }
    if (m_search && target < 0) {
        e->ignore();
        return;
    }
    FileOps::acceptDrag(e, target >= 0 ? m_entries[target].path : m_dir);
}

void DirPane::dragLeaveEvent(QDragLeaveEvent *)
{
    m_dropIndex = -1;
    viewport()->update();
}

void DirPane::dropEvent(QDropEvent *e)
{
    const int target = m_dropIndex;
    m_dropIndex = -1;
    viewport()->update();
    const QString dest = target >= 0 ? m_entries[target].path : m_dir;
    const QStringList paths = FileOps::pathsFromMime(e->mimeData());
    const Qt::DropAction act = FileOps::dropActionFor(e, paths, dest);
    e->setDropAction(act);
    e->accept();
    emit dropRequested(paths, dest, act);
}

void DirPane::contextMenuEvent(QContextMenuEvent *e)
{
    emit contextMenuRequested(e->globalPos());
}
