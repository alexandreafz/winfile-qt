#include "dirwindow.h"

#include "bitmaps.h"
#include "dirpane.h"
#include "drives.h"
#include "fileops.h"
#include "theme.h"
#include "treepane.h"

#include <QApplication>
#include <QFileInfo>
#include <QKeyEvent>
#include <QPainter>
#include <QStyle>

DirWindow::DirWindow(const QString &root, const QString &path, const Params &params, QWidget *parent)
    : QWidget(parent), m_root(root), m_path(path), m_params(params)
{
    setupPanes();
    m_tree->setShowPluses(m_params.pluses);
    m_tree->setShowHidden(m_params.attr & ATTR_HS);
    m_tree->setShowLinks(m_params.attr & ATTR_JUNCTION);
    m_tree->setRoot(root, path);
    m_path = m_tree->currentPath();
    loadDir();
    setMode(m_params.mode);
}

DirWindow::DirWindow(const QString &title, const QVector<FileEntry> &results, const Params &params, QWidget *parent)
    : QWidget(parent), m_search(true), m_searchTitle(title), m_params(params)
{
    m_params.mode = DirOnly;
    setupPanes();
    m_tree->hide();
    m_dir->setSearchMode(true);
    m_dir->setViewFlags(m_params.view);
    m_dir->setEntries(results, QString());
    layoutPanes();
    updateTitle();
}

void DirWindow::setupPanes()
{
    setAutoFillBackground(false);
    setMouseTracking(true);
    m_tree = new TreePane(this);
    m_dir = new DirPane(this);
    m_dir->setViewFlags(m_params.view);
    m_tree->installEventFilter(this);
    m_dir->installEventFilter(this);
    m_lastFocus = m_tree;

    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(300);
    connect(&m_refreshTimer, &QTimer::timeout, this, [this] {
        loadDir();
        m_tree->refreshPath(m_path);
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_refreshTimer.start(); });

    connect(m_tree, &TreePane::dirSelected, this, [this](const QString &p) {
        m_path = p;
        loadDir();
        updateTitle();
        emit pathChanged(p);
    });
    connect(m_tree, &TreePane::focusChanged, this, [this] {
        m_lastFocus = m_tree;
        emit statusChanged();
    });
    connect(m_dir, &DirPane::focusChanged, this, [this] {
        m_lastFocus = m_dir;
        emit statusChanged();
    });
    connect(m_dir, &DirPane::selectionChanged, this, &DirWindow::statusChanged);
    connect(m_dir, &DirPane::activated, this, &DirWindow::onActivated);
    connect(m_dir, &DirPane::goUp, this, [this] {
        if (!m_search && m_path != m_root && m_path != QLatin1String("/"))
            setPath(FsUtil::parentOf(m_path));
    });
    auto drop = [this](const QStringList &paths, const QString &target, Qt::DropAction act) {
        FileOps::handleDrop(window(), paths, target, act);
    };
    connect(m_tree, &TreePane::dropRequested, this, drop);
    connect(m_dir, &DirPane::dropRequested, this, drop);
    connect(m_tree, &TreePane::contextMenuRequested, this, [this](const QPoint &p) { emit contextMenuRequested(p, true); });
    connect(m_dir, &DirPane::contextMenuRequested, this, [this](const QPoint &p) { emit contextMenuRequested(p, false); });

    connect(FileOps::instance(), &FileOps::changed, this, [this](const QStringList &dirs) {
        if (m_search)
            return;
        for (const QString &d : dirs) {
            m_tree->refreshPath(d);
            if (d == m_path)
                m_refreshTimer.start();
        }
        if (!QFileInfo(m_path).isDir()) {
            QString p = m_path;
            while (!QFileInfo(p).isDir() && p != m_root && p != QLatin1String("/"))
                p = FsUtil::parentOf(p);
            setPath(p);
        }
    });
}

bool DirWindow::treeHasFocus() const
{
    if (m_params.mode == DirOnly)
        return false;
    if (m_params.mode == TreeOnly)
        return true;
    if (m_tree->hasFocus())
        return true;
    if (m_dir->hasFocus())
        return false;
    return m_lastFocus == m_tree;
}

void DirWindow::setRoot(const QString &rootRef, const QString &pathRef)
{
    const QString root = rootRef, path = pathRef;
    m_root = root;
    m_tree->setRoot(root, path);
    m_path = m_tree->currentPath();
    loadDir();
    updateTitle();
    emit pathChanged(m_path);
}

void DirWindow::setPath(const QString &pathRef)
{
    // cópia: a referência pode apontar para um item da lista, que loadDir() apaga
    const QString path = pathRef;
    if (m_search)
        return;
    if (!path.startsWith(m_root) && m_root != QLatin1String("/")) {
        const int d = Drives::instance()->indexForPath(path);
        if (d >= 0)
            m_root = Drives::instance()->list()[d].root;
        else
            m_root = QStringLiteral("/");
        m_tree->setRoot(m_root, path);
    } else {
        m_tree->selectPath(path, false);
    }
    m_path = path;
    loadDir();
    updateTitle();
    emit pathChanged(path);
}

void DirWindow::loadDir()
{
    if (m_search)
        return;
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    if (m_params.mode == TreeOnly) {
        emit statusChanged();
        return;
    }
    QString err;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QVector<FileEntry> list = FsUtil::readDir(m_path, m_params.pattern, m_params.attr, m_params.sort, &err, m_path != m_root);
    QApplication::restoreOverrideCursor();
    m_dir->setEntries(list, m_path, err);
    if (!m_pendingSelect.isEmpty()) {
        for (const FileEntry &e : list)
            if (e.name == m_pendingSelect) {
                m_dir->selectByName(m_pendingSelect);
                m_pendingSelect.clear();
                break;
            }
    }
    if (QFileInfo(m_path).isDir())
        m_watcher.addPath(m_path);
    emit statusChanged();
}

void DirWindow::refresh()
{
    if (m_search)
        return;
    m_tree->refresh();
    loadDir();
}

void DirWindow::updateTitle()
{
    QString t;
    if (m_search) {
        t = QStringLiteral("Resultados da pesquisa: %1").arg(m_searchTitle);
    } else {
        t = FsUtil::joinPath(m_path, m_params.pattern);
        const int d = Drives::instance()->indexForPath(m_path);
        QString vol = d >= 0 ? Drives::instance()->list()[d].volume : QString();
        t += QStringLiteral(" - ") + vol;
        t = t.trimmed();
    }
    setWindowTitle(t);
    const char *icon = m_search ? "wfdir" : m_params.mode == Both ? "wftrdir" : m_params.mode == TreeOnly ? "wftree" : "wfdir";
    setWindowIcon(QIcon(Bitmaps::windowIcon(icon)));
}

void DirWindow::setMode(Mode m)
{
    const Mode old = m_params.mode;
    m_params.mode = m;
    m_tree->setVisible(m != DirOnly);
    m_dir->setVisible(m != TreeOnly);
    if (m != TreeOnly && old == TreeOnly)
        loadDir();
    if (m == Both && (m_split <= 0 || m_split >= width()))
        m_splitInit = false;
    layoutPanes();
    updateTitle();
    if (m == DirOnly && m_tree->hasFocus())
        m_dir->setFocus();
    if (m == TreeOnly && m_dir->hasFocus())
        m_tree->setFocus();
    emit statusChanged();
}

void DirWindow::setView(int view)
{
    m_params.view = (view & VIEW_EVERYTHING) | (m_params.view & VIEW_PLUSES);
    m_dir->setViewFlags(m_params.view);
}

void DirWindow::setSort(int sort)
{
    m_params.sort = sort;
    if (m_search) {
        QVector<FileEntry> e = m_dir->entries();
        FsUtil::sortEntries(e, sort);
        m_dir->setEntries(e, QString());
        return;
    }
    loadDir();
}

void DirWindow::setFilter(const QString &pattern, int attr)
{
    m_params.pattern = pattern.isEmpty() ? QStringLiteral("*") : pattern;
    m_params.attr = attr;
    m_tree->setShowHidden(attr & ATTR_HS);
    m_tree->setShowLinks(attr & ATTR_JUNCTION);
    loadDir();
    updateTitle();
}

void DirWindow::setPluses(bool on)
{
    m_params.pluses = on;
    m_tree->setShowPluses(on);
}

void DirWindow::setSplit(int x)
{
    m_split = qBound(dxDriveBitmap * 2, x, qMax(dxDriveBitmap * 2, width() - dxDriveBitmap * 2));
    m_splitInit = true;
    layoutPanes();
}

void DirWindow::layoutPanes()
{
    const int w = width(), h = height();
    if (!m_splitInit && w > 0) {
        m_split = m_params.split > 0 ? qMin(m_params.split, w - dxDriveBitmap * 2) : w / 2;
        m_splitInit = true;
    }
    const int y = -dyBorder, dy = h + 2 * dyBorder;
    switch (m_params.mode) {
    case Both:
        m_tree->setGeometry(-dyBorder, y, m_split + dyBorder, dy);
        m_dir->setGeometry(m_split + dxFrame(), y, w - m_split - dxFrame() + dyBorder, dy);
        break;
    case TreeOnly:
        m_tree->setGeometry(dxFrame(), y, w - dxFrame() + dyBorder, dy);
        break;
    case DirOnly:
        m_dir->setGeometry(dxFrame(), y, w - dxFrame() + dyBorder, dy);
        break;
    }
    update();
}

void DirWindow::resizeEvent(QResizeEvent *)
{
    if (m_splitInit && m_split > width() - dxDriveBitmap * 2 && width() > dxDriveBitmap * 4)
        m_split = width() - dxDriveBitmap * 2;
    layoutPanes();
}

void DirWindow::paintEvent(QPaintEvent *)
{
    // a faixa da divisória: cor da janela com o "puxador" preto embaixo
    QPainter p(this);
    int left = m_params.mode == Both ? m_split : 0;
    QRect rc(left, 0, dxFrame(), height());
    const int sb = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
    p.fillRect(rc.adjusted(0, 0, 0, -sb), Sys::window());
    p.fillRect(QRect(rc.left(), rc.bottom() - sb + 1, rc.width(), sb), Sys::frame());
}

bool DirWindow::overSplit(const QPoint &pt) const
{
    return m_params.mode == Both && pt.x() >= m_split - 1 && pt.x() <= m_split + dxFrame();
}

void DirWindow::mousePressEvent(QMouseEvent *e)
{
    if (m_kbdSplit) {
        m_kbdSplit = false;
        releaseMouse();
        unsetCursor();
        setSplit(e->pos().x());
        return;
    }
    if (overSplit(e->pos()) && e->button() == Qt::LeftButton)
        m_dragSplit = true;
}

void DirWindow::mouseMoveEvent(QMouseEvent *e)
{
    if (m_dragSplit || m_kbdSplit) {
        setSplit(e->pos().x());
        return;
    }
    if (overSplit(e->pos()))
        setCursor(QCursor(QPixmap(QStringLiteral(":/cur/split.png")), 15, 12));
    else
        unsetCursor();
}

void DirWindow::mouseReleaseEvent(QMouseEvent *)
{
    m_dragSplit = false;
}

void DirWindow::beginKeyboardSplit()
{
    // Exibir > Dividir: a divisória segue o mouse até um clique
    if (m_params.mode != Both)
        setMode(Both);
    m_kbdSplit = true;
    setCursor(QCursor(QPixmap(QStringLiteral(":/cur/split.png")), 15, 12));
    grabMouse();
    setFocus();
}

void DirWindow::keyPressEvent(QKeyEvent *e)
{
    if (m_kbdSplit) {
        if (e->key() == Qt::Key_Left) setSplit(m_split - 8);
        else if (e->key() == Qt::Key_Right) setSplit(m_split + 8);
        else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Escape || e->key() == Qt::Key_Enter) {
            m_kbdSplit = false;
            releaseMouse();
            unsetCursor();
            m_tree->setFocus();
        }
        return;
    }
    QWidget::keyPressEvent(e);
}

bool DirWindow::focusNextPrevChild(bool next)
{
    Q_UNUSED(next)
    // Tab: árvore -> lista -> barra de unidades
    if (m_tree->hasFocus() && m_params.mode == Both) {
        m_dir->setFocus(Qt::TabFocusReason);
        return true;
    }
    emit tabToDrives();
    return true;
}

bool DirWindow::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::KeyPress) {
        auto *k = static_cast<QKeyEvent *>(e);
        if (k->key() == Qt::Key_Tab && (o == m_tree || o == m_dir)) {
            focusNextPrevChild(true);
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

void DirWindow::onActivated(int index)
{
    // cópia: abrir a pasta troca a lista e apagaria o item original
    const FileEntry e = m_dir->entries().at(index);
    if (e.isUp) {
        setPath(e.path);
        return;
    }
    if (e.isDir) {
        if (m_search) {
            emit openRequested(e.path);
            return;
        }
        setPath(e.path);
        m_dir->setFocus();
        return;
    }
    emit openRequested(e.path);
}

QStringList DirWindow::selection(bool forceTreeDir) const
{
    if (forceTreeDir || treeHasFocus()) {
        if (m_search)
            return {};
        return {m_path};
    }
    return m_dir->selectedPaths(false);
}

QStringList DirWindow::selectionFrom(bool tree) const
{
    if (tree)
        return m_search ? QStringList() : QStringList{m_path};
    return m_dir->selectedPaths(false);
}

QString DirWindow::focusTarget() const
{
    return m_search ? QString() : m_path;
}
