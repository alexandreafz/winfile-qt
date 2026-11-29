#include "bitmaps.h"

#include "theme.h"

#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QVector>

namespace {
struct Cache {
    bool loaded = false;
    QVector<QPixmap> files[2];
    QVector<QPixmap> drives;
    QVector<QPixmap> mini[2];
    QVector<QPixmap> tools;
    QVector<QPixmap> toolsDisabled;
};

Cache &cache()
{
    static Cache c;
    return c;
}

// Troca as cores especiais (LoadBitmaps em wfinit.c)
QImage fixColors(QImage img, const QColor &bg, const QColor &bgSel, bool transparentFace, bool inkFromTheme = false)
{
    // em tema escuro, o traço preto dos botões e unidades vira a cor do texto do tema
    const bool ink = inkFromTheme && Sys::btnFace().lightness() < 128;
    const QRgb inkColor = Sys::btnText().rgb();
    img = img.convertToFormat(QImage::Format_ARGB32);
    const QRgb face = Sys::btnFace().rgb();
    const QRgb shadow = Sys::btnShadow().rgb();
    for (int y = 0; y < img.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const QRgb c = line[x] & 0xFFFFFF;
            if (c == 0x00FF00)
                line[x] = bg.rgb();
            else if (c == 0xFF00FF)
                line[x] = bgSel.rgb();
            else if (c == 0xC0C0C0)
                line[x] = transparentFace ? qRgba(0, 0, 0, 0) : face;
            else if (c == 0x808080)
                line[x] = shadow;
            else if (ink && c == 0x000000 && qAlpha(line[x]) == 255)
                line[x] = inkColor;
            else if (ink && c == 0xFFFFFF && qAlpha(line[x]) == 255)
                line[x] = face;  // páginas brancas viram o fundo: desenho invertido
        }
    }
    return img;
}

// Scale2x (EPX): dobra a imagem sem borrar, preservando as diagonais da pixel art
QImage scale2x(const QImage &src)
{
    const int w = src.width(), h = src.height();
    QImage out(w * 2, h * 2, QImage::Format_ARGB32);
    auto px = [&](int x, int y) { return src.pixel(qBound(0, x, w - 1), qBound(0, y, h - 1)); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const QRgb p = px(x, y), a = px(x, y - 1), b = px(x + 1, y), c = px(x - 1, y), d = px(x, y + 1);
            QRgb e1 = p, e2 = p, e3 = p, e4 = p;
            if (c == a && c != d && a != b) e1 = a;
            if (a == b && a != c && b != d) e2 = b;
            if (d == c && d != b && c != a) e3 = c;
            if (b == d && b != a && d != c) e4 = d;
            out.setPixel(2 * x, 2 * y, e1);
            out.setPixel(2 * x + 1, 2 * y, e2);
            out.setPixel(2 * x, 2 * y + 1, e3);
            out.setPixel(2 * x + 1, 2 * y + 1, e4);
        }
    return out;
}

// No visual moderno, amplia 4x com Scale2x e reduz suavemente para a resolução
// real da tela (ex.: 20 px para 16 px lógicos em 125%); no clássico, pixels originais.
QPixmap make(const QImage &img)
{
    if (!Theme::instance()->modern())
        return QPixmap::fromImage(img);
    const qreal dpr = qMax<qreal>(1.0, qApp->devicePixelRatio());
    const QImage big = scale2x(scale2x(img.convertToFormat(QImage::Format_ARGB32)));
    const QSize dev(qRound(img.width() * dpr), qRound(img.height() * dpr));
    QPixmap pm = QPixmap::fromImage(big.scaled(dev, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    pm.setDevicePixelRatio(qreal(dev.width()) / img.width());
    return pm;
}

// Versão "desabilitada" no estilo comctl32: relevo branco + cinza escuro
QImage disabledTool(const QImage &src)
{
    QImage mask(src.size(), QImage::Format_ARGB32);
    mask.fill(Qt::transparent);
    QImage hi = mask, sh = mask;
    for (int y = 0; y < src.height(); ++y)
        for (int x = 0; x < src.width(); ++x) {
            const QRgb c = src.pixel(x, y);
            if (qAlpha(c) == 0)
                continue;
            if (qGray(c) < 0xC0) {
                sh.setPixel(x, y, Sys::btnShadow().rgb());
                if (x + 1 < src.width() && y + 1 < src.height())
                    hi.setPixel(x + 1, y + 1, Sys::btnHighlight().rgb());
            }
        }
    QImage out(src.size(), QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.drawImage(0, 0, hi);
    p.drawImage(0, 0, sh);
    p.end();
    return out;
}

void ensure()
{
    Cache &c = cache();
    if (c.loaded)
        return;
    c.loaded = true;

    QImage wb(QStringLiteral(":/bmp/wbbitmap.bmp"));
    for (int sel = 0; sel < 2; ++sel) {
        QImage img = fixColors(wb, sel ? Sys::highlight() : Sys::window(), Sys::highlight(), false);
        c.files[sel].clear();
        for (int i = 0; i < wb.width() / dxFolder; ++i)
            c.files[sel].append(make(img.copy(i * dxFolder, sel * dyFolder, dxFolder, dyFolder)));
    }
    {
        QImage img = fixColors(wb, Sys::btnFace(), Sys::btnFace(), false, true);
        c.drives.clear();
        for (int i = 0; i < 6; ++i)
            c.drives.append(make(img.copy(i * dxDriveBitmap, 2 * dyFolder, dxDriveBitmap, dyDriveBitmap)));
    }
    for (int sel = 0; sel < 2; ++sel) {
        const QColor bg = sel ? Sys::highlight() : Sys::window();
        QImage img = fixColors(wb, bg, bg, false);
        c.mini[sel].clear();
        for (int i = 0; i < 6; ++i)
            c.mini[sel].append(make(img.copy(i * dxDriveBitmap, 2 * dyFolder + dyDriveBitmap, 16, 9)));
        // DrivePlace: a pasta fechada do winfile reduzida para 16x9
        QImage mini(16, 9, QImage::Format_ARGB32);
        mini.fill(bg);
        QPainter p(&mini);
        p.drawImage(2, 0, img.copy(BM_IND_CLOSE * dxFolder, 2, dxFolder, 13).scaled(12, 9, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        p.end();
        c.mini[sel].append(make(mini));
    }
    c.tools.clear();
    c.toolsDisabled.clear();
    for (const char *name : {":/bmp/toolbar.bmp", ":/bmp/xtratool.bmp"}) {
        QImage img = fixColors(QImage(QString::fromLatin1(name)), Sys::btnFace(), Sys::btnFace(), true, true);
        for (int i = 0; i < img.width() / 16; ++i) {
            QImage one = img.copy(i * 16, 0, 16, 15);
            c.tools.append(make(one));
            c.toolsDisabled.append(make(disabledTool(one)));
        }
    }
}
}

namespace Bitmaps {
void reload()
{
    cache().loaded = false;
    ensure();
}

const QPixmap &file(int index, bool selected)
{
    ensure();
    const auto &v = cache().files[selected ? 1 : 0];
    return v[qBound(0, index, int(v.size()) - 1)];
}

const QPixmap &drive(int kind)
{
    ensure();
    return cache().drives[qBound(0, kind, 5)];
}

const QPixmap &miniDrive(int kind, bool selected)
{
    ensure();
    return cache().mini[selected ? 1 : 0][qBound(0, kind, int(DrivePlace))];
}

QIcon toolButton(int index)
{
    ensure();
    QIcon icon;
    if (index >= 0 && index < cache().tools.size()) {
        icon.addPixmap(cache().tools[index], QIcon::Normal);
        icon.addPixmap(cache().toolsDisabled[index], QIcon::Disabled);
    }
    return icon;
}

QIcon appIcon()
{
    QIcon icon;
    for (const char *s : {":/ico/winfile16.png", ":/ico/winfile32.png", ":/ico/winfile48.png", ":/ico/winfile256.png"})
        icon.addFile(QString::fromLatin1(s));
    return icon;
}

QPixmap windowIcon(const char *name)
{
    return QPixmap(QStringLiteral(":/ico/%1.png").arg(QString::fromLatin1(name)));
}

QCursor dragCursor(bool copy, bool multiple, int kind)
{
    const char *names[3][2] = {{"smove", "scopy"}, {"slink", "slink"}, {"shard", "shard"}};
    QString n = QString::fromLatin1(names[qBound(0, kind, 2)][copy ? 1 : 0]);
    if (multiple)
        n[0] = QLatin1Char('m');
    return QCursor(QPixmap(QStringLiteral(":/cur/%1.png").arg(n)), multiple ? 9 : 5, 9);
}
}
