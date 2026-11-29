// Barra de status com três partes (SB_SETPARTS em winfile.c)
#pragma once

#include <QWidget>

class StatusBar : public QWidget {
    Q_OBJECT
public:
    explicit StatusBar(QWidget *parent = nullptr);
    void setTexts(const QString &left, const QString &middle, const QString &right = QString());
    void setSimple(const QString &text);   // mensagem única (ex.: menus)
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;

private:
    QString m_parts[3];
    QString m_simple;
};
