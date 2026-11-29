#include "theme.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QFileSystemWatcher>
#include <QFontMetrics>
#include <QHash>
#include <QTimer>
#include <QPainter>

namespace {
struct Colors {
    QColor window, windowText, highlight, highlightText, btnFace, btnShadow,
        btnHighlight, btnText, grayText, appWorkspace, darkShadow, light;
    QColor frame;  // bordas de 1 px (WS_BORDER): preto no clássico
};

Colors g_kde;

// Esquema de cores do KDE Plasma (~/.config/kdeglobals), com o Breeze como reserva
Colors readKdeColors()
{
    QHash<QString, QColor> v;
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals"));
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QString group;
        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.startsWith(QLatin1Char('['))) {
                group = line;
                continue;
            }
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq < 0)
                continue;
            const QStringList rgb = line.mid(eq + 1).split(QLatin1Char(','));
            if (rgb.size() >= 3)
                v.insert(group + line.left(eq), QColor(rgb[0].toInt(), rgb[1].toInt(), rgb[2].toInt()));
        }
    }
    auto get = [&](const char *group, const char *key, QColor def) {
        return v.value(QStringLiteral("[%1]%2").arg(QLatin1String(group), QLatin1String(key)), def);
    };
    Colors c;
    c.window = get("Colors:View", "BackgroundNormal", QColor(255, 255, 255));
    c.windowText = get("Colors:View", "ForegroundNormal", QColor(35, 38, 41));
    c.highlight = get("Colors:Selection", "BackgroundNormal", QColor(61, 174, 233));
    c.highlightText = get("Colors:Selection", "ForegroundNormal", QColor(255, 255, 255));
    c.btnFace = get("Colors:Window", "BackgroundNormal", QColor(239, 240, 241));
    c.btnText = get("Colors:Window", "ForegroundNormal", QColor(35, 38, 41));
    c.grayText = get("Colors:Window", "ForegroundInactive", QColor(112, 125, 138));
    const bool dark = c.btnFace.lightness() < 128;
    c.btnShadow = dark ? c.btnFace.lighter(170) : c.btnFace.darker(135);
    c.btnHighlight = dark ? c.btnFace.lighter(130) : c.btnFace.lighter(115);
    if (!dark && c.btnHighlight == c.btnFace)
        c.btnHighlight = QColor(255, 255, 255);
    c.darkShadow = dark ? c.btnFace.darker(200) : c.btnFace.darker(220);
    c.light = dark ? c.btnFace.lighter(115) : c.btnFace.lighter(105);
    c.appWorkspace = dark ? c.btnFace.darker(140) : c.btnFace.darker(118);
    c.frame = dark ? c.btnFace.lighter(160) : c.btnFace.darker(150);
    return c;
}

const Colors &colors()
{
    static const Colors nt4 = {
        QColor(0xFF, 0xFF, 0xFF), QColor(0, 0, 0), QColor(0x00, 0x00, 0x80), QColor(0xFF, 0xFF, 0xFF),
        QColor(0xC0, 0xC0, 0xC0), QColor(0x80, 0x80, 0x80), QColor(0xFF, 0xFF, 0xFF), QColor(0, 0, 0),
        QColor(0x80, 0x80, 0x80), QColor(0x80, 0x80, 0x80), QColor(0, 0, 0), QColor(0xDF, 0xDF, 0xDF),
        QColor(0, 0, 0)};
    static const Colors w2k = {
        QColor(0xFF, 0xFF, 0xFF), QColor(0, 0, 0), QColor(0x0A, 0x24, 0x6A), QColor(0xFF, 0xFF, 0xFF),
        QColor(0xD4, 0xD0, 0xC8), QColor(0x80, 0x80, 0x80), QColor(0xFF, 0xFF, 0xFF), QColor(0, 0, 0),
        QColor(0x80, 0x80, 0x80), QColor(0x80, 0x80, 0x80), QColor(0x40, 0x40, 0x40), QColor(0xD4, 0xD0, 0xC8),
        QColor(0, 0, 0)};
    if (Theme::instance()->modern())
        return g_kde;
    return Theme::instance()->scheme() == Theme::Win2000 ? w2k : nt4;
}
}

namespace Sys {
QColor window() { return colors().window; }
QColor windowText() { return colors().windowText; }
QColor highlight() { return colors().highlight; }
QColor highlightText() { return colors().highlightText; }
QColor btnFace() { return colors().btnFace; }
QColor btnShadow() { return colors().btnShadow; }
QColor btnHighlight() { return colors().btnHighlight; }
QColor btnText() { return colors().btnText; }
QColor grayText() { return colors().grayText; }
QColor appWorkspace() { return colors().appWorkspace; }
QColor darkShadow() { return colors().darkShadow; }
QColor frame() { return colors().frame; }
}

Theme *Theme::instance()
{
    static Theme *t = new Theme;
    return t;
}

Theme::Theme()
{
    m_metrics.font = uiFont();
    recompute();
}

QFont Theme::kdeFont(const char *key, const QFont &fallback)
{
    // ~/.config/kdeglobals, grupo [General]: "font=Noto Sans,10,-1,5,400,..."
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals"));
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        bool general = false;
        const QString prefix = QString::fromLatin1(key) + QLatin1Char('=');
        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.startsWith(QLatin1Char('[')))
                general = line == QLatin1String("[General]");
            else if (general && line.startsWith(prefix)) {
                QFont font;
                if (font.fromString(line.mid(prefix.size())))
                    return font;
            }
        }
    }
    return fallback;
}

QFont Theme::uiFont() const
{
    if (m_modern) {
        // padrão do Plasma: Noto Sans 10
        QFont f = kdeFont("font", QFont(QStringLiteral("Noto Sans"), 10));
        f.setStyleStrategy(QFont::PreferAntialias);
        // hinting só vertical ("leve", como no Plasma): nítido e com medidas estáveis em 125%
        f.setHintingPreference(QFont::PreferVerticalHinting);
        f.setWeight(QFont::Normal);
        return f;
    }
    if (m_scheme == Win2000) {
        QFont f(QStringLiteral("Tahoma"));
        f.setPointSizeF(8);
        // sem hinting: medidas iguais com escala fracionária (ex.: 125%)
        f.setHintingPreference(QFont::PreferNoHinting);
        f.setWeight(QFont::Normal);
        return f;
    }
    // MS Sans Serif 8 (bitmaps do Wine convertidos por tools/fon2ttf.py):
    // 11 px por em = 1 pixel da fonte original por pixel lógico
    QFont f(QStringLiteral("Winfile Sans Serif"));
    f.setPixelSize(11);
    f.setHintingPreference(QFont::PreferNoHinting);
    f.setWeight(QFont::Normal);  // explícito: não herda o negrito do título da janela
    return f;
}

QFont Theme::menuFont() const
{
    if (!m_modern)
        return uiFont();
    QFont f = kdeFont("menuFont", uiFont());
    f.setStyleStrategy(QFont::PreferAntialias);
    f.setHintingPreference(QFont::PreferVerticalHinting);
    return f;
}

QFont Theme::titleFont() const
{
    QFont f = m_modern ? kdeFont("activeFont", uiFont()) : uiFont();
    f.setStyleStrategy(QFont::PreferAntialias);
    f.setHintingPreference(m_modern ? QFont::PreferVerticalHinting : QFont::PreferNoHinting);
    f.setBold(true);
    return f;
}

void Theme::setModern(bool on)
{
    if (m_modern == on)
        return;
    m_modern = on;
    if (on) {
        g_kde = readKdeColors();
        // acompanha a troca de tema no Plasma com o programa aberto
        static QFileSystemWatcher *watcher = nullptr;
        if (!watcher) {
            watcher = new QFileSystemWatcher(this);
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
            watcher->addPath(dir + QStringLiteral("/kdeglobals"));
            watcher->addPath(dir);  // o kdeglobals é regravado por substituição
            auto *debounce = new QTimer(this);
            debounce->setSingleShot(true);
            debounce->setInterval(400);
            connect(debounce, &QTimer::timeout, this, [this, dir] {
                if (!m_modern)
                    return;
                if (!watcher->files().contains(dir + QStringLiteral("/kdeglobals")))
                    watcher->addPath(dir + QStringLiteral("/kdeglobals"));
                const Colors c = readKdeColors();
                const QFont oldFont = uiFont();
                if (c.window == g_kde.window && c.btnFace == g_kde.btnFace && c.highlight == g_kde.highlight &&
                    c.windowText == g_kde.windowText && c.btnText == g_kde.btnText)
                    return;
                g_kde = c;
                Q_UNUSED(oldFont)
                emit changed();
            });
            connect(watcher, &QFileSystemWatcher::fileChanged, debounce, qOverload<>(&QTimer::start));
            connect(watcher, &QFileSystemWatcher::directoryChanged, debounce, qOverload<>(&QTimer::start));
        }
    }
    m_metrics.font = uiFont();
    recompute();
    emit changed();
}

void Theme::setScheme(Scheme s)
{
    m_scheme = s;
    emit changed();
}

void Theme::setListFont(const QFont &font)
{
    QFont f = font;
    f.setHintingPreference(m_modern ? QFont::PreferVerticalHinting : QFont::PreferNoHinting);
    f.setWeight(font.weight());
    f.setItalic(font.italic());
    m_metrics.font = f;
    recompute();
    emit changed();
}

void Theme::recompute()
{
    QFontMetrics fm(m_metrics.font);
    m_metrics.dxText = qMax(1, fm.averageCharWidth());
    m_metrics.dyText = fm.height();
    m_metrics.dyFileName = qMax(m_metrics.dyText, int(dyFolder));
    // wfinit.c: dxDrive = dxDriveBitmap + tmMaxCharWidth + 4*dyBorderx2
    m_metrics.dxDrive = dxDriveBitmap + 4 * dyBorderx2;
    m_metrics.dyDrive = qMax(dyDriveBitmap + 4 * dyBorderx2, m_metrics.dyText);
}

QPalette Theme::palette() const
{
    const Colors &c = colors();
    QPalette p;
    for (auto g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        p.setColor(g, QPalette::Window, c.btnFace);
        p.setColor(g, QPalette::WindowText, c.btnText);
        p.setColor(g, QPalette::Base, c.window);
        p.setColor(g, QPalette::AlternateBase, c.window);
        p.setColor(g, QPalette::Text, c.windowText);
        p.setColor(g, QPalette::Button, c.btnFace);
        p.setColor(g, QPalette::ButtonText, c.btnText);
        p.setColor(g, QPalette::Light, c.btnHighlight);
        p.setColor(g, QPalette::Midlight, c.light);
        p.setColor(g, QPalette::Mid, c.btnShadow);
        p.setColor(g, QPalette::Dark, c.btnShadow);
        p.setColor(g, QPalette::Shadow, c.darkShadow);
        p.setColor(g, QPalette::Highlight, c.highlight);
        p.setColor(g, QPalette::HighlightedText, c.highlightText);
        p.setColor(g, QPalette::ToolTipBase, QColor(0xFF, 0xFF, 0xE1));
        p.setColor(g, QPalette::ToolTipText, Qt::black);
        p.setColor(g, QPalette::Link, QColor(0, 0, 0xFF));
        p.setColor(g, QPalette::PlaceholderText, c.grayText);
    }
    p.setColor(QPalette::Inactive, QPalette::Highlight, c.btnShadow);
    p.setColor(QPalette::Disabled, QPalette::WindowText, c.grayText);
    p.setColor(QPalette::Disabled, QPalette::Text, c.grayText);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, c.grayText);
    p.setColor(QPalette::Disabled, QPalette::Base, c.btnFace);
    return p;
}

void Theme::drawFocusRect(QPainter &p, const QRect &r)
{
    if (r.width() <= 0 || r.height() <= 0)
        return;
    p.save();
    p.setCompositionMode(QPainter::RasterOp_SourceXorDestination);
    auto dot = [&](int x, int y) {
        if (((x + y) & 1) == 0)
            p.fillRect(x, y, 1, 1, Qt::white);
    };
    for (int x = r.left(); x <= r.right(); ++x) {
        dot(x, r.top());
        if (r.bottom() != r.top())
            dot(x, r.bottom());
    }
    for (int y = r.top() + 1; y < r.bottom(); ++y) {
        dot(r.left(), y);
        if (r.right() != r.left())
            dot(r.right(), y);
    }
    p.restore();
}

void Theme::drawSunken(QPainter &p, const QRect &r)
{
    p.save();
    p.setPen(Sys::btnShadow());
    p.drawLine(r.topLeft(), r.topRight());
    p.drawLine(r.topLeft(), r.bottomLeft());
    p.setPen(Sys::btnHighlight());
    p.drawLine(r.bottomLeft(), r.bottomRight());
    p.drawLine(r.topRight(), r.bottomRight());
    p.restore();
}
