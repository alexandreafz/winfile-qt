#include "mainwindow.h"

#include "bitmaps.h"
#include "dialogs.h"
#include "dirpane.h"
#include "dirwindow.h"
#include "drivebar.h"
#include "drives.h"
#include "fileops.h"
#include "modicons.h"
#include "statusbar.h"
#include "theme.h"
#include "toolbar.h"
#include "treepane.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFontDialog>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QClipboard>
#include <QGuiApplication>
#include <QMenu>
#include <QMenuBar>
#include <QJsonArray>
#include <QJsonObject>
#include <QMimeDatabase>
#include <Purpose/AlternativesModel>
#include <Purpose/Menu>
#include <QMessageBox>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>
#include <QUrl>

MainWindow::MainWindow()
{
    setWindowTitle(QStringLiteral("Gerenciador de Arquivos"));
    setWindowIcon(Bitmaps::appIcon());

    m_central = new QWidget(this);
    m_central->setAutoFillBackground(true);
    setCentralWidget(m_central);
    m_central->installEventFilter(this);

    m_toolbar = new ToolBar(m_central);
    m_drivebar = new DriveBar(m_central);
    m_mdi = new QMdiArea(m_central);
    m_mdi->setFrameStyle(QFrame::Box | QFrame::Plain);
    m_mdi->setLineWidth(1);
    {
        QPalette p = m_mdi->palette();
        p.setColor(QPalette::WindowText, Sys::frame());
        m_mdi->setPalette(p);
    }
    m_mdi->setBackground(Sys::appWorkspace());
    m_mdi->setActivationOrder(QMdiArea::ActivationHistoryOrder);
    m_status = new StatusBar(m_central);

    createActions();
    createMenus();

    connect(m_mdi, &QMdiArea::subWindowActivated, this, [this](QMdiSubWindow *sw) {
        if (sw)
            m_current = qobject_cast<DirWindow *>(sw->widget());
        syncDriveSelection();
        updateStatus();
        updateMenus();
    });
    connect(m_drivebar, &DriveBar::driveActivated, this, &MainWindow::changeDrive);
    connect(m_drivebar, &DriveBar::driveOpenNew, this, [this](int i) {
        const auto &l = Drives::instance()->list();
        if (i >= 0 && i < l.size())
            newWindow(m_drivePaths.value(l[i].root, l[i].root));
    });
    connect(m_drivebar, &DriveBar::dropRequested, this, [this](const QStringList &p, const QString &t, Qt::DropAction a) {
        FileOps::handleDrop(this, p, t, a);
    });
    connect(m_drivebar, &DriveBar::tabOut, this, [this] {
        if (DirWindow *w = active())
            (w->mode() == DirWindow::DirOnly ? static_cast<QWidget *>(w->dirPane()) : w->tree())->setFocus(Qt::TabFocusReason);
    });
    connect(m_toolbar->driveCombo(), qOverload<int>(&QComboBox::activated), this, [this](int i) {
        const QString place = m_toolbar->driveCombo()->itemData(i, DriveCombo::PlacePathRole).toString();
        if (place.isEmpty()) {
            changeDrive(i);   // as unidades vêm primeiro: índice da lista = índice da unidade
            return;
        }
        // atalho do Dolphin: a janela ativa vai para a pasta (ou abre uma, se for de pesquisa)
        DirWindow *w = active();
        if (!w || w->isSearch())
            newWindow(place);
        else
            w->setPath(place);
        syncDriveSelection();
        updateStatus();
    });
    connect(Drives::instance(), &Drives::changed, this, [this] {
        syncDriveSelection();
        layoutFrame();
    });
    connect(Theme::instance(), &Theme::changed, this, [this] {
        QApplication::setPalette(Theme::instance()->palette());
        Bitmaps::reload();
        m_mdi->setBackground(Sys::appWorkspace());
        QPalette mp = m_mdi->palette();
        mp.setColor(QPalette::WindowText, Sys::frame());
        m_mdi->setPalette(mp);
        applyFonts();
        layoutFrame();
        for (QWidget *w : QApplication::allWidgets())
            w->update();
    });
    connect(FileOps::instance(), &FileOps::changed, this, [this] { QTimer::singleShot(0, this, &MainWindow::updateStatus); });

    // botões da barra de ferramentas (tbButtons em tbar.c)
    m_buttons = {
        {0, aConnect}, {1, aDisconnect}, {-1, nullptr},
        {2, aShare}, {-1, nullptr},
        {4, aVName}, {5, aVDetails}, {-1, nullptr},
        {6, aByName}, {7, aByType}, {8, aBySize}, {9, aByDate}, {30, aByFDate}, {-1, nullptr},
        {10, aNewWin}, {-1, nullptr},
        {11, aCopy}, {12, aMove}, {13, aDelete},
    };
    m_toolbar->setButtons(m_buttons);
    aModern->setChecked(Theme::instance()->modern());
    aModernIcons->setChecked(ModernIcons::enabled());

    loadSettings();
    applyBars();
    updateMenus();
    updateStatus();
}

// ---------------------------------------------------------------- ações e menus

QAction *MainWindow::act(const QString &text, const QString &tip, void (MainWindow::*slot)(), const QKeySequence &key)
{
    auto *a = new QAction(text, this);
    a->setStatusTip(tip);
    QString tt = text;
    tt.remove(QLatin1Char('&'));
    tt = tt.section(QLatin1Char('\t'), 0, 0);
    tt.remove(QStringLiteral("..."));
    a->setToolTip(tt);
    if (!key.isEmpty()) {
        a->setShortcut(key);
        a->setShortcutContext(Qt::WindowShortcut);
    }
    if (slot)
        connect(a, &QAction::triggered, this, slot);
    addAction(a);
    return a;
}

void MainWindow::createActions()
{
    aOpen = act(QStringLiteral("&Abrir\tEnter"), QStringLiteral("Abre o arquivo ou diretório selecionado"), &MainWindow::cmdOpen);
    aEdit = act(QStringLiteral("E&ditar"), QStringLiteral("Abre o arquivo selecionado no editor"), &MainWindow::cmdEdit, Qt::Key_F12);
    aMove = act(QStringLiteral("&Mover..."), QStringLiteral("Move arquivos ou diretórios"), &MainWindow::cmdMove, Qt::Key_F7);
    aCopy = act(QStringLiteral("&Copiar..."), QStringLiteral("Copia arquivos ou diretórios"), &MainWindow::cmdCopy, Qt::Key_F8);
    aSymlink = act(QStringLiteral("&Link simbólico..."), QStringLiteral("Cria links simbólicos"), &MainWindow::cmdSymlink, Qt::Key_F11);
    aHardlink = act(QStringLiteral("&Hardlink..."), QStringLiteral("Cria hardlinks"), &MainWindow::cmdHardlink, QKeySequence(Qt::SHIFT | Qt::Key_F11));
    aCopyClip = act(QStringLiteral("Copiar para a área de &transferência"), QStringLiteral("Copia os itens selecionados para a área de transferência"), &MainWindow::cmdCopyClip, QKeySequence(Qt::CTRL | Qt::Key_C));
    aCopyPath = act(QStringLiteral("Copiar locali&zação"), QStringLiteral("Copia o caminho completo dos itens selecionados como texto"), &MainWindow::cmdCopyPath);
    aCutClip = act(QStringLiteral("Recortar para a área de transferência"), QStringLiteral("Recorta os itens selecionados para a área de transferência"), &MainWindow::cmdCutClip, QKeySequence(Qt::CTRL | Qt::Key_X));
    aPaste = act(QStringLiteral("Co&lar"), QStringLiteral("Cola os itens da área de transferência"), &MainWindow::cmdPaste, QKeySequence(Qt::CTRL | Qt::Key_V));
    aDelete = act(QStringLiteral("E&xcluir..."), QStringLiteral("Exclui arquivos ou diretórios"), &MainWindow::cmdDelete, Qt::Key_Delete);
    aRename = act(QStringLiteral("Re&nomear..."), QStringLiteral("Renomeia um arquivo ou diretório"), &MainWindow::cmdRename, Qt::Key_F2);
    aProps = act(QStringLiteral("Propr&iedades...\tAlt+Enter"), QStringLiteral("Mostra ou altera as propriedades do item selecionado"), &MainWindow::cmdProperties);
    {
        auto *s = new QAction(this);
        s->setShortcuts({QKeySequence(Qt::ALT | Qt::Key_Return), QKeySequence(Qt::ALT | Qt::Key_Enter)});
        connect(s, &QAction::triggered, this, &MainWindow::cmdProperties);
        addAction(s);
    }
    aCompress = act(QStringLiteral("Co&mpactar..."), QStringLiteral("Não disponível no Linux"), nullptr);
    aUncompress = act(QStringLiteral("&Descompactar..."), QStringLiteral("Não disponível no Linux"), nullptr);
    aCompress->setEnabled(false);
    aUncompress->setEnabled(false);
    aRun = act(QStringLiteral("Exec&utar..."), QStringLiteral("Executa um programa"), &MainWindow::cmdRun);
    aPrint = act(QStringLiteral("Im&primir..."), QStringLiteral("Imprime um arquivo"), &MainWindow::cmdPrint);
    aAssociate = act(QStringLiteral("Ass&ociar..."), QStringLiteral("Não disponível nesta versão"), nullptr);
    aAssociate->setEnabled(false);
    aMakeDir = act(QStringLiteral("Criar d&iretório..."), QStringLiteral("Cria um diretório"), &MainWindow::cmdMakeDir, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N));
    aMakeFile = act(QStringLiteral("Criar arqui&vo..."), QStringLiteral("Cria um arquivo em branco"), &MainWindow::cmdMakeFile, QKeySequence(Qt::CTRL | Qt::Key_N));
    aSearch = act(QStringLiteral("Pes&quisar..."), QStringLiteral("Procura arquivos"), &MainWindow::cmdSearch, QKeySequence(Qt::CTRL | Qt::Key_F));
    aSelect = act(QStringLiteral("&Selecionar arquivos..."), QStringLiteral("Seleciona arquivos por um padrão"), &MainWindow::cmdSelect);
    aBash = act(QStringLiteral("Shell &Bash..."), QStringLiteral("Abre o Bash no diretório atual"), &MainWindow::cmdStartBash, QKeySequence(Qt::CTRL | Qt::Key_B));
    aTerminal = act(QStringLiteral("&Terminal..."), QStringLiteral("Abre um terminal no diretório atual"), &MainWindow::cmdStartTerminal, QKeySequence(Qt::CTRL | Qt::Key_K));
    aExplorer = act(QStringLiteral("&Gerenciador de arquivos do sistema..."), QStringLiteral("Abre o diretório atual no gerenciador de arquivos do sistema"), &MainWindow::cmdStartExplorer, QKeySequence(Qt::CTRL | Qt::Key_E));
    aGoto = act(QStringLiteral("&Ir para diretório..."), QStringLiteral("Vai rapidamente para um diretório"), &MainWindow::cmdGoto, QKeySequence(Qt::CTRL | Qt::Key_G));
    aExit = act(QStringLiteral("Sai&r"), QStringLiteral("Fecha o Gerenciador de Arquivos"), &MainWindow::cmdExit);

    aDiskCopy = act(QStringLiteral("&Copiar disco..."), QStringLiteral("Não disponível no Linux"), nullptr);
    aLabel = act(QStringLiteral("&Rotular disco..."), QStringLiteral("Não disponível no Linux"), nullptr);
    aFormat = act(QStringLiteral("&Formatar disco..."), QStringLiteral("Não disponível no Linux"), nullptr);
    aDiskCopy->setEnabled(false);
    aLabel->setEnabled(false);
    aFormat->setEnabled(false);
    aConnect = act(QStringLiteral("Co&nectar unidade de rede..."), QStringLiteral("Conecta a um compartilhamento de rede"), &MainWindow::cmdConnect);
    aDisconnect = act(QStringLiteral("&Desconectar unidade de rede..."), QStringLiteral("Desconecta um compartilhamento de rede"), &MainWindow::cmdDisconnect);
    aShare = act(QStringLiteral("Co&mpartilhar como..."), QStringLiteral("Envia os itens selecionados (KDE Connect, Bluetooth, e-mail...)"), &MainWindow::cmdShare);
    m_shareMenu = new Purpose::Menu(this);
    m_shareMenu->setTitle(QStringLiteral("Co&mpartilhar como"));
    m_shareMenu->menuAction()->setStatusTip(aShare->statusTip());
    connect(m_shareMenu, &QMenu::aboutToShow, this, &MainWindow::prepareShare);
    connect(static_cast<Purpose::Menu *>(m_shareMenu), &Purpose::Menu::finished, this,
            [this](const QJsonObject &output, int error, const QString &message) {
                if (error == 1 /* KIO::ERR_USER_CANCELED */)
                    return;
                if (error) {
                    QMessageBox::warning(this, QStringLiteral("Compartilhar"),
                                         message.isEmpty() ? QStringLiteral("Não foi possível compartilhar.") : message);
                    return;
                }
                // serviços que devolvem um endereço (Imgur, Pastebin...): copia, como o Dolphin
                const QString url = output.value(QStringLiteral("url")).toString();
                if (!url.isEmpty()) {
                    QGuiApplication::clipboard()->setText(url);
                    QMessageBox::information(this, QStringLiteral("Compartilhar"),
                                             QStringLiteral("Endereço copiado para a área de transferência:\n%1").arg(url));
                }
            });
    aSelectDrive = act(QStringLiteral("&Selecionar unidade..."), QStringLiteral("Escolhe a unidade da janela ativa"), &MainWindow::cmdSelectDrive);

    aExpOne = act(QStringLiteral("&Expandir um nível\t+"), QStringLiteral("Mostra os subdiretórios do diretório selecionado"), &MainWindow::cmdExpandOne);
    aExpBranch = act(QStringLiteral("Expandir &ramo\t*"), QStringLiteral("Mostra todos os níveis abaixo do diretório selecionado"), &MainWindow::cmdExpandBranch);
    aExpAll = act(QStringLiteral("Expandir &tudo\tCtrl+*"), QStringLiteral("Mostra todos os diretórios da unidade"), &MainWindow::cmdExpandAll);
    aCollapse = act(QStringLiteral("Re&colher ramo\t-"), QStringLiteral("Oculta os subdiretórios do diretório selecionado"), &MainWindow::cmdCollapse);
    aPluses = act(QStringLiteral("&Indicar ramos expansíveis"), QStringLiteral("Marca as pastas que têm subdiretórios com +"), &MainWindow::cmdPluses);
    aPluses->setCheckable(true);

    aBoth = act(QStringLiteral("Á&rvore e diretório"), QStringLiteral("Mostra a árvore e o conteúdo do diretório"), &MainWindow::cmdBoth);
    aTreeOnly = act(QStringLiteral("Somente á&rvore"), QStringLiteral("Mostra só a árvore de diretórios"), &MainWindow::cmdTreeOnly);
    aDirOnly = act(QStringLiteral("Somente &diretório"), QStringLiteral("Mostra só o conteúdo do diretório"), &MainWindow::cmdDirOnly);
    for (QAction *a : {aBoth, aTreeOnly, aDirOnly})
        a->setCheckable(true);
    aSplit = act(QStringLiteral("Di&vidir"), QStringLiteral("Move a divisão entre a árvore e o diretório"), &MainWindow::cmdSplit);
    aVName = act(QStringLiteral("&Nome"), QStringLiteral("Mostra só os nomes dos arquivos"), &MainWindow::cmdViewName);
    aVDetails = act(QStringLiteral("&Todos os detalhes"), QStringLiteral("Mostra todos os detalhes dos arquivos"), &MainWindow::cmdViewDetails);
    aVOther = act(QStringLiteral("Detalhes &parciais..."), QStringLiteral("Escolhe os detalhes mostrados"), &MainWindow::cmdViewOther);
    for (QAction *a : {aVName, aVDetails, aVOther})
        a->setCheckable(true);
    aByName = act(QStringLiteral("Classificar por &nome"), QStringLiteral("Classifica por nome"), &MainWindow::cmdSortName);
    aByType = act(QStringLiteral("Classificar por &tipo"), QStringLiteral("Classifica por extensão"), &MainWindow::cmdSortType);
    aBySize = act(QStringLiteral("Classificar por ta&manho"), QStringLiteral("Classifica por tamanho"), &MainWindow::cmdSortSize);
    aByDate = act(QStringLiteral("Classificar por &data"), QStringLiteral("Classifica por data (mais recentes primeiro)"), &MainWindow::cmdSortDate);
    aByFDate = act(QStringLiteral("Classificar por data &crescente"), QStringLiteral("Classifica por data (mais antigos primeiro)"), &MainWindow::cmdSortFDate);
    for (QAction *a : {aByName, aByType, aBySize, aByDate, aByFDate})
        a->setCheckable(true);
    aInclude = act(QStringLiteral("Por tipo de &arquivo..."), QStringLiteral("Escolhe quais arquivos aparecem"), &MainWindow::cmdInclude);

    aConfirm = act(QStringLiteral("&Confirmação..."), QStringLiteral("Escolhe quando pedir confirmação"), &MainWindow::cmdConfirm);
    aFont = act(QStringLiteral("&Fonte..."), QStringLiteral("Muda a fonte das janelas"), &MainWindow::cmdFont);
    aToolbarCust = act(QStringLiteral("Personalizar a barra de &ferramentas..."), QStringLiteral("Não disponível nesta versão"), nullptr);
    aToolbarCust->setEnabled(false);
    aPrefs = act(QStringLiteral("&Preferências adicionais..."), QStringLiteral("Editor, terminal e cores"), &MainWindow::cmdPrefs);
    aModern = act(QStringLiteral("&Visual moderno"), QStringLiteral("Fontes do sistema (KDE Plasma), texto suavizado e ícones em alta resolução"), &MainWindow::cmdModern);
    aModern->setCheckable(true);
    aModernIcons = act(QStringLiteral("Ícones m&odernos"), QStringLiteral("Ícones do sistema conforme o tipo de arquivo (PDF, CSV, fotos, APK...)"), &MainWindow::cmdModernIcons);
    aModernIcons->setCheckable(true);
    aToolbar = act(QStringLiteral("&Barra de ferramentas"), QStringLiteral("Mostra ou oculta a barra de ferramentas"), &MainWindow::cmdToggleToolbar);
    aDrivebar = act(QStringLiteral("Barra de &unidades"), QStringLiteral("Mostra ou oculta a barra de unidades"), &MainWindow::cmdToggleDrivebar);
    aStatusbar = act(QStringLiteral("Barra de &status"), QStringLiteral("Mostra ou oculta a barra de status"), &MainWindow::cmdToggleStatus);
    aMinOnRun = act(QStringLiteral("Executar &minimizado"), QStringLiteral("Minimiza o Gerenciador ao executar um programa"), &MainWindow::cmdMinOnRun);
    aIndex = act(QStringLiteral("Criar índice 'Ir para' ao &iniciar"), QStringLiteral("Indexa os diretórios ao iniciar"), &MainWindow::cmdIndexOnLaunch);
    aSaveOnExit = act(QStringLiteral("&Salvar configurações ao sair"), QStringLiteral("Guarda as janelas e opções ao sair"), &MainWindow::cmdSaveOnExit);
    aSaveNow = act(QStringLiteral("Salvar configurações &agora"), QStringLiteral("Guarda as janelas e opções agora"), &MainWindow::cmdSaveNow);
    for (QAction *a : {aToolbar, aDrivebar, aStatusbar, aMinOnRun, aIndex, aSaveOnExit})
        a->setCheckable(true);

    aPerms = act(QStringLiteral("&Permissões..."), QStringLiteral("Mostra ou altera as permissões"), &MainWindow::cmdProperties);
    aAudit = act(QStringLiteral("&Auditoria..."), QStringLiteral("Não disponível no Linux"), nullptr);
    aAudit->setEnabled(false);
    aOwner = act(QStringLiteral("P&roprietário..."), QStringLiteral("Mostra o proprietário do item selecionado"), &MainWindow::cmdOwner);

    aNewWin = act(QStringLiteral("&Nova janela"), QStringLiteral("Abre uma nova janela de diretório"), &MainWindow::cmdNewWindow, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Return));
    aCascade = act(QStringLiteral("&Cascata"), QStringLiteral("Organiza as janelas em cascata"), &MainWindow::cmdCascade, QKeySequence(Qt::SHIFT | Qt::Key_F5));
    aTileH = act(QStringLiteral("Lado a lado na &horizontal"), QStringLiteral("Organiza as janelas uma sobre a outra"), &MainWindow::cmdTileH);
    aTileV = act(QStringLiteral("&Lado a lado na vertical"), QStringLiteral("Organiza as janelas lado a lado"), &MainWindow::cmdTileV, QKeySequence(Qt::SHIFT | Qt::Key_F4));
    aArrange = act(QStringLiteral("&Organizar ícones"), QStringLiteral("Organiza as janelas minimizadas"), &MainWindow::cmdArrange);
    aRefresh = act(QStringLiteral("&Atualizar"), QStringLiteral("Relê o conteúdo da janela ativa"), &MainWindow::cmdRefresh, Qt::Key_F5);

    aHelp = act(QStringLiteral("&Conteúdo"), QStringLiteral("Mostra a ajuda"), &MainWindow::cmdHelp, Qt::Key_F1);
    aHelpSearch = act(QStringLiteral("&Pesquisar ajuda sobre..."), QStringLiteral("Mostra a ajuda"), &MainWindow::cmdHelp);
    aHelpHelp = act(QStringLiteral("&Como usar a Ajuda"), QStringLiteral("Mostra a ajuda"), &MainWindow::cmdHelp);
    aAbout = act(QStringLiteral("&Sobre o Gerenciador de Arquivos..."), QStringLiteral("Versão e créditos"), &MainWindow::cmdAbout);

    // dicas da barra de ferramentas (como o winfile mostra)
    aConnect->setToolTip(QStringLiteral("Conectar unidade de rede"));
    aDisconnect->setToolTip(QStringLiteral("Desconectar unidade de rede"));
    aShare->setToolTip(QStringLiteral("Compartilhar como"));
    aVName->setToolTip(QStringLiteral("Nome"));
    aVDetails->setToolTip(QStringLiteral("Todos os detalhes"));
    aNewWin->setToolTip(QStringLiteral("Nova janela"));
}

void MainWindow::createMenus()
{
    QMenuBar *mb = menuBar();
    auto hover = [this](QMenu *m) {
        connect(m, &QMenu::hovered, this, [this](QAction *a) {
            if (m_showStatus)
                m_status->setSimple(a->statusTip());
        });
        connect(m, &QMenu::aboutToHide, this, [this] { updateStatus(); });
    };

    QMenu *file = mb->addMenu(QStringLiteral("&Arquivo"));
    file->addActions({aOpen, aEdit, aMove, aCopy, aSymlink, aHardlink, aCopyClip, aCutClip, aPaste, aDelete, aRename, aProps});
    file->addSeparator();
    file->addActions({aCompress, aUncompress});
    file->addSeparator();
    file->addActions({aRun, aPrint, aAssociate});
    file->addSeparator();
    file->addActions({aMakeDir, aMakeFile, aSearch, aSelect});
    QMenu *start = file->addMenu(QStringLiteral("Iniciar (&.)"));
    start->addActions({aBash, aTerminal, aExplorer});
    file->addAction(aGoto);
    file->addSeparator();
    file->addAction(aExit);
    hover(file);
    hover(start);
    connect(file, &QMenu::aboutToShow, this, &MainWindow::updateMenus);

    QMenu *disk = mb->addMenu(QStringLiteral("&Disco"));
    disk->addActions({aDiskCopy, aLabel});
    disk->addSeparator();
    disk->addAction(aFormat);
    disk->addSeparator();
    disk->addActions({aConnect, aDisconnect});
    disk->addMenu(m_shareMenu);
    disk->addSeparator();
    disk->addAction(aSelectDrive);
    hover(disk);

    QMenu *tree = mb->addMenu(QStringLiteral("Ár&vore"));
    tree->addActions({aExpOne, aExpBranch, aExpAll, aCollapse});
    tree->addSeparator();
    tree->addAction(aPluses);
    hover(tree);
    connect(tree, &QMenu::aboutToShow, this, &MainWindow::updateMenus);

    QMenu *view = mb->addMenu(QStringLiteral("&Exibir"));
    view->addActions({aBoth, aTreeOnly, aDirOnly});
    view->addSeparator();
    view->addAction(aSplit);
    view->addSeparator();
    view->addActions({aVName, aVDetails, aVOther});
    view->addSeparator();
    view->addActions({aByName, aByType, aBySize, aByDate, aByFDate});
    view->addSeparator();
    view->addAction(aInclude);
    hover(view);
    connect(view, &QMenu::aboutToShow, this, &MainWindow::updateMenus);

    QMenu *opt = mb->addMenu(QStringLiteral("&Opções"));
    opt->addActions({aConfirm, aFont, aToolbarCust, aPrefs});
    opt->addSeparator();
    opt->addActions({aModern, aModernIcons});
    opt->addSeparator();
    opt->addActions({aToolbar, aDrivebar, aStatusbar});
    opt->addSeparator();
    opt->addActions({aMinOnRun, aIndex, aSaveOnExit});
    opt->addSeparator();
    opt->addAction(aSaveNow);
    hover(opt);

    QMenu *sec = mb->addMenu(QStringLiteral("&Segurança"));
    sec->addActions({aPerms, aAudit, aOwner});
    hover(sec);

    m_windowMenu = mb->addMenu(QStringLiteral("&Janela"));
    connect(m_windowMenu, &QMenu::aboutToShow, this, &MainWindow::updateWindowMenu);
    hover(m_windowMenu);

    QMenu *help = mb->addMenu(QStringLiteral("A&juda"));
    help->addActions({aHelp, aHelpSearch, aHelpHelp});
    help->addSeparator();
    help->addAction(aAbout);
    hover(help);

    // menu de contexto (CTXMENU)
    m_ctxMenu = new QMenu(this);
    m_ctxMenu->addActions({aNewWin, aOpen, aEdit, aMove, aCopy, aSymlink, aHardlink, aCopyClip, aCopyPath, aCutClip, aPaste,
                           aDelete, aRename, aProps});
    m_ctxMenu->addSeparator();
    m_ctxMenu->addActions({aMakeDir, aMakeFile});
    m_ctxMenu->addSeparator();
    m_ctxMenu->addActions({aRun, aBash, aTerminal, aExplorer, aGoto});
    // o alvo do clique vale até a ação escolhida rodar (ela vem logo depois de fechar o menu)
    connect(m_ctxMenu, &QMenu::aboutToHide, this, [this] {
        QTimer::singleShot(0, this, [this] {
            m_ctxWindow = nullptr;
            updateMenus();
        });
    });
}

void MainWindow::updateWindowMenu()
{
    m_windowMenu->clear();
    m_windowMenu->addActions({aNewWin, aCascade, aTileH, aTileV, aArrange, aRefresh});
    const QList<QMdiSubWindow *> wins = m_mdi->subWindowList(QMdiArea::CreationOrder);
    if (!wins.isEmpty())
        m_windowMenu->addSeparator();
    int n = 1;
    for (QMdiSubWindow *sw : wins) {
        QString t = sw->windowTitle();
        QAction *a = m_windowMenu->addAction(n <= 9 ? QStringLiteral("&%1 %2").arg(n).arg(t) : t);
        a->setCheckable(true);
        a->setChecked(sw == m_mdi->activeSubWindow());
        connect(a, &QAction::triggered, this, [this, sw] { m_mdi->setActiveSubWindow(sw); });
        ++n;
    }
}

// ---------------------------------------------------------------- layout

bool MainWindow::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_central && (e->type() == QEvent::Resize || e->type() == QEvent::Show))
        layoutFrame();
    return QMainWindow::eventFilter(o, e);
}

void MainWindow::layoutFrame()
{
    // como em winfile.c: as bordas laterais da barra de unidades e da área MDI
    // ficam fora da área visível (posicionadas em -dyBorder)
    const int w = m_central->width(), h = m_central->height();
    int y = 0;
    if (m_showToolbar) {
        const int th = m_toolbar->sizeHint().height();
        m_toolbar->setGeometry(0, 0, w, th);
        y += th;
    }
    if (m_showDrivebar) {
        const int dh = m_drivebar->heightForWidth(w + 2);
        m_drivebar->setGeometry(-dyBorder, y - (m_showToolbar ? 0 : dyBorder), w + 2 * dyBorder, dh);
        y += dh - dyBorder - (m_showToolbar ? 0 : dyBorder);
    }
    int sh = m_showStatus ? m_status->sizeHint().height() : 0;
    m_mdi->setGeometry(-dyBorder, y - dyBorder, w + 2 * dyBorder, h - y - sh + 2 * dyBorder - 1);
    if (m_showStatus)
        m_status->setGeometry(0, h - sh, w, sh);
    m_drivebar->raise();
}

void MainWindow::applyBars()
{
    m_toolbar->setVisible(m_showToolbar);
    m_drivebar->setVisible(m_showDrivebar);
    m_status->setVisible(m_showStatus);
    aToolbar->setChecked(m_showToolbar);
    aDrivebar->setChecked(m_showDrivebar);
    aStatusbar->setChecked(m_showStatus);
    layoutFrame();
}

// ---------------------------------------------------------------- janelas

DirWindow *MainWindow::active() const
{
    if (m_ctxWindow)
        return m_ctxWindow;
    QMdiSubWindow *sw = m_mdi->activeSubWindow();
    if (!sw && m_current)
        return m_current;
    if (!sw) {
        const auto list = m_mdi->subWindowList(QMdiArea::ActivationHistoryOrder);
        sw = list.isEmpty() ? nullptr : list.last();
    }
    return sw ? qobject_cast<DirWindow *>(sw->widget()) : nullptr;
}

void MainWindow::attach(DirWindow *w, QMdiSubWindow *sw)
{
    sw->setFont(Theme::instance()->titleFont());
    w->setFont(Theme::instance()->uiFont());
    auto sync = [w, sw] {
        sw->setWindowTitle(w->windowTitle());
        sw->setWindowIcon(w->windowIcon());
    };
    sync();
    connect(w, &QWidget::windowTitleChanged, sw, sync);
    connect(w, &QWidget::windowIconChanged, sw, sync);
    connect(w, &DirWindow::statusChanged, this, [this, w] {
        if (w == active())
            updateStatus();
    });
    connect(w, &DirWindow::pathChanged, this, [this, w](const QString &p) {
        // a última pasta é lembrada pela unidade da janela (a raiz da árvore)
        if (!w->root().isEmpty())
            m_drivePaths.insert(w->root(), p);
        if (w == active())
            syncDriveSelection();
    });
    connect(w, &DirWindow::openRequested, this, &MainWindow::openPath);
    connect(w, &DirWindow::contextMenuRequested, this, [this, w, sw](const QPoint &pos, bool fromTree) {
        m_mdi->setActiveSubWindow(sw);
        m_ctxWindow = w;
        m_ctxTree = fromTree;
        updateMenus();
        m_ctxMenu->popup(pos);
    });
    connect(w, &DirWindow::tabToDrives, this, [this] {
        if (m_showDrivebar)
            m_drivebar->setFocus(Qt::TabFocusReason);
        else if (DirWindow *a = active())
            a->tree()->setFocus();
    });
}

QMdiSubWindow *MainWindow::newWindow(const QString &pathIn, bool fill)
{
    QString path = QFileInfo(pathIn).isDir() ? pathIn : QDir::homePath();
    const int d = Drives::instance()->indexForPath(path);
    const QString root = d >= 0 ? Drives::instance()->list()[d].root : QStringLiteral("/");
    DirWindow::Params params;
    if (DirWindow *cur = active()) {
        if (!cur->isSearch()) {
            params = cur->params();
            params.split = cur->split();
        }
    } else {
        QSettings s;
        params.view = s.value(QStringLiteral("Settings/View"), params.view).toInt();
        params.sort = s.value(QStringLiteral("Settings/Sort"), params.sort).toInt();
        params.attr = s.value(QStringLiteral("Settings/Attribs"), params.attr).toInt();
        params.pluses = s.value(QStringLiteral("Settings/Pluses"), false).toBool();
    }
    auto *w = new DirWindow(root, path, params);
    QMdiSubWindow *sw = m_mdi->addSubWindow(w);
    sw->setAttribute(Qt::WA_DeleteOnClose);
    attach(w, sw);
    if (fill) {
        sw->setGeometry(QRect(QPoint(0, 0), m_mdi->viewport()->size()));
    } else {
        const QSize vs = m_mdi->viewport()->size();
        const int n = m_mdi->subWindowList().size() - 1;
        const int off = (n % 8) * 22;
        sw->setGeometry(off, off, qMax(300, vs.width() * 3 / 4), qMax(200, vs.height() * 3 / 4));
    }
    sw->show();
    w->tree()->setFocus();
    return sw;
}

int MainWindow::driveOf(DirWindow *w) const
{
    const auto &l = Drives::instance()->list();
    if (!w->isSearch())
        for (int i = 0; i < l.size(); ++i)
            if (l[i].root == w->root())
                return i;
    return Drives::instance()->indexForPath(w->isSearch() ? QDir::homePath() : w->path());
}

void MainWindow::syncDriveSelection()
{
    DirWindow *w = active();
    if (!w)
        return;
    const int d = driveOf(w);
    if (d >= 0) {
        m_drivebar->setCurrent(d);
        m_toolbar->driveCombo()->setCurrentIndex(d);
    }
}

void MainWindow::changeDrive(int index)
{
    const auto &l = Drives::instance()->list();
    if (index < 0 || index >= l.size())
        return;
    DirWindow *w = active();
    const QString root = l[index].root;
    QString path = m_drivePaths.value(root, root);
    if (!QFileInfo(path).isDir())
        path = root;
    if (!w || w->isSearch()) {
        newWindow(path);
        return;
    }
    if (w->root() == root) {
        m_drivebar->setCurrent(index);
        return;
    }
    w->setRoot(root, path);
    m_drivebar->setCurrent(index);
    m_toolbar->driveCombo()->setCurrentIndex(index);
    updateStatus();
}

void MainWindow::openPath(const QString &path)
{
    QFileInfo fi(path);
    if (fi.isDir()) {
        newWindow(path);
        return;
    }
    const FileEntry e = FsUtil::entryFor(path);
    bool ok;
    if (e.bitmap == BM_IND_APP && !path.endsWith(QLatin1String(".desktop")))
        ok = QProcess::startDetached(path, {}, fi.path());
    else
        ok = QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    if (!ok)
        QMessageBox::critical(this, QStringLiteral("Gerenciador de Arquivos"),
                              QStringLiteral("Não foi possível abrir %1.\n\nNão há aplicativo associado a este tipo de arquivo.").arg(fi.fileName()));
    else if (config().minOnRun)
        showMinimized();
}

QString MainWindow::curDir() const
{
    DirWindow *w = active();
    if (!w)
        return QDir::homePath();
    if (w->isSearch()) {
        const FileEntry *e = w->dirPane()->caretEntry();
        return e ? QFileInfo(e->path).path() : QDir::homePath();
    }
    return w->path();
}

QStringList MainWindow::selection() const
{
    if (m_ctxWindow)
        return m_ctxWindow->selectionFrom(m_ctxTree);
    DirWindow *w = active();
    return w ? w->selection() : QStringList();
}

// ---------------------------------------------------------------- status e menus

void MainWindow::updateStatus()
{
    updateMenus();
    if (!m_showStatus)
        return;
    DirWindow *w = active();
    if (!w) {
        m_status->setTexts(QString(), QString());
        return;
    }
    QString left;
    if (!w->isSearch()) {
        const int d = driveOf(w);
        QStorageInfo si(w->path());
        const QString label = d >= 0 ? Drives::instance()->list()[d].label : w->path();
        left = QStringLiteral("%1: %2 livres,  %3 no total").arg(label, FsUtil::shortSize(si.bytesAvailable()),
                                                              FsUtil::shortSize(si.bytesTotal()));
    }
    QString mid;
    DirPane *pane = w->dirPane();
    if (w->mode() == DirWindow::TreeOnly) {
        mid.clear();
    } else if (!w->treeHasFocus() && pane->selectedCount() > 0) {
        mid = QStringLiteral("Selecionado(s) %1 arquivo(s) (%2)").arg(pane->selectedCount()).arg(FsUtil::shortSize(pane->selectedSize()));
    } else {
        int n = 0;
        qint64 total = 0;
        for (const FileEntry &e : pane->entries()) {
            if (e.isUp)
                continue;
            ++n;
            if (!e.isDir)
                total += e.size;
        }
        mid = QStringLiteral("Total de %1 arquivo(s) (%2)").arg(n).arg(FsUtil::shortSize(total));
    }
    m_status->setTexts(left, mid);
}

void MainWindow::updateMenus()
{
    DirWindow *w = active();
    const bool has = w != nullptr;
    const bool search = has && w->isSearch();
    const bool sel = !selection().isEmpty();
    for (QAction *a : {aOpen, aMove, aCopy, aSymlink, aHardlink, aCopyClip, aCopyPath, aCutClip, aShare, aDelete, aRename, aProps, aPrint, aEdit, aPerms, aOwner})
        a->setEnabled(sel);
    aPaste->setEnabled(has && !search && FileOps::canPaste());
    for (QAction *a : {aExpOne, aExpBranch, aExpAll, aCollapse, aPluses, aBoth, aTreeOnly, aDirOnly, aSplit, aInclude, aMakeDir, aMakeFile})
        a->setEnabled(has && !search);
    for (QAction *a : {aVName, aVDetails, aVOther, aByName, aByType, aBySize, aByDate, aByFDate, aRefresh, aSelect})
        a->setEnabled(has);
    if (!has)
        return;
    const auto &p = w->params();
    aPluses->setChecked(p.pluses);
    aBoth->setChecked(p.mode == DirWindow::Both);
    aTreeOnly->setChecked(p.mode == DirWindow::TreeOnly);
    aDirOnly->setChecked(p.mode == DirWindow::DirOnly);
    const int v = p.view & VIEW_EVERYTHING;
    aVName->setChecked(v == 0);
    aVDetails->setChecked(v == VIEW_EVERYTHING);
    aVOther->setChecked(v != 0 && v != VIEW_EVERYTHING);
    aByName->setChecked(p.sort == SORT_NAME);
    aByType->setChecked(p.sort == SORT_TYPE);
    aBySize->setChecked(p.sort == SORT_SIZE);
    aByDate->setChecked(p.sort == SORT_DATE);
    aByFDate->setChecked(p.sort == SORT_FDATE);
    const bool treeActive = w->treeHasFocus() && !search;
    for (QAction *a : {aExpOne, aExpBranch, aCollapse})
        a->setEnabled(treeActive && w->mode() != DirWindow::DirOnly);
    aExpAll->setEnabled(!search && w->mode() != DirWindow::DirOnly);
}

// ---------------------------------------------------------------- configurações

void MainWindow::loadSettings()
{
    QSettings s;
    config().load();
    Theme::instance()->setScheme(Theme::Scheme(s.value(QStringLiteral("Settings/Scheme"), int(Theme::NT4)).toInt()));
    if (s.contains(QStringLiteral("Settings/Font"))) {
        QFont f;
        if (f.fromString(s.value(QStringLiteral("Settings/Font")).toString()))
            Theme::instance()->setListFont(f);
    }
    m_showToolbar = s.value(QStringLiteral("Settings/ToolBar"), true).toBool();
    m_showDrivebar = s.value(QStringLiteral("Settings/DriveBar"), true).toBool();
    m_showStatus = s.value(QStringLiteral("Settings/StatusBar"), true).toBool();
    aMinOnRun->setChecked(config().minOnRun);
    aIndex->setChecked(config().indexOnLaunch);
    aSaveOnExit->setChecked(config().saveSettings);

    const QRect geo = s.value(QStringLiteral("Window/Geometry")).toRect();
    if (geo.isValid())
        resize(geo.size());
    else
        resize(820, 600);
    if (s.value(QStringLiteral("Window/Maximized"), false).toBool())
        setWindowState(Qt::WindowMaximized);

    const int n = s.beginReadArray(QStringLiteral("Windows"));
    struct Saved { QString path; DirWindow::Params p; QRect g; bool max; };
    QVector<Saved> saved;
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        Saved sv;
        sv.path = s.value(QStringLiteral("Path")).toString();
        sv.p.view = s.value(QStringLiteral("View"), sv.p.view).toInt();
        sv.p.sort = s.value(QStringLiteral("Sort"), sv.p.sort).toInt();
        sv.p.attr = s.value(QStringLiteral("Attribs"), sv.p.attr).toInt();
        sv.p.pattern = s.value(QStringLiteral("Pattern"), QStringLiteral("*")).toString();
        sv.p.split = s.value(QStringLiteral("Split"), -1).toInt();
        sv.p.mode = DirWindow::Mode(s.value(QStringLiteral("Mode"), 0).toInt());
        sv.p.pluses = s.value(QStringLiteral("Pluses"), false).toBool();
        sv.g = s.value(QStringLiteral("Geometry")).toRect();
        sv.max = s.value(QStringLiteral("Maximized"), false).toBool();
        saved << sv;
    }
    s.endArray();
    const QVariantMap dp = s.value(QStringLiteral("DrivePaths")).toMap();
    for (auto it = dp.begin(); it != dp.end(); ++it)
        m_drivePaths.insert(it.key(), it.value().toString());

    // as janelas são criadas depois que a janela principal tem tamanho
    QTimer::singleShot(0, this, [this, saved] {
        layoutFrame();
        if (saved.isEmpty()) {
            newWindow(QDir::homePath(), true);
            return;
        }
        for (const Saved &sv : saved) {
            QString path = QFileInfo(sv.path).isDir() ? sv.path : QDir::homePath();
            const int d = Drives::instance()->indexForPath(path);
            const QString root = d >= 0 ? Drives::instance()->list()[d].root : QStringLiteral("/");
            auto *w = new DirWindow(root, path, sv.p);
            QMdiSubWindow *sw = m_mdi->addSubWindow(w);
            sw->setAttribute(Qt::WA_DeleteOnClose);
            attach(w, sw);
            if (sv.g.isValid())
                sw->setGeometry(sv.g);
            if (sv.max)
                sw->showMaximized();
            else
                sw->show();
        }
        if (DirWindow *w = active())
            w->tree()->setFocus();
    });
}

void MainWindow::saveSettings()
{
    QSettings s;
    config().save();
    s.setValue(QStringLiteral("Settings/ToolBar"), m_showToolbar);
    s.setValue(QStringLiteral("Settings/DriveBar"), m_showDrivebar);
    s.setValue(QStringLiteral("Settings/StatusBar"), m_showStatus);
    s.setValue(QStringLiteral("Settings/Modern"), Theme::instance()->modern());
    s.setValue(QStringLiteral("Settings/ModernIcons"), ModernIcons::enabled());
    if (Theme::m().font != Theme::instance()->uiFont())
        s.setValue(QStringLiteral("Settings/Font"), Theme::m().font.toString());
    else
        s.remove(QStringLiteral("Settings/Font"));
    s.setValue(QStringLiteral("Window/Geometry"), normalGeometry());
    s.setValue(QStringLiteral("Window/Maximized"), isMaximized());
    if (DirWindow *w = active()) {
        if (!w->isSearch()) {
            s.setValue(QStringLiteral("Settings/View"), w->params().view);
            s.setValue(QStringLiteral("Settings/Sort"), w->params().sort);
            s.setValue(QStringLiteral("Settings/Attribs"), w->params().attr);
            s.setValue(QStringLiteral("Settings/Pluses"), w->params().pluses);
        }
    }
    s.remove(QStringLiteral("Windows"));
    s.beginWriteArray(QStringLiteral("Windows"));
    int i = 0;
    // a janela ativa por último, para voltar ativa
    QList<QMdiSubWindow *> wins = m_mdi->subWindowList(QMdiArea::ActivationHistoryOrder);
    for (QMdiSubWindow *sw : wins) {
        auto *w = qobject_cast<DirWindow *>(sw->widget());
        if (!w || w->isSearch())
            continue;
        s.setArrayIndex(i++);
        s.setValue(QStringLiteral("Path"), w->path());
        s.setValue(QStringLiteral("View"), w->params().view);
        s.setValue(QStringLiteral("Sort"), w->params().sort);
        s.setValue(QStringLiteral("Attribs"), w->params().attr);
        s.setValue(QStringLiteral("Pattern"), w->params().pattern);
        s.setValue(QStringLiteral("Split"), w->split());
        s.setValue(QStringLiteral("Mode"), int(w->mode()));
        s.setValue(QStringLiteral("Pluses"), w->params().pluses);
        s.setValue(QStringLiteral("Maximized"), sw->isMaximized());
        s.setValue(QStringLiteral("Geometry"), sw->isMaximized() ? QRect() : sw->geometry());
    }
    s.endArray();
    QVariantMap dp;
    for (auto it = m_drivePaths.begin(); it != m_drivePaths.end(); ++it)
        dp.insert(it.key(), it.value());
    s.setValue(QStringLiteral("DrivePaths"), dp);
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (config().saveSettings)
        saveSettings();
    else
        config().save();
    e->accept();
}

QString MainWindow::terminalCommand() const
{
    if (!config().terminal.isEmpty())
        return config().terminal;
    for (const char *t : {"konsole", "x-terminal-emulator", "gnome-terminal", "xfce4-terminal", "alacritty", "kitty", "xterm"}) {
        const QString p = QStandardPaths::findExecutable(QString::fromLatin1(t));
        if (!p.isEmpty())
            return p;
    }
    return QStringLiteral("xterm");
}

// ---------------------------------------------------------------- comandos: Arquivo

void MainWindow::cmdOpen()
{
    DirWindow *w = active();
    if (!w)
        return;
    if (w->treeHasFocus()) {
        w->tree()->expandOne();
        return;
    }
    const QStringList sel = w->dirPane()->selectedPaths(false);
    if (sel.size() == 1 && QFileInfo(sel.first()).isDir() && !w->isSearch()) {
        w->setPath(sel.first());
        return;
    }
    for (const QString &p : sel)
        openPath(p);
}

// Linha de comando de um .desktop (Exec=) com os arquivos no lugar de %f/%F/%u/%U
static QStringList desktopCommand(const QString &desktopId, const QStringList &files)
{
    const QString path = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, desktopId);
    QFile f(path);
    if (path.isEmpty() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    QString exec;
    bool entry = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith(QLatin1Char('[')))
            entry = line == QLatin1String("[Desktop Entry]");
        else if (entry && line.startsWith(QLatin1String("Exec="))) {
            exec = line.mid(5);
            break;
        }
    }
    if (exec.isEmpty())
        return {};
    QStringList out;
    bool used = false;
    for (const QString &tok : QProcess::splitCommand(exec)) {
        if (tok == QLatin1String("%f") || tok == QLatin1String("%u")) {
            out << files.first();
            used = true;
        } else if (tok == QLatin1String("%F") || tok == QLatin1String("%U")) {
            out << files;
            used = true;
        } else if (tok == QLatin1String("%i") || tok == QLatin1String("%c") || tok == QLatin1String("%k")) {
            continue;
        } else {
            QString t = tok;
            t.replace(QLatin1String("%%"), QLatin1String("%"));
            out << t;
        }
    }
    if (!used)
        out << files;
    return out;
}

void MainWindow::editFiles(const QStringList &files)
{
    QStringList cmd;
    // 1. editor configurado em Preferências adicionais
    if (!config().editor.isEmpty())
        cmd = QProcess::splitCommand(config().editor) + files;
    // 2. editor de texto padrão do sistema (xdg-mime: text/plain)
    if (cmd.isEmpty()) {
        QProcess q;
        q.start(QStringLiteral("xdg-mime"), {QStringLiteral("query"), QStringLiteral("default"), QStringLiteral("text/plain")});
        if (q.waitForFinished(3000)) {
            const QString id = QString::fromUtf8(q.readAllStandardOutput()).trimmed();
            if (!id.isEmpty())
                cmd = desktopCommand(id, files);
        }
    }
    // 3. editores conhecidos, o Kate primeiro
    if (cmd.isEmpty()) {
        for (const char *e : {"kate", "kwrite", "gnome-text-editor", "gedit", "mousepad", "xed", "featherpad"}) {
            const QString p = QStandardPaths::findExecutable(QString::fromLatin1(e));
            if (!p.isEmpty()) {
                cmd = QStringList{p} + files;
                break;
            }
        }
    }
    if (cmd.isEmpty() || !QProcess::startDetached(cmd.first(), cmd.mid(1), QFileInfo(files.first()).path()))
        QMessageBox::critical(this, QStringLiteral("Editar"),
                              QStringLiteral("Não foi possível abrir o editor de texto.\n\nEscolha um editor em Opções > Preferências adicionais."));
}

void MainWindow::cmdEdit()
{
    QStringList files;
    for (const QString &p : selection())
        if (!QFileInfo(p).isDir())
            files << p;
    if (files.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Editar"), QStringLiteral("Selecione um arquivo para editar."));
        return;
    }
    editFiles(files);
}

void MainWindow::cmdMove() { Dialogs::moveCopy(this, FileOps::Move, curDir(), selection()); }
void MainWindow::cmdCopy() { Dialogs::moveCopy(this, FileOps::Copy, curDir(), selection()); }
void MainWindow::cmdSymlink() { Dialogs::moveCopy(this, FileOps::Link, curDir(), selection()); }
void MainWindow::cmdHardlink() { Dialogs::moveCopy(this, FileOps::HardLink, curDir(), selection()); }
void MainWindow::cmdCopyClip() { FileOps::toClipboard(selection(), false); }
void MainWindow::cmdCopyPath()
{
    const QStringList sel = selection();
    if (!sel.isEmpty())
        QGuiApplication::clipboard()->setText(sel.join(QLatin1Char('\n')));
}
void MainWindow::cmdCutClip() { FileOps::toClipboard(selection(), true); }

void MainWindow::cmdPaste()
{
    DirWindow *w = active();
    if (w && !w->isSearch())
        FileOps::paste(this, w->path());
}

void MainWindow::cmdDelete()
{
    const QStringList sel = selection();
    if (!sel.isEmpty())
        Dialogs::deleteFiles(this, curDir(), sel);
}

void MainWindow::cmdRename()
{
    const QStringList sel = selection();
    if (!sel.isEmpty())
        Dialogs::moveCopy(this, FileOps::Rename, curDir(), sel);
}

void MainWindow::cmdProperties() { Dialogs::properties(this, selection()); }

void MainWindow::cmdRun()
{
    QString initial;
    DirWindow *w = active();
    if (w && !w->treeHasFocus()) {
        if (const FileEntry *e = w->dirPane()->caretEntry())
            if (!e->isDir)
                initial = e->name.contains(QLatin1Char(' ')) ? QLatin1Char('"') + e->path + QLatin1Char('"') : e->path;
    }
    Dialogs::run(this, curDir(), initial);
}

void MainWindow::cmdPrint() { Dialogs::print(this, curDir(), selection()); }

void MainWindow::cmdMakeDir()
{
    if (active() && !active()->isSearch())
        Dialogs::makeDir(this, curDir());
}

void MainWindow::cmdMakeFile()
{
    DirWindow *w = active();
    if (!w || w->isSearch())
        return;
    bool edit = false;
    const QString path = Dialogs::makeFile(this, w->path(), &edit);
    if (path.isEmpty())
        return;
    if (QFileInfo(path).path() == w->path())
        w->selectAfterLoad(QFileInfo(path).fileName());
    if (edit)
        editFiles({path});
}

void MainWindow::cmdSearch()
{
    QString title;
    QVector<FileEntry> results;
    if (!Dialogs::search(this, curDir(), &title, &results))
        return;
    DirWindow::Params p;
    if (DirWindow *w = active())
        p.view = w->params().view;
    auto *w = new DirWindow(title, results, p);
    QMdiSubWindow *sw = m_mdi->addSubWindow(w);
    sw->setAttribute(Qt::WA_DeleteOnClose);
    attach(w, sw);
    const QSize vs = m_mdi->viewport()->size();
    sw->setGeometry(20, 20, vs.width() * 3 / 4, vs.height() * 3 / 4);
    sw->show();
    w->dirPane()->setFocus();
}

void MainWindow::cmdSelect()
{
    if (DirWindow *w = active())
        Dialogs::selectFiles(this, w->dirPane());
}

void MainWindow::cmdStartBash()
{
    QProcess::startDetached(terminalCommand(), {QStringLiteral("-e"), QStringLiteral("bash")}, curDir());
}

void MainWindow::cmdStartTerminal()
{
    const QString t = terminalCommand();
    QStringList args;
    if (t.endsWith(QLatin1String("konsole")))
        args << QStringLiteral("--workdir") << curDir();
    QProcess::startDetached(t, args, curDir());
}

void MainWindow::cmdStartExplorer()
{
    QProcess::startDetached(QStringLiteral("xdg-open"), {curDir()});
}

void MainWindow::cmdGoto()
{
    const QString p = Dialogs::gotoDir(this, curDir());
    if (p.isEmpty())
        return;
    DirWindow *w = active();
    if (!w || w->isSearch()) {
        newWindow(p);
        return;
    }
    w->setPath(p);
    syncDriveSelection();
}

void MainWindow::cmdExit() { close(); }

// ---------------------------------------------------------------- Disco

void MainWindow::cmdConnect() { Dialogs::connections(this); }
void MainWindow::cmdDisconnect() { Dialogs::connections(this); }

void MainWindow::cmdSelectDrive()
{
    const int i = Dialogs::selectDrive(this, m_drivebar->current());
    if (i >= 0)
        changeDrive(i);
}

// ---------------------------------------------------------------- Árvore

void MainWindow::cmdExpandOne() { if (DirWindow *w = active()) w->tree()->expandOne(); }
void MainWindow::cmdExpandBranch() { if (DirWindow *w = active()) w->tree()->expandBranch(); }
void MainWindow::cmdExpandAll() { if (DirWindow *w = active()) w->tree()->expandAll(); }
void MainWindow::cmdCollapse() { if (DirWindow *w = active()) w->tree()->collapseBranch(); }
void MainWindow::cmdPluses()
{
    if (DirWindow *w = active())
        w->setPluses(!w->params().pluses);
}

// ---------------------------------------------------------------- Exibir

void MainWindow::cmdBoth() { if (DirWindow *w = active()) w->setMode(DirWindow::Both); }
void MainWindow::cmdTreeOnly() { if (DirWindow *w = active()) w->setMode(DirWindow::TreeOnly); }
void MainWindow::cmdDirOnly() { if (DirWindow *w = active()) w->setMode(DirWindow::DirOnly); }
void MainWindow::cmdSplit() { if (DirWindow *w = active()) w->beginKeyboardSplit(); }
void MainWindow::cmdViewName() { if (DirWindow *w = active()) w->setView(VIEW_NAMEONLY); updateMenus(); }
void MainWindow::cmdViewDetails() { if (DirWindow *w = active()) w->setView(VIEW_EVERYTHING); updateMenus(); }

void MainWindow::cmdViewOther()
{
    DirWindow *w = active();
    if (!w)
        return;
    int v = w->params().view & VIEW_EVERYTHING;
    if (Dialogs::partialDetails(this, &v))
        w->setView(v);
    updateMenus();
}

void MainWindow::cmdSortName() { if (DirWindow *w = active()) w->setSort(SORT_NAME); updateMenus(); }
void MainWindow::cmdSortType() { if (DirWindow *w = active()) w->setSort(SORT_TYPE); updateMenus(); }
void MainWindow::cmdSortSize() { if (DirWindow *w = active()) w->setSort(SORT_SIZE); updateMenus(); }
void MainWindow::cmdSortDate() { if (DirWindow *w = active()) w->setSort(SORT_DATE); updateMenus(); }
void MainWindow::cmdSortFDate() { if (DirWindow *w = active()) w->setSort(SORT_FDATE); updateMenus(); }

void MainWindow::cmdInclude()
{
    DirWindow *w = active();
    if (!w || w->isSearch())
        return;
    QString pat = w->pattern();
    int attr = w->params().attr;
    if (Dialogs::byFileType(this, &pat, &attr))
        w->setFilter(pat, attr);
}

// ---------------------------------------------------------------- Opções

void MainWindow::cmdConfirm() { Dialogs::confirmation(this); }

void MainWindow::cmdFont()
{
    bool ok = false;
    const QFont f = QFontDialog::getFont(&ok, Theme::m().font, this, QStringLiteral("Fonte"), QFontDialog::DontUseNativeDialog);
    if (ok) {
        Theme::instance()->setListFont(f);
        QSettings().setValue(QStringLiteral("Settings/Font"), f.toString());
    }
}

void MainWindow::cmdPrefs() { Dialogs::preferences(this); }

void MainWindow::cmdModern()
{
    // a fonte escolhida em Opções > Fonte volta à padrão do visual escolhido
    QSettings s;
    s.setValue(QStringLiteral("Settings/Modern"), aModern->isChecked());
    s.remove(QStringLiteral("Settings/Font"));
    Theme::instance()->setModern(aModern->isChecked());
}

void MainWindow::cmdModernIcons()
{
    QSettings().setValue(QStringLiteral("Settings/ModernIcons"), aModernIcons->isChecked());
    ModernIcons::setEnabled(aModernIcons->isChecked());
    for (QWidget *w : QApplication::allWidgets())
        w->update();
}

// "Compartilhar como": monta o menu do Purpose (KDE Connect, Bluetooth, e-mail, Imgur...)
// com os itens selecionados, do mesmo jeito que o Dolphin
void MainWindow::prepareShare()
{
    const QStringList sel = selection();
    QJsonArray urls;
    QString mime;
    static QMimeDatabase db;
    for (const QString &p : sel) {
        urls.append(QUrl::fromLocalFile(p).toString());
        const QString m = db.mimeTypeForFile(p).name();
        if (mime.isEmpty())
            mime = m;
        else if (mime != m) {
            // tipos diferentes: fica o grupo comum (image/*) ou qualquer coisa
            const QString g = m.section(QLatin1Char('/'), 0, 0);
            mime = mime.section(QLatin1Char('/'), 0, 0) == g ? g + QStringLiteral("/*") : QStringLiteral("application/octet-stream");
        }
    }
    auto *menu = static_cast<Purpose::Menu *>(m_shareMenu);
    menu->model()->setInputData(QJsonObject{{QStringLiteral("urls"), urls},
                                            {QStringLiteral("mimeType"), mime.isEmpty() ? QStringLiteral("application/octet-stream") : mime}});
    menu->model()->setPluginType(QStringLiteral("Export"));
    menu->reload();
    ModernIcons::setEnabled(ModernIcons::enabled());  // garante o tema de ícones do Plasma
    for (QAction *a : menu->actions()) {
        a->setIconVisibleInMenu(ModernIcons::enabled() || Theme::instance()->modern());
        a->setEnabled(!sel.isEmpty());
    }
}

void MainWindow::cmdShare()
{
    if (selection().isEmpty())
        return;
    m_shareMenu->popup(QCursor::pos());
}

void MainWindow::applyFonts()
{
    Theme *t = Theme::instance();
    QApplication::setFont(t->uiFont());
    QApplication::setFont(t->menuFont(), "QMenu");
    QApplication::setFont(t->menuFont(), "QMenuBar");
    QApplication::setFont(t->titleFont(), "QMdiSubWindowTitleBar");
    menuBar()->setFont(t->menuFont());
    for (QMdiSubWindow *sw : m_mdi->subWindowList()) {
        sw->setFont(t->titleFont());
        if (sw->widget())
            sw->widget()->setFont(t->uiFont());
    }
    m_status->setFont(t->uiFont());
    m_status->updateGeometry();
    m_toolbar->driveCombo()->setFont(t->uiFont());
    m_toolbar->setButtons(m_buttons);
}

void MainWindow::cmdToggleToolbar() { m_showToolbar = !m_showToolbar; applyBars(); }
void MainWindow::cmdToggleDrivebar() { m_showDrivebar = !m_showDrivebar; applyBars(); }
void MainWindow::cmdToggleStatus() { m_showStatus = !m_showStatus; applyBars(); updateStatus(); }
void MainWindow::cmdMinOnRun() { config().minOnRun = aMinOnRun->isChecked(); config().save(); }
void MainWindow::cmdIndexOnLaunch() { config().indexOnLaunch = aIndex->isChecked(); config().save(); }
void MainWindow::cmdSaveOnExit() { config().saveSettings = aSaveOnExit->isChecked(); config().save(); }
void MainWindow::cmdSaveNow() { saveSettings(); }

// ---------------------------------------------------------------- Segurança

void MainWindow::cmdOwner()
{
    const QStringList sel = selection();
    if (sel.isEmpty())
        return;
    QFileInfo fi(sel.first());
    QMessageBox::information(this, QStringLiteral("Proprietário"),
                             QStringLiteral("%1\n\nProprietário: %2\nGrupo: %3").arg(fi.filePath(), fi.owner(), fi.group()));
}

// ---------------------------------------------------------------- Janela

void MainWindow::cmdNewWindow()
{
    DirWindow *w = active();
    newWindow(w && !w->isSearch() ? w->path() : QDir::homePath());
}

void MainWindow::cmdCascade() { m_mdi->cascadeSubWindows(); }

void MainWindow::cmdTileH()
{
    // uma janela embaixo da outra
    const auto wins = m_mdi->subWindowList();
    QList<QMdiSubWindow *> vis;
    for (QMdiSubWindow *sw : wins)
        if (!sw->isMinimized())
            vis << sw;
    if (vis.isEmpty())
        return;
    const QSize vs = m_mdi->viewport()->size();
    const int h = vs.height() / vis.size();
    for (int i = 0; i < vis.size(); ++i) {
        vis[i]->showNormal();
        vis[i]->setGeometry(0, i * h, vs.width(), h);
    }
}

void MainWindow::cmdTileV()
{
    const auto wins = m_mdi->subWindowList();
    QList<QMdiSubWindow *> vis;
    for (QMdiSubWindow *sw : wins)
        if (!sw->isMinimized())
            vis << sw;
    if (vis.isEmpty())
        return;
    const QSize vs = m_mdi->viewport()->size();
    const int w = vs.width() / vis.size();
    for (int i = 0; i < vis.size(); ++i) {
        vis[i]->showNormal();
        vis[i]->setGeometry(i * w, 0, w, vs.height());
    }
}

void MainWindow::cmdArrange()
{
    // reposiciona as minimizadas no rodapé
    const QSize vs = m_mdi->viewport()->size();
    int x = 0;
    for (QMdiSubWindow *sw : m_mdi->subWindowList())
        if (sw->isMinimized()) {
            sw->move(x, vs.height() - sw->height());
            x += sw->width();
        }
}

void MainWindow::cmdRefresh()
{
    Drives::instance()->refresh();
    if (DirWindow *w = active())
        w->refresh();
    updateStatus();
}

// ---------------------------------------------------------------- Ajuda

void MainWindow::cmdHelp()
{
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Ajuda do Gerenciador de Arquivos"));
    box.setIconPixmap(Bitmaps::appIcon().pixmap(32, 32));
    box.setText(QStringLiteral(
        "<b>Gerenciador de Arquivos</b><br><br>"
        "<b>Unidades:</b> clique numa unidade para mostrá-la na janela ativa; clique duplo abre uma nova janela. "
        "\"~\" é a sua pasta pessoal.<br>"
        "<b>Árvore:</b> clique duplo (ou Enter) abre e fecha uma pasta; + expande um nível, * expande o ramo, "
        "Ctrl+* expande tudo, - recolhe.<br>"
        "<b>Lista:</b> Ctrl+clique e Shift+clique selecionam vários; Ctrl+/ seleciona tudo; Ctrl+\\ limpa a seleção; "
        "Backspace sobe um nível.<br>"
        "<b>Arrastar:</b> na mesma unidade move, em outra copia. Ctrl copia, Shift move, Alt (ou Ctrl+Shift) cria link.<br>"
        "<b>Teclas:</b> F7 mover, F8 copiar, F2 renomear, Del excluir, F11 link simbólico, F12 editar, F5 atualizar, "
        "Ctrl+G ir para diretório, Ctrl+F pesquisar, Alt+Enter propriedades, Tab alterna árvore, lista e unidades."));
    box.exec();
}

void MainWindow::cmdAbout() { Dialogs::about(this); }
