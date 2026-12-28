#include "views.h"

#include "blood/blocks.h"

#include <QBoxLayout>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <QResizeEvent>

namespace blood {

Flow::Flow(int gap)
    : gap_(gap)
{
    setContentsMargins(0, 0, 0, 0);
}

Flow::~Flow()
{
    while (QLayoutItem *item = takeAt(0))
        delete item;
}

QLayoutItem *Flow::takeAt(int index)
{
    return index >= 0 && index < items_.size() ? items_.takeAt(index) : nullptr;
}

QSize Flow::minimumSize() const
{
    QSize size;
    for (const QLayoutItem *item : items_)
        size = size.expandedTo(item->minimumSize());
    return size;
}

void Flow::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    place(rect, true);
}

int Flow::place(const QRect &in, bool move) const
{
    // Line by line, each as tall as its tallest, the others in its middle.
    int y = in.y();
    qsizetype at = 0;
    while (at < items_.size()) {
        int x = 0, high = 0;
        qsizetype end = at;
        while (end < items_.size()) {
            const QSize size = items_[end]->sizeHint();
            if (end > at && !items_[end]->isEmpty() && x + size.width() > in.width())
                break;
            if (!items_[end]->isEmpty()) {
                x += size.width() + gap_;
                high = qMax(high, size.height());
            }
            ++end;
        }
        x = in.x();
        for (; at < end; ++at) {
            QLayoutItem *item = items_[at];
            if (item->isEmpty())
                continue;
            const QSize size = item->sizeHint();
            const int width = qMin(size.width(), in.width());
            if (move)
                item->setGeometry(QRect(x, y + (high - size.height()) / 2, width, size.height()));
            x += width + gap_;
        }
        if (high)
            y += high + gap_;
    }
    return qMax(0, y - gap_ - in.y());
}

Columns::Columns(int narrowest)
    : row_(new QBoxLayout(QBoxLayout::LeftToRight, this))
    , narrowest_(narrowest)
{
    row_->setContentsMargins(0, 0, 0, 0);
    row_->setSpacing(40);
    for (QVBoxLayout **column : {&left_, &right_}) {
        second_ = new QWidget;
        // As wide as each other, however long the words in one are.
        QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        policy.setHeightForWidth(true);
        second_->setSizePolicy(policy);
        *column = new QVBoxLayout(second_);
        (*column)->setContentsMargins(0, 0, 0, 0);
        (*column)->setSpacing(8);
        row_->addWidget(second_, 1);
    }
}

void Columns::alone()
{
    second_->hide();
}

void Columns::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    const bool narrow = width() < narrowest_;
    row_->setDirection(narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    row_->setSpacing(narrow ? 24 : 40);
    // Under each other they take what they need, not halves.
    for (int i = 0; i < row_->count(); ++i)
        row_->setStretch(i, narrow ? 0 : 1);
}

namespace {

class Stacking : public QObject {
public:
    Stacking(QWidget *row, QBoxLayout *buttons, int narrowest)
        : QObject(row)
        , buttons_(buttons)
        , narrowest_(narrowest)
    {
    }
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Resize)
            buttons_->setDirection(static_cast<QResizeEvent *>(event)->size().width() < narrowest_ ? QBoxLayout::TopToBottom
                                                                                                  : QBoxLayout::LeftToRight);
        return QObject::eventFilter(watched, event);
    }

private:
    QBoxLayout *buttons_;
    int narrowest_;
};

} // namespace

void stackWhenNarrow(QWidget *row, QBoxLayout *buttons, int narrowest)
{
    row->installEventFilter(new Stacking(row, buttons, narrowest));
}

QWidget *snugPicture(const QString &name, const QString &category, int px)
{
    ProgramPicture picture(name, category, QString(), px);
    const qreal ratio = picture.devicePixelRatioF();
    QImage drawn(picture.size() * ratio, QImage::Format_ARGB32_Premultiplied);
    drawn.setDevicePixelRatio(ratio);
    drawn.fill(Qt::transparent);
    picture.render(&drawn, QPoint(), QRegion(), QWidget::DrawChildren);
    int from = drawn.width(), to = -1;
    for (int y = 0; y < drawn.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(drawn.constScanLine(y));
        for (int x = 0; x < drawn.width(); ++x)
            if (qAlpha(line[x])) {
                from = qMin(from, x);
                to = qMax(to, x);
            }
    }
    auto *label = new QLabel;
    if (to < from)
        return label;
    QImage cut = drawn.copy(from, 0, to - from + 1, drawn.height());
    cut.setDevicePixelRatio(ratio);
    label->setPixmap(QPixmap::fromImage(cut));
    label->setFixedSize(cut.deviceIndependentSize().toSize());
    return label;
}

namespace {

// The button goes to a line of its own where the name would have no room beside it.
class Stored : public QWidget {
public:
    Stored(const QString &name, const QString &words, const QString &size, QPushButton *button, bool part)
        : all_(new QVBoxLayout(this))
        , line_(new QHBoxLayout)
        , button_(button)
    {
        all_->setContentsMargins(part ? 24 : 0, part ? 8 : 12, 0, part ? 8 : 14);
        all_->setSpacing(4);
        line_->setSpacing(14);
        auto *named = new Name(name, part ? 16 : 17, part ? soft : bone);
        named->setWordWrap(true);
        line_->addWidget(named, 1);
        line_->addWidget(new Name(size, 16, soft));
        if (button_)
            line_->addWidget(button_);
        else
            line_->addSpacing(1);
        line_->setAlignment(Qt::AlignVCenter);
        all_->addLayout(line_);
        if (!words.isEmpty())
            all_->addWidget(note(words, 15));
        if (part)
            setMinimumHeight(60);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        const bool under = button_ && button_->sizeHint().width() > width() / 2;
        if (under == under_)
            return;
        under_ = under;
        if (under) {
            line_->removeWidget(button_);
            all_->addWidget(button_, 0, Qt::AlignLeft);
        } else {
            all_->removeWidget(button_);
            line_->addWidget(button_);
        }
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(0, 0, width(), 1, blood::line);
    }

private:
    QVBoxLayout *all_;
    QHBoxLayout *line_;
    QPushButton *button_;
    bool under_ = false;
};

} // namespace

QWidget *storedRow(const QString &name, const QString &words, const QString &size, QPushButton *button, bool part)
{
    return new Stored(name, words, size, button, part);
}

QWidget *doneRow(const QString &what, const QString &when)
{
    auto *row = new Row(QString(), QString(), QString(), 64);
    row->words()->insertWidget(1, sentence(what, 16));
    row->words()->insertWidget(2, note(when, 15));
    row->layout()->setContentsMargins(0, 11, 0, 11);
    return row;
}

Broken::Broken(const QString &headline, const QString &words, const QString &drop)
{
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(36);
    drop_ = new Art(drop, 250);
    drop_->setFixedSize(drop_->maximumSize());
    row->addWidget(drop_, 0, Qt::AlignTop);
    auto *all = new QVBoxLayout;
    all->setSpacing(14);
    row->addLayout(all, 1);
    all->addWidget(new Headline(headline, 72));
    column_ = new QVBoxLayout;
    column_->setSpacing(10);
    if (!words.isEmpty())
        column_->addWidget(sentence(words, 18));
    all->addLayout(column_);
    all->addStretch();
}

void Broken::addFact(const QString &word, const QString &value)
{
    if (!facts_) {
        facts_ = new Facts(130);
        column_->addWidget(facts_);
    }
    facts_->add(word, value);
}

void Broken::addLast(const QString &words)
{
    QLabel *said = note(words, 15);
    said->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    column_->addWidget(said);
}

void Broken::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    // In a narrow window the words need the room.
    drop_->setVisible(width() >= 600);
}

void foot(QBoxLayout *page, const QList<QPushButton *> &buttons, const QString &after)
{
    auto *row = new Flow;
    for (QPushButton *button : buttons)
        row->addWidget(button);
    page->addLayout(row);
    if (!after.isEmpty())
        page->addWidget(note(after, 15));
}

void oneMain(QWidget *inside)
{
    bool found = false;
    for (QPushButton *button : inside->findChildren<QPushButton *>()) {
        if (button->property(kindProperty).toInt() != int(Kind::Main) || !button->property(kindProperty).isValid())
            continue;
        if (found) {
            button->setDefault(false);
            setKind(button, Kind::Line);
        }
        found = true;
    }
}

} // namespace blood
