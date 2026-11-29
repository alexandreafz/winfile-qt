// Barra de ferramentas (tbar.c): lista de unidades + botões com os bitmaps originais.
#pragma once

#include <QComboBox>
#include <QHash>
#include <QWidget>

class QAction;
class QToolButton;
class QHBoxLayout;

class DriveCombo : public QComboBox {
    Q_OBJECT
public:
    explicit DriveCombo(QWidget *parent = nullptr);
    void reload();
    static constexpr int PlacePathRole = Qt::UserRole + 1;   // caminho de um atalho do Dolphin
protected:
    void paintEvent(QPaintEvent *) override;
};

class ToolBar : public QWidget {
    Q_OBJECT
public:
    explicit ToolBar(QWidget *parent = nullptr);

    // Monta os botões: índices de bitmap e ações (nullptr = separador)
    void setButtons(const QList<QPair<int, QAction *>> &buttons);
    DriveCombo *driveCombo() const { return m_combo; }
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    DriveCombo *m_combo;
    QHBoxLayout *m_layout;
    QList<QWidget *> m_items;
};
