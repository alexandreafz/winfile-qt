// Árvore de diretórios (treectl.c): lista desenhada à mão, com as linhas,
// pastas e realce exatamente como no winfile.
#pragma once

#include <QAbstractScrollArea>
#include <QStringList>
#include <QTimer>
#include <memory>
#include <vector>

struct TNode {
    QString name;
    QString path;
    int level = 0;
    TNode *parent = nullptr;
    std::vector<std::unique_ptr<TNode>> kids;
    bool expanded = false;
    bool scanned = false;
    bool hasKids = false;
    bool kidsKnown = false;
    bool last = true;
    bool link = false;
};

class TreePane : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit TreePane(QWidget *parent = nullptr);

    void setRoot(const QString &root, const QString &select);
    QString root() const;
    QString currentPath() const;
    bool selectPath(const QString &path, bool emitSignal = true);
    void refresh();                      // relê os ramos abertos
    void refreshPath(const QString &dir);

    void expandOne();
    void expandBranch();
    void expandAll();
    void collapseBranch();

    void setShowPluses(bool on);
    void setShowHidden(bool on);
    void setShowLinks(bool on);
    bool showPluses() const { return m_pluses; }
    QStringList expandedPaths() const;
    void restoreExpanded(const QStringList &paths);

signals:
    void dirSelected(const QString &path);
    void dropRequested(const QStringList &paths, const QString &target, Qt::DropAction action);
    void focusChanged();
    void contextMenuRequested(const QPoint &globalPos);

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
    void scan(TNode *n);
    void computeHasKids(TNode *n);
    void expand(TNode *n, bool recurse);
    void collapse(TNode *n);
    void rebuildRows();
    void updateScrollBars();
    void setCurrent(int row, bool delayedSignal);
    void ensureVisible(int row);
    int rowAt(const QPoint &pos) const;
    QRect itemRect(int row) const;       // retângulo do realce (ícone + texto)
    int textWidth(const TNode *n) const;
    TNode *findNode(const QString &path, bool expandAlong);

    std::unique_ptr<TNode> m_root;
    std::vector<TNode *> m_rows;
    int m_cur = 0;
    QString m_curPath;   // caminho do atual: sobrevive a nós apagados ao reler a árvore
    int m_dropRow = -1;
    bool m_pluses = false;
    bool m_hidden = false;
    bool m_links = true;
    QPoint m_pressPos;
    bool m_pressed = false;
    QTimer m_selTimer;
    QString m_typeBuffer;
};
