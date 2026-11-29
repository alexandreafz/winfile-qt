#include "dlgloader.h"

#include "bitmaps.h"
#include "theme.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFrame>
#include <QGroupBox>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QStyle>

namespace {

struct Tok {
    enum Kind { Str, Num, Ident, Sym, End } kind = End;
    QString text;
};

class Lexer {
public:
    explicit Lexer(const QString &s) : m_s(s) {}
    QVector<Tok> all()
    {
        QVector<Tok> v;
        for (;;) {
            Tok t = next();
            v.append(t);
            if (t.kind == Tok::End)
                break;
        }
        return v;
    }

private:
    Tok next()
    {
        skipSpace();
        Tok t;
        if (m_i >= m_s.size())
            return t;
        QChar c = m_s[m_i];
        if (c == QLatin1Char('"')) {
            ++m_i;
            QString out;
            while (m_i < m_s.size()) {
                QChar d = m_s[m_i++];
                if (d == QLatin1Char('"')) {
                    if (m_i < m_s.size() && m_s[m_i] == QLatin1Char('"')) {
                        out += d;
                        ++m_i;
                        continue;
                    }
                    break;
                }
                if (d == QLatin1Char('\\') && m_i < m_s.size()) {
                    QChar e = m_s[m_i++];
                    if (e == QLatin1Char('n')) out += QLatin1Char('\n');
                    else if (e == QLatin1Char('t')) out += QLatin1Char('\t');
                    else out += e;
                    continue;
                }
                out += d;
            }
            t.kind = Tok::Str;
            t.text = out;
            return t;
        }
        if (c.isDigit() || (c == QLatin1Char('-') && m_i + 1 < m_s.size() && m_s[m_i + 1].isDigit())) {
            int st = m_i++;
            while (m_i < m_s.size() && (m_s[m_i].isLetterOrNumber()))
                ++m_i;
            t.kind = Tok::Num;
            t.text = m_s.mid(st, m_i - st);
            return t;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            int st = m_i++;
            while (m_i < m_s.size() && (m_s[m_i].isLetterOrNumber() || m_s[m_i] == QLatin1Char('_')))
                ++m_i;
            t.kind = Tok::Ident;
            t.text = m_s.mid(st, m_i - st);
            return t;
        }
        ++m_i;
        t.kind = Tok::Sym;
        t.text = c;
        return t;
    }

    void skipSpace()
    {
        for (;;) {
            while (m_i < m_s.size() && m_s[m_i].isSpace())
                ++m_i;
            if (m_s.mid(m_i, 2) == QLatin1String("//")) {
                while (m_i < m_s.size() && m_s[m_i] != QLatin1Char('\n'))
                    ++m_i;
                continue;
            }
            if (m_s.mid(m_i, 2) == QLatin1String("/*")) {
                int e = m_s.indexOf(QLatin1String("*/"), m_i + 2);
                m_i = e < 0 ? m_s.size() : e + 2;
                continue;
            }
            if (m_i < m_s.size() && m_s[m_i] == QLatin1Char('#')) {
                while (m_i < m_s.size() && m_s[m_i] != QLatin1Char('\n'))
                    ++m_i;
                continue;
            }
            break;
        }
    }

    QString m_s;
    int m_i = 0;
};

// Um argumento: termos ligados por '|', cada termo pode ter NOT
struct Arg {
    QStringList terms;    // estilos/identificadores (NOT X vira "!X")
    QString str;          // se for string
    bool isStr = false;
    int num() const { return terms.isEmpty() ? 0 : terms.first().toInt(); }
    QString ident() const { return isStr ? str : (terms.isEmpty() ? QString() : terms.first()); }
    bool has(const char *s) const { return terms.contains(QString::fromLatin1(s)); }
    bool hasNot(const char *s) const { return terms.contains(QLatin1Char('!') + QString::fromLatin1(s)); }
};

struct Control {
    QString keyword;
    QVector<Arg> args;
};

struct DlgDef {
    QString name;
    int x = 0, y = 0, w = 0, h = 0;
    QString caption;
    QVector<Control> controls;
};

class Parser {
public:
    explicit Parser(const QVector<Tok> &t) : m_t(t) {}

    QHash<QString, DlgDef> parse()
    {
        QHash<QString, DlgDef> out;
        while (peek().kind != Tok::End) {
            if (peek().kind == Tok::Ident && (peek(1).text == QLatin1String("DIALOG") || peek(1).text == QLatin1String("DIALOGEX"))) {
                DlgDef d;
                d.name = take().text;
                take();
                QVector<Arg> hdr = args();
                if (hdr.size() >= 4) {
                    d.x = hdr[0].num();
                    d.y = hdr[1].num();
                    d.w = hdr[2].num();
                    d.h = hdr[3].num();
                }
                while (peek().kind != Tok::End && peek().text != QLatin1String("BEGIN")) {
                    const QString kw = take().text;
                    if (kw == QLatin1String("CAPTION"))
                        d.caption = take().text;
                    else if (kw == QLatin1String("STYLE") || kw == QLatin1String("EXSTYLE") || kw == QLatin1String("FONT"))
                        args();
                    else if (kw == QLatin1String("DIALOGRESIZE") || kw == QLatin1String("DIALOGRESIZECONTROL"))
                        skipBraces();
                }
                take();  // BEGIN
                while (peek().kind != Tok::End && peek().text != QLatin1String("END")) {
                    if (peek().text == QLatin1String("DIALOGRESIZECONTROL")) {
                        take();
                        skipBraces();
                        continue;
                    }
                    Control c;
                    c.keyword = take().text;
                    c.args = args();
                    d.controls.append(c);
                }
                take();  // END
                out.insert(d.name, d);
            } else {
                take();
            }
        }
        return out;
    }

private:
    const Tok &peek(int k = 0) const
    {
        static Tok end;
        return m_i + k < m_t.size() ? m_t[m_i + k] : end;
    }
    Tok take() { return m_i < m_t.size() ? m_t[m_i++] : Tok(); }

    void skipBraces()
    {
        if (peek().text != QLatin1String("{"))
            return;
        int depth = 0;
        do {
            Tok t = take();
            if (t.text == QLatin1String("{")) ++depth;
            else if (t.text == QLatin1String("}")) --depth;
            if (t.kind == Tok::End) return;
        } while (depth > 0);
    }

    Arg arg()
    {
        Arg a;
        if (peek().kind == Tok::Str) {
            a.isStr = true;
            a.str = take().text;
            return a;
        }
        for (;;) {
            bool neg = false;
            if (peek().text == QLatin1String("NOT")) {
                take();
                neg = true;
            }
            Tok t = take();
            a.terms << (neg ? QLatin1Char('!') + t.text : t.text);
            if (peek().text == QLatin1String("|")) {
                take();
                continue;
            }
            break;
        }
        return a;
    }

    QVector<Arg> args()
    {
        QVector<Arg> v;
        v.append(arg());
        while (peek().text == QLatin1String(",")) {
            take();
            v.append(arg());
        }
        return v;
    }

    QVector<Tok> m_t;
    int m_i = 0;
};

const QHash<QString, DlgDef> &definitions()
{
    static QHash<QString, DlgDef> defs = [] {
        QFile f(QStringLiteral(":/dlg/winfile_pt-BR.dlg"));
        f.open(QIODevice::ReadOnly);
        return Parser(Lexer(QString::fromUtf8(f.readAll())).all()).parse();
    }();
    return defs;
}

int resultFor(const QString &id)
{
    static const QHash<QString, int> ids = {
        {QStringLiteral("IDOK"), IDOK}, {QStringLiteral("1"), IDOK},
        {QStringLiteral("IDCANCEL"), IDCANCEL}, {QStringLiteral("2"), IDCANCEL},
        {QStringLiteral("IDABORT"), IDABORT}, {QStringLiteral("IDRETRY"), IDRETRY},
        {QStringLiteral("IDIGNORE"), IDIGNORE}, {QStringLiteral("IDYES"), IDYES},
        {QStringLiteral("IDNO"), IDNO}, {QStringLiteral("IDD_YESALL"), IDD_YESALL}};
    return ids.value(id, 0);
}

QString canonicalId(const QString &id)
{
    if (id == QLatin1String("1")) return QStringLiteral("IDOK");
    if (id == QLatin1String("2")) return QStringLiteral("IDCANCEL");
    return id;
}

}  // namespace

ResDialog::ResDialog(const QString &name, QWidget *parent) : QDialog(parent)
{
    setObjectName(name);
    setFont(Theme::instance()->uiFont());
    setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint | Qt::WindowCloseButtonHint);

    // Unidades base: largura média de "A..Za..z" e altura da fonte (GetDialogBaseUnits)
    QFontMetrics fm(font());
    const QString az = QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz");
    m_baseX = (fm.horizontalAdvance(az) / 26 + 1) / 2;
    m_baseY = fm.height();

    const DlgDef d = definitions().value(name);
    setWindowTitle(d.caption);
    setFixedSize(dluX(d.w), dluY(d.h));

    QWidget *pendingBuddy = nullptr;  // rótulo esperando o próximo controle
    QLabel *pendingLabel = nullptr;
    QVector<QWidget *> groups;

    for (const Control &c : d.controls) {
        QString text, id, cls;
        QStringList style;
        bool styleNot = false;
        QStringList notStyles;
        int x = 0, y = 0, w = 0, h = 0;
        bool hasText = false;
        const auto &a = c.args;
        auto geom = [&](int i) {
            if (a.size() > i + 3) {
                x = a[i].num();
                y = a[i + 1].num();
                w = a[i + 2].num();
                h = a[i + 3].num();
            }
        };
        auto styles = [&](int i) {
            if (a.size() > i)
                for (const QString &s : a[i].terms) {
                    if (s.startsWith(QLatin1Char('!')))
                        notStyles << s.mid(1);
                    else
                        style << s;
                }
        };
        const QString kw = c.keyword;
        if (kw == QLatin1String("CONTROL")) {
            if (a.size() < 8)
                continue;
            text = a[0].ident();
            hasText = true;
            id = a[1].ident();
            cls = a[2].ident().toLower();
            styles(3);
            geom(4);
        } else if (kw == QLatin1String("LTEXT") || kw == QLatin1String("RTEXT") || kw == QLatin1String("CTEXT")) {
            text = a.value(0).ident();
            hasText = true;
            id = a.value(1).ident();
            cls = QStringLiteral("static");
            geom(2);
            styles(6);
            style << (kw == QLatin1String("RTEXT") ? QStringLiteral("SS_RIGHT")
                      : kw == QLatin1String("CTEXT") ? QStringLiteral("SS_CENTER") : QStringLiteral("SS_LEFT"));
        } else if (kw == QLatin1String("PUSHBUTTON") || kw == QLatin1String("DEFPUSHBUTTON") ||
                   kw == QLatin1String("GROUPBOX") || kw == QLatin1String("AUTOCHECKBOX") ||
                   kw == QLatin1String("CHECKBOX") || kw == QLatin1String("AUTORADIOBUTTON") ||
                   kw == QLatin1String("RADIOBUTTON")) {
            text = a.value(0).ident();
            hasText = true;
            id = a.value(1).ident();
            cls = QStringLiteral("button");
            geom(2);
            styles(6);
            if (kw == QLatin1String("DEFPUSHBUTTON")) style << QStringLiteral("BS_DEFPUSHBUTTON");
            else if (kw == QLatin1String("GROUPBOX")) style << QStringLiteral("BS_GROUPBOX");
            else if (kw.contains(QLatin1String("CHECKBOX"))) style << QStringLiteral("BS_AUTOCHECKBOX");
            else if (kw.contains(QLatin1String("RADIO"))) style << QStringLiteral("BS_AUTORADIOBUTTON");
        } else if (kw == QLatin1String("EDITTEXT") || kw == QLatin1String("LISTBOX") || kw == QLatin1String("COMBOBOX")) {
            id = a.value(0).ident();
            cls = kw == QLatin1String("EDITTEXT") ? QStringLiteral("edit")
                  : kw == QLatin1String("LISTBOX") ? QStringLiteral("listbox") : QStringLiteral("combobox");
            geom(1);
            styles(5);
            if (cls == QLatin1String("edit") || cls == QLatin1String("listbox"))
                if (!notStyles.contains(QLatin1String("WS_BORDER")))
                    style << QStringLiteral("WS_BORDER");
        } else if (kw == QLatin1String("ICON")) {
            text = a.value(0).ident();
            id = a.value(1).ident();
            cls = QStringLiteral("static");
            style << QStringLiteral("SS_ICON");
            x = a.value(2).num();
            y = a.value(3).num();
            w = a.size() > 4 ? a[4].num() : 32;
            h = a.size() > 5 ? a[5].num() : 32;
        } else {
            continue;
        }
        Q_UNUSED(styleNot)
        if (w == 0 && h == 0)
            continue;

        const QRect r(dluX(x), dluY(y), dluX(w), dluY(h));
        auto has = [&](const char *s) { return style.contains(QString::fromLatin1(s)); };
        QWidget *wdg = nullptr;
        bool focusable = false;

        if (cls == QLatin1String("static")) {
            auto *l = new QLabel(this);
            if (has("SS_ICON")) {
                QPixmap pm;
                if (text == QLatin1String("APPICON"))
                    pm = Bitmaps::appIcon().pixmap(32, 32);
                else if (text == QLatin1String("32514"))
                    pm = this->style()->standardIcon(QStyle::SP_MessageBoxQuestion).pixmap(32, 32);
                else
                    pm = this->style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(32, 32);
                l->setPixmap(pm);
                l->setAlignment(Qt::AlignLeft | Qt::AlignTop);
                l->setGeometry(QRect(r.topLeft(), QSize(32, 32)));
            } else if (has("SS_BLACKFRAME")) {
                l->setFrameStyle(QFrame::Box | QFrame::Plain);
                l->setGeometry(r);
            } else {
                QString t = text;
                if (has("SS_NOPREFIX"))
                    t.replace(QLatin1Char('&'), QLatin1String("&&"));
                l->setText(t);
                l->setTextFormat(Qt::PlainText);
                Qt::Alignment al = Qt::AlignTop;
                al |= has("SS_RIGHT") ? Qt::AlignRight : has("SS_CENTER") ? Qt::AlignHCenter : Qt::AlignLeft;
                l->setAlignment(al);
                l->setWordWrap(!has("SS_LEFTNOWORDWRAP") && !has("SS_SIMPLE") && t.contains(QLatin1Char(' ')) && r.height() > dluY(10));
                l->setGeometry(r);
                if (text.contains(QLatin1Char('&')) && !has("SS_NOPREFIX"))
                    pendingLabel = l;
            }
            wdg = l;
        } else if (cls == QLatin1String("edit")) {
            if (has("ES_MULTILINE")) {
                auto *e = new QPlainTextEdit(this);
                e->setReadOnly(has("ES_READONLY"));
                wdg = e;
            } else {
                auto *e = new QLineEdit(this);
                e->setReadOnly(has("ES_READONLY"));
                if (notStyles.contains(QLatin1String("WS_BORDER"))) {
                    e->setFrame(false);
                    QPalette p = e->palette();
                    p.setColor(QPalette::Base, Sys::btnFace());
                    e->setPalette(p);
                }
                if (has("ES_PASSWORD"))
                    e->setEchoMode(QLineEdit::Password);
                wdg = e;
            }
            wdg->setGeometry(r);
            focusable = true;
        } else if (cls == QLatin1String("button")) {
            if (has("BS_GROUPBOX")) {
                auto *g = new QGroupBox(text, this);
                g->setGeometry(r.adjusted(0, -2, 0, 0));
                groups.append(g);
                wdg = g;
            } else if (has("BS_AUTOCHECKBOX") || has("BS_CHECKBOX")) {
                auto *cb = new QCheckBox(text, this);
                cb->setGeometry(r);
                wdg = cb;
                focusable = true;
            } else if (has("BS_AUTORADIOBUTTON") || has("BS_RADIOBUTTON")) {
                auto *rb = new QRadioButton(text, this);
                rb->setGeometry(r);
                wdg = rb;
                focusable = true;
            } else {
                auto *b = new QPushButton(text, this);
                b->setGeometry(r);
                b->setAutoDefault(false);
                if (has("BS_DEFPUSHBUTTON"))
                    b->setDefault(true);
                const QString cid = canonicalId(id);
                connect(b, &QPushButton::clicked, this, [this, cid] {
                    emit buttonClicked(cid);
                    if (property("keepOpen").toStringList().contains(cid))
                        return;
                    const int res = resultFor(cid);
                    if (cid == QLatin1String("IDD_HELP"))
                        QMessageBox::information(this, windowTitle(), QStringLiteral("A Ajuda não está disponível nesta versão."));
                    else if (res == IDCANCEL)
                        reject();
                    else if (res == IDOK && !property("manualOk").toBool())
                        accept();
                    else if (res && res != IDOK)
                        done(res);
                });
                wdg = b;
                focusable = true;
            }
        } else if (cls == QLatin1String("listbox")) {
            auto *lb = new QListWidget(this);
            lb->setGeometry(r);
            lb->setUniformItemSizes(true);
            wdg = lb;
            focusable = true;
        } else if (cls == QLatin1String("combobox")) {
            auto *cb = new QComboBox(this);
            cb->setEditable(!has("CBS_DROPDOWNLIST"));
            cb->setGeometry(r.x(), r.y(), r.width(), qMin(r.height(), cb->sizeHint().height()));
            wdg = cb;
            focusable = true;
        }
        if (!wdg)
            continue;
        wdg->setObjectName(canonicalId(id));
        if (has("WS_DISABLED"))
            wdg->setEnabled(false);
        if (focusable && pendingLabel && pendingLabel != wdg) {
            pendingLabel->setBuddy(wdg);
            pendingLabel = nullptr;
        }
        Q_UNUSED(pendingBuddy)
    }
    for (QWidget *g : groups)
        g->lower();
}

int ResDialog::dluX(int x) const { return (x * m_baseX + 2) / 4; }
int ResDialog::dluY(int y) const { return (y * m_baseY + 4) / 8; }

QString ResDialog::text(const char *id) const
{
    QWidget *w = findChild<QWidget *>(QString::fromLatin1(id));
    if (auto *e = qobject_cast<QLineEdit *>(w)) return e->text();
    if (auto *l = qobject_cast<QLabel *>(w)) return l->text();
    if (auto *b = qobject_cast<QAbstractButton *>(w)) return b->text();
    if (auto *c = qobject_cast<QComboBox *>(w)) return c->currentText();
    if (auto *p = qobject_cast<QPlainTextEdit *>(w)) return p->toPlainText();
    return QString();
}

void ResDialog::setText(const char *id, const QString &text)
{
    QWidget *w = findChild<QWidget *>(QString::fromLatin1(id));
    if (auto *e = qobject_cast<QLineEdit *>(w)) { e->setText(text); e->setCursorPosition(0); }
    else if (auto *l = qobject_cast<QLabel *>(w)) l->setText(text);
    else if (auto *b = qobject_cast<QAbstractButton *>(w)) b->setText(text);
    else if (auto *c = qobject_cast<QComboBox *>(w)) c->setEditText(text);
    else if (auto *p = qobject_cast<QPlainTextEdit *>(w)) p->setPlainText(text);
}

bool ResDialog::checked(const char *id) const
{
    auto *b = findChild<QAbstractButton *>(QString::fromLatin1(id));
    return b && b->isChecked();
}

void ResDialog::setChecked(const char *id, bool on)
{
    if (auto *b = findChild<QAbstractButton *>(QString::fromLatin1(id)))
        b->setChecked(on);
}

void ResDialog::setItemEnabled(const char *id, bool on)
{
    if (auto *w = findChild<QWidget *>(QString::fromLatin1(id)))
        w->setEnabled(on);
}

void ResDialog::setItemVisible(const char *id, bool on)
{
    if (auto *w = findChild<QWidget *>(QString::fromLatin1(id)))
        w->setVisible(on);
}
