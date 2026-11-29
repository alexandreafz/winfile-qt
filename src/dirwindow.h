// Janela filha MDI (wftree.c): árvore à esquerda, divisória e lista à direita.
// Também serve de janela de "Resultados da pesquisa" (wfsearch.c).
#pragma once

#include "fsutil.h"

#include <QFileSystemWatcher>
#include <QTimer>
#include <QWidget>

class TreePane;
class DirPane;

class DirWindow : public QWidget {
    Q_OBJECT
public:
    enum Mode { Both, TreeOnly, DirOnly };

    struct Params {
        int view = VIEW_EVERYTHING;  // "Todos os detalhes", marcado no menu original
        int sort = SORT_NAME;
        int attr = ATTR_DEFAULT;
        QString pattern = QStringLiteral("*");
        int split = -1;  // -1 = meio
        Mode mode = Both;
        bool pluses = false;
    };

    DirWindow(const QString &root, const QString &path, const Params &params, QWidget *parent = nullptr);
    // Janela de pesquisa
    DirWindow(const QString &title, const QVector<FileEntry> &results, const Params &params, QWidget *parent = nullptr);

    bool isSearch() const { return m_search; }
    QString root() const { return m_root; }
    QString path() const { return m_path; }
    QString pattern() const { return m_params.pattern; }
    const Params &params() const { return m_params; }
    int split() const { return m_split; }
    Mode mode() const { return m_params.mode; }

    TreePane *tree() const { return m_tree; }
    DirPane *dirPane() const { return m_dir; }
    bool treeHasFocus() const;

    void setRoot(const QString &root, const QString &path);
    void setPath(const QString &path);
    void setMode(Mode m);
    void setView(int view);
    void setSort(int sort);
    void setFilter(const QString &pattern, int attr);
    void setPluses(bool on);
    void setSplit(int x);
    void beginKeyboardSplit();
    void refresh();
    void updateTitle();
    QStringList selection(bool forceTreeDir = false) const;  // caminhos selecionados no painel ativo
    QStringList selectionFrom(bool tree) const;              // de um painel específico
    void selectAfterLoad(const QString &name) { m_pendingSelect = name; }
    QString focusTarget() const;   // pasta "atual" do painel ativo

signals:
    void statusChanged();
    void pathChanged(const QString &path);
    void openRequested(const QString &path);
    void contextMenuRequested(const QPoint &globalPos, bool fromTree);
    void tabToDrives();

protected:
    void resizeEvent(QResizeEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    bool focusNextPrevChild(bool next) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void setupPanes();
    void layoutPanes();
    void loadDir();
    void onActivated(int index);
    int dxFrame() const { return 3; }
    bool overSplit(const QPoint &p) const;

    bool m_search = false;
    QString m_root;
    QString m_path;
    QString m_searchTitle;
    Params m_params;
    int m_split = 0;
    bool m_splitInit = false;
    bool m_dragSplit = false;
    bool m_kbdSplit = false;
    TreePane *m_tree = nullptr;
    DirPane *m_dir = nullptr;
    QFileSystemWatcher m_watcher;
    QTimer m_refreshTimer;
    QWidget *m_lastFocus = nullptr;
    QString m_pendingSelect;   // item a selecionar quando a lista for relida
};
