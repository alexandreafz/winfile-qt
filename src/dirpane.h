// Lista do diretório (wfdir.c): itens desenhados como no DrawItem original,
// colunas com tabulação alinhada à direita e modo "Nome" em várias colunas.
#pragma once

#include "fsutil.h"

#include <QAbstractScrollArea>
#include <QVector>

class DirPane : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit DirPane(QWidget *parent = nullptr);

    void setEntries(const QVector<FileEntry> &entries, const QString &dir, const QString &error = QString());
    void setViewFlags(int flags);
    int viewFlags() const { return m_view; }
    void setSearchMode(bool on) { m_search = on; }   // nomes com caminho completo

    const QVector<FileEntry> &entries() const { return m_entries; }
    QString dir() const { return m_dir; }
    QStringList selectedPaths(bool includeUp = false) const;
    int selectedCount() const;
    qint64 selectedSize() const;
    int caret() const { return m_caret; }
    const FileEntry *caretEntry() const;
    void selectAll(bool on);
    void selectPattern(const QString &pattern, bool on);
    void selectByName(const QString &name);
    QString caretName() const;

signals:
    void activated(int index);
    void selectionChanged();
    void dropRequested(const QStringList &paths, const QString &target, Qt::DropAction action);
    void focusChanged();
    void contextMenuRequested(const QPoint &globalPos);
    void goUp();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void focusInEvent(QFocusEvent *) override;
    void focusOutEvent(QFocusEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dragMoveEvent(QDragMoveEvent *) override;
    void dragLeaveEvent(QDragLeaveEvent *) override;
    void dropEvent(QDropEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;

private:
    bool multiColumn() const { return (m_view & VIEW_EVERYTHING) == 0; }
    void computeLayout();
    void updateScrollBars();
    int rowsPerColumn() const;
    QRect itemRect(int i) const;
    int indexAt(const QPoint &pos) const;
    void moveCaret(int i, Qt::KeyboardModifiers mods);
    void ensureVisible(int i);
    QString displayName(const FileEntry &e) const;

    QVector<FileEntry> m_entries;
    QVector<bool> m_sel;
    QString m_dir;
    QString m_error;
    int m_view = VIEW_EVERYTHING;
    bool m_search = false;
    int m_caret = 0;
    int m_anchor = 0;
    int m_dropIndex = -1;
    QVector<int> m_tabs;     // posições de tabulação (FixTabsAndThings)
    int m_nameWidth = 0;     // maior nome
    int m_extent = 0;        // largura total de uma linha
    int m_colWidth = 0;      // modo várias colunas
    QPoint m_pressPos;
    int m_pressIndex = -1;
    bool m_pressSelected = false;
};
