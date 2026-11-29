#include "drives.h"

#include "bitmaps.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrl>
#include <QXmlStreamReader>

Drives *Drives::instance()
{
    static Drives *d = new Drives;
    return d;
}

Drives::Drives()
{
    m_list = scan();
    m_timer.setInterval(3000);
    connect(&m_timer, &QTimer::timeout, this, &Drives::refresh);
    m_timer.start();
}

QVector<Drive> Drives::places()
{
    QVector<Drive> out;
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/user-places.xbel"));
    if (!f.open(QIODevice::ReadOnly))
        return out;
    QXmlStreamReader x(&f);
    QString href, title;
    bool hidden = false;
    while (!x.atEnd()) {
        x.readNext();
        if (x.isStartElement()) {
            if (x.name() == QLatin1String("bookmark")) {
                href = x.attributes().value(QStringLiteral("href")).toString();
                title.clear();
                hidden = false;
            } else if (x.name() == QLatin1String("title") && !href.isEmpty()) {
                title = x.readElementText();
            } else if (x.name() == QLatin1String("IsHidden")) {
                hidden = x.readElementText() == QLatin1String("true");
            }
        } else if (x.isEndElement() && x.name() == QLatin1String("bookmark")) {
            // só pastas locais e não ocultas (fora: lixeira, recentes, celular...)
            const QUrl url(href);
            const QString path = url.isLocalFile() ? QDir::cleanPath(url.toLocalFile()) : QString();
            if (!hidden && !path.isEmpty() && QFileInfo(path).isDir()) {
                Drive d;
                d.root = path;
                // os locais padrão do KDE guardam o título em inglês (traduzido só na tela):
                // nesses casos vale o nome real da pasta ("Área de trabalho", "Músicas"...)
                static const QStringList english = {
                    QStringLiteral("Desktop"), QStringLiteral("Documents"), QStringLiteral("Downloads"),
                    QStringLiteral("Music"), QStringLiteral("Pictures"), QStringLiteral("Videos")};
                d.label = (title.isEmpty() || english.contains(title)) ? QFileInfo(path).fileName() : title;
                if (path == QDir::homePath() && (title.isEmpty() || title == QLatin1String("Home")))
                    d.label = QStringLiteral("Pasta pessoal");
                d.kind = DrivePlace;
                out.append(d);
            }
            href.clear();
        }
    }
    return out;
}

void Drives::refresh()
{
    QStringList sig;
    for (const Drive &p : places())
        sig << p.root + QLatin1Char('|') + p.label;
    if (sig != m_placesSig) {
        m_placesSig = sig;
        emit placesChanged();
    }

    QVector<Drive> l = scan();
    bool same = l.size() == m_list.size();
    for (int i = 0; same && i < l.size(); ++i)
        same = l[i].root == m_list[i].root && l[i].volume == m_list[i].volume;
    if (!same) {
        m_list = l;
        emit changed();
    }
}

static bool isRemovableDevice(const QString &device)
{
    // /dev/sdb1 -> /sys/block/sdb/removable
    QString dev = QFileInfo(device).canonicalFilePath();
    if (!dev.startsWith(QLatin1String("/dev/")))
        return false;
    QString name = dev.mid(5);
    QString sysPath = QStringLiteral("/sys/class/block/") + name;
    QString real = QFileInfo(sysPath).canonicalFilePath();
    // sobe até o disco inteiro
    for (int i = 0; i < 2 && !real.isEmpty(); ++i) {
        QFile f(real + QStringLiteral("/removable"));
        if (f.open(QIODevice::ReadOnly))
            return f.readAll().trimmed() == "1";
        real = QFileInfo(real).path();
    }
    return false;
}

QVector<Drive> Drives::scan() const
{
    static const QStringList skipFs = {
        QStringLiteral("proc"), QStringLiteral("sysfs"), QStringLiteral("devtmpfs"), QStringLiteral("devpts"),
        QStringLiteral("cgroup"), QStringLiteral("cgroup2"), QStringLiteral("securityfs"), QStringLiteral("pstore"),
        QStringLiteral("efivarfs"), QStringLiteral("bpf"), QStringLiteral("tracefs"), QStringLiteral("debugfs"),
        QStringLiteral("mqueue"), QStringLiteral("hugetlbfs"), QStringLiteral("configfs"), QStringLiteral("fusectl"),
        QStringLiteral("autofs"), QStringLiteral("squashfs"), QStringLiteral("overlay"), QStringLiteral("nsfs"),
        QStringLiteral("ramfs"), QStringLiteral("binfmt_misc"), QStringLiteral("fuse.portal"),
        QStringLiteral("fuse.gvfsd-fuse"), QStringLiteral("rpc_pipefs")};
    static const QStringList netFs = {
        QStringLiteral("cifs"), QStringLiteral("smb3"), QStringLiteral("smbfs"), QStringLiteral("nfs"),
        QStringLiteral("nfs4"), QStringLiteral("fuse.sshfs"), QStringLiteral("fuse.rclone"),
        QStringLiteral("davfs"), QStringLiteral("fuse.davfs2")};

    QVector<Drive> out;
    const QString home = QDir::homePath();

    Drive h;
    h.root = home;
    h.label = QStringLiteral("~");
    h.kind = DriveFixed;
    QStorageInfo hs(home);
    h.volume = hs.name();
    h.device = QString::fromLocal8Bit(hs.device());
    h.fsType = QString::fromLocal8Bit(hs.fileSystemType());
    out.append(h);

    for (const QStorageInfo &s : QStorageInfo::mountedVolumes()) {
        if (!s.isValid())
            continue;
        const QString fs = QString::fromLocal8Bit(s.fileSystemType());
        const QString root = s.rootPath();
        if (skipFs.contains(fs))
            continue;
        if (root != QLatin1String("/") &&
            (root.startsWith(QLatin1String("/proc")) || root.startsWith(QLatin1String("/sys")) ||
             root.startsWith(QLatin1String("/dev")) || root.startsWith(QLatin1String("/snap")) ||
             root.startsWith(QLatin1String("/boot")) || root.startsWith(QLatin1String("/var/lib")) ||
             (root.startsWith(QLatin1String("/run")) && !root.startsWith(QLatin1String("/run/media")))))
            continue;
        if (fs == QLatin1String("tmpfs") && root != QLatin1String("/tmp"))
            continue;
        if (root == home)
            continue;

        Drive d;
        d.root = root;
        d.volume = s.name();
        d.device = QString::fromLocal8Bit(s.device());
        d.fsType = fs;
        if (fs == QLatin1String("iso9660") || fs == QLatin1String("udf"))
            d.kind = DriveCDRom;
        else if (netFs.contains(fs))
            d.kind = DriveNet;
        else if (fs == QLatin1String("tmpfs"))
            d.kind = DriveRam;
        else if (root.startsWith(QLatin1String("/media/")) || root.startsWith(QLatin1String("/run/media/")) ||
                 isRemovableDevice(d.device))
            d.kind = DriveRemovable;
        else
            d.kind = DriveFixed;

        if (root == QLatin1String("/"))
            d.label = QStringLiteral("/");
        else {
            d.label = !d.volume.isEmpty() ? d.volume : QFileInfo(root).fileName();
            if (d.label.size() > 12)
                d.label = d.label.left(11) + QChar(0x2026);
        }
        out.append(d);
    }
    // "/" logo depois de "~", o resto pela ordem do caminho
    std::stable_sort(out.begin() + 1, out.end(), [](const Drive &a, const Drive &b) {
        if (a.root == QLatin1String("/")) return b.root != QLatin1String("/");
        if (b.root == QLatin1String("/")) return false;
        return a.root < b.root;
    });
    return out;
}

int Drives::indexForPath(const QString &path) const
{
    int best = -1, bestLen = -1;
    for (int i = 0; i < m_list.size(); ++i) {
        const QString &r = m_list[i].root;
        bool inside = path == r || r == QLatin1String("/") || path.startsWith(r + QLatin1Char('/'));
        if (inside && r.size() > bestLen) {
            best = i;
            bestLen = r.size();
        }
    }
    return best;
}
