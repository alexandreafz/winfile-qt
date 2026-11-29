#include "toolbar.h"

#include "bitmaps.h"
#include "drives.h"
#include "theme.h"

#include <QAbstractItemView>
#include <QAction>
#include <QHBoxLayout>
#include <QPainter>
#include <QStyleOptionComboBox>
#include <QStyledItemDelegate>
#include <QToolButton>

namespace {
// Item da lista suspensa: minibitmap + texto, como DrawDriveListItem
class DriveItemDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        if (idx.data(Qt::AccessibleDescriptionRole).toString() == QLatin1String("separator")) {
            const int y = opt.rect.center().y();
            p->fillRect(opt.rect, Sys::window());
            p->fillRect(opt.rect.left() + 2, y, opt.rect.width() - 4, 1, Sys::btnShadow());
            return;
        }
        const bool sel = opt.state & QStyle::State_Selected;
        p->fillRect(opt.rect, sel ? Sys::highlight() : Sys::window());
        const int kind = idx.data(Qt::UserRole).toInt();
        const QPixmap &pm = Bitmaps::miniDrive(kind, sel);
        p->drawPixmap(opt.rect.x() + 4, opt.rect.y() + (opt.rect.height() - 9) / 2, pm);
        p->setPen(sel ? Sys::highlightText() : Sys::windowText());
        p->setFont(opt.font);
        p->drawText(opt.rect.adjusted(16 + 8, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, idx.data().toString());
    }
    QSize sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(opt, idx);
        if (idx.data(Qt::AccessibleDescriptionRole).toString() == QLatin1String("separator"))
            return QSize(s.width(), 7);
        s.setHeight(QFontMetrics(opt.font).height() + 3);
        return s;
    }
};
}

DriveCombo::DriveCombo(QWidget *parent) : QComboBox(parent)
{
    setFocusPolicy(Qt::TabFocus);
    setItemDelegate(new DriveItemDelegate(this));
    setFixedWidth(205);
    reload();
    connect(Drives::instance(), &Drives::changed, this, &DriveCombo::reload);
    connect(Drives::instance(), &Drives::placesChanged, this, &DriveCombo::reload);
    connect(Theme::instance(), &Theme::changed, this, &DriveCombo::reload);
}

void DriveCombo::reload()
{
    const int cur = currentIndex();
    blockSignals(true);
    clear();
    for (const Drive &d : Drives::instance()->list()) {
        QString text = d.label;
        if (d.root != d.label)
            text += QStringLiteral("  ") + d.root;
        if (!d.volume.isEmpty() && d.volume != d.label)
            text += QStringLiteral("  [%1]").arg(d.volume);
        addItem(text, d.kind);
    }
    // visual moderno: os atalhos do Dolphin depois das unidades (dado: o caminho)
    if (Theme::instance()->modern()) {
        const QVector<Drive> pl = Drives::places();
        if (!pl.isEmpty())
            insertSeparator(count());
        for (const Drive &d : pl) {
            addItem(d.label, d.kind);
            setItemData(count() - 1, d.root, PlacePathRole);
            setItemData(count() - 1, d.root, Qt::ToolTipRole);
        }
    }
    // a lista suspensa pode ser mais larga que a caixa, para caber os nomes
    int w = 0;
    const QFontMetrics fm(font());
    for (int i = 0; i < count(); ++i)
        w = qMax(w, fm.horizontalAdvance(itemText(i)) + 16 + 8 + 24);
    view()->setMinimumWidth(qMax(width(), w));
    setCurrentIndex(qBound(0, cur, count() - 1));
    blockSignals(false);
}

void DriveCombo::paintEvent(QPaintEvent *)
{
    // moldura e botão pelo estilo; conteúdo desenhado como no original
    QPainter p(this);
    QStyleOptionComboBox opt;
    initStyleOption(&opt);
    opt.currentText.clear();
    opt.currentIcon = QIcon();
    style()->drawComplexControl(QStyle::CC_ComboBox, &opt, &p, this);
    QRect r = style()->subControlRect(QStyle::CC_ComboBox, &opt, QStyle::SC_ComboBoxEditField, this);
    const bool sel = hasFocus();
    if (sel)
        p.fillRect(r, Sys::highlight());
    const int kind = currentData().toInt();
    p.drawPixmap(r.x() + 4, r.y() + (r.height() - 9) / 2, Bitmaps::miniDrive(kind, sel));
    p.setPen(sel ? Sys::highlightText() : Sys::windowText());
    p.drawText(r.adjusted(16 + 8, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, currentText());
    if (sel)
        Theme::drawFocusRect(p, r);
}

ToolBar::ToolBar(QWidget *parent) : QWidget(parent)
{
    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(8, 2, 4, 2);  // TB_SETINDENT 8
    m_layout->setSpacing(0);
    m_combo = new DriveCombo(this);
    m_layout->addWidget(m_combo);
    m_layout->addStretch(1);
}

QSize ToolBar::sizeHint() const
{
    return QSize(600, qMax(22, m_combo->sizeHint().height()) + 4 + 2);
}

void ToolBar::setButtons(const QList<QPair<int, QAction *>> &buttons)
{
    for (QWidget *w : m_items)
        delete w;
    m_items.clear();
    // remove o stretch final
    delete m_layout->takeAt(m_layout->count() - 1);
    int pos = 1;
    auto sep = [&] {
        auto *s = new QWidget(this);
        s->setFixedWidth(8);
        m_layout->insertWidget(pos++, s);
        m_items << s;
    };
    sep();  // separador depois da lista de unidades
    for (const auto &b : buttons) {
        if (!b.second) {
            sep();
            continue;
        }
        auto *tb = new QToolButton(this);
        b.second->setIcon(Bitmaps::toolButton(b.first));
        tb->setDefaultAction(b.second);
        tb->setIconSize(QSize(16, 15));
        tb->setFixedSize(24, 22);
        tb->setAutoRaise(false);
        tb->setFocusPolicy(Qt::NoFocus);
        tb->setToolTip(b.second->toolTip());
        m_layout->insertWidget(pos++, tb);
        m_items << tb;
    }
    m_layout->addStretch(1);
}

void ToolBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Sys::btnFace());
    // linha clara no topo (separa do menu), como a borda 3D do comctl32
    p.fillRect(0, 0, width(), 1, Sys::btnHighlight());
}
