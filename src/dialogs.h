// Comandos que abrem diálogos (wfdlgs.c, wfdlgs2.c, wfdlgs3.c, wfsearch.c, wfgoto.cpp)
#pragma once

#include "fileops.h"
#include "fsutil.h"

#include <QString>
#include <QStringList>

class QWidget;
class DirPane;

namespace Dialogs {
// Mover/Copiar/Link/Hardlink/Renomear. Retorna false se cancelado.
bool moveCopy(QWidget *parent, FileOps::Op op, const QString &curDir, const QStringList &sel);
bool deleteFiles(QWidget *parent, const QString &curDir, const QStringList &sel);
bool makeDir(QWidget *parent, const QString &curDir);
// Cria um arquivo vazio; devolve o caminho criado (vazio se cancelado). *openInEditor = caixa marcada
QString makeFile(QWidget *parent, const QString &curDir, bool *openInEditor);
void selectFiles(QWidget *parent, DirPane *pane);
void run(QWidget *parent, const QString &curDir, const QString &initial);
bool search(QWidget *parent, const QString &curDir, QString *pattern, QVector<FileEntry> *results);
void properties(QWidget *parent, const QStringList &sel);
bool partialDetails(QWidget *parent, int *view);
bool byFileType(QWidget *parent, QString *pattern, int *attr);
void confirmation(QWidget *parent);
QString gotoDir(QWidget *parent, const QString &curDir);
bool preferences(QWidget *parent);
void about(QWidget *parent);
int selectDrive(QWidget *parent, int current);
void connections(QWidget *parent);
void print(QWidget *parent, const QString &curDir, const QStringList &sel);
}
