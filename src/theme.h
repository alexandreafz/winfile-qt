// Cores do sistema (GetSysColor) e medidas de fonte usadas pelo winfile original.
#pragma once

#include <QColor>
#include <QFont>
#include <QObject>
#include <QPalette>

class QPainter;
class QRect;

namespace Sys {
QColor window();
QColor windowText();
QColor highlight();
QColor highlightText();
QColor btnFace();
QColor btnShadow();
QColor btnHighlight();
QColor btnText();
QColor grayText();
QColor appWorkspace();
QColor darkShadow();
QColor frame();
}

// Equivalentes das globais dxText, dyText, dyFileName etc. do winfile.
struct Metrics {
    QFont font;           // fonte das listas (Opções > Fonte)
    int dxText = 6;       // largura média de caractere
    int dyText = 13;      // altura da linha de texto
    int dyFileName = 16;  // altura de um item nas listas
    int dxDrive = 40;     // célula da barra de unidades (sem o rótulo)
    int dyDrive = 22;
};

enum { dxFolder = 16, dyFolder = 16, dxDriveBitmap = 23, dyDriveBitmap = 14, dyBorder = 1, dyBorderx2 = 2 };

class Theme : public QObject {
    Q_OBJECT
public:
    enum Scheme { NT4, Win2000 };

    static Theme *instance();
    static const Metrics &m() { return instance()->m_metrics; }

    Scheme scheme() const { return m_scheme; }
    void setScheme(Scheme s);
    // Visual moderno: fontes do sistema (KDE Plasma) com suavização e bitmaps ampliados
    bool modern() const { return m_modern; }
    void setModern(bool on);
    QFont menuFont() const;
    QFont titleFont() const;
    void setListFont(const QFont &f);
    QPalette palette() const;
    QFont uiFont() const;

    // DrawFocusRect: retângulo pontilhado em XOR.
    static void drawFocusRect(QPainter &p, const QRect &r);
    // Borda 3D afundada de 1 pixel (estilo das áreas de status).
    static void drawSunken(QPainter &p, const QRect &r);

signals:
    void changed();

private:
    Theme();
    void recompute();

    static QFont kdeFont(const char *key, const QFont &fallback);

    Scheme m_scheme = NT4;
    bool m_modern = false;
    Metrics m_metrics;
};
