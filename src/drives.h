// Unidades: no Linux, pontos de montagem (mais a pasta pessoal como "~").
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>

struct Drive {
    QString root;     // caminho do ponto de montagem
    QString label;    // texto curto na barra de unidades
    QString volume;   // rótulo do volume (vai no título da janela)
    QString device;
    QString fsType;
    int kind = 2;     // DriveKind
};

class Drives : public QObject {
    Q_OBJECT
public:
    static Drives *instance();
    const QVector<Drive> &list() const { return m_list; }
    int indexForPath(const QString &path) const;   // unidade que contém o caminho
    void refresh();
    // atalhos do painel "Locais" do Dolphin (~/.local/share/user-places.xbel), kind = DrivePlace
    static QVector<Drive> places();

signals:
    void changed();
    void placesChanged();

private:
    Drives();
    QVector<Drive> scan() const;
    QVector<Drive> m_list;
    QStringList m_placesSig;
    QTimer m_timer;
};
