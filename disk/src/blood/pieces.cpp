#include "pieces.h"

#include "parts.h"
#include "words.h"

#include "blood/blocks.h"

#include <QApplication>
#include <QHash>
#include <QHeaderView>
#include <QLayout>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <cmath>

using namespace blood;

namespace diskblood {

namespace {

const QColor faint(0x6f, 0x69, 0x65);

// One tile of a texture, `ratio` device pixels to each of its own.
QPixmap tile(Texture texture, const QColor &ink, int ratio)
{
    static QHash<quint64, QPixmap> made;
    const quint64 key = (quint64(ink.rgb()) << 16) | (quint64(texture) << 8) | quint64(ratio);
    if (const auto known = made.constFind(key); known != made.constEnd())
        return *known;
    const int size = texture == Texture::Few || texture == Texture::Slash || texture == Texture::Back ? 8
                     : texture == Texture::Rows || texture == Texture::Columns || texture == Texture::Grid ? 6
                                                                                                          : 4;
    QImage image(size * ratio, size * ratio, QImage::Format_RGB32);
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const int u = x / ratio, v = y / ratio;
            bool on = false;
            switch (texture) {
            case Texture::Few: on = (u == 3 || u == 4) && (v == 3 || v == 4); break;
            case Texture::Half: on = (u < 2) == (v < 2); break;
            case Texture::Quarter: on = u < 2 && v < 2; break;
            case Texture::Slash: on = (u + v) % 8 < 3; break;
            case Texture::Back: on = (u - v + 8) % 8 < 3; break;
            case Texture::Rows: on = v < 2; break;
            case Texture::Columns: on = u < 2; break;
            case Texture::Grid: on = u < 1 || v < 1; break;
            case Texture::Dense: on = u >= 2 || v >= 2; break;
            case Texture::Solid: on = true; break;
            case Texture::Missing: break;
            }
            image.setPixel(x, y, on ? ink.rgb() : black.rgb());
        }
    QPixmap pixmap = QPixmap::fromImage(image);
    pixmap.setDevicePixelRatio(ratio);
    made.insert(key, pixmap);
    return pixmap;
}

QColor inkOf(Texture texture)
{
    return texture == Texture::Solid ? bone : texture == Texture::Few ? faint : grey;
}

void fill(QPainter &painter, const QRect &in, Texture texture, const QColor &ink)
{
    const int ratio = qMax(1, int(std::lround(painter.device()->devicePixelRatio())));
    painter.drawTiledPixmap(in, tile(texture, ink, ratio));
}

QPixmap swatch(Texture texture, int px, qreal ratio, bool chosen)
{
    QPixmap pixmap(QSize(px, px) * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(chosen ? bone : black);
    QPainter painter(&pixmap);
    const QRect in(0, 0, px, px);
    if (texture == Texture::Missing) {
        painter.setPen(QPen(chosen ? black : bone, 1, Qt::DashLine));
        painter.drawRect(in.adjusted(0, 0, -1, -1));
        return pixmap;
    }
    if (chosen) {
        painter.fillRect(in.adjusted(1, 1, -1, -1), black);
        fill(painter, in.adjusted(2, 2, -2, -2), texture, texture == Texture::Solid ? bone : soft);
    } else {
        fill(painter, in, texture, inkOf(texture));
        frame(&painter, in, grey);
    }
    return pixmap;
}

class Swatch : public QWidget {
public:
    Swatch(Texture texture, int px)
        : texture_(texture)
    {
        setFixedSize(px, px);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter(this).drawPixmap(0, 0, swatch(texture_, width(), devicePixelRatioF(), false));
    }

private:
    Texture texture_;
};

class Bar : public QWidget {
public:
    Bar(const QList<Part> &parts, qint64 whole, int height, const QColor &ink)
        : parts_(parts)
        , whole_(whole)
        , ink_(ink)
    {
        setFixedHeight(height);
        setMinimumWidth(60);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), black);
        const QRect in = rect().adjusted(1, 1, -1, -1);
        qint64 before = 0;
        int left = in.left();
        for (const Part &part : parts_) {
            if (part.bytes <= 0 || whole_ <= 0)
                continue;
            before += part.bytes;
            // A part too small to see is still drawn, so nothing is left out of the bar.
            const int right = qMin(in.right() + 1, qMax(left + 3, in.left() + int(in.width() * double(before) / double(whole_))));
            const QRect one(left, in.top(), right - left, in.height());
            fill(painter, one, part.texture, ink_.isValid() ? ink_ : inkOf(part.texture));
            painter.fillRect(one.right(), one.top(), 1, one.height(), grey);
            left = right;
        }
        frame(&painter, rect(), grey);
    }

private:
    QList<Part> parts_;
    qint64 whole_;
    QColor ink_;
};

// Widgets from the left, going on to the next line when one is full.
class Flow : public QLayout {
public:
    explicit Flow(int apart)
        : apart_(apart)
    {
    }
    ~Flow() override
    {
        while (QLayoutItem *item = takeAt(0))
            delete item;
    }
    void addItem(QLayoutItem *item) override { items_ << item; }
    int count() const override { return int(items_.size()); }
    QLayoutItem *itemAt(int i) const override { return items_.value(i); }
    QLayoutItem *takeAt(int i) override { return i >= 0 && i < items_.size() ? items_.takeAt(i) : nullptr; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return place(QRect(0, 0, width, 0), false); }
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override
    {
        QSize size;
        for (const QLayoutItem *item : items_)
            if (!item->isEmpty())
                size = size.expandedTo(item->minimumSize());
        return size;
    }
    void setGeometry(const QRect &rect) override
    {
        QLayout::setGeometry(rect);
        place(rect, true);
    }

private:
    int place(const QRect &in, bool move) const
    {
        int x = in.x(), y = in.y(), high = 0;
        for (QLayoutItem *item : items_) {
            if (item->isEmpty())
                continue;
            QSize size = item->sizeHint();
            if (size.width() > in.width()) {
                size.setWidth(in.width());
                if (item->hasHeightForWidth())
                    size.setHeight(item->heightForWidth(in.width()));
            }
            if (x > in.x() && x + size.width() > in.right() + 1) {
                x = in.x();
                y += high + 8;
                high = 0;
            }
            if (move)
                item->setGeometry(QRect(QPoint(x, y), size));
            x += size.width() + apart_;
            high = qMax(high, size.height());
        }
        return y + high - in.y();
    }
    QList<QLayoutItem *> items_;
    int apart_;
};

// A key of a legend: on one line, and on more where one is too long, so that no amount is cut.
class Entry : public QWidget {
public:
    Entry(Texture texture, const QString &words)
    {
        auto *row = new QHBoxLayout(this);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(9);
        row->addWidget(new Swatch(texture, 18), 0, Qt::AlignTop);
        name_ = new Name(words, 15, soft);
        row->addWidget(name_, 1);
        QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
        policy.setHeightForWidth(true);
        setSizePolicy(policy);
    }
    QSize sizeHint() const override
    {
        return {27 + name_->fontMetrics().horizontalAdvance(small(name_->text())) + 2, qMax(18, name_->fontMetrics().height())};
    }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override
    {
        if (width >= sizeHint().width())
            return sizeHint().height();
        return name_->fontMetrics().boundingRect(QRect(0, 0, width - 27, 1000), Qt::TextWordWrap, small(name_->text())).height();
    }

protected:
    void resizeEvent(QResizeEvent *) override { name_->setWordWrap(width() < sizeHint().width()); }

private:
    Name *name_;
};

// A page that takes the window as it is. A window grows to the height that the wrapped words of any
// of its pages would like, shown or not; this keeps that from it, so the page shrinks its list instead.
class Still : public QWidget {
public:
    Still()
        : body(new QWidget(this))
    {
    }
    QWidget *body;
    QSize sizeHint() const override { return {200, 200}; }
    QSize minimumSizeHint() const override { return {200, 200}; }

protected:
    void resizeEvent(QResizeEvent *) override { body->setGeometry(rect()); }
};

class ShareDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    static constexpr int shareRole = Qt::UserRole + 1; // browse.cpp's
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        return {QStyledItemDelegate::sizeHint(option, index).width(), 46};
    }
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const QVariant share = index.data(shareRole);
        QStyleOptionViewItem view = option;
        initStyleOption(&view, index);
        if (share.isValid())
            view.text.clear();
        view.widget->style()->drawControl(QStyle::CE_ItemViewItem, &view, painter, view.widget);
        painter->fillRect(view.rect.left(), view.rect.bottom(), view.rect.width(), 1, line);
        if (share.isValid()) {
            const QRect track = view.rect.adjusted(6, (view.rect.height() - 8) / 2, -10, 0);
            painter->fillRect(track.left(), track.top(), qMax(2, int(track.width() * share.toDouble())), 8,
                              view.state & QStyle::State_Selected ? black : grey);
        }
    }
};

const int placeHeight = 50, groupHeight = 36;

class SquaresDelegate : public QStyledItemDelegate {
public:
    explicit SquaresDelegate(QTreeWidget *list)
        : QStyledItemDelegate(list)
        , list_(list)
    {
    }
    qint64 unit = 1ll << 30;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override
    {
        // A size is never cut: its column is as wide as the longest of them.
        const int wide = index.column() == 3 ? QFontMetrics(mono(17)).horizontalAdvance(index.data().toString()) + 24 : 60;
        return {wide, index.parent().isValid() ? placeHeight : groupHeight};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem view = option;
        initStyleOption(&view, index);
        const bool heading = !index.parent().isValid();
        const QModelIndex current = list_->currentIndex();
        const bool chosen = !heading && current.isValid() && current.row() == index.row() && current.parent() == index.parent();
        QStyle *style = view.widget->style();
        painter->save();
        if (chosen || (!heading && view.state & QStyle::State_MouseOver))
            painter->fillRect(view.rect, raised);
        painter->fillRect(view.rect.left(), heading ? view.rect.bottom() : view.rect.top(), view.rect.width(), 1, line);
        QRect words = view.rect.adjusted(index.column() == 0 ? 10 : 0, 0, -10, 0);
        if (index.column() == 0 && view.features & QStyleOptionViewItem::HasCheckIndicator) {
            QStyleOptionViewItem box = view;
            box.rect = style->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &view, view.widget);
            box.state &= ~(QStyle::State_On | QStyle::State_Off);
            box.state |= view.checkState == Qt::Checked     ? QStyle::State_On
                         : view.checkState == Qt::Unchecked ? QStyle::State_Off
                                                            : QStyle::State_NoChange;
            style->drawPrimitive(QStyle::PE_IndicatorItemViewItemCheck, &box, painter, view.widget);
        }
        // A line without a box keeps its room, so that all lines stand alike.
        if (index.column() == 0)
            words.setLeft(view.rect.left() + 42);
        const QColor ink = view.palette.color(QPalette::Text);
        if (index.column() == 0 && heading) {
            const QString name = small(index.data().toString().section(QLatin1Char('\n'), 0, 0));
            painter->setFont(mono(16));
            painter->setPen(soft);
            painter->drawText(words, Qt::AlignVCenter | Qt::AlignLeft, name);
            words.setLeft(words.left() + painter->fontMetrics().horizontalAdvance(name) + 14);
            // The group's total, at the end of its line.
            const QString total = index.siblingAtColumn(3).data().toString();
            const int end = list_->viewport()->width() - 10;
            const int wide = painter->fontMetrics().horizontalAdvance(total);
            painter->drawText(QRect(end - wide, words.top(), wide + 1, words.height()), Qt::AlignVCenter | Qt::AlignRight, total);
            const QRect rest(words.left(), words.top(), end - wide - 16 - words.left(), words.height());
            painter->setFont(read(15));
            painter->setPen(grey);
            if (rest.width() > 40)
                painter->drawText(rest, Qt::AlignVCenter | Qt::AlignLeft,
                                  painter->fontMetrics().elidedText(index.data().toString().section(QLatin1Char('\n'), 1),
                                                                    Qt::ElideRight, rest.width()));
        } else if (index.column() == 0) {
            painter->setFont(mono(17));
            painter->setPen(ink);
            painter->drawText(QRect(words.left(), view.rect.top() + 5, words.width(), 22), Qt::AlignVCenter | Qt::AlignLeft,
                              painter->fontMetrics().elidedText(index.data(firstRole).toString(), Qt::ElideMiddle, words.width()));
            painter->setFont(read(14));
            painter->setPen(grey);
            painter->drawText(QRect(words.left(), view.rect.top() + 27, words.width(), 19), Qt::AlignVCenter | Qt::AlignLeft,
                              painter->fontMetrics().elidedText(index.data(secondRole).toString(), Qt::ElideRight, words.width()));
        } else if (index.column() == 2 && !heading) {
            const qint64 bytes = index.data(Qt::UserRole + 2).toLongLong(); // pages.cpp's bytesRole
            const QColor colour = view.palette.color(QPalette::Active, QPalette::Highlight);
            const int y = view.rect.center().y() - 6;
            int x = view.rect.left() + 4;
            qint64 left = bytes;
            for (; left >= unit && x + 12 <= view.rect.right(); left -= unit, x += 15)
                painter->fillRect(x, y, 12, 12, colour);
            if (left > 0 && left < unit && (left * 12 / unit >= 1 || bytes < unit) && x + 4 <= view.rect.right())
                painter->fillRect(x, y, qBound(4, int(left * 12 / unit), 11), 12, colour);
        } else if (index.column() == 3) {
            painter->setFont(mono(heading ? 16 : 17));
            painter->setPen(heading ? grey : ink);
            painter->drawText(words, Qt::AlignVCenter | Qt::AlignRight, index.data().toString());
        }
        painter->restore();
    }

private:
    QTreeWidget *list_;
};

} // namespace

void paintTexture(QPainter &painter, const QRect &in, Texture texture)
{
    fill(painter, in, texture, inkOf(texture));
}

QIcon swatchIcon(Texture texture)
{
    QIcon icon;
    for (qreal ratio : {1.0, 2.0, 3.0}) {
        icon.addPixmap(swatch(texture, 14, ratio, false), QIcon::Normal);
        icon.addPixmap(swatch(texture, 14, ratio, true), QIcon::Selected);
    }
    return icon;
}

QWidget *bar(const QList<Part> &parts, qint64 whole, int height, const QColor &ink)
{
    return new Bar(parts, whole, height, ink);
}

QLayout *flow(int apart)
{
    auto *made = new Flow(apart);
    made->setContentsMargins(0, 0, 0, 0);
    return made;
}

QWidget *legend(const QList<Key> &keys)
{
    auto *widget = new QWidget;
    auto *flow = new Flow(24);
    flow->setContentsMargins(0, 0, 0, 0);
    widget->setLayout(flow);
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    policy.setHeightForWidth(true);
    widget->setSizePolicy(policy);
    for (const Key &key : keys)
        flow->addWidget(new Entry(key.texture, key.words));
    return widget;
}

QLabel *headline(const QString &words, int px)
{
    return new Headline(words, px);
}

void reading(QVBoxLayout *column, const QString &title, const QString &words)
{
    column->addWidget(new Headline(title));
    column->addWidget(sentence(words, 18));
    column->addSpacing(12);
    column->addWidget(progressBar());
    column->addStretch();
}

QVBoxLayout *still(QBoxLayout *into, int spacing)
{
    auto *page = new Still;
    auto *column = new QVBoxLayout(page->body);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(spacing);
    into->addWidget(page, 1);
    return column;
}

QStyledItemDelegate *shareDelegate(QTreeWidget *list)
{
    return new ShareDelegate(list);
}

QStyledItemDelegate *squaresDelegate(QTreeWidget *list)
{
    return new SquaresDelegate(list);
}

int squaresHeight(const QTreeWidget *list)
{
    int high = 0;
    for (int top = 0; top < list->topLevelItemCount(); ++top) {
        const QTreeWidgetItem *group = list->topLevelItem(top);
        high += groupHeight + (group->isExpanded() ? placeHeight * group->childCount() : 0);
    }
    return high;
}

qint64 setSquares(QAbstractItemDelegate *delegate, qint64 biggest, int width)
{
    const int fit = qMax(1, (width - 8) / 15);
    qint64 gib = 1;
    for (qint64 step = 1; biggest / (gib << 30) >= fit; step *= 10)
        for (qint64 next : {2 * step, 5 * step, 10 * step}) {
            gib = next;
            if (biggest / (gib << 30) < fit)
                break;
        }
    static_cast<SquaresDelegate *>(delegate)->unit = gib << 30;
    return gib << 30;
}

} // namespace diskblood
