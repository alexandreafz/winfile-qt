#include "fileops.h"

#include "bitmaps.h"
#include "dlgloader.h"
#include "fsutil.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QDrag>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QUrl>

#include <cerrno>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

// ---------------------------------------------------------------- Config

Config &config()
{
    static Config c;
    return c;
}

void Config::load()
{
    QSettings s;
    s.beginGroup(QStringLiteral("Settings"));
    confirmDelete = s.value(QStringLiteral("ConfirmDelete"), true).toBool();
    confirmSubDel = s.value(QStringLiteral("ConfirmSubDel"), true).toBool();
    confirmReplace = s.value(QStringLiteral("ConfirmReplace"), true).toBool();
    confirmMouse = s.value(QStringLiteral("ConfirmMouse"), true).toBool();
    confirmFormat = s.value(QStringLiteral("ConfirmFormat"), true).toBool();
    confirmSystem = s.value(QStringLiteral("ConfirmSystem"), true).toBool();
    useTrash = s.value(QStringLiteral("UseTrash"), true).toBool();
    minOnRun = s.value(QStringLiteral("MinOnRun"), false).toBool();
    saveSettings = s.value(QStringLiteral("Save Settings"), true).toBool();
    indexOnLaunch = s.value(QStringLiteral("IndexOnLaunch"), false).toBool();
    editor = s.value(QStringLiteral("EditorPath")).toString();
    terminal = s.value(QStringLiteral("Terminal")).toString();
    s.endGroup();
}

void Config::save() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("Settings"));
    s.setValue(QStringLiteral("ConfirmDelete"), confirmDelete);
    s.setValue(QStringLiteral("ConfirmSubDel"), confirmSubDel);
    s.setValue(QStringLiteral("ConfirmReplace"), confirmReplace);
    s.setValue(QStringLiteral("ConfirmMouse"), confirmMouse);
    s.setValue(QStringLiteral("ConfirmFormat"), confirmFormat);
    s.setValue(QStringLiteral("ConfirmSystem"), confirmSystem);
    s.setValue(QStringLiteral("UseTrash"), useTrash);
    s.setValue(QStringLiteral("MinOnRun"), minOnRun);
    s.setValue(QStringLiteral("Save Settings"), saveSettings);
    s.setValue(QStringLiteral("IndexOnLaunch"), indexOnLaunch);
    s.setValue(QStringLiteral("EditorPath"), editor);
    s.setValue(QStringLiteral("Terminal"), terminal);
    s.endGroup();
}

// ---------------------------------------------------------------- execução

static bool g_interactive = true;
void FileOps::setInteractive(bool on) { g_interactive = on; }
bool FileOps::interactive() { return g_interactive; }

static void critical(QWidget *parent, const QString &title, const QString &text)
{
    if (g_interactive)
        critical(parent, title, text);
    else
        qWarning("%s: %s", qPrintable(title), qPrintable(text));
}

namespace {

class Runner {
public:
    Runner(QWidget *parent, FileOps::Op op) : m_parent(parent), m_op(op) {}
    ~Runner() { delete m_status; }

    bool cancelled() const { return m_cancel; }
    QSet<QString> touched;

    void showStatus()
    {
        m_status = new ResDialog(QStringLiteral("DMSTATUSDLG"), m_parent);
        const char *title = "Copiando...";
        const char *verb = "Copiando:";
        switch (m_op) {
        case FileOps::Move: title = "Movendo..."; verb = "Movendo:"; break;
        case FileOps::Delete: title = "Excluindo..."; verb = "Excluindo:"; break;
        case FileOps::Rename: title = "Renomeando..."; verb = "Renomeando:"; break;
        case FileOps::Link: title = "Criando links..."; verb = "Link:"; break;
        case FileOps::HardLink: title = "Criando hardlinks..."; verb = "Hardlink:"; break;
        default: break;
        }
        m_status->setWindowTitle(QString::fromUtf8(title));
        m_status->setText("IDD_STATUS", QString::fromUtf8(verb));
        if (m_op == FileOps::Delete) {
            m_status->setItemVisible("IDD_TOSTATUS", false);
            m_status->setItemVisible("IDD_TONAME", false);
        }
        m_status->setModal(true);
        QObject::connect(m_status, &QDialog::rejected, [this] { m_cancel = true; });
        m_timer.start();
    }

    void status(const QString &from, const QString &to)
    {
        if (!m_status)
            return;
        // só mostra o diálogo se a operação demorar
        if (!m_status->isVisible() && m_timer.elapsed() > 400)
            m_status->show();
        if (m_status->isVisible()) {
            m_status->setText("IDD_NAME", QFileInfo(from).fileName());
            m_status->setText("IDD_TONAME", to);
        }
        pump();
    }

    void pump()
    {
        if (m_pump.isValid() && m_pump.elapsed() < 30)
            return;
        m_pump.start();
        QApplication::processEvents();
    }

    // Retorna IDYES, IDNO, IDCANCEL (respeitando "Sim para todos")
    int confirm(const char *dlg, bool &all, const QString &from, const QString &to = QString())
    {
        if (all)
            return IDYES;
        ResDialog d(QString::fromLatin1(dlg), m_parent);
        d.setText("IDD_FROM", from);
        if (!to.isEmpty())
            d.setText("IDD_TO", to);
        if (QString::fromLatin1(dlg) == QLatin1String("CONFIRMREPLACE")) {
            QFileInfo a(to), b(from);
            d.setText("IDD_DATE1", QStringLiteral("%1 bytes  %2 %3").arg(FsUtil::groupDigits(a.size()),
                      FsUtil::dateText(a.lastModified()), FsUtil::timeText(a.lastModified())));
            d.setText("IDD_DATE2", QStringLiteral("%1 bytes  %2 %3").arg(FsUtil::groupDigits(b.size()),
                      FsUtil::dateText(b.lastModified()), FsUtil::timeText(b.lastModified())));
        }
        if (m_status)
            m_status->hide();
        const int r = d.exec();
        if (r == IDD_YESALL) {
            all = true;
            return IDYES;
        }
        if (r == IDYES || r == IDNO)
            return r;
        m_cancel = true;
        return IDCANCEL;
    }

    bool error(const QString &title, const QString &what, const QString &why)
    {
        if (m_status)
            m_status->hide();
        // sempre falha; "Cancelar" interrompe o resto da operação
        if (!g_interactive) {
            qWarning("%s: %s (%s)", qPrintable(title), qPrintable(what), qPrintable(why));
            return false;
        }
        const auto r = QMessageBox::critical(m_parent, title, QStringLiteral("%1\n\n%2").arg(what, why),
                                             QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok);
        if (r == QMessageBox::Cancel)
            m_cancel = true;
        return false;
    }

    bool copyFile(const QString &src, const QString &dst)
    {
        QFileInfo si(src);
        if (si.isSymLink()) {
            const QString target = si.symLinkTarget();
            const QByteArray raw = QFile::encodeName(src);
            char buf[4096];
            ssize_t n = ::readlink(raw.constData(), buf, sizeof(buf) - 1);
            QByteArray link = n > 0 ? QByteArray(buf, int(n)) : QFile::encodeName(target);
            if (::symlink(link.constData(), QFile::encodeName(dst).constData()) != 0)
                return error(QStringLiteral("Erro ao copiar arquivo"), src, QString::fromLocal8Bit(strerror(errno)));
            return true;
        }
        QFile in(src), out(dst);
        if (!in.open(QIODevice::ReadOnly))
            return error(QStringLiteral("Erro ao copiar arquivo"), src, in.errorString());
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return error(QStringLiteral("Erro ao copiar arquivo"), dst, out.errorString());
        QByteArray buf;
        buf.resize(1 << 20);
        for (;;) {
            const qint64 n = in.read(buf.data(), buf.size());
            if (n < 0)
                return error(QStringLiteral("Erro ao copiar arquivo"), src, in.errorString());
            if (n == 0)
                break;
            if (out.write(buf.constData(), n) != n) {
                out.close();
                QFile::remove(dst);
                return error(QStringLiteral("Erro ao copiar arquivo"), dst, out.errorString());
            }
            pump();
            if (m_cancel) {
                out.close();
                QFile::remove(dst);
                return false;
            }
        }
        out.close();
        out.setPermissions(in.permissions());
        struct stat st;
        if (::stat(QFile::encodeName(src).constData(), &st) == 0) {
            struct utimbuf t;
            t.actime = st.st_atime;
            t.modtime = st.st_mtime;
            ::utime(QFile::encodeName(dst).constData(), &t);
        }
        return true;
    }

    bool copyTree(const QString &src, const QString &dst)
    {
        QFileInfo si(src);
        if (si.isDir() && !si.isSymLink()) {
            if (FsUtil::joinPath(dst, QString()).startsWith(FsUtil::joinPath(src, QString())))
                return error(QStringLiteral("Erro ao copiar"), src,
                             QStringLiteral("O diretório de destino é um subdiretório do diretório de origem."));
            if (!QFileInfo(dst).isDir() && !QDir().mkdir(dst))
                return error(QStringLiteral("Erro ao criar diretório"), dst, QStringLiteral("Não foi possível criar o diretório."));
            QFile::setPermissions(dst, QFile::permissions(src));
            const QStringList entries = QDir(src).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
            for (const QString &e : entries) {
                if (m_cancel)
                    return false;
                if (!copyOne(FsUtil::joinPath(src, e), FsUtil::joinPath(dst, e), false) && m_cancel)
                    return false;
            }
            return true;
        }
        return copyFile(src, dst);
    }

    // Copia (ou move) um item para o caminho final dst, tratando substituição
    bool copyOne(const QString &src, const QString &dst, bool top)
    {
        status(src, QFileInfo(dst).path());
        QFileInfo di(dst);
        if (di.exists() || di.isSymLink()) {
            if (QFileInfo(src).canonicalFilePath() == di.canonicalFilePath()) {
                if (top)
                    error(QStringLiteral("Erro ao copiar"), src, QStringLiteral("O arquivo não pode ser copiado sobre ele mesmo."));
                return false;
            }
            if (!(di.isDir() && QFileInfo(src).isDir())) {
                if (config().confirmReplace) {
                    const int r = confirm("CONFIRMREPLACE", m_replaceAll, src, dst);
                    if (r != IDYES)
                        return false;
                }
                if (di.isDir() && !di.isSymLink()) {
                    if (!QDir(dst).removeRecursively())
                        return error(QStringLiteral("Erro ao substituir"), dst, QStringLiteral("Não foi possível remover."));
                } else if (!QFile::remove(dst)) {
                    return error(QStringLiteral("Erro ao substituir"), dst, QStringLiteral("Não foi possível remover o arquivo existente."));
                }
            }
        }
        if (m_op == FileOps::Move || m_op == FileOps::Rename) {
            if (::rename(QFile::encodeName(src).constData(), QFile::encodeName(dst).constData()) == 0) {
                touched << QFileInfo(src).path() << QFileInfo(dst).path();
                return true;
            }
            if (errno != EXDEV)
                return error(m_op == FileOps::Rename ? QStringLiteral("Erro ao renomear") : QStringLiteral("Erro ao mover"),
                             src, QString::fromLocal8Bit(strerror(errno)));
            // outro sistema de arquivos: copia e apaga
            if (!copyTree(src, dst))
                return false;
            QFileInfo si(src);
            bool ok = (si.isDir() && !si.isSymLink()) ? QDir(src).removeRecursively() : QFile::remove(src);
            if (!ok)
                error(QStringLiteral("Erro ao mover"), src, QStringLiteral("Copiado, mas não foi possível apagar a origem."));
            touched << QFileInfo(src).path() << QFileInfo(dst).path();
            return ok;
        }
        if (m_op == FileOps::Link) {
            if (::symlink(QFile::encodeName(src).constData(), QFile::encodeName(dst).constData()) != 0)
                return error(QStringLiteral("Erro ao criar link simbólico"), dst, QString::fromLocal8Bit(strerror(errno)));
            touched << QFileInfo(dst).path();
            return true;
        }
        if (m_op == FileOps::HardLink) {
            if (::link(QFile::encodeName(src).constData(), QFile::encodeName(dst).constData()) != 0)
                return error(QStringLiteral("Erro ao criar hardlink"), dst, QString::fromLocal8Bit(strerror(errno)));
            touched << QFileInfo(dst).path();
            return true;
        }
        const bool ok = copyTree(src, dst);
        touched << QFileInfo(dst).path();
        return ok;
    }

    bool deleteTree(const QString &path, bool top)
    {
        QFileInfo fi(path);
        status(path, QString());
        if (fi.isDir() && !fi.isSymLink()) {
            if (config().confirmSubDel) {
                const int r = confirm("CONFIRMRMDIR", m_rmdirAll, path);
                if (r != IDYES)
                    return false;
            }
            if (config().useTrash && top) {
                if (!QFile::moveToTrash(path))
                    return error(QStringLiteral("Erro ao excluir"), path, QStringLiteral("Não foi possível mover para a lixeira."));
                touched << fi.path();
                return true;
            }
            const QStringList entries = QDir(path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
            bool allOk = true;
            for (const QString &e : entries) {
                if (m_cancel)
                    return false;
                if (!deleteTree(FsUtil::joinPath(path, e), false))
                    allOk = false;
            }
            if (!allOk)
                return false;
            if (!QDir().rmdir(path))
                return error(QStringLiteral("Erro ao excluir diretório"), path, QStringLiteral("Não foi possível remover o diretório."));
            touched << fi.path();
            return true;
        }
        const bool special = (fi.fileName().startsWith(QLatin1Char('.')) || !fi.isWritable()) && !fi.isSymLink();
        if (top && (config().confirmDelete || (config().confirmSystem && special))) {
            const int r = confirm("CONFIRMDELETE", m_deleteAll, path);
            if (r != IDYES)
                return false;
        }
        bool ok = (config().useTrash && top) ? QFile::moveToTrash(path) : QFile::remove(path);
        if (!ok)
            return error(QStringLiteral("Erro ao excluir arquivo"), path, QStringLiteral("Acesso negado ou arquivo em uso."));
        touched << fi.path();
        return true;
    }

private:
    QWidget *m_parent;
    FileOps::Op m_op;
    QPointer<ResDialog> m_status;
    QElapsedTimer m_timer, m_pump;
    bool m_cancel = false;
    bool m_replaceAll = false;
    bool m_deleteAll = false;
    bool m_rmdirAll = false;
};

}  // namespace

FileOps *FileOps::instance()
{
    static FileOps *f = new FileOps;
    return f;
}

bool FileOps::run(QWidget *parent, Op op, const QStringList &sources, const QString &destIn)
{
    if (sources.isEmpty())
        return false;
    Runner r(parent, op);
    r.showStatus();
    bool ok = true;

    if (op == Delete) {
        for (const QString &s : sources) {
            if (r.cancelled())
                break;
            if (!r.deleteTree(s, true))
                ok = false;
        }
    } else {
        QString dest = destIn.trimmed();
        if (dest.startsWith(QLatin1String("~/")))
            dest = QDir::homePath() + dest.mid(1);
        QFileInfo di(dest);
        const bool intoDir = di.isDir() && !(op == Rename);
        if (sources.size() > 1 && !intoDir && op != Rename) {
            critical(parent, QStringLiteral("Erro"),
                                  QStringLiteral("O destino precisa ser um diretório existente:\n%1").arg(dest));
            return false;
        }
        for (const QString &s : sources) {
            if (r.cancelled())
                break;
            QString target;
            if (op == Rename)
                target = dest.contains(QLatin1Char('/')) ? dest : FsUtil::joinPath(QFileInfo(s).path(), dest);
            else if (intoDir)
                target = FsUtil::joinPath(dest, QFileInfo(s).fileName());
            else
                target = dest;
            if (op == Copy && QFileInfo(target).absoluteFilePath() == QFileInfo(s).absoluteFilePath())
                target = FsUtil::uniqueName(QFileInfo(target).path(), QFileInfo(s).fileName());
            if (!r.copyOne(s, target, true))
                ok = false;
        }
    }
    emit instance()->changed(QStringList(r.touched.begin(), r.touched.end()));
    return ok && !r.cancelled();
}

bool FileOps::mkdir(QWidget *parent, const QString &path)
{
    if (QFileInfo::exists(path)) {
        critical(parent, QStringLiteral("Erro ao criar diretório"),
                              QStringLiteral("Não é possível criar o diretório %1.\n\nJá existe um arquivo ou diretório com esse nome.").arg(path));
        return false;
    }
    if (!QDir().mkpath(path)) {
        critical(parent, QStringLiteral("Erro ao criar diretório"),
                              QStringLiteral("Não é possível criar o diretório %1.\n\nAcesso negado.").arg(path));
        return false;
    }
    emit instance()->changed({QFileInfo(path).path()});
    return true;
}

bool FileOps::createFile(QWidget *parent, const QString &path)
{
    if (QFileInfo::exists(path) || QFileInfo(path).isSymLink()) {
        critical(parent, QStringLiteral("Erro ao criar arquivo"),
                 QStringLiteral("Não é possível criar o arquivo %1.\n\nJá existe um arquivo ou diretório com esse nome.").arg(path));
        return false;
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        critical(parent, QStringLiteral("Erro ao criar arquivo"),
                 QStringLiteral("Não é possível criar o arquivo %1.\n\n%2").arg(path, f.errorString()));
        return false;
    }
    f.close();
    emit instance()->changed({QFileInfo(path).path()});
    return true;
}

// ---------------------------------------------------------------- arrastar e soltar

void FileOps::startDrag(QWidget *source, const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    auto *mime = new QMimeData;
    QList<QUrl> urls;
    for (const QString &p : paths)
        urls << QUrl::fromLocalFile(p);
    mime->setUrls(urls);
    auto *drag = new QDrag(source);
    drag->setMimeData(mime);
    const bool multi = paths.size() > 1;
    // QDrag espera pixmaps; usa os cursores originais do winfile
    drag->setDragCursor(Bitmaps::dragCursor(false, multi).pixmap(), Qt::MoveAction);
    drag->setDragCursor(Bitmaps::dragCursor(true, multi).pixmap(), Qt::CopyAction);
    drag->setDragCursor(Bitmaps::dragCursor(false, multi, 1).pixmap(), Qt::LinkAction);
    drag->exec(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, Qt::MoveAction);
}

QStringList FileOps::pathsFromMime(const QMimeData *mime)
{
    QStringList out;
    for (const QUrl &u : mime->urls())
        if (u.isLocalFile())
            out << u.toLocalFile();
    return out;
}

bool FileOps::sameDevice(const QString &a, const QString &b)
{
    struct stat sa, sb;
    if (::lstat(QFile::encodeName(a).constData(), &sa) != 0 || ::stat(QFile::encodeName(b).constData(), &sb) != 0)
        return false;
    return sa.st_dev == sb.st_dev;
}

Qt::DropAction FileOps::dropActionFor(const QDropEvent *e, const QStringList &paths, const QString &target)
{
    const Qt::KeyboardModifiers m = e->modifiers();
    Qt::DropAction act;
    if ((m & Qt::AltModifier) || ((m & Qt::ControlModifier) && (m & Qt::ShiftModifier)))
        act = Qt::LinkAction;
    else if (m & Qt::ControlModifier)
        act = Qt::CopyAction;
    else if (m & Qt::ShiftModifier)
        act = Qt::MoveAction;
    else
        act = (!paths.isEmpty() && sameDevice(paths.first(), target)) ? Qt::MoveAction : Qt::CopyAction;
    if (!(e->possibleActions() & act))
        act = e->proposedAction();
    return act;
}

void FileOps::acceptDrag(QDragMoveEvent *e, const QString &target)
{
    const QStringList paths = pathsFromMime(e->mimeData());
    for (const QString &p : paths) {
        if (p == target || target.startsWith(p + QLatin1Char('/'))) {
            e->ignore();
            return;
        }
    }
    if (paths.isEmpty()) {
        e->ignore();
        return;
    }
    // soltar na própria pasta de origem não faz nada (exceto copiar)
    e->setDropAction(dropActionFor(e, paths, target));
    e->accept();
}

void FileOps::handleDrop(QWidget *parent, const QStringList &paths, const QString &target, Qt::DropAction act)
{
    if (paths.isEmpty())
        return;
    Op op = act == Qt::CopyAction ? Copy : act == Qt::LinkAction ? Link : Move;
    if (op == Move) {
        bool allSame = true;
        for (const QString &p : paths)
            if (QFileInfo(p).path() != target)
                allSame = false;
        if (allSame)
            return;
    }
    if (config().confirmMouse) {
        ResDialog d(QStringLiteral("CONFIRMMOUSE"), parent);
        const QString what = paths.size() == 1 ? QFileInfo(paths.first()).fileName()
                                               : QStringLiteral("os arquivos selecionados");
        const char *verb = op == Copy ? "copiar" : op == Link ? "criar um link para" : "mover";
        d.setText("IDD_STATUS", QStringLiteral("Tem certeza de que deseja %1 %2").arg(QString::fromUtf8(verb), what));
        d.setText("IDD_OTHER", QStringLiteral("para %1?").arg(target));
        if (d.exec() != IDYES)
            return;
    }
    run(parent, op, paths, target);
}

// ---------------------------------------------------------------- área de transferência

void FileOps::toClipboard(const QStringList &paths, bool cut)
{
    auto *mime = new QMimeData;
    QList<QUrl> urls;
    QByteArray gnome = cut ? "cut" : "copy";
    for (const QString &p : paths) {
        urls << QUrl::fromLocalFile(p);
        gnome += '\n' + QUrl::fromLocalFile(p).toEncoded();
    }
    mime->setUrls(urls);
    mime->setData(QStringLiteral("x-special/gnome-copied-files"), gnome);
    mime->setData(QStringLiteral("application/x-kde-cutselection"), cut ? "1" : "0");
    mime->setText(paths.join(QLatin1Char('\n')));
    QApplication::clipboard()->setMimeData(mime);
}

bool FileOps::canPaste()
{
    const QMimeData *m = QApplication::clipboard()->mimeData();
    return m && m->hasUrls();
}

void FileOps::paste(QWidget *parent, const QString &targetDir)
{
    const QMimeData *m = QApplication::clipboard()->mimeData();
    if (!m || !m->hasUrls())
        return;
    const QStringList paths = pathsFromMime(m);
    bool cut = m->data(QStringLiteral("application/x-kde-cutselection")) == "1" ||
               m->data(QStringLiteral("x-special/gnome-copied-files")).startsWith("cut");
    if (run(parent, cut ? Move : Copy, paths, targetDir) && cut)
        QApplication::clipboard()->clear();
}
