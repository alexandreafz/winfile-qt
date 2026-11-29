// Gerenciador de Arquivos do Windows (winfile) — porte para Linux em C++/Qt6.
#include "bitmaps.h"
#include "dialogs.h"
#include "dlgloader.h"
#include "mainwindow.h"
#include "modicons.h"
#include "theme.h"

#include <QApplication>
#include <QTimer>
#include <QFontDatabase>
#include <QSettings>
#include <QStyleFactory>

int main(int argc, char *argv[])
{
    // o tema do Plasma não deve mudar o visual clássico
    // (só para este processo: os programas abertos daqui recebem o valor original)
    const bool hadTheme = qEnvironmentVariableIsSet("QT_QPA_PLATFORMTHEME");
    const QByteArray oldTheme = qgetenv("QT_QPA_PLATFORMTHEME");
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    QApplication::setAttribute(Qt::AA_DontShowIconsInMenus);
    QApplication app(argc, argv);
    if (hadTheme)
        qputenv("QT_QPA_PLATFORMTHEME", oldTheme);
    else
        qunsetenv("QT_QPA_PLATFORMTHEME");
    QApplication::setOrganizationName(QStringLiteral("winfile-qt"));
    QApplication::setApplicationName(QStringLiteral("winfile"));
    QApplication::setApplicationDisplayName(QString());
    QApplication::setDesktopFileName(QStringLiteral("winfile-qt"));
    QSettings::setDefaultFormat(QSettings::IniFormat);

    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/winsans.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/winsansbd.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/tahoma.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/tahomabd.ttf"));

    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Windows")));
    {
        QSettings s;
        Theme::instance()->setScheme(Theme::Scheme(s.value(QStringLiteral("Settings/Scheme"), int(Theme::NT4)).toInt()));
        Theme::instance()->setModern(s.value(QStringLiteral("Settings/Modern"), false).toBool());
        ModernIcons::setEnabled(s.value(QStringLiteral("Settings/ModernIcons"), false).toBool());
        if (!s.contains(QStringLiteral("Settings/Font")))
            Theme::instance()->setListFont(Theme::instance()->uiFont());
    }
    QApplication::setPalette(Theme::instance()->palette());
    QApplication::setFont(Theme::instance()->uiFont());
    QApplication::setFont(Theme::instance()->menuFont(), "QMenu");
    QApplication::setFont(Theme::instance()->menuFont(), "QMenuBar");
    QApplication::setFont(Theme::instance()->titleFont(), "QMdiSubWindowTitleBar");
    QApplication::setWindowIcon(Bitmaps::appIcon());
    QApplication::setEffectEnabled(Qt::UI_AnimateMenu, false);
    QApplication::setEffectEnabled(Qt::UI_AnimateCombo, false);
    QApplication::setEffectEnabled(Qt::UI_FadeMenu, false);

    MainWindow w;
    w.show();

    // WINFILE_TEST_DIALOG=NOME: abre um diálogo do .dlg (para conferir o desenho)
    const QString testDlg = qEnvironmentVariable("WINFILE_TEST_DIALOG");
    if (!testDlg.isEmpty())
        QTimer::singleShot(600, &w, [&w, testDlg] {
            if (testDlg == QLatin1String("ABOUTDLG")) {
                Dialogs::about(&w);
                return;
            }
            auto *d = new ResDialog(testDlg, &w);
            d->setModal(true);
            d->show();
        });

    // WINFILE_SCREENSHOT=arquivo.png: salva uma captura da janela e sai (para testes)
    const QString shot = qEnvironmentVariable("WINFILE_SCREENSHOT");
    if (!shot.isEmpty()) {
        QTimer::singleShot(qEnvironmentVariableIntValue("WINFILE_SHOT_DELAY") > 0 ? qEnvironmentVariableIntValue("WINFILE_SHOT_DELAY") : 1500, &w, [&w, shot] {
            QWidget *target = QApplication::activeModalWidget() ? QApplication::activeModalWidget() : &w;
            target->grab().save(shot);
            if (qEnvironmentVariableIsSet("WINFILE_SHOT_PARTS"))
                for (QWidget *c : w.findChildren<QWidget *>())
                    if (!c->objectName().isEmpty())
                        c->grab().save(shot + QLatin1Char('.') + c->objectName() + QStringLiteral(".png"));
            QApplication::exit(0);
        });
    }
    return app.exec();
}
