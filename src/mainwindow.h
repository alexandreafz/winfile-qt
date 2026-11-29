// Janela principal (winfile.c / wfcomman.c): menus, MDI, barras e comandos.
#pragma once

#include <QHash>
#include <QMainWindow>
#include <QPointer>

class QAction;
class QActionGroup;
class QMdiArea;
class QMdiSubWindow;
class QMenu;
class DirWindow;
class DriveBar;
class StatusBar;
class ToolBar;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();

protected:
    void closeEvent(QCloseEvent *) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void createActions();
    void createMenus();
    void layoutFrame();
    QAction *act(const QString &text, const QString &tip, void (MainWindow::*slot)(), const QKeySequence &key = {});

    DirWindow *active() const;
    QMdiSubWindow *newWindow(const QString &path, bool fill = false);
    void attach(DirWindow *w, QMdiSubWindow *sw);
    void updateStatus();
    void updateMenus();
    void updateWindowMenu();
    void syncDriveSelection();
    int driveOf(DirWindow *w) const;
    void changeDrive(int index);
    void openPath(const QString &path);
    QString curDir() const;
    QStringList selection() const;
    void loadSettings();
    void saveSettings();
    void applyBars();
    void applyFonts();
    QString terminalCommand() const;

    // comandos
    void cmdOpen();
    void cmdEdit();
    void cmdMove();
    void cmdCopy();
    void cmdSymlink();
    void cmdHardlink();
    void cmdCopyClip();
    void cmdCopyPath();
    void cmdCutClip();
    void cmdPaste();
    void cmdDelete();
    void cmdRename();
    void cmdProperties();
    void cmdRun();
    void cmdPrint();
    void cmdMakeDir();
    void cmdMakeFile();
    void editFiles(const QStringList &files);
    void cmdSearch();
    void cmdSelect();
    void cmdStartBash();
    void cmdStartTerminal();
    void cmdStartExplorer();
    void cmdGoto();
    void cmdExit();
    void cmdConnect();
    void cmdDisconnect();
    void cmdSelectDrive();
    void cmdExpandOne();
    void cmdExpandBranch();
    void cmdExpandAll();
    void cmdCollapse();
    void cmdPluses();
    void cmdBoth();
    void cmdTreeOnly();
    void cmdDirOnly();
    void cmdSplit();
    void cmdViewName();
    void cmdViewDetails();
    void cmdViewOther();
    void cmdSortName();
    void cmdSortType();
    void cmdSortSize();
    void cmdSortDate();
    void cmdSortFDate();
    void cmdInclude();
    void cmdConfirm();
    void cmdFont();
    void cmdPrefs();
    void cmdModern();
    void cmdModernIcons();
    void cmdShare();
    void prepareShare();
    void cmdToggleToolbar();
    void cmdToggleDrivebar();
    void cmdToggleStatus();
    void cmdMinOnRun();
    void cmdIndexOnLaunch();
    void cmdSaveOnExit();
    void cmdSaveNow();
    void cmdOwner();
    void cmdNewWindow();
    void cmdCascade();
    void cmdTileH();
    void cmdTileV();
    void cmdArrange();
    void cmdRefresh();
    void cmdHelp();
    void cmdAbout();

    QMdiArea *m_mdi;
    ToolBar *m_toolbar;
    DriveBar *m_drivebar;
    StatusBar *m_status;
    QWidget *m_central;
    QHash<QString, QString> m_drivePaths;   // última pasta por unidade
    QMenu *m_windowMenu = nullptr;
    QMenu *m_ctxMenu = nullptr;
    QMenu *m_shareMenu = nullptr;  // Purpose::Menu (o mesmo "Compartilhar" do Dolphin)
    bool m_showToolbar = true;
    bool m_showDrivebar = true;
    bool m_showStatus = true;

    QPointer<DirWindow> m_current;     // última janela ativa (o menu de contexto tira a ativação)
    QPointer<DirWindow> m_ctxWindow;   // janela e painel do clique com o botão direito
    bool m_ctxTree = false;
    QAction *aMakeFile;
    QAction *aOpen, *aEdit, *aMove, *aCopy, *aSymlink, *aHardlink, *aCopyClip, *aCopyPath, *aCutClip, *aPaste, *aDelete,
        *aRename, *aProps, *aCompress, *aUncompress, *aRun, *aPrint, *aAssociate, *aMakeDir, *aSearch, *aSelect,
        *aBash, *aTerminal, *aExplorer, *aGoto, *aExit;
    QAction *aDiskCopy, *aLabel, *aFormat, *aConnect, *aDisconnect, *aShare, *aSelectDrive;
    QAction *aExpOne, *aExpBranch, *aExpAll, *aCollapse, *aPluses;
    QAction *aBoth, *aTreeOnly, *aDirOnly, *aSplit, *aVName, *aVDetails, *aVOther, *aByName, *aByType, *aBySize,
        *aByDate, *aByFDate, *aInclude;
    QAction *aModern, *aModernIcons;
    QList<QPair<int, QAction *>> m_buttons;
    QAction *aConfirm, *aFont, *aToolbarCust, *aPrefs, *aToolbar, *aDrivebar, *aStatusbar, *aMinOnRun, *aIndex,
        *aSaveOnExit, *aSaveNow;
    QAction *aPerms, *aAudit, *aOwner;
    QAction *aNewWin, *aCascade, *aTileH, *aTileV, *aArrange, *aRefresh;
    QAction *aHelp, *aHelpSearch, *aHelpHelp, *aAbout;
};
