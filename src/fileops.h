// Operações de arquivo (wfcopy.c), arrastar e soltar (wfdrop.c) e configurações gerais.
#pragma once

#include <QDropEvent>
#include <QObject>
#include <QString>
#include <QStringList>

class QMimeData;
class QWidget;

struct Config {
    // Opções > Confirmação
    bool confirmDelete = true;
    bool confirmSubDel = true;
    bool confirmReplace = true;
    bool confirmMouse = true;
    bool confirmFormat = true;
    bool confirmSystem = true;
    // outras
    bool useTrash = true;
    bool minOnRun = false;
    bool saveSettings = true;
    bool indexOnLaunch = false;
    QString editor;
    QString terminal;

    void load();
    void save() const;
};

Config &config();

class FileOps : public QObject {
    Q_OBJECT
public:
    enum Op { Copy, Move, Link, HardLink, Delete, Rename };

    static FileOps *instance();
    static void setInteractive(bool on);   // false: erros sem caixas de mensagem (testes)
    static bool interactive();

    // Executa a operação; dest pode ser pasta ou novo nome (um único arquivo).
    static bool run(QWidget *parent, Op op, const QStringList &sources, const QString &dest);
    static bool mkdir(QWidget *parent, const QString &path);
    static bool createFile(QWidget *parent, const QString &path);

    // Arrastar e soltar
    static void startDrag(QWidget *source, const QStringList &paths);
    static QStringList pathsFromMime(const QMimeData *mime);
    static Qt::DropAction dropActionFor(const QDropEvent *e, const QStringList &paths, const QString &target);
    static void acceptDrag(QDragMoveEvent *e, const QString &target);
    // Confirma a ação do mouse (se configurado) e executa
    static void handleDrop(QWidget *parent, const QStringList &paths, const QString &target, Qt::DropAction act);

    // Área de transferência
    static void toClipboard(const QStringList &paths, bool cut);
    static void paste(QWidget *parent, const QString &targetDir);
    static bool canPaste();

    static bool sameDevice(const QString &a, const QString &b);

signals:
    void changed(const QStringList &dirs);   // pastas que mudaram

private:
    FileOps() = default;
};
