// Teste da interface: abre a janela principal e executa os comandos principais.
#include "../src/dirpane.h"
#include "../src/dirwindow.h"
#include "../src/drivebar.h"
#include "../src/drives.h"
#include "../src/fileops.h"
#include "../src/mainwindow.h"
#include "../src/theme.h"
#include "../src/toolbar.h"
#include "../src/treepane.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QLineEdit>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QPushButton>
#include <QSettings>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static void write(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(data);
}

static QAction *action(QWidget *w, const QString &text)
{
    for (QAction *a : w->findChildren<QAction *>())
        if (a->text().section(QLatin1Char('\t'), 0, 0) == text)
            return a;
    std::fprintf(stderr, "ação não encontrada: %s\n", qPrintable(text));
    return nullptr;
}

// aceita automaticamente qualquer diálogo modal (clica OK/Sim)
static QTimer *autoAccept()
{
    QTimer *t = new QTimer(qApp);
    QObject::connect(t, &QTimer::timeout, [] {
        QWidget *m = QApplication::activeModalWidget();
        if (!m)
            return;
        for (const char *id : {"IDOK", "IDYES"})
            if (auto *b = m->findChild<QPushButton *>(QString::fromLatin1(id))) {
                b->click();
                return;
            }
    });
    t->start(50);
    return t;
}

static DirWindow *activeDir(QMdiArea *mdi)
{
    QMdiSubWindow *sw = mdi->activeSubWindow();
    if (!sw && !mdi->subWindowList().isEmpty())
        sw = mdi->subWindowList().last();
    return sw ? qobject_cast<DirWindow *>(sw->widget()) : nullptr;
}

// quando o diálogo modal aparecer, preenche IDD_NAME e clica OK
static void fillWhenModal(const QString &text)
{
    QTimer *t = new QTimer(qApp);
    QObject::connect(t, &QTimer::timeout, [t, text] {
        if (QWidget *m = QApplication::activeModalWidget())
            if (auto *e = m->findChild<QLineEdit *>("IDD_NAME")) {
                e->setText(text);
                m->findChild<QPushButton *>("IDOK")->click();
                t->deleteLater();
            }
    });
    t->start(30);
}

static void dumpModal()
{
    QTimer *t = new QTimer(qApp);
    QObject::connect(t, &QTimer::timeout, [] {
        if (QWidget *m = QApplication::activeModalWidget()) {
            std::fprintf(stderr, "modal aberto: %s %s\n", m->metaObject()->className(), qPrintable(m->windowTitle()));
            m->close();
        }
    });
    t->start(2000);
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/.config").toLocal8Bit());
    QApplication app(argc, argv);
    QApplication::setOrganizationName("winfile-qt");
    QApplication::setApplicationName("winfile");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QFontDatabase::addApplicationFont(":/fonts/winsans.ttf");
    QApplication::setStyle(QStyleFactory::create("Windows"));
    QApplication::setPalette(Theme::instance()->palette());
    Theme::instance()->setListFont(Theme::instance()->uiFont());

    const QString h = home.path();
    write(h + "/docs/b.txt", "BBB");
    write(h + "/docs/deep/c.txt", "CCC");
    write(h + "/docs/z.bin", QByteArray(5000, 'x'));
    write(h + "/run.sh", "#!/bin/sh\n");
    QFile::setPermissions(h + "/run.sh", QFile::permissions(h + "/run.sh") | QFile::ExeOwner);
    QDir().mkpath(h + "/dest");
    // atalhos do Dolphin: um válido, um oculto e um que não é pasta local
    QDir().mkpath(h + "/Lugar");
    QDir().mkpath(h + "/Oculto");
    write(h + "/.local/share/user-places.xbel",
          "<?xml version=\"1.0\"?>\n<xbel>\n"
          " <bookmark href=\"file://" + h.toUtf8() + "/Lugar\"><title>Meu lugar</title></bookmark>\n"
          " <bookmark href=\"file://" + h.toUtf8() + "/Oculto\"><title>Oculto</title><info><metadata owner=\"http://www.kde.org\"><IsHidden>true</IsHidden></metadata></info></bookmark>\n"
          " <bookmark href=\"trash:/\"><title>Lixeira</title></bookmark>\n"
          "</xbel>\n");
    for (int i = 0; i < 60; ++i)
        write(h + QString("/muitos/arquivo%1.txt").arg(i, 2, 10, QLatin1Char('0')), "x");

    dumpModal();
    MainWindow mw;
    mw.resize(800, 560);
    mw.show();
    QTest::qWait(400);
    auto *mdi = mw.findChild<QMdiArea *>();
    CHECK(mdi && mdi->subWindowList().size() == 1);
    DirWindow *w = activeDir(mdi);
    CHECK(w);
    if (!w)
        return 1;
    CHECK(w->path() == h);
    CHECK(w->windowTitle().startsWith(h + "/*"));

    // navegar pela árvore
    w->setPath(h + "/docs");
    QTest::qWait(50);
    bool hasB = false;
    for (const FileEntry &e : w->dirPane()->entries())
        hasB |= e.name == "b.txt";
    CHECK(hasB);
    CHECK(w->tree()->currentPath() == h + "/docs");

    // teclado na lista: Home, Down até "deep", Enter entra
    w->dirPane()->setFocus();
    QTest::keyClick(w->dirPane(), Qt::Key_Home);
    w->dirPane()->selectByName("deep");
    QTest::keyClick(w->dirPane(), Qt::Key_Return);
    QTest::qWait(50);
    CHECK(w->path() == h + "/docs/deep");
    QTest::keyClick(w->dirPane(), Qt::Key_Backspace);
    QTest::qWait(50);
    CHECK(w->path() == h + "/docs");

    // raiz da unidade não tem ".."
    w->setPath(h);
    QTest::qWait(50);
    CHECK(w->dirPane()->entries().isEmpty() || !w->dirPane()->entries().first().isUp);

    // modos de exibição e classificação
    action(&mw, "Somente á&rvore")->trigger();
    CHECK(w->mode() == DirWindow::TreeOnly);
    action(&mw, "Somente &diretório")->trigger();
    CHECK(w->mode() == DirWindow::DirOnly);
    action(&mw, "Á&rvore e diretório")->trigger();
    CHECK(w->mode() == DirWindow::Both);
    w->setPath(h + "/muitos");
    action(&mw, "&Nome")->trigger();
    CHECK((w->params().view & VIEW_EVERYTHING) == 0);
    QTest::qWait(100);
    mw.grab().save(h + "/../winfile_test_nome.png");
    action(&mw, "&Todos os detalhes")->trigger();
    CHECK((w->params().view & VIEW_EVERYTHING) == VIEW_EVERYTHING);
    w->setPath(h + "/docs");
    action(&mw, "Classificar por ta&manho")->trigger();
    CHECK(w->params().sort == SORT_SIZE);
    {
        // z.bin (5000 bytes) antes de b.txt
        int iz = -1, ib = -1, i = 0;
        for (const FileEntry &e : w->dirPane()->entries()) {
            if (e.name == "z.bin") iz = i;
            if (e.name == "b.txt") ib = i;
            ++i;
        }
        CHECK(iz >= 0 && ib >= 0 && iz < ib);
    }
    action(&mw, "Classificar por &nome")->trigger();

    // árvore: expandir tudo / indicar ramos
    w->tree()->setFocus();
    action(&mw, "Expandir &tudo")->trigger();
    action(&mw, "&Indicar ramos expansíveis")->trigger();
    CHECK(w->params().pluses);
    QTest::qWait(50);

    // área de transferência: copiar b.txt e colar em dest
    w->dirPane()->setFocus();
    w->dirPane()->selectByName("b.txt");
    action(&mw, "Copiar para a área de &transferência")->trigger();
    w->setPath(h + "/dest");
    w->dirPane()->setFocus();
    config().confirmReplace = false;
    action(&mw, "Co&lar")->trigger();
    QTest::qWait(600);  // a lista se atualiza 300 ms depois da mudança
    CHECK(QFile::exists(h + "/dest/b.txt"));

    // excluir com o diálogo (aceito automaticamente)
    config().confirmDelete = false;
    config().useTrash = false;
    QTimer *acc = autoAccept();
    w->dirPane()->selectByName("b.txt");
    CHECK(w->dirPane()->selectedPaths() == QStringList{h + "/dest/b.txt"});
    action(&mw, "E&xcluir...")->trigger();
    QTest::qWait(300);
    delete acc;
    CHECK(!QFile::exists(h + "/dest/b.txt"));

    // criar diretório pelo diálogo
    {
        fillWhenModal("criada");
        action(&mw, "Criar d&iretório...")->trigger();
        QTest::qWait(300);
        CHECK(QFileInfo(h + "/dest/criada").isDir());
    }

    // nova janela e lado a lado
    action(&mw, "&Nova janela")->trigger();
    QTest::qWait(100);
    CHECK(mdi->subWindowList().size() == 2);
    action(&mw, "&Lado a lado na vertical")->trigger();
    action(&mw, "&Cascata")->trigger();

    // trocar de unidade pela barra (unidade 1 = "/")
    DriveBar *bar = mw.findChild<DriveBar *>();
    QMetaObject::invokeMethod(bar, "driveActivated", Q_ARG(int, 1));
    QTest::qWait(100);
    CHECK(activeDir(mdi) && activeDir(mdi)->root() == "/");

    // Editar: abre o arquivo selecionado no editor configurado (na janela ativa)
    {
        write(h + "/editor.sh", "#!/bin/sh\necho \"$@\" > \"$HOME/editado.txt\"\n");
        QFile::setPermissions(h + "/editor.sh", QFile::permissions(h + "/editor.sh") | QFile::ExeOwner);
        config().editor = h + "/editor.sh";
        DirWindow *a = activeDir(mdi);
        for (QMdiSubWindow *sw : mdi->subWindowList())
            if (sw->widget() == a)
                mdi->setActiveSubWindow(sw);
        a->setPath(h + "/docs");
        QTest::qWait(400);
        // clique no 3º item (.., deep, b.txt)
        const int dy = Theme::m().dyFileName;
        QTest::mouseClick(a->dirPane()->viewport(), Qt::LeftButton, {}, QPoint(30, dy * 2 + dy / 2));
        CHECK(a->dirPane()->selectedPaths() == QStringList{h + "/docs/b.txt"});
        action(&mw, "E&ditar")->trigger();
        QTest::qWait(800);
        QFile f(h + "/editado.txt");
        CHECK(f.open(QIODevice::ReadOnly) && f.readAll().trimmed() == (h + "/docs/b.txt").toUtf8());

        // menu de contexto vindo da lista de OUTRA janela (não ativa): usa o arquivo clicado
        QFile::remove(h + "/editado.txt");
        w->setPath(h + "/docs");
        QTest::qWait(400);
        w->dirPane()->selectByName("z.bin");
        QMetaObject::invokeMethod(w, "contextMenuRequested", Q_ARG(QPoint, QPoint(10, 10)), Q_ARG(bool, false));
        QTest::qWait(100);
        action(&mw, "E&ditar")->trigger();
        if (QWidget *popup = QApplication::activePopupWidget())
            popup->close();
        QTest::qWait(800);
        QFile g(h + "/editado.txt");
        CHECK(g.open(QIODevice::ReadOnly) && g.readAll().trimmed() == (h + "/docs/z.bin").toUtf8());

        // Criar arquivo em branco (sem abrir o editor)
        QFile::remove(h + "/editado.txt");
        QSettings().setValue("Settings/EditNewFile", false);
        DirWindow *c = activeDir(mdi);
        fillWhenModal("vazio.txt");
        action(&mw, "Criar arqui&vo...")->trigger();
        QTest::qWait(600);
        CHECK(QFileInfo(c->path() + "/vazio.txt").isFile() && QFileInfo(c->path() + "/vazio.txt").size() == 0);
        CHECK(c->dirPane()->selectedPaths() == QStringList{c->path() + "/vazio.txt"});
        CHECK(!QFile::exists(h + "/editado.txt"));
    }

    // visual moderno: liga e desliga em tempo real
    action(&mw, "&Visual moderno")->trigger();
    QTest::qWait(100);
    CHECK(Theme::instance()->modern());
    {
        // os atalhos entram só na lista de unidades, depois de um separador
        DriveCombo *combo = mw.findChild<DriveCombo *>();
        QStringList places;
        int placeIdx = -1;
        for (int i = 0; i < combo->count(); ++i) {
            const QString p = combo->itemData(i, DriveCombo::PlacePathRole).toString();
            if (!p.isEmpty()) {
                places << p;
                placeIdx = i;
            }
        }
        CHECK(places == QStringList{h + "/Lugar"});
        CHECK(placeIdx > 0 && combo->itemText(placeIdx) == "Meu lugar");
        CHECK(combo->count() == Drives::instance()->list().size() + 2);   // + separador + atalho
        for (const Drive &d : Drives::instance()->list())
            CHECK(!d.root.isEmpty());   // a barra de unidades não ganhou nada
        // escolher o atalho leva a janela ativa para a pasta
        emit combo->activated(placeIdx);
        QTest::qWait(100);
        CHECK(activeDir(mdi) && activeDir(mdi)->path() == h + "/Lugar");
    }
    CHECK(Theme::m().font.family() != "Winfile Sans Serif");
    mw.grab().save(h + "/../winfile_test_moderno.png");
    action(&mw, "&Visual moderno")->trigger();
    QTest::qWait(100);
    CHECK(!Theme::instance()->modern());
    {
        DriveCombo *combo = mw.findChild<DriveCombo *>();
        CHECK(combo->count() == Drives::instance()->list().size());   // clássico: só unidades
    }
    CHECK(Theme::m().font.family() == "Winfile Sans Serif");

    // estresse: trocar de unidade muitas vezes e apagar a pasta aberta na árvore
    {
        DriveBar *db = mw.findChild<DriveBar *>();
        const int n = Drives::instance()->list().size();
        for (int i = 0; i < 40; ++i) {
            QMetaObject::invokeMethod(db, "driveActivated", Q_ARG(int, i % n));
            QTest::qWait(5);
        }
        QMetaObject::invokeMethod(db, "driveActivated", Q_ARG(int, 0));   // "~" = HOME do teste
        QTest::qWait(50);
        DirWindow *a = activeDir(mdi);
        QDir().mkpath(h + "/some/sub");
        a->setPath(h + "/some/sub");
        a->tree()->refresh();
        QTest::qWait(50);
        QDir(h + "/some").removeRecursively();
        a->tree()->refresh();          // o nó atual foi apagado
        a->refresh();
        QTest::qWait(400);
        CHECK(QFileInfo(a->tree()->currentPath()).isDir());
        for (int i = 0; i < 20; ++i) {
            QMetaObject::invokeMethod(db, "driveActivated", Q_ARG(int, i % n));
            QTest::qWait(5);
        }
    }

    // atualizar e fechar
    action(&mw, "&Atualizar")->trigger();
    QTest::qWait(100);
    mw.grab().save(h + "/../winfile_test_final.png");
    mw.close();
    CHECK(QFile::exists(h + "/.config/winfile-qt/winfile.ini"));

    if (failures)
        std::fprintf(stderr, "%d falha(s)\n", failures);
    else
        std::printf("teste da interface passou\n");
    return failures ? 1 : 0;
}
