#include "treepane.h"

#include "bitmaps.h"
#include "fileops.h"
#include "fsutil.h"
#include "theme.h"

#include <QApplication>
#include <QCollator>
#include <QDir>
#include <QDirIterator>
#include <QDrag>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>

#include <functional>

static QCollator &treeCollator()
{
    static QCollator c = [] {
        QCollator x(QLocale(QLocale::Portuguese, QLocale::Brazil));
        x.setCaseSensitivity(Qt::CaseInsensitive);
        return x;
    }();
    return c;
}

TreePane::TreePane(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFrameStyle(QFrame::Box | QFrame::Plain);
    setLineWidth(1);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    QPalette p = palette();
    p.setColor(QPalette::WindowText, Sys::frame());  // borda preta (WS_BORDER)
    setPalette(p);
    viewport()->setAutoFillBackground(false);
    m_selTimer.setSingleShot(true);
    m_selTimer.setInterval(200);
    connect(&m_selTimer, &QTimer::timeout, this, [this] { emit dirSelected(currentPath()); });
    connect(Theme::instance(), &Theme::changed, this, [this] {
        QPalette pal = palette();
        pal.setColor(QPalette::WindowText, Sys::frame());
        setPalette(pal);
        updateScrollBars();
        viewport()->update();
    });
}

void TreePane::setRoot(const QString &root, const QString &select)
{
    // os nós antigos vão ser apagados: nada pode mais apontar para eles
    m_rows.clear();
    m_cur = 0;
    m_curPath.clear();
    m_root = std::make_unique<TNode>();
    m_root->path = root;
    m_root->name = root;
    m_root->level = 0;
    m_root->last = true;
    expand(m_root.get(), false);
    rebuildRows();
    m_cur = 0;
    if (!select.isEmpty() && select != root)
        selectPath(select, false);
    else
        setCurrent(0, false);
    updateScrollBars();
    viewport()->update();
}

QString TreePane::root() const { return m_root ? m_root->path : QString(); }

QString TreePane::currentPath() const
{
    if (m_cur >= 0 && m_cur < int(m_rows.size()))
        return m_rows[m_cur]->path;
    return root();
}

void TreePane::scan(TNode *n)
{
    QDir::Filters f = QDir::Dirs | QDir::NoDotAndDotDot | QDir::System;
    if (m_hidden)
        f |= QDir::Hidden;
    QDir d(n->path);
    QFileInfoList list = d.entryInfoList(f, QDir::NoSort);
    std::sort(list.begin(), list.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return treeCollator().compare(a.fileName(), b.fileName()) < 0;
    });

    std::vector<std::unique_ptr<TNode>> old;
    old.swap(n->kids);
    for (const QFileInfo &fi : list) {
        if (!m_links && fi.isSymLink())
            continue;
        std::unique_ptr<TNode> k;
        for (auto &o : old)
            if (o && o->name == fi.fileName()) {
                k = std::move(o);
                break;
            }
        if (!k) {
            k = std::make_unique<TNode>();
            k->name = fi.fileName();
            k->path = FsUtil::joinPath(n->path, k->name);
        }
        k->parent = n;
        k->level = n->level + 1;
        k->link = fi.isSymLink();
        k->last = false;
        n->kids.push_back(std::move(k));
    }
    if (!n->kids.empty())
        n->kids.back()->last = true;
    n->scanned = true;
    n->hasKids = !n->kids.empty();
    n->kidsKnown = true;
    if (m_pluses)
        for (auto &k : n->kids)
            if (!k->scanned)
                computeHasKids(k.get());
}

void TreePane::computeHasKids(TNode *n)
{
    QDir::Filters f = QDir::Dirs | QDir::NoDotAndDotDot | QDir::System;
    if (m_hidden)
        f |= QDir::Hidden;
    QDirIterator it(n->path, f);
    n->hasKids = it.hasNext();
    n->kidsKnown = true;
}

void TreePane::expand(TNode *n, bool recurse)
{
    if (!n->scanned)
        scan(n);
    n->expanded = !n->kids.empty() || n == m_root.get();
    // não desce em links nem em outros sistemas de arquivos (/proc, /sys, montagens)
    if (recurse)
        for (auto &k : n->kids)
            if (!k->link && FileOps::sameDevice(k->path, n->path))
                expand(k.get(), true);
}

void TreePane::collapse(TNode *n)
{
    n->expanded = false;
}

void TreePane::rebuildRows()
{
    // não ler m_rows aqui: depois de scan() eles podem apontar para nós já apagados
    const QString cur = m_curPath;
    m_rows.clear();
    if (!m_root)
        return;
    std::function<void(TNode *)> add = [&](TNode *n) {
        m_rows.push_back(n);
        if (n->expanded)
            for (auto &k : n->kids)
                add(k.get());
    };
    add(m_root.get());
    m_cur = 0;
    if (!cur.isEmpty()) {
        // se o atual sumiu (ramo fechado), sobe para o ancestral visível
        QString p = cur;
        for (;;) {
            for (int i = 0; i < int(m_rows.size()); ++i)
                if (m_rows[i]->path == p) {
                    m_cur = i;
                    m_curPath = p;
                    return;
                }
            if (p == root() || p == QLatin1String("/"))
                break;
            p = FsUtil::parentOf(p);
        }
    }
    if (!m_rows.empty())
        m_curPath = m_rows[m_cur]->path;
}

int TreePane::textWidth(const TNode *n) const
{
    return QFontMetrics(Theme::m().font).horizontalAdvance(n->name);
}

QRect TreePane::itemRect(int row) const
{
    const Metrics &m = Theme::m();
    const TNode *n = m_rows[row];
    const int left = n->level * m.dxText * 2 - horizontalScrollBar()->value();
    const int top = (row - verticalScrollBar()->value()) * m.dyFileName;
    const int w = dxFolder + textWidth(n) + dyBorder + 4 * dyBorderx2;
    return QRect(left, top, w, m.dyFileName);
}

void TreePane::updateScrollBars()
{
    const Metrics &m = Theme::m();
    const int visible = qMax(1, viewport()->height() / m.dyFileName);
    verticalScrollBar()->setRange(0, qMax(0, int(m_rows.size()) - visible));
    verticalScrollBar()->setPageStep(visible);
    verticalScrollBar()->setSingleStep(1);
    int extent = 0;
    for (const TNode *n : m_rows)
        extent = qMax(extent, 2 * n->level * m.dxText + dxFolder + textWidth(n) + 3 * dyBorderx2 + m.dxText);
    horizontalScrollBar()->setRange(0, qMax(0, extent - viewport()->width()));
    horizontalScrollBar()->setPageStep(viewport()->width());
    horizontalScrollBar()->setSingleStep(m.dxText);
}

void TreePane::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    updateScrollBars();
}

void TreePane::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    const Metrics &m = Theme::m();
    p.fillRect(viewport()->rect(), Sys::window());
    p.setFont(m.font);
    const bool focus = hasFocus();
    const int first = verticalScrollBar()->value();
    const int hx = horizontalScrollBar()->value();
    const int dy = m.dyFileName;
    const QFontMetrics fm(m.font);

    for (int row = first; row < int(m_rows.size()); ++row) {
        const int top = (row - first) * dy;
        if (top > viewport()->height())
            break;
        const TNode *n = m_rows[row];
        const int x = n->level * m.dxText * 2 - m.dxText + dyBorderx2 - hx;
        const int y = top + dy / 2;

        // linhas da árvore (COLOR_GRAYTEXT)
        if (n->parent) {
            p.fillRect(x, y, m.dyText, dyBorder, Sys::grayText());
            p.fillRect(x, top, dyBorder, dy / 2, Sys::grayText());
            if (!n->last)
                p.fillRect(x, y + dyBorder, dyBorder, dy - dy / 2, Sys::grayText());
            int lvl = n->level;
            for (const TNode *a = n->parent; a; a = a->parent) {
                --lvl;
                if (!a->last && a->parent)
                    p.fillRect(lvl * m.dxText * 2 - m.dxText + dyBorderx2 - hx, top, dyBorder, dy, Sys::grayText());
            }
        }

        const bool selected = row == m_cur;
        QRect rc = itemRect(row);
        if (selected && focus) {
            p.fillRect(rc, Sys::highlight());
            p.setPen(Sys::highlightText());
        } else {
            p.setPen(Sys::windowText());
        }
        p.drawText(x + m.dxText + dxFolder + 2 * dyBorderx2, y - m.dyText / 2 + fm.ascent(), n->name);

        int bmp;
        if (!m_pluses || !n->hasKids || n == m_root.get()) {
            if (selected)
                bmp = n->link ? BM_IND_OPENREPARSE : BM_IND_OPEN;
            else
                bmp = n->link ? BM_IND_CLOSEREPARSE : BM_IND_CLOSE;
        } else if (n->expanded) {
            bmp = selected ? BM_IND_OPENMINUS : BM_IND_CLOSEMINUS;
        } else {
            bmp = selected ? BM_IND_OPENPLUS : BM_IND_CLOSEPLUS;
        }
        p.drawPixmap(x + m.dxText + dyBorder, y - dyFolder / 2, Bitmaps::file(bmp, selected && focus));

        if (selected && !focus) {
            p.setPen(Sys::highlight());
            p.setBrush(Qt::NoBrush);
            p.drawRect(rc.adjusted(0, 0, -1, -1));
        }
        if (selected && focus)
            Theme::drawFocusRect(p, rc);
        if (row == m_dropRow) {
            p.setPen(Sys::windowText());
            p.setBrush(Qt::NoBrush);
            p.drawRect(rc.adjusted(dyBorder, dyBorder, -1 - dyBorder, -1 - dyBorder));
        }
    }
}

int TreePane::rowAt(const QPoint &pos) const
{
    const int row = verticalScrollBar()->value() + pos.y() / Theme::m().dyFileName;
    if (pos.y() < 0 || row < 0 || row >= int(m_rows.size()))
        return -1;
    return row;
}

void TreePane::ensureVisible(int row)
{
    const int visible = qMax(1, viewport()->height() / Theme::m().dyFileName);
    if (row < verticalScrollBar()->value())
        verticalScrollBar()->setValue(row);
    else if (row >= verticalScrollBar()->value() + visible)
        verticalScrollBar()->setValue(row - visible + 1);
}

void TreePane::setCurrent(int row, bool delayed)
{
    if (m_rows.empty())
        return;
    row = qBound(0, row, int(m_rows.size()) - 1);
    const bool changed = row != m_cur;
    m_cur = row;
    m_curPath = m_rows[row]->path;
    ensureVisible(row);
    viewport()->update();
    if (!changed)
        return;
    if (delayed)
        m_selTimer.start();
    else {
        m_selTimer.stop();
        emit dirSelected(currentPath());
    }
}

TNode *TreePane::findNode(const QString &path, bool expandAlong)
{
    if (!m_root)
        return nullptr;
    const QString r = m_root->path;
    if (path == r)
        return m_root.get();
    QString rel;
    if (r == QLatin1String("/"))
        rel = path.mid(1);
    else if (path.startsWith(r + QLatin1Char('/')))
        rel = path.mid(r.size() + 1);
    else
        return nullptr;
    TNode *n = m_root.get();
    for (const QString &part : rel.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (!n->scanned)
            scan(n);
        TNode *next = nullptr;
        for (auto &k : n->kids)
            if (k->name == part) {
                next = k.get();
                break;
            }
        if (!next)
            return n;  // o mais próximo que existe
        if (expandAlong)
            n->expanded = true;
        n = next;
    }
    return n;
}

bool TreePane::selectPath(const QString &path, bool emitSignal)
{
    TNode *n = findNode(path, true);
    if (!n)
        return false;
    rebuildRows();
    for (int i = 0; i < int(m_rows.size()); ++i)
        if (m_rows[i] == n) {
            const bool was = m_cur == i;
            m_cur = i;
            m_curPath = n->path;
            ensureVisible(i);
            updateScrollBars();
            viewport()->update();
            if (emitSignal && !was)
                emit dirSelected(currentPath());
            return n->path == path;
        }
    return false;
}

void TreePane::refresh()
{
    if (!m_root)
        return;
    std::function<void(TNode *)> re = [&](TNode *n) {
        if (n->scanned) {
            if (!QFileInfo(n->path).isDir())
                return;
            scan(n);
            for (auto &k : n->kids)
                re(k.get());
        }
    };
    re(m_root.get());
    rebuildRows();
    updateScrollBars();
    viewport()->update();
}

void TreePane::refreshPath(const QString &dir)
{
    TNode *n = findNode(dir, false);
    if (!n || n->path != dir || !n->scanned)
        return;
    scan(n);
    if (n->kids.empty() && n != m_root.get())
        n->expanded = false;
    rebuildRows();
    updateScrollBars();
    viewport()->update();
}

QStringList TreePane::expandedPaths() const
{
    QStringList out;
    for (const TNode *n : m_rows)
        if (n->expanded)
            out << n->path;
    return out;
}

void TreePane::restoreExpanded(const QStringList &paths)
{
    for (const QString &p : paths)
        if (TNode *n = findNode(p, true))
            if (n->path == p)
                expand(n, false);
    rebuildRows();
    updateScrollBars();
    viewport()->update();
}

void TreePane::expandOne()
{
    if (m_rows.empty()) return;
    expand(m_rows[m_cur], false);
    rebuildRows();
    updateScrollBars();
    viewport()->update();
}

void TreePane::expandBranch()
{
    if (m_rows.empty()) return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    expand(m_rows[m_cur], true);
    QApplication::restoreOverrideCursor();
    rebuildRows();
    updateScrollBars();
    viewport()->update();
}

void TreePane::expandAll()
{
    if (!m_root) return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    expand(m_root.get(), true);
    QApplication::restoreOverrideCursor();
    rebuildRows();
    updateScrollBars();
    viewport()->update();
}

void TreePane::collapseBranch()
{
    if (m_rows.empty()) return;
    TNode *n = m_rows[m_cur];
    if (n == m_root.get()) {
        for (auto &k : n->kids)
            k->expanded = false;
    } else {
        collapse(n);
    }
    rebuildRows();
    updateScrollBars();
    viewport()->update();
}

void TreePane::setShowPluses(bool on)
{
    m_pluses = on;
    if (on && m_root) {
        std::function<void(TNode *)> f = [&](TNode *n) {
            for (auto &k : n->kids) {
                if (!k->scanned && !k->kidsKnown)
                    computeHasKids(k.get());
                if (k->scanned)
                    f(k.get());
            }
        };
        f(m_root.get());
    }
    viewport()->update();
}

void TreePane::setShowHidden(bool on)
{
    if (m_hidden == on) return;
    m_hidden = on;
    refresh();
}

void TreePane::setShowLinks(bool on)
{
    if (m_links == on) return;
    m_links = on;
    refresh();
}

void TreePane::mousePressEvent(QMouseEvent *e)
{
    setFocus(Qt::MouseFocusReason);
    emit focusChanged();  // marca este painel como o ativo mesmo se o foco não chegar
    const int row = rowAt(e->pos());
    if (row >= 0 && e->button() != Qt::MiddleButton) {
        setCurrent(row, false);
        m_pressed = e->button() == Qt::LeftButton;
        m_pressPos = e->pos();
    }
}

void TreePane::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_pressed || (e->pos() - m_pressPos).manhattanLength() < QApplication::startDragDistance())
        return;
    m_pressed = false;
    if (m_cur <= 0 && m_rows.size() && m_rows[m_cur] == m_root.get())
        return;  // não arrasta a raiz
    FileOps::startDrag(this, {currentPath()});
}

void TreePane::mouseReleaseEvent(QMouseEvent *)
{
    m_pressed = false;
}

void TreePane::mouseDoubleClickEvent(QMouseEvent *e)
{
    const int row = rowAt(e->pos());
    if (row < 0)
        return;
    TNode *n = m_rows[row];
    if (n->expanded && n != m_root.get())
        collapse(n);
    else
        expand(n, false);
    rebuildRows();
    updateScrollBars();
    viewport()->update();
}

void TreePane::keyPressEvent(QKeyEvent *e)
{
    const int visible = qMax(1, viewport()->height() / Theme::m().dyFileName);
    const bool ctrl = e->modifiers() & Qt::ControlModifier;
    switch (e->key()) {
    case Qt::Key_Up: setCurrent(m_cur - 1, true); return;
    case Qt::Key_Down: setCurrent(m_cur + 1, true); return;
    case Qt::Key_PageUp: setCurrent(m_cur - visible + 1, true); return;
    case Qt::Key_PageDown: setCurrent(m_cur + visible - 1, true); return;
    case Qt::Key_Home: setCurrent(0, true); return;
    case Qt::Key_End: setCurrent(int(m_rows.size()) - 1, true); return;
    case Qt::Key_Left:
    case Qt::Key_Backspace:
        if (!m_rows.empty() && m_rows[m_cur]->parent) {
            TNode *par = m_rows[m_cur]->parent;
            for (int i = 0; i < int(m_rows.size()); ++i)
                if (m_rows[i] == par) {
                    setCurrent(i, true);
                    break;
                }
        }
        return;
    case Qt::Key_Right:
        if (!m_rows.empty()) {
            TNode *n = m_rows[m_cur];
            if (!n->expanded) {
                expand(n, false);
                rebuildRows();
                updateScrollBars();
            }
            if (n->expanded && !n->kids.empty())
                setCurrent(m_cur + 1, true);
            viewport()->update();
        }
        return;
    case Qt::Key_Plus:
        expandOne();
        return;
    case Qt::Key_Minus:
        collapseBranch();
        return;
    case Qt::Key_Asterisk:
        if (ctrl) expandAll(); else expandBranch();
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (!m_rows.empty()) {
            TNode *n = m_rows[m_cur];
            if (n->expanded && n != m_root.get()) collapse(n); else expand(n, false);
            rebuildRows();
            updateScrollBars();
            viewport()->update();
        }
        return;
    default:
        break;
    }
    const QString t = e->text();
    if (!t.isEmpty() && t[0].isPrint() && !ctrl && !(e->modifiers() & Qt::AltModifier)) {
        const QChar c = t[0].toLower();
        for (int k = 1; k <= int(m_rows.size()); ++k) {
            int i = (m_cur + k) % int(m_rows.size());
            if (!m_rows[i]->name.isEmpty() && m_rows[i]->name[0].toLower() == c) {
                setCurrent(i, true);
                break;
            }
        }
        return;
    }
    QAbstractScrollArea::keyPressEvent(e);
}

void TreePane::focusInEvent(QFocusEvent *e)
{
    QAbstractScrollArea::focusInEvent(e);
    viewport()->update();
    emit focusChanged();
}

void TreePane::focusOutEvent(QFocusEvent *e)
{
    QAbstractScrollArea::focusOutEvent(e);
    viewport()->update();
}

void TreePane::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void TreePane::dragMoveEvent(QDragMoveEvent *e)
{
    const int row = rowAt(e->position().toPoint());
    if (row != m_dropRow) {
        m_dropRow = row;
        viewport()->update();
    }
    // rolagem automática perto das bordas
    const int y = e->position().toPoint().y();
    if (y < Theme::m().dyFileName)
        verticalScrollBar()->setValue(verticalScrollBar()->value() - 1);
    else if (y > viewport()->height() - Theme::m().dyFileName)
        verticalScrollBar()->setValue(verticalScrollBar()->value() + 1);
    if (row < 0) {
        e->ignore();
        return;
    }
    FileOps::acceptDrag(e, m_rows[row]->path);
}

void TreePane::dragLeaveEvent(QDragLeaveEvent *)
{
    m_dropRow = -1;
    viewport()->update();
}

void TreePane::dropEvent(QDropEvent *e)
{
    const int row = rowAt(e->position().toPoint());
    m_dropRow = -1;
    viewport()->update();
    if (row < 0)
        return;
    const QString target = m_rows[row]->path;
    const QStringList paths = FileOps::pathsFromMime(e->mimeData());
    const Qt::DropAction act = FileOps::dropActionFor(e, paths, target);
    e->setDropAction(act);
    e->accept();
    emit dropRequested(paths, target, act);
}

void TreePane::contextMenuEvent(QContextMenuEvent *e)
{
    const int row = rowAt(e->pos());
    if (row >= 0)
        setCurrent(row, false);
    emit contextMenuRequested(e->globalPos());
}
