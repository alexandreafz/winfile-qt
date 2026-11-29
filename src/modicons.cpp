#include "modicons.h"

#include "fsutil.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QMimeDatabase>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>

namespace {
bool g_enabled = false;
bool g_themeReady = false;

// o winfile apaga QT_QPA_PLATFORMTHEME, então o tema de ícones do Plasma é lido do kdeglobals
void ensureTheme()
{
    if (g_themeReady)
        return;
    g_themeReady = true;
    // sem o tema da plataforma (o winfile o desliga), o Qt só procura em ":/icons":
    // acrescenta as pastas de ícones do padrão XDG
    QStringList paths = QIcon::themeSearchPaths();
    auto addPath = [&paths](const QString &p) {
        if (!paths.contains(p) && QFileInfo(p).isDir())
            paths << p;
    };
    const QString dataHome = qEnvironmentVariable("XDG_DATA_HOME", QDir::homePath() + QStringLiteral("/.local/share"));
    addPath(dataHome + QStringLiteral("/icons"));
    addPath(QDir::homePath() + QStringLiteral("/.icons"));
    QString dataDirs = qEnvironmentVariable("XDG_DATA_DIRS");
    if (dataDirs.isEmpty())
        dataDirs = QStringLiteral("/usr/local/share:/usr/share");
    for (const QString &d : dataDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts))
        addPath(d + QStringLiteral("/icons"));
    QIcon::setThemeSearchPaths(paths);
    const QString cur = QIcon::themeName();
    if (cur.isEmpty() || cur == QLatin1String("hicolor")) {
        const QString kg = QStandardPaths::locate(QStandardPaths::GenericConfigLocation, QStringLiteral("kdeglobals"));
        QString name;
        if (!kg.isEmpty()) {
            QSettings s(kg, QSettings::IniFormat);
            name = s.value(QStringLiteral("Icons/Theme")).toString();
        }
        QIcon::setThemeName(name.isEmpty() ? QStringLiteral("breeze") : name);
    }
    QIcon::setFallbackThemeName(QStringLiteral("breeze"));
}

// procura o arquivo do ícone direto nas pastas do tema: o Qt confia no icon-theme.cache,
// que pode estar desatualizado (ex.: text-csv do Breeze); o Dolphin não depende dele
QIcon fromThemeDirs(const QString &name)
{
    static QHash<QString, QIcon> found;
    auto it = found.constFind(name);
    if (it != found.constEnd())
        return *it;
    QStringList themes{QIcon::themeName(), QStringLiteral("breeze"), QStringLiteral("hicolor")};
    themes.removeDuplicates();
    static const char *const cats[] = {"mimetypes", "places", "devices", "emblems", "apps", "actions"};
    static const char *const sizes[] = {"16", "22", "24", "32", "48", "64", "scalable"};
    QIcon icon;
    for (const QString &th : themes)
        for (const QString &base : QIcon::themeSearchPaths())
            for (const char *cat : cats)
                for (const char *sz : sizes)
                    for (const char *ext : {".svg", ".png"}) {
                        const QString f = QStringLiteral("%1/%2/%3/%4/%5%6").arg(base, th, QLatin1String(cat), QLatin1String(sz), name, QLatin1String(ext));
                        if (QFileInfo::exists(f))
                            icon.addFile(f);
                    }
    found.insert(name, icon);
    return icon;
}

QIcon themed(const QStringList &names)
{
    for (const QString &n : names) {
        if (n.isEmpty())
            continue;
        if (QIcon::hasThemeIcon(n))
            return QIcon::fromTheme(n);
        const QIcon i = fromThemeDirs(n);
        if (!i.isNull())
            return i;
    }
    return QIcon::fromTheme(QStringLiteral("unknown"));
}

// pastas especiais do usuário, como o Dolphin mostra
QString folderIconName(const QString &path)
{
    static QHash<QString, QString> special;
    if (special.isEmpty()) {
        auto add = [](QStandardPaths::StandardLocation loc, const char *icon) {
            const QString p = QStandardPaths::writableLocation(loc);
            if (!p.isEmpty() && p != QDir::homePath())
                special.insert(QDir::cleanPath(p), QString::fromLatin1(icon));
        };
        add(QStandardPaths::DesktopLocation, "user-desktop");
        add(QStandardPaths::DocumentsLocation, "folder-documents");
        add(QStandardPaths::DownloadLocation, "folder-download");
        add(QStandardPaths::MusicLocation, "folder-music");
        add(QStandardPaths::PicturesLocation, "folder-pictures");
        add(QStandardPaths::MoviesLocation, "folder-videos");
        add(QStandardPaths::TemplatesLocation, "folder-templates");
        add(QStandardPaths::PublicShareLocation, "folder-public");
        special.insert(QDir::cleanPath(QDir::homePath()), QStringLiteral("user-home"));
    }
    return special.value(QDir::cleanPath(path));
}

// tipos que o banco de tipos do sistema não conhece
QString extraIconName(const QString &name)
{
    const QString ext = name.section(QLatin1Char('.'), -1).toLower();
    if (ext == QLatin1String("aab"))
        return QStringLiteral("application-vnd.android.package-archive");
    return {};
}

QStringList namesFor(const FileEntry &e)
{
    if (e.isUp)
        return {QStringLiteral("go-parent-folder"), QStringLiteral("go-up")};
    if (e.isDir)
        return {folderIconName(e.path), QStringLiteral("folder")};
    static QMimeDatabase db;
    const QMimeType t = db.mimeTypeForFile(e.path, QMimeDatabase::MatchExtension);
    QStringList names{extraIconName(e.name)};
    if (t.isValid() && !t.isDefault()) {
        names << t.iconName() << t.genericIconName();
        const QString major = t.name().section(QLatin1Char('/'), 0, 0);
        if (major == QLatin1String("text") || major == QLatin1String("image") || major == QLatin1String("audio") ||
            major == QLatin1String("video"))
            names << major + QStringLiteral("-x-generic");
    }
    if (FsUtil::isProgram(e))
        names << QStringLiteral("application-x-executable");
    names << QStringLiteral("application-octet-stream") << QStringLiteral("unknown");
    return names;
}
}

namespace ModernIcons {

bool enabled() { return g_enabled; }

void setEnabled(bool on)
{
    g_enabled = on;
    if (on)
        ensureTheme();
}

QPixmap forEntry(const FileEntry &e, qreal dpr)
{
    ensureTheme();
    const QStringList names = namesFor(e);
    const QString key = names.join(QLatin1Char('|')) + QLatin1Char('#') + QString::number(dpr) +
                        (e.isLink ? QLatin1Char('L') : QLatin1Char('-')) + (e.hidden ? QLatin1Char('H') : QLatin1Char('-'));
    static QHash<QString, QPixmap> cache;
    auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return *it;

    QPixmap pm(QSize(16, 16) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        if (e.hidden)
            p.setOpacity(0.5);  // ocultos aparecem esmaecidos, como no Dolphin
        p.drawPixmap(0, 0, themed(names).pixmap(QSize(16, 16), dpr));
        if (e.isLink && !e.isUp) {
            p.setOpacity(1.0);
            const QIcon emb = themed({QStringLiteral("emblem-symbolic-link")});
            if (!emb.isNull())
                p.drawPixmap(0, 8, emb.pixmap(QSize(8, 8), dpr));
        }
    }
    cache.insert(key, pm);
    return pm;
}

}
