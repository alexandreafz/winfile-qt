// Leitura de pastas e formatação de números/datas (equivalente a wfdirrd.c / numfmt.c).
#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

// Opções de exibição (winfile.h)
enum ViewFlags {
    VIEW_NAMEONLY = 0x0000,
    VIEW_SIZE = 0x0002,
    VIEW_DATE = 0x0004,
    VIEW_TIME = 0x0008,
    VIEW_FLAGS = 0x0010,
    VIEW_PLUSES = 0x0020,
    VIEW_EVERYTHING = VIEW_SIZE | VIEW_TIME | VIEW_DATE | VIEW_FLAGS,
};

enum SortOrder { SORT_NAME = 1, SORT_TYPE = 2, SORT_SIZE = 3, SORT_DATE = 4, SORT_FDATE = 5 };

// Filtro "Por tipo de arquivo" (ATTR_DIR, ATTR_PROGRAMS...)
enum AttrFilter {
    ATTR_DIRS = 0x01,
    ATTR_PROGS = 0x02,
    ATTR_DOCS = 0x04,
    ATTR_OTHERS = 0x08,
    ATTR_HS = 0x10,        // mostrar ocultos
    ATTR_JUNCTION = 0x20,  // mostrar links simbólicos para pastas
    ATTR_DEFAULT = ATTR_DIRS | ATTR_PROGS | ATTR_DOCS | ATTR_OTHERS | ATTR_JUNCTION,
};

struct FileEntry {
    QString name;
    QString path;
    qint64 size = 0;
    QDateTime mtime;
    uint mode = 0;        // st_mode
    bool isDir = false;
    bool isLink = false;
    bool isUp = false;    // ".."
    bool hidden = false;
    bool readOnly = false;
    int bitmap = 2;       // BitmapIndex
};

namespace FsUtil {
QVector<FileEntry> readDir(const QString &dir, const QString &pattern, int attrFilter, int sort, QString *error, bool withUp = true);
void sortEntries(QVector<FileEntry> &v, int sort);
bool matchesPattern(const QString &name, const QString &pattern);  // "*.txt;*.md"
bool isProgram(const FileEntry &e);
bool isDocument(const QString &path);
FileEntry entryFor(const QString &path);

QString groupDigits(qint64 n);            // 1.234.567
QString shortSize(qint64 n);              // 26,7 GB / 516 bytes
QString dateText(const QDateTime &t);     // 19/10/2026
QString timeText(const QDateTime &t);     // 14:30:05
QString attrText(const FileEntry &e);     // rwxr-xr-x
QString joinPath(const QString &dir, const QString &name);
QString parentOf(const QString &path);
QString uniqueName(const QString &dir, const QString &name);
QString uniqueNewName(const QString &dir, const QString &name);  // "Novo documento (2).txt"
}
