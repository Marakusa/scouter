#include "fileitemdelegate.h"
#include "ops/tags.h"
#include "theme/theme.h"

#include <KDirModel>
#include <KFileItem>

#include <QAbstractItemView>
#include <QApplication>
#include <QLineEdit>
#include <QMimeDatabase>
#include <QPainter>
#include <QTreeView>
#include <QPainterPath>
#include <QTextLayout>
#include <QTimer>

FileItemDelegate::FileItemDelegate(QAbstractItemView *view, Mode mode)
    : QStyledItemDelegate(view)
    , m_view(view)
    , m_mode(mode)
{
}

QSize FileItemDelegate::cellSize() const
{
    const QFontMetrics fm(m_view->font());
    if (m_mode == Mode::Strip) {
        return QSize(m_iconSize + 16, m_iconSize + 16);
    }
    const int w = std::max(m_iconSize + 36, 96);
    const int h = m_iconSize + 10 + fm.height() * 2 + 10;
    return QSize(w, h);
}

QSize FileItemDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (m_mode == Mode::List) {
        QSize s = QStyledItemDelegate::sizeHint(option, index);
        s.setHeight(std::max(s.height(), m_iconSize + 6));
        if (index.column() == KDirModel::Name) {
            s.rwidth() += 40;
        }
        return s;
    }
    return cellSize();
}

QRect FileItemDelegate::iconRect(const QRect &cell) const
{
    const int top = m_mode == Mode::Strip ? (cell.height() - m_iconSize) / 2 : 6;
    return QRect(cell.x() + (cell.width() - m_iconSize) / 2, cell.y() + top, m_iconSize, m_iconSize);
}

bool FileItemDelegate::isOnName(const QRect &cell, const QPoint &pos) const
{
    if (!cell.contains(pos)) {
        return false;
    }
    switch (m_mode) {
    case Mode::Icons:
        return pos.y() > iconRect(cell).bottom() + 2;
    case Mode::List:
        return pos.x() >= cell.x() + m_iconSize + 6;
    case Mode::Strip:
        break;
    }
    return false;
}

QStringList FileItemDelegate::wrapName(const QString &name, const QFontMetrics &fm, int width, int maxLines) const
{
    QStringList lines;
    QTextLayout layout(name, m_view->font());
    QTextOption opt;
    opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    opt.setAlignment(Qt::AlignHCenter);
    layout.setTextOption(opt);
    layout.beginLayout();
    int consumed = 0;
    while (true) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(width);
        if (lines.size() == maxLines - 1) {
            // Last line gets everything that's left, elided in the middle like Finder.
            lines.append(fm.elidedText(name.mid(consumed), Qt::ElideMiddle, width));
            break;
        }
        lines.append(name.mid(line.textStart(), line.textLength()).trimmed());
        consumed = line.textStart() + line.textLength();
    }
    layout.endLayout();
    if (lines.isEmpty()) {
        lines.append(name);
    }
    return lines;
}

void FileItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    if (m_mode == Mode::List) {
        paintListName(painter, option, index);
    } else {
        paintIcons(painter, option, index);
    }
    painter->restore();
}

static QIcon iconFor(const QModelIndex &index)
{
    const QVariant deco = index.data(Qt::DecorationRole);
    if (deco.canConvert<QIcon>()) {
        return deco.value<QIcon>();
    }
    if (deco.canConvert<QPixmap>()) {
        return QIcon(deco.value<QPixmap>());
    }
    return {};
}

static void paintTagDots(QPainter *p, const QStringList &tags, QPointF origin, qreal d, const QColor &ring)
{
    int n = 0;
    for (const QString &tag : tags) {
        const QColor c = Theme::tagColor(tag);
        if (!c.isValid()) {
            continue;
        }
        const QRectF r(origin.x() + n * d * 0.55, origin.y(), d, d);
        p->setPen(QPen(ring, 1.2));
        p->setBrush(c);
        p->drawEllipse(r);
        if (++n >= 3) {
            break;
        }
    }
}

void FileItemDelegate::paintIcons(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const Theme *t = Theme::self();
    const QRect cell = option.rect;
    const bool selected = option.state & QStyle::State_Selected;
    const bool active = m_view->hasFocus() || (option.state & QStyle::State_Active && m_view->window()->isActiveWindow());
    const KFileItem item = index.data(KDirModel::FileItemRole).value<KFileItem>();
    const bool hidden = item.isHidden();

    const QRect ir = iconRect(cell);
    if (selected) {
        p->setPen(Qt::NoPen);
        p->setBrush(t->selectionInactive());
        p->drawRoundedRect(QRectF(ir).adjusted(-5, -5, 5, 5), 7, 7);
    } else if (option.state & QStyle::State_MouseOver) {
        p->setPen(Qt::NoPen);
        p->setBrush(t->hover());
        p->drawRoundedRect(QRectF(ir).adjusted(-5, -5, 5, 5), 7, 7);
    }

    const QIcon icon = iconFor(index);
    QPixmap pm = icon.pixmap(QSize(m_iconSize, m_iconSize), m_view->devicePixelRatioF());
    if (!pm.isNull()) {
        QSizeF s = pm.deviceIndependentSize();
        if (s.width() > m_iconSize || s.height() > m_iconSize) {
            s.scale(m_iconSize, m_iconSize, Qt::KeepAspectRatio);
        }
        const QRectF target(ir.x() + (ir.width() - s.width()) / 2.0, ir.y() + (ir.height() - s.height()), s.width(), s.height());
        if (hidden) {
            p->setOpacity(0.55);
        }
        p->drawPixmap(target, pm, QRectF(QPointF(0, 0), QSizeF(pm.size())));
        p->setOpacity(1.0);
    }

    if (m_mode == Mode::Strip) {
        paintTagDots(p, Tags::tagsFor(item), QPointF(ir.right() - 8, ir.top()), 9, t->windowBg());
        return;
    }

    if (isEditing(index)) {
        return; // the rename field covers the name
    }
    // Name: two lines, centered.
    const QFontMetrics fm(option.font);
    const int textWidth = cell.width() - 8;
    const QStringList tags = Tags::tagsFor(item);
    int dotsWidth = 0;
    for (const QString &tg : tags) {
        if (Theme::tagColor(tg).isValid()) {
            dotsWidth = dotsWidth ? dotsWidth + 5 : 12;
        }
    }
    dotsWidth = std::min(dotsWidth, 22);
    const QStringList lines = wrapName(index.data(Qt::DisplayRole).toString(), fm, textWidth - dotsWidth, 2);
    int y = ir.bottom() + 8;
    const int lh = fm.height();
    for (int i = 0; i < lines.size(); ++i) {
        const int lw = fm.horizontalAdvance(lines[i]);
        const int extra = (i == 0) ? dotsWidth : 0;
        const int x = cell.x() + (cell.width() - lw - extra) / 2 + extra;
        const QRect lineRect(x, y, lw, lh);
        if (selected) {
            p->setPen(Qt::NoPen);
            p->setBrush(active ? t->selection() : t->selectionInactive());
            p->drawRoundedRect(QRectF(lineRect).adjusted(-4, 0, 4, 0), 4, 4);
        }
        if (i == 0 && dotsWidth) {
            paintTagDots(p, tags, QPointF(x - dotsWidth - 1, y + (lh - 9) / 2.0), 9, selected ? t->selection() : t->windowBg());
        }
        QColor c = selected && active ? QColor(Qt::white) : t->text();
        if (hidden && !selected) {
            c = t->secondaryText();
        }
        p->setPen(c);
        p->setFont(option.font);
        p->drawText(lineRect, Qt::AlignCenter | Qt::TextSingleLine, lines[i]);
        y += lh;
    }
}

void FileItemDelegate::paintListName(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const Theme *t = Theme::self();
    const bool selected = option.state & QStyle::State_Selected;
    const bool active = m_view->hasFocus() || (option.widget && option.widget->hasFocus());
    const QRect r = option.rect;

    // The tree view paints full-row selection/hover itself (drawRow); the Columns
    // view's lists rely on the delegate.
    if (!qobject_cast<const QTreeView *>(m_view)) {
        const QRectF row = QRectF(r).adjusted(5, 0.5, -5, -0.5);
        if (selected) {
            p->setPen(Qt::NoPen);
            p->setBrush(active ? t->selection() : t->selectionInactive());
            p->drawRoundedRect(row, 5, 5);
        } else if (option.state & QStyle::State_MouseOver) {
            p->setPen(Qt::NoPen);
            p->setBrush(t->hover());
            p->drawRoundedRect(row, 5, 5);
        }
    }

    // Full-row selection is painted by the tree view (drawRow); here only content.
    QColor fg = selected && active ? QColor(Qt::white) : t->text();
    if (index.column() != KDirModel::Name) {
        fg = selected && active ? QColor(255, 255, 255, 220) : t->secondaryText();
        p->setPen(fg);
        p->setFont(option.font);
        const Qt::Alignment align = index.column() == KDirModel::Size ? Qt::AlignRight | Qt::AlignVCenter : Qt::AlignLeft | Qt::AlignVCenter;
        p->drawText(r.adjusted(8, 0, -10, 0), align, option.fontMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, r.width() - 18));
        return;
    }
    const KFileItem item = index.data(KDirModel::FileItemRole).value<KFileItem>();
    const QIcon icon = iconFor(index);
    const int s = m_iconSize;
    const QRect ir(r.x() + 4, r.y() + (r.height() - s) / 2, s, s);
    if (item.isHidden()) {
        p->setOpacity(0.55);
    }
    icon.paint(p, ir);
    p->setOpacity(1.0);
    if (isEditing(index)) {
        return; // the rename field covers the name
    }

    const QStringList tags = Tags::tagsFor(item);
    QString name = index.data(Qt::DisplayRole).toString();
    const int textX = ir.right() + 8;
    int dotsWidth = 0;
    for (const QString &tg : tags) {
        if (Theme::tagColor(tg).isValid()) {
            dotsWidth = dotsWidth ? dotsWidth + 5 : 14;
        }
    }
    dotsWidth = std::min(dotsWidth, 24);
    const int avail = r.right() - textX - dotsWidth - 6;
    name = option.fontMetrics.elidedText(name, Qt::ElideMiddle, avail);
    p->setPen(fg);
    p->setFont(option.font);
    const QRect textRect(textX, r.y(), avail, r.height());
    p->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, name);
    if (dotsWidth) {
        const int x = textX + option.fontMetrics.horizontalAdvance(name) + 6;
        paintTagDots(p, tags, QPointF(x, r.y() + (r.height() - 9) / 2.0), 9, selected ? t->selection() : t->windowBg());
    }
}

QWidget *FileItemDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &index) const
{
    auto *edit = new QLineEdit(parent);
    edit->setObjectName(QStringLiteral("ScouterRename")); // opaque field + accent ring (theme.cpp)
    edit->setAlignment(m_mode == Mode::Icons ? Qt::AlignCenter : Qt::AlignLeft);
    edit->setFrame(false);
    edit->setAutoFillBackground(true);
    m_editing = index;
    // Hide the painted name while the field is open; show it again when it closes.
    connect(edit, &QObject::destroyed, this, [this]() {
        m_editing = QPersistentModelIndex();
        m_view->viewport()->update();
    });
    m_view->viewport()->update();
    return edit;
}

void FileItemDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    auto *edit = static_cast<QLineEdit *>(editor);
    const QString name = index.data(Qt::DisplayRole).toString();
    edit->setText(name);
    // Select the base name only, like Finder.
    const KFileItem item = index.data(KDirModel::FileItemRole).value<KFileItem>();
    int len = name.size();
    if (!item.isDir()) {
        const QString suffix = QMimeDatabase().suffixForFileName(name);
        if (!suffix.isEmpty()) {
            len = name.size() - suffix.size() - 1;
        } else if (name.lastIndexOf(QLatin1Char('.')) > 0) {
            len = name.lastIndexOf(QLatin1Char('.'));
        }
    }
    edit->setSelection(0, len);
    // QAbstractItemView selects all text right after opening the editor; reselect the
    // base name once that has happened.
    QTimer::singleShot(0, edit, [edit, len]() {
        edit->setSelection(0, len);
    });
}

void FileItemDelegate::setModelData(QWidget *editor, QAbstractItemModel *, const QModelIndex &index) const
{
    auto *edit = static_cast<QLineEdit *>(editor);
    const QString newName = edit->text().trimmed();
    if (!newName.isEmpty() && newName != index.data(Qt::DisplayRole).toString() && m_rename) {
        m_rename(index, newName);
    }
}

void FileItemDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &) const
{
    if (m_mode == Mode::Icons) {
        const QRect ir = iconRect(option.rect);
        const QFontMetrics fm(option.font);
        editor->setGeometry(option.rect.x() - 4, ir.bottom() + 3, option.rect.width() + 8, fm.height() + 10);
    } else if (m_mode == Mode::List) {
        // Text starts at icon + 12; the field's border + padding (5px) sits just left of it.
        const int x = option.rect.x() + m_iconSize + 6;
        editor->setGeometry(x, option.rect.y() + 1, option.rect.right() - 4 - x, option.rect.height() - 2);
    } else {
        editor->setGeometry(option.rect);
    }
}
