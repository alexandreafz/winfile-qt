#include "fsutil.h"

#include "bitmaps.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QRegularExpression>

#include <sys/stat.h>

namespace FsUtil {

static QCollator &collator()
{
    static QCollator c = [] {
        QCollator x(QLocale(QLocale::Portuguese, QLocale::Brazil));
        x.setCaseSensitivity(Qt::CaseInsensitive);
        x.setNumericMode(false);
        return x;
    }();
    return c;
}

bool matchesPattern(const QString &name, const QString &pattern)
{
    const QString p = pattern.trimmed();
    if (p.isEmpty() || p == QLatin1String("*") || p == QLatin1String("*.*"))
        return true;
    for (const QString &part : p.split(QRegularExpression(QStringLiteral("[;\\s]+")), Qt::SkipEmptyParts)) {
        QString w = part;
        // "*.*" do DOS também casa arquivos sem extensão
        if (w == QLatin1String("*.*"))
            return true;
        if (w.endsWith(QLatin1String(".*")) && !name.contains(QLatin1Char('.'))) {
            QRegularExpression re(QRegularExpression::wildcardToRegularExpression(w.left(w.size() - 2)),
                                  QRegularExpression::CaseInsensitiveOption);
            if (re.match(name).hasMatch())
                return true;
        }
        QRegularExpression re(QRegularExpression::wildcardToRegularExpression(w),
                              QRegularExpression::CaseInsensitiveOption);
        if (re.match(name).hasMatch())
            return true;
    }
    return false;
}

bool isProgram(const FileEntry &e)
{
    if (e.isDir)
        return false;
    if (e.mode & (S_IXUSR | S_IXGRP | S_IXOTH))
        return true;
    const QString suf = QFileInfo(e.name).suffix().toLower();
    static const QStringList progs = {QStringLiteral("exe"), QStringLiteral("com"), QStringLiteral("bat"),
                                      QStringLiteral("sh"), QStringLiteral("appimage"), QStringLiteral("desktop")};
    return progs.contains(suf);
}

bool isDocument(const QString &path)
{
    static QMimeDatabase db;
    const QMimeType t = db.mimeTypeForFile(path, QMimeDatabase::MatchExtension);
    return t.isValid() && !t.isDefault();
}

static void classify(FileEntry &e)
{
    if (e.isUp)
        e.bitmap = BM_IND_DIRUP;
    else if (e.isDir)
        e.bitmap = e.isLink ? BM_IND_CLOSEREPARSE : BM_IND_CLOSE;
    else if (e.isLink)
        e.bitmap = BM_IND_FILREPARSE;
    else if (e.hidden)
        e.bitmap = BM_IND_RO;
    else if (isProgram(e))
        e.bitmap = BM_IND_APP;
    else if (isDocument(e.path))
        e.bitmap = BM_IND_DOC;
    else
        e.bitmap = BM_IND_FIL;
}

FileEntry entryFor(const QString &path)
{
    FileEntry e;
    QFileInfo fi(path);
    e.name = fi.fileName();
    e.path = path;
    e.isLink = fi.isSymLink();
    e.isDir = fi.isDir();
    e.size = e.isDir ? 0 : fi.size();
    e.mtime = fi.lastModified();
    e.hidden = e.name.startsWith(QLatin1Char('.'));
    e.readOnly = !fi.isWritable();
    struct stat st;
    if (::stat(QFile::encodeName(path).constData(), &st) == 0)
        e.mode = st.st_mode;
    classify(e);
    return e;
}

void sortEntries(QVector<FileEntry> &v, int sort)
{
    std::stable_sort(v.begin(), v.end(), [sort](const FileEntry &a, const FileEntry &b) {
        if (a.isUp != b.isUp)
            return a.isUp;
        if (a.isDir != b.isDir)
            return a.isDir;
        if (a.isDir)  // pastas sempre por nome
            return collator().compare(a.name, b.name) < 0;
        switch (sort) {
        case SORT_TYPE: {
            int c = collator().compare(QFileInfo(a.name).suffix(), QFileInfo(b.name).suffix());
            if (c)
                return c < 0;
            break;
        }
        case SORT_SIZE:
            if (a.size != b.size)
                return a.size > b.size;
            break;
        case SORT_DATE:
            if (a.mtime != b.mtime)
                return a.mtime > b.mtime;
            break;
        case SORT_FDATE:
            if (a.mtime != b.mtime)
                return a.mtime < b.mtime;
            break;
        default:
            break;
        }
        return collator().compare(a.name, b.name) < 0;
    });
}

QVector<FileEntry> readDir(const QString &dir, const QString &pattern, int attr, int sort, QString *error, bool withUp)
{
    QVector<FileEntry> out;
    QDir d(dir);
    if (!d.exists() || !QFileInfo(dir).isReadable()) {
        if (error)
            *error = QStringLiteral("Acesso negado.");
        return out;
    }
    if (withUp && dir != QLatin1String("/")) {
        FileEntry up;
        up.name = QStringLiteral("..");
        up.path = parentOf(dir);
        up.isUp = up.isDir = true;
        classify(up);
        out.append(up);
    }
    QDir::Filters f = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (attr & ATTR_HS)
        f |= QDir::Hidden;
    const QFileInfoList list = d.entryInfoList(f, QDir::NoSort);
    for (const QFileInfo &fi : list) {
        FileEntry e;
        e.name = fi.fileName();
        e.path = fi.absoluteFilePath();
        e.isLink = fi.isSymLink();
        e.isDir = fi.isDir();
        e.size = e.isDir ? 0 : (e.isLink && !fi.exists() ? 0 : fi.size());
        e.mtime = fi.lastModified();
        e.hidden = e.name.startsWith(QLatin1Char('.'));
        e.readOnly = !fi.isWritable();
        e.mode = uint(fi.permissions());
        struct stat st;
        if (::lstat(QFile::encodeName(e.path).constData(), &st) == 0) {
            e.mode = st.st_mode;
            if (e.isLink) {
                struct stat st2;
                if (::stat(QFile::encodeName(e.path).constData(), &st2) == 0)
                    e.mode = (st2.st_mode & ~S_IFMT) | (st2.st_mode & S_IFMT);
            }
        }
        if (e.isDir) {
            if (!(attr & ATTR_DIRS))
                continue;
            if (e.isLink && !(attr & ATTR_JUNCTION))
                continue;
        } else {
            if (!matchesPattern(e.name, pattern))
                continue;
        }
        classify(e);
        if (!e.isDir) {
            const bool prog = e.bitmap == BM_IND_APP;
            const bool doc = e.bitmap == BM_IND_DOC;
            if (prog && !(attr & ATTR_PROGS))
                continue;
            if (doc && !(attr & ATTR_DOCS))
                continue;
            if (!prog && !doc && !(attr & ATTR_OTHERS))
                continue;
        }
        out.append(e);
    }
    sortEntries(out, sort);
    return out;
}

QString groupDigits(qint64 n)
{
    QString s = QString::number(n);
    for (int i = s.size() - 3; i > 0; i -= 3)
        s.insert(i, QLatin1Char('.'));
    return s;
}

QString shortSize(qint64 n)
{
    // ShortSizeFormat: três algarismos significativos
    static const char *units[] = {"KB", "MB", "GB", "TB", "PB"};
    if (n < 1024)
        return QStringLiteral("%1 bytes").arg(n);
    double v = double(n);
    int u = -1;
    while (v >= 1024.0 && u < 4) {
        v /= 1024.0;
        ++u;
    }
    int dec = v >= 100 ? 0 : (v >= 10 ? 1 : 2);
    QString s = QString::number(v, 'f', dec);
    if (dec > 0) {
        while (s.endsWith(QLatin1Char('0')))
            s.chop(1);
        if (s.endsWith(QLatin1Char('.')))
            s.chop(1);
    }
    s.replace(QLatin1Char('.'), QLatin1Char(','));
    return s + QString::fromLatin1(units[u]);
}

QString dateText(const QDateTime &t)
{
    return t.toString(QStringLiteral("dd/MM/yyyy"));
}

QString timeText(const QDateTime &t)
{
    return t.toString(QStringLiteral("HH:mm:ss"));
}

QString attrText(const FileEntry &e)
{
    QString s;
    const uint m = e.mode;
    const uint bits[9] = {S_IRUSR, S_IWUSR, S_IXUSR, S_IRGRP, S_IWGRP, S_IXGRP, S_IROTH, S_IWOTH, S_IXOTH};
    const char ch[9] = {'r', 'w', 'x', 'r', 'w', 'x', 'r', 'w', 'x'};
    for (int i = 0; i < 9; ++i)
        s += (m & bits[i]) ? QLatin1Char(ch[i]) : QLatin1Char('-');
    return s;
}

QString joinPath(const QString &dir, const QString &name)
{
    if (dir.endsWith(QLatin1Char('/')))
        return dir + name;
    return dir + QLatin1Char('/') + name;
}

QString parentOf(const QString &path)
{
    if (path == QLatin1String("/"))
        return path;
    QString p = path;
    while (p.size() > 1 && p.endsWith(QLatin1Char('/')))
        p.chop(1);
    int i = p.lastIndexOf(QLatin1Char('/'));
    return i <= 0 ? QStringLiteral("/") : p.left(i);
}

QString uniqueNewName(const QString &dir, const QString &name)
{
    if (!QFileInfo::exists(joinPath(dir, name)))
        return name;
    QFileInfo fi(name);
    const QString suf = fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix();
    for (int i = 2;; ++i) {
        const QString n = QStringLiteral("%1 (%2)%3").arg(fi.completeBaseName()).arg(i).arg(suf);
        if (!QFileInfo::exists(joinPath(dir, n)))
            return n;
    }
}

QString uniqueName(const QString &dir, const QString &name)
{
    QString candidate = joinPath(dir, name);
    if (!QFileInfo::exists(candidate) && !QFileInfo(candidate).isSymLink())
        return candidate;
    QFileInfo fi(name);
    const QString base = fi.completeBaseName().isEmpty() ? name : fi.completeBaseName();
    const QString suf = fi.suffix().isEmpty() || fi.completeBaseName().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix();
    for (int i = 1;; ++i) {
        const QString n = i == 1 ? QStringLiteral("Cópia de %1%2").arg(base, suf)
                                 : QStringLiteral("Cópia (%1) de %2%3").arg(i).arg(base, suf);
        candidate = joinPath(dir, n);
        if (!QFileInfo::exists(candidate))
            return candidate;
    }
}
}
