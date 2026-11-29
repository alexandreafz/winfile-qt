// Monta QDialogs a partir de um arquivo .dlg no formato de recursos do Windows,
// convertendo unidades de diálogo em pixels como o Windows faz.
#pragma once

#include <QDialog>
#include <QString>

// Códigos de retorno de botões (winuser.h + winfile)
enum DlgResult { IDOK = 1, IDCANCEL = 2, IDABORT = 3, IDRETRY = 4, IDIGNORE = 5, IDYES = 6, IDNO = 7, IDD_YESALL = 100 };

class ResDialog : public QDialog {
    Q_OBJECT
public:
    // Cria o diálogo pelo nome (ex.: "MOVECOPYDLG"); nunca retorna nulo.
    explicit ResDialog(const QString &name, QWidget *parent = nullptr);

    template <typename T> T *item(const char *id) const { return findChild<T *>(QString::fromLatin1(id)); }
    QString text(const char *id) const;
    void setText(const char *id, const QString &text);
    bool checked(const char *id) const;
    void setChecked(const char *id, bool on);
    void setItemEnabled(const char *id, bool on);
    void setItemVisible(const char *id, bool on);

    // Conversão de unidades de diálogo
    int dluX(int x) const;
    int dluY(int y) const;

signals:
    void buttonClicked(const QString &id);

private:
    int m_baseX = 6;
    int m_baseY = 13;
};
