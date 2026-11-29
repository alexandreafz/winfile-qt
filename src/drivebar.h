// Barra de unidades (wfdrives.c)
#pragma once

#include <QWidget>

class DriveBar : public QWidget {
    Q_OBJECT
public:
    explicit DriveBar(QWidget *parent = nullptr);

    void setCurrent(int index);
    int current() const { return m_current; }
    int heightForWidth(int w) const override;
    bool hasHeightForWidth() const override { return true; }
    QSize sizeHint() const override;

signals:
    void driveActivated(int index);         // clique simples
    void driveOpenNew(int index);           // duplo clique: nova janela
    void dropRequested(const QStringList &paths, const QString &target, Qt::DropAction action);
    void tabOut();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void focusInEvent(QFocusEvent *) override;
    void focusOutEvent(QFocusEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dragMoveEvent(QDragMoveEvent *) override;
    void dragLeaveEvent(QDragLeaveEvent *) override;
    void dropEvent(QDropEvent *) override;
    bool focusNextPrevChild(bool) override { emit tabOut(); return true; }

private:
    QVector<QRect> layoutRects(int width) const;
    int cellWidth(int i) const;
    int driveAt(const QPoint &p) const;

    int m_current = 0;
    int m_focus = 0;
    int m_drop = -1;
};
