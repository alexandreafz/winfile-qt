#include "dialogs.h"

#include "bitmaps.h"
#include "dirpane.h"
#include "dlgloader.h"
#include "drives.h"
#include "theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

// Junta caminhos para os campos "De:" (separados por espaço, com aspas se preciso)
QString joinNames(const QStringList &paths, const QString &curDir)
{
    QStringList out;
    for (const QString &p : paths) {
        QString n = QFileInfo(p).path() == curDir ? QFileInfo(p).fileName() : p;
        if (n.contains(QLatin1Char(' ')))
            n = QLatin1Char('"') + n + QLatin1Char('"');
        out << n;
    }
    return out.join(QLatin1Char(' '));
}

QStringList splitNames(const QString &text, const QString &curDir)
{
    QStringList out;
    QRegularExpression re(QStringLiteral("\"([^\"]*)\"|(\\S+)"));
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        auto m = it.next();
        QString n = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
        if (n.startsWith(QLatin1String("~/")))
            n = QDir::homePath() + n.mid(1);
        if (!n.startsWith(QLatin1Char('/')))
            n = FsUtil::joinPath(curDir, n);
        // curingas
        const QString name = QFileInfo(n).fileName();
        if (name.contains(QLatin1Char('*')) || name.contains(QLatin1Char('?'))) {
            const QString dir = QFileInfo(n).path();
            for (const QString &e : QDir(dir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
                if (FsUtil::matchesPattern(e, name))
                    out << FsUtil::joinPath(dir, e);
        } else {
            out << n;
        }
    }
    return out;
}

QString ownerOf(const QString &path)
{
    struct stat st;
    if (::lstat(QFile::encodeName(path).constData(), &st) != 0)
        return QString();
    QString u = QString::number(st.st_uid), g = QString::number(st.st_gid);
    if (struct passwd *pw = ::getpwuid(st.st_uid))
        u = QString::fromLocal8Bit(pw->pw_name);
    if (struct group *gr = ::getgrgid(st.st_gid))
        g = QString::fromLocal8Bit(gr->gr_name);
    return u + QLatin1Char(':') + g;
}

}  // namespace

namespace Dialogs {

bool moveCopy(QWidget *parent, FileOps::Op op, const QString &curDir, const QStringList &sel)
{
    ResDialog d(QStringLiteral("MOVECOPYDLG"), parent);
    const char *title = "Mover";
    switch (op) {
    case FileOps::Copy: title = "Copiar"; break;
    case FileOps::Link: title = "Link simbólico"; break;
    case FileOps::HardLink: title = "Hardlink"; break;
    case FileOps::Rename: title = "Renomear"; break;
    default: break;
    }
    d.setWindowTitle(QString::fromUtf8(title));
    d.setText("IDD_DIR", QStringLiteral("Diretório atual: %1").arg(curDir));
    d.setText("IDD_FROM", joinNames(sel, curDir));
    if (op == FileOps::Rename && sel.size() == 1)
        d.setText("IDD_TO", QFileInfo(sel.first()).fileName());
    d.item<QLineEdit>("IDD_TO")->setFocus();
    if (d.exec() != QDialog::Accepted)
        return false;
    const QStringList from = splitNames(d.text("IDD_FROM"), curDir);
    QString to = d.text("IDD_TO").trimmed();
    if (from.isEmpty() || to.isEmpty())
        return false;
    if (to.startsWith(QLatin1String("~/")))
        to = QDir::homePath() + to.mid(1);
    if (op != FileOps::Rename && !to.startsWith(QLatin1Char('/')))
        to = FsUtil::joinPath(curDir, to);
    return FileOps::run(parent, op, from, to);
}

bool deleteFiles(QWidget *parent, const QString &curDir, const QStringList &sel)
{
    ResDialog d(QStringLiteral("DELETEDLG"), parent);
    d.setText("IDD_DIR", QStringLiteral("Diretório atual: %1").arg(curDir));
    d.setText("IDD_FROM", joinNames(sel, curDir));
    d.setChecked("IDD_TRASH", config().useTrash);
    if (d.exec() != QDialog::Accepted)
        return false;
    config().useTrash = d.checked("IDD_TRASH");
    config().save();
    const QStringList from = splitNames(d.text("IDD_FROM"), curDir);
    return FileOps::run(parent, FileOps::Delete, from, QString());
}

bool makeDir(QWidget *parent, const QString &curDir)
{
    ResDialog d(QStringLiteral("MAKEDIRDLG"), parent);
    d.setText("IDD_DIR", QStringLiteral("Diretório atual: %1").arg(curDir));
    if (d.exec() != QDialog::Accepted)
        return false;
    QString name = d.text("IDD_NAME").trimmed();
    if (name.isEmpty())
        return false;
    if (name.startsWith(QLatin1String("~/")))
        name = QDir::homePath() + name.mid(1);
    const QString path = name.startsWith(QLatin1Char('/')) ? name : FsUtil::joinPath(curDir, name);
    return FileOps::mkdir(parent, path);
}

QString makeFile(QWidget *parent, const QString &curDir, bool *openInEditor)
{
    ResDialog d(QStringLiteral("MAKEFILEDLG"), parent);
    QSettings s;
    d.setText("IDD_DIR", QStringLiteral("Diretório atual: %1").arg(curDir));
    d.setText("IDD_NAME", FsUtil::uniqueNewName(curDir, QStringLiteral("Novo documento.txt")));
    d.setChecked("IDD_EDITOR", s.value(QStringLiteral("Settings/EditNewFile"), true).toBool());
    // seleciona só o nome, sem a extensão
    auto *e = d.item<QLineEdit>("IDD_NAME");
    const int dot = e->text().lastIndexOf(QLatin1Char('.'));
    e->setSelection(0, dot > 0 ? dot : e->text().size());
    e->setFocus();
    if (d.exec() != QDialog::Accepted)
        return QString();
    QString name = d.text("IDD_NAME").trimmed();
    if (name.isEmpty())
        return QString();
    if (name.startsWith(QLatin1String("~/")))
        name = QDir::homePath() + name.mid(1);
    const QString path = name.startsWith(QLatin1Char('/')) ? name : FsUtil::joinPath(curDir, name);
    s.setValue(QStringLiteral("Settings/EditNewFile"), d.checked("IDD_EDITOR"));
    *openInEditor = d.checked("IDD_EDITOR");
    return FileOps::createFile(parent, path) ? path : QString();
}

void selectFiles(QWidget *parent, DirPane *pane)
{
    // fica aberto: "Selecionar" e "Desmarcar" agem na lista até "Fechar"
    ResDialog d(QStringLiteral("SELECTDLG"), parent);
    d.setProperty("keepOpen", QStringList{QStringLiteral("IDOK"), QStringLiteral("IDYES")});
    d.setText("IDD_DIR", QStringLiteral("Diretório atual: %1").arg(QFileInfo(pane->dir()).fileName()));
    d.setText("IDD_NAME", QStringLiteral("*"));
    d.item<QLineEdit>("IDD_NAME")->selectAll();
    QObject::connect(&d, &ResDialog::buttonClicked, &d, [&](const QString &id) {
        if (id == QLatin1String("IDOK"))
            pane->selectPattern(d.text("IDD_NAME"), true);
        else if (id == QLatin1String("IDYES"))
            pane->selectPattern(d.text("IDD_NAME"), false);
    });
    d.exec();
}

void run(QWidget *parent, const QString &curDir, const QString &initial)
{
    ResDialog d(QStringLiteral("RUNDLG"), parent);
    d.setText("IDD_DIR", QStringLiteral("Diretório atual: %1").arg(curDir));
    d.setText("IDD_NAME", initial);
    d.setChecked("IDD_LOAD", config().minOnRun);
    if (d.exec() != QDialog::Accepted)
        return;
    QString cmd = d.text("IDD_NAME").trimmed();
    if (cmd.isEmpty())
        return;
    QStringList args = QProcess::splitCommand(cmd);
    if (args.isEmpty())
        return;
    if (d.checked("IDD_RUNAS"))
        args.prepend(QStringLiteral("pkexec"));
    const QString prog = args.takeFirst();
    if (!QProcess::startDetached(prog, args, curDir))
        QMessageBox::critical(parent, QStringLiteral("Executar"),
                              QStringLiteral("Não foi possível executar \"%1\".").arg(prog));
    else if (d.checked("IDD_LOAD") && parent)
        parent->window()->showMinimized();
}

bool search(QWidget *parent, const QString &curDir, QString *patternOut, QVector<FileEntry> *results)
{
    ResDialog d(QStringLiteral("SEARCHDLG"), parent);
    QSettings s;
    d.setText("IDD_NAME", s.value(QStringLiteral("Search/Last"), QStringLiteral("*")).toString());
    d.setText("IDD_DIR", curDir);
    d.setChecked("IDD_SEARCHALL", true);
    d.setChecked("IDD_INCLUDEDIRS", s.value(QStringLiteral("Search/IncludeDirs"), false).toBool());
    d.item<QLineEdit>("IDD_NAME")->selectAll();
    d.item<QLineEdit>("IDD_DATE")->setPlaceholderText(QStringLiteral("dd/mm/aaaa"));
    if (d.exec() != QDialog::Accepted)
        return false;
    const QString pattern = d.text("IDD_NAME").trimmed().isEmpty() ? QStringLiteral("*") : d.text("IDD_NAME").trimmed();
    QString dir = d.text("IDD_DIR").trimmed();
    if (dir.startsWith(QLatin1String("~")))
        dir = QDir::homePath() + dir.mid(1);
    const bool recurse = d.checked("IDD_SEARCHALL");
    const bool includeDirs = d.checked("IDD_INCLUDEDIRS");
    QDateTime since;
    if (!d.text("IDD_DATE").trimmed().isEmpty()) {
        since = QDateTime(QDate::fromString(d.text("IDD_DATE").trimmed(), QStringLiteral("dd/MM/yyyy")), QTime(0, 0));
        if (!since.isValid())
            since = QDateTime(QDate::fromString(d.text("IDD_DATE").trimmed(), QStringLiteral("d/M/yyyy")), QTime(0, 0));
    }
    s.setValue(QStringLiteral("Search/Last"), pattern);
    s.setValue(QStringLiteral("Search/IncludeDirs"), includeDirs);
    if (!QFileInfo(dir).isDir()) {
        QMessageBox::critical(parent, QStringLiteral("Pesquisar"), QStringLiteral("O diretório %1 não existe.").arg(dir));
        return false;
    }

    // progresso (SEARCHPROGDLG)
    ResDialog prog(QStringLiteral("SEARCHPROGDLG"), parent);
    prog.setText("IDD_NAME", pattern);
    prog.setText("IDD_DATE", since.isValid() ? FsUtil::dateText(since) : QString());
    prog.setText("IDD_PATH", dir);
    bool cancel = false;
    QObject::connect(&prog, &QDialog::rejected, [&] { cancel = true; });
    QObject::connect(&prog, &ResDialog::buttonClicked, [&](const QString &id) {
        if (id == QLatin1String("IDD_HIDE"))
            prog.hide();
    });
    prog.show();
    QApplication::setOverrideCursor(Qt::BusyCursor);

    int dirs = 0;
    QElapsedTimer t;
    t.start();
    QVector<FileEntry> out;
    QStringList stack{dir};
    while (!stack.isEmpty() && !cancel) {
        const QString cur = stack.takeLast();
        ++dirs;
        const QFileInfoList list = QDir(cur).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System | QDir::Hidden, QDir::Name);
        for (const QFileInfo &fi : list) {
            const bool isDir = fi.isDir() && !fi.isSymLink();
            static const QStringList virtualDirs = {QStringLiteral("/proc"), QStringLiteral("/sys"),
                                                    QStringLiteral("/dev"), QStringLiteral("/run")};
            if (isDir && recurse && !virtualDirs.contains(fi.absoluteFilePath()))
                stack.prepend(fi.absoluteFilePath());
            if (fi.isDir() && !includeDirs)
                continue;
            if (!FsUtil::matchesPattern(fi.fileName(), pattern))
                continue;
            if (since.isValid() && fi.lastModified() < since)
                continue;
            out << FsUtil::entryFor(fi.absoluteFilePath());
        }
        if (t.elapsed() > 50) {
            prog.setText("IDD_TIME", QString::number(dirs));
            prog.setText("IDD_FOUND", QString::number(out.size()));
            QApplication::processEvents();
            t.restart();
        }
    }
    QApplication::restoreOverrideCursor();
    prog.close();
    if (out.isEmpty()) {
        QMessageBox::information(parent, QStringLiteral("Resultados da pesquisa"), QStringLiteral("Nenhum arquivo correspondente foi encontrado."));
        return false;
    }
    FsUtil::sortEntries(out, SORT_NAME);
    *patternOut = FsUtil::joinPath(dir, pattern);
    *results = out;
    return true;
}

void properties(QWidget *parent, const QStringList &sel)
{
    if (sel.isEmpty())
        return;
    if (sel.size() > 1) {
        ResDialog d(QStringLiteral("MULTIPLEATTRIBSDLG"), parent);
        qint64 total = 0;
        int ro = 0, hid = 0, ex = 0;
        for (const QString &p : sel) {
            QFileInfo fi(p);
            total += fi.isDir() ? 0 : fi.size();
            ro += fi.isWritable() ? 0 : 1;
            hid += fi.fileName().startsWith(QLatin1Char('.')) ? 1 : 0;
            ex += fi.isExecutable() ? 1 : 0;
        }
        d.setText("IDD_TEXT1", QStringLiteral("%1 arquivos selecionados").arg(sel.size()));
        d.setText("IDD_TEXT2", QStringLiteral("Total de %1 bytes").arg(FsUtil::groupDigits(total)));
        auto tri = [&](const char *id, int n) {
            auto *cb = d.item<QCheckBox>(id);
            if (n == 0) cb->setCheckState(Qt::Unchecked);
            else if (n == sel.size()) cb->setCheckState(Qt::Checked);
            else { cb->setTristate(true); cb->setCheckState(Qt::PartiallyChecked); }
        };
        tri("IDD_READONLY", ro);
        tri("IDD_HIDDEN", hid);
        tri("IDD_ARCHIVE", ex);
        const auto ro0 = d.item<QCheckBox>("IDD_READONLY")->checkState();
        const auto hid0 = d.item<QCheckBox>("IDD_HIDDEN")->checkState();
        const auto ex0 = d.item<QCheckBox>("IDD_ARCHIVE")->checkState();
        if (d.exec() != QDialog::Accepted)
            return;
        const auto ro1 = d.item<QCheckBox>("IDD_READONLY")->checkState();
        const auto hid1 = d.item<QCheckBox>("IDD_HIDDEN")->checkState();
        const auto ex1 = d.item<QCheckBox>("IDD_ARCHIVE")->checkState();
        QStringList touched;
        for (QString p : sel) {
            QFile f(p);
            QFile::Permissions perm = f.permissions();
            if (ro1 != ro0 && ro1 != Qt::PartiallyChecked) {
                if (ro1 == Qt::Checked) perm &= ~(QFile::WriteOwner | QFile::WriteUser | QFile::WriteGroup | QFile::WriteOther);
                else perm |= QFile::WriteOwner | QFile::WriteUser;
            }
            if (ex1 != ex0 && ex1 != Qt::PartiallyChecked) {
                if (ex1 == Qt::Checked) perm |= QFile::ExeOwner | QFile::ExeUser | ((perm & QFile::ReadGroup) ? QFile::ExeGroup : QFile::Permissions()) | ((perm & QFile::ReadOther) ? QFile::ExeOther : QFile::Permissions());
                else perm &= ~(QFile::ExeOwner | QFile::ExeUser | QFile::ExeGroup | QFile::ExeOther);
            }
            f.setPermissions(perm);
            if (hid1 != hid0 && hid1 != Qt::PartiallyChecked) {
                QFileInfo fi(p);
                const bool isHidden = fi.fileName().startsWith(QLatin1Char('.'));
                QString nn;
                if (hid1 == Qt::Checked && !isHidden) nn = FsUtil::joinPath(fi.path(), QLatin1Char('.') + fi.fileName());
                if (hid1 == Qt::Unchecked && isHidden) nn = FsUtil::joinPath(fi.path(), fi.fileName().mid(1));
                if (!nn.isEmpty() && !QFileInfo::exists(nn))
                    QFile::rename(p, nn);
            }
            touched << QFileInfo(p).path();
        }
        touched.removeDuplicates();
        emit FileOps::instance()->changed(touched);
        return;
    }

    const QString path = sel.first();
    QFileInfo fi(path);
    ResDialog d(QStringLiteral("ATTRIBSDLG"), parent);
    d.setWindowTitle(QStringLiteral("Propriedades de %1").arg(fi.fileName().isEmpty() ? path : fi.fileName()));
    d.setText("IDD_NAME", fi.fileName());
    d.setText("IDD_DIR", fi.path());
    d.setText("IDD_DATE", QStringLiteral("%1 %2").arg(FsUtil::dateText(fi.lastModified()), FsUtil::timeText(fi.lastModified())));
    d.setText("IDD_CRATIO", QStringLiteral("%1 %2").arg(FsUtil::dateText(fi.lastRead()), FsUtil::timeText(fi.lastRead())));
    static QMimeDatabase db;
    d.setText("IDD_VERSION", fi.isDir() ? QStringLiteral("Diretório") : db.mimeTypeForFile(path).comment());
    d.setText("IDD_COPYRIGHT", ownerOf(path));
    d.setText("IDD_SIZE", fi.isDir() ? QString() : QStringLiteral("%1 bytes").arg(FsUtil::groupDigits(fi.size())));
    if (fi.isSymLink())
        d.setText("IDD_CSIZE", fi.symLinkTarget());
    else {
        d.setItemVisible("IDD_CSIZELABEL", false);
        d.setItemVisible("IDD_CSIZE", false);
    }
    const QFile::Permissions perm = QFile::permissions(path);
    d.setChecked("IDD_READONLY", !fi.isWritable());
    d.setChecked("IDD_HIDDEN", fi.fileName().startsWith(QLatin1Char('.')));
    d.setChecked("IDD_ARCHIVE", perm & QFile::ExeOwner);
    struct { const char *id; QFile::Permission p; } bits[] = {
        {"IDD_P_UR", QFile::ReadOwner}, {"IDD_P_UW", QFile::WriteOwner}, {"IDD_P_UX", QFile::ExeOwner},
        {"IDD_P_GR", QFile::ReadGroup}, {"IDD_P_GW", QFile::WriteGroup}, {"IDD_P_GX", QFile::ExeGroup},
        {"IDD_P_OR", QFile::ReadOther}, {"IDD_P_OW", QFile::WriteOther}, {"IDD_P_OX", QFile::ExeOther}};
    for (auto &b : bits)
        d.setChecked(b.id, perm & b.p);
    // atributos e permissões andam juntos
    QObject::connect(d.item<QCheckBox>("IDD_READONLY"), &QCheckBox::toggled, &d, [&](bool on) {
        d.setChecked("IDD_P_UW", !on);
        if (on) { d.setChecked("IDD_P_GW", false); d.setChecked("IDD_P_OW", false); }
    });
    QObject::connect(d.item<QCheckBox>("IDD_ARCHIVE"), &QCheckBox::toggled, &d, [&](bool on) { d.setChecked("IDD_P_UX", on); });
    QObject::connect(d.item<QCheckBox>("IDD_P_UW"), &QCheckBox::toggled, &d, [&](bool on) { d.item<QCheckBox>("IDD_READONLY")->blockSignals(true); d.setChecked("IDD_READONLY", !on); d.item<QCheckBox>("IDD_READONLY")->blockSignals(false); });
    QObject::connect(d.item<QCheckBox>("IDD_P_UX"), &QCheckBox::toggled, &d, [&](bool on) { d.item<QCheckBox>("IDD_ARCHIVE")->blockSignals(true); d.setChecked("IDD_ARCHIVE", on); d.item<QCheckBox>("IDD_ARCHIVE")->blockSignals(false); });

    if (d.exec() != QDialog::Accepted)
        return;
    QFile::Permissions np;
    for (auto &b : bits)
        if (d.checked(b.id))
            np |= b.p;
    if (np & QFile::ReadOwner) np |= QFile::ReadUser;
    if (np & QFile::WriteOwner) np |= QFile::WriteUser;
    if (np & QFile::ExeOwner) np |= QFile::ExeUser;
    if (!fi.isSymLink() && np != perm && !QFile::setPermissions(path, np))
        QMessageBox::critical(parent, QStringLiteral("Propriedades"), QStringLiteral("Não foi possível alterar as permissões de %1.").arg(path));
    const bool wantHidden = d.checked("IDD_HIDDEN");
    const bool isHidden = fi.fileName().startsWith(QLatin1Char('.'));
    if (wantHidden != isHidden) {
        const QString nn = FsUtil::joinPath(fi.path(), wantHidden ? QLatin1Char('.') + fi.fileName() : fi.fileName().mid(1));
        if (QFileInfo::exists(nn) || !QFile::rename(path, nn))
            QMessageBox::critical(parent, QStringLiteral("Propriedades"), QStringLiteral("Não foi possível renomear para %1.").arg(nn));
    }
    emit FileOps::instance()->changed({fi.path()});
}

bool partialDetails(QWidget *parent, int *view)
{
    ResDialog d(QStringLiteral("OTHERDLG"), parent);
    d.setChecked("IDD_SIZE", *view & VIEW_SIZE);
    d.setChecked("IDD_DATE", *view & VIEW_DATE);
    d.setChecked("IDD_TIME", *view & VIEW_TIME);
    d.setChecked("IDD_FLAGS", *view & VIEW_FLAGS);
    if (d.exec() != QDialog::Accepted)
        return false;
    int v = 0;
    if (d.checked("IDD_SIZE")) v |= VIEW_SIZE;
    if (d.checked("IDD_DATE")) v |= VIEW_DATE;
    if (d.checked("IDD_TIME")) v |= VIEW_TIME;
    if (d.checked("IDD_FLAGS")) v |= VIEW_FLAGS;
    *view = v;
    return true;
}

bool byFileType(QWidget *parent, QString *pattern, int *attr)
{
    ResDialog d(QStringLiteral("INCLUDEDLG"), parent);
    d.setText("IDD_NAME", *pattern);
    d.setChecked("IDD_DIR", *attr & ATTR_DIRS);
    d.setChecked("IDD_PROGRAMS", *attr & ATTR_PROGS);
    d.setChecked("IDD_DOCS", *attr & ATTR_DOCS);
    d.setChecked("IDD_OTHER", *attr & ATTR_OTHERS);
    d.setChecked("IDD_SHOWHIDDEN", *attr & ATTR_HS);
    d.setChecked("IDD_SHOWJUNCTION", *attr & ATTR_JUNCTION);
    if (d.exec() != QDialog::Accepted)
        return false;
    *pattern = d.text("IDD_NAME").trimmed().isEmpty() ? QStringLiteral("*") : d.text("IDD_NAME").trimmed();
    int a = 0;
    if (d.checked("IDD_DIR")) a |= ATTR_DIRS;
    if (d.checked("IDD_PROGRAMS")) a |= ATTR_PROGS;
    if (d.checked("IDD_DOCS")) a |= ATTR_DOCS;
    if (d.checked("IDD_OTHER")) a |= ATTR_OTHERS;
    if (d.checked("IDD_SHOWHIDDEN")) a |= ATTR_HS;
    if (d.checked("IDD_SHOWJUNCTION")) a |= ATTR_JUNCTION;
    *attr = a;
    return true;
}

void confirmation(QWidget *parent)
{
    ResDialog d(QStringLiteral("CONFIRMDLG"), parent);
    Config &c = config();
    d.setChecked("IDD_DELETE", c.confirmDelete);
    d.setChecked("IDD_SUBDEL", c.confirmSubDel);
    d.setChecked("IDD_REPLACE", c.confirmReplace);
    d.setChecked("IDD_MOUSE", c.confirmMouse);
    d.setChecked("IDD_CONFIG", c.confirmFormat);
    d.setChecked("IDD_READONLY", c.confirmSystem);
    if (d.exec() != QDialog::Accepted)
        return;
    c.confirmDelete = d.checked("IDD_DELETE");
    c.confirmSubDel = d.checked("IDD_SUBDEL");
    c.confirmReplace = d.checked("IDD_REPLACE");
    c.confirmMouse = d.checked("IDD_MOUSE");
    c.confirmFormat = d.checked("IDD_CONFIG");
    c.confirmSystem = d.checked("IDD_READONLY");
    c.save();
}

QString gotoDir(QWidget *parent, const QString &curDir)
{
    ResDialog d(QStringLiteral("GOTODIRDLG"), parent);
    auto *edit = d.item<QLineEdit>("IDD_GOTODIR");
    auto *list = d.item<QListWidget>("IDD_GOTOLIST");
    QSettings s;
    QStringList history = s.value(QStringLiteral("Goto/History")).toStringList();

    // índice: pastas da casa até 3 níveis + histórico (wfgoto.cpp indexa o disco)
    QStringList index = history;
    {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QStringList stack{QDir::homePath()};
        QElapsedTimer t;
        t.start();
        while (!stack.isEmpty() && t.elapsed() < 800 && index.size() < 20000) {
            const QString cur = stack.takeFirst();
            index << cur;
            const int depth = cur.count(QLatin1Char('/')) - QDir::homePath().count(QLatin1Char('/'));
            if (depth >= 4)
                continue;
            for (const QString &e : QDir(cur).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                stack << FsUtil::joinPath(cur, e);
        }
        QApplication::restoreOverrideCursor();
        index.removeDuplicates();
    }
    auto fill = [&](const QString &text) {
        list->clear();
        const QStringList words = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        int n = 0;
        for (const QString &p : index) {
            bool ok = true;
            for (const QString &w : words)
                if (!p.contains(w, Qt::CaseInsensitive)) { ok = false; break; }
            if (ok) {
                list->addItem(p);
                if (++n > 500)
                    break;
            }
        }
        if (list->count())
            list->setCurrentRow(0);
    };
    QObject::connect(edit, &QLineEdit::textChanged, &d, fill);
    QObject::connect(list, &QListWidget::itemDoubleClicked, &d, [&](QListWidgetItem *) { d.accept(); });
    edit->setText(QString());
    fill(QString());
    Q_UNUSED(curDir)
    if (d.exec() != QDialog::Accepted)
        return QString();
    QString target = list->currentItem() ? list->currentItem()->text() : edit->text().trimmed();
    if (QFileInfo(edit->text().trimmed()).isDir() && edit->text().startsWith(QLatin1Char('/')))
        target = edit->text().trimmed();
    if (target.startsWith(QLatin1Char('~')))
        target = QDir::homePath() + target.mid(1);
    if (!QFileInfo(target).isDir())
        return QString();
    history.removeAll(target);
    history.prepend(target);
    while (history.size() > 30)
        history.removeLast();
    s.setValue(QStringLiteral("Goto/History"), history);
    return target;
}

bool preferences(QWidget *parent)
{
    ResDialog d(QStringLiteral("PREFDLG"), parent);
    d.setText("IDD_EDITOR", config().editor);
    d.setText("IDD_TERMINAL", config().terminal);
    d.setChecked("IDC_GOTO", config().indexOnLaunch);
    auto *cb = d.item<QComboBox>("IDC_LANGCB");
    cb->addItems({QStringLiteral("Clássico (anos 90)"), QStringLiteral("Clássico (anos 2000)")});
    cb->setCurrentIndex(Theme::instance()->scheme() == Theme::Win2000 ? 1 : 0);
    QObject::connect(&d, &ResDialog::buttonClicked, &d, [&](const QString &id) {
        if (id == QLatin1String("IDC_EDITOR")) {
            const QString f = QFileDialog::getOpenFileName(&d, QStringLiteral("Editor"), QStringLiteral("/usr/bin"));
            if (!f.isEmpty())
                d.setText("IDD_EDITOR", f);
        }
    });
    if (d.exec() != QDialog::Accepted)
        return false;
    config().editor = d.text("IDD_EDITOR").trimmed();
    config().terminal = d.text("IDD_TERMINAL").trimmed();
    config().indexOnLaunch = d.checked("IDC_GOTO");
    config().save();
    const Theme::Scheme sc = cb->currentIndex() == 1 ? Theme::Win2000 : Theme::NT4;
    if (sc != Theme::instance()->scheme()) {
        QSettings().setValue(QStringLiteral("Settings/Scheme"), int(sc));
        Theme::instance()->setScheme(sc);
    }
    return true;
}

void about(QWidget *parent)
{
    ResDialog d(QStringLiteral("ABOUTDLG"), parent);
    d.setText("IDD_VERTEXT", QStringLiteral("Versão %1 (Qt %2)").arg(QStringLiteral(WINFILE_VERSION), QString::fromLatin1(qVersion())));
    if (auto *link = d.item<QLabel>("IDD_LINK")) {
        const QString url = QStringLiteral("https://github.com/alexandreafz/winfile-qt");
        link->setText(QStringLiteral("<a href=\"%1\">%1</a>").arg(url));
        link->setTextFormat(Qt::RichText);
        link->setOpenExternalLinks(true);
        link->setTextInteractionFlags(Qt::TextBrowserInteraction);
    }
    d.exec();
}

int selectDrive(QWidget *parent, int current)
{
    ResDialog d(QStringLiteral("DRIVEDLG"), parent);
    auto *list = d.item<QListWidget>("IDD_DRIVE");
    for (const Drive &dr : Drives::instance()->list()) {
        auto *it = new QListWidgetItem(QIcon(Bitmaps::drive(dr.kind)),
                                       QStringLiteral("%1\t%2%3").arg(dr.label, dr.root,
                                       dr.volume.isEmpty() ? QString() : QStringLiteral("  [%1]").arg(dr.volume)));
        list->addItem(it);
    }
    list->setIconSize(QSize(dxDriveBitmap, dyDriveBitmap));
    list->setCurrentRow(current);
    QObject::connect(list, &QListWidget::itemDoubleClicked, &d, [&](QListWidgetItem *) { d.accept(); });
    if (d.exec() != QDialog::Accepted)
        return -1;
    return list->currentRow();
}

void connections(QWidget *parent)
{
    ResDialog d(QStringLiteral("CONNECTDLG"), parent);
    d.setProperty("keepOpen", QStringList{QStringLiteral("IDOK")});
    auto *list = d.item<QListWidget>("IDD_DRIVE1");
    auto reload = [&] {
        list->clear();
        for (const Drive &dr : Drives::instance()->list())
            if (dr.kind == DriveNet)
                list->addItem(QStringLiteral("%1  (%2)").arg(dr.root, dr.device));
        // montagens do GVFS
        const QString gvfs = QStringLiteral("/run/user/%1/gvfs").arg(::getuid());
        for (const QString &e : QDir(gvfs).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            list->addItem(FsUtil::joinPath(gvfs, e));
    };
    reload();
    QObject::connect(&d, &ResDialog::buttonClicked, &d, [&](const QString &id) {
        if (id == QLatin1String("IDOK")) {
            const QString url = d.text("IDD_PATH").trimmed();
            if (url.isEmpty())
                return;
            QProcess p;
            QApplication::setOverrideCursor(Qt::WaitCursor);
            p.start(QStringLiteral("gio"), {QStringLiteral("mount"), url});
            p.waitForFinished(60000);
            QApplication::restoreOverrideCursor();
            if (p.exitCode() != 0)
                QMessageBox::critical(&d, QStringLiteral("Conectar"),
                                      QStringLiteral("Não foi possível conectar a %1.\n\n%2").arg(url, QString::fromLocal8Bit(p.readAllStandardError())));
            Drives::instance()->refresh();
            reload();
        } else if (id == QLatin1String("IDD_DISCONNECT") && list->currentItem()) {
            QString path = list->currentItem()->text().section(QStringLiteral("  ("), 0, 0);
            QProcess p;
            p.start(QStringLiteral("gio"), {QStringLiteral("mount"), QStringLiteral("-u"), path});
            p.waitForFinished(30000);
            if (p.exitCode() != 0) {
                QProcess u;
                u.start(QStringLiteral("umount"), {path});
                u.waitForFinished(30000);
            }
            Drives::instance()->refresh();
            reload();
        }
    });
    d.exec();
}

void print(QWidget *parent, const QString &curDir, const QStringList &sel)
{
    ResDialog d(QStringLiteral("MYPRINTDLG"), parent);
    d.setText("IDD_DIR", QStringLiteral("Diretório atual: %1").arg(curDir));
    d.setText("IDD_FROM", joinNames(sel, curDir));
    if (d.exec() != QDialog::Accepted)
        return;
    const QStringList files = splitNames(d.text("IDD_FROM"), curDir);
    for (const QString &f : files) {
        if (!QProcess::startDetached(QStringLiteral("lp"), {f})) {
            QMessageBox::critical(parent, QStringLiteral("Imprimir"), QStringLiteral("Não foi possível imprimir %1 (comando lp).").arg(f));
            return;
        }
    }
}

}  // namespace Dialogs
