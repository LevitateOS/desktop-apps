#include "shared.h"

#include <QEvent>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace blood;

namespace recabblood {

QString breakable(QString words)
{
    return words.replace(QLatin1Char('/'), QStringLiteral("/\u200b"));
}

// ---------------------------------------------------------------- Hearts

namespace {

constexpr int PulseHeight = 52;

QWidget *sideColumn(const QString &letter, const Side &side, Qt::Alignment at)
{
    auto *widget = new QWidget;
    auto *column = new QVBoxLayout(widget);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);
    auto *head = new QHBoxLayout;
    head->setSpacing(10);
    auto *name = new QLabel(letter);
    name->setObjectName(QStringLiteral("letter"));
    name->setTextFormat(Qt::PlainText);
    name->setFont(mono(44));
    QPalette p = name->palette();
    p.setColor(QPalette::WindowText, bone);
    name->setPalette(p);
    QLabel *mark = nullptr;
    if (!side.icon.isEmpty()) {
        mark = new QLabel;
        mark->setPixmap(icon(side.icon, 22, grey, widget->devicePixelRatioF()));
    }
    if (at == Qt::AlignRight)
        head->addStretch();
    head->addWidget(name);
    if (mark)
        head->addWidget(mark);
    if (at == Qt::AlignLeft)
        head->addStretch();
    column->addLayout(head);
    for (int i = 0; i < side.lines.size(); ++i) {
        auto *said = new Name(side.lines[i], 15, i == 0 ? soft : grey);
        said->setWordWrap(true);
        said->setAlignment(at | Qt::AlignTop);
        column->addWidget(said);
    }
    column->addStretch();
    return widget;
}

// The two hearts, each as dark as its root is.
class TwoHearts : public Art {
public:
    TwoHearts(Heart a, Heart b)
        : Art(QStringLiteral("hearts"), 300)
        , a_(a)
        , b_(b)
    {
    }
protected:
    void paintEvent(QPaintEvent *event) override
    {
        Art::paintEvent(event);
        QPainter painter(this);
        const int part = int(width() * 0.44);
        painter.fillRect(QRect(0, 0, part, height()), shade(a_));
        painter.fillRect(QRect(width() - part, 0, part, height()), shade(b_));
    }
private:
    static QColor shade(Heart heart)
    {
        QColor over = black;
        over.setAlphaF(heart == Heart::Dark ? 0.68f : heart == Heart::Half ? 0.38f : 0.0f);
        return over;
    }
    Heart a_, b_;
};

} // namespace

Hearts::Hearts(const Side &a, const Side &b, bool pulse)
    : a_(sideColumn(QStringLiteral("A"), a, Qt::AlignLeft))
    , art_(new TwoHearts(a.heart, b.heart))
    , b_(sideColumn(QStringLiteral("B"), b, Qt::AlignRight))
    , changesA_(a.changes)
    , changesB_(b.changes)
{
    letters_ << a_->findChild<QLabel *>(QStringLiteral("letter")) << b_->findChild<QLabel *>(QStringLiteral("letter"));
    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    row->addWidget(a_, 0, Qt::AlignVCenter);
    row->addWidget(art_, 1, Qt::AlignVCenter);
    row->addWidget(b_, 0, Qt::AlignVCenter);
    all->addLayout(row);
    if (pulse) {
        pulse_ = new Pulse;
        pulse_->setFixedHeight(PulseHeight);
        pulse_->setAccessibleName(QString());
        all->addWidget(pulse_);
    }
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    const QFontMetricsF said(mono(15));
    for (const QString &line : a.lines + b.lines)
        longest_ = std::max(longest_, int(std::ceil(said.horizontalAdvance(line))) + 4);
    fit(500);
    setArtHeight(200);
}

void Hearts::setArtHeight(int height)
{
    art_->setMinimumSize(0, 0);
    art_->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    art_->setFixedHeight(height);
    updateGeometry();
    beats();
}

void Hearts::setCompact(bool on)
{
    for (QLabel *letter : std::as_const(letters_))
        letter->setFont(mono(on ? 28 : 44));
    for (QWidget *side : {a_, b_})
        side->layout()->setSpacing(on ? 0 : 4);
    if (pulse_)
        pulse_->setFixedHeight(on ? 40 : PulseHeight);
    fit(width());
}

void Hearts::fit(int width)
{
    // The hearts keep this much; a narrower window wraps the lines.
    constexpr int LeastArt = 130, Gaps = 24;
    const int room = std::max(150, (width - Gaps - LeastArt) / 2);
    // A long line wraps before it takes the room of the hearts.
    const int side = std::min({std::max(longest_, 150), room, std::max(200, width * 3 / 10)});
    int high = 0;
    for (QWidget *column : {a_, b_}) {
        column->setFixedWidth(side);
        column->layout()->invalidate();
        high = std::max(high, column->layout()->totalHeightForWidth(side));
    }
    // Both as high as the taller one, so that A and B stand on the same line.
    a_->setFixedHeight(high);
    b_->setFixedHeight(high);
}

void Hearts::beats()
{
    if (!pulse_ || width() <= 0)
        return;
    layout()->activate();
    const QRect in = art_->geometry();
    // As high as the hearts are drawn: their picture is 720 by 419.
    const qreal high = std::min<qreal>(in.height(), in.width() * 419.0 / 720);
    const qreal middle = in.center().x(), w = width();
    const qreal a = (middle - 0.55 * high) / w, b = (middle + 0.55 * high) / w;
    pulse_->setCalm({a, b}, {{a - 48 / w, -changesA_}, {b + 40 / w, changesB_}});
}

void Hearts::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    fit(width());
    beats();
}

bool Hearts::event(QEvent *event)
{
    const bool done = QWidget::event(event);
    if (event->type() == QEvent::LayoutRequest)
        beats();
    return done;
}

// ---------------------------------------------------------------- Flow

Flow::Flow(int column, int gap)
    : column_(column)
    , gap_(gap)
{
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

void Flow::add(QWidget *widget)
{
    widget->setParent(this);
    widgets_ << widget;
    // Not hidden from the start, so that the keyboard can be put on it at once.
    widget->show();
    updateGeometry();
}

int Flow::place(int width, bool move) const
{
    QList<QWidget *> shown;
    for (QWidget *widget : widgets_)
        if (!widget->isHidden() || !widget->testAttribute(Qt::WA_WState_ExplicitShowHide))
            shown << widget;
    const int share = column_ > 0 ? qMax(1, (width + gap_) / (column_ + gap_)) : 0;
    int y = 0;
    for (qsizetype i = 0; i < shown.size();) {
        QList<QSize> sizes;
        int used = 0, high = 0;
        qsizetype j = i;
        for (; j < shown.size(); ++j) {
            QWidget *widget = shown[j];
            widget->ensurePolished();
            int w = share ? (width - (share - 1) * gap_) / share : widget->sizeHint().expandedTo(widget->minimumSize()).width();
            if (share ? j - i == share : j > i && used + gap_ + w > width)
                break;
            w = qMin(w, width);
            const int h = widget->hasHeightForWidth() ? widget->heightForWidth(w)
                                                      : widget->sizeHint().expandedTo(widget->minimumSize()).height();
            sizes << QSize(w, h);
            used += (j > i ? gap_ : 0) + w;
            high = qMax(high, h);
        }
        int x = 0;
        for (qsizetype k = 0; k < sizes.size(); ++k) {
            if (move)
                shown[i + k]->setGeometry(x, y, sizes[k].width(), share ? high : sizes[k].height());
            x += sizes[k].width() + gap_;
        }
        i = j;
        y += high + (i < shown.size() ? gap_ : 0);
    }
    return y;
}

int Flow::heightForWidth(int width) const
{
    return place(width, false);
}

QSize Flow::sizeHint() const
{
    const int width = this->width() > 0 && testAttribute(Qt::WA_Resized) ? this->width() : 500;
    return {width, place(width, false)};
}

QSize Flow::minimumSizeHint() const
{
    int w = 0;
    for (QWidget *widget : widgets_)
        w = qMax(w, column_ > 0 ? 0 : widget->sizeHint().width());
    return {w, place(qMax(w, this->width()), false)};
}

void Flow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    place(width(), true);
    updateGeometry();
}

bool Flow::event(QEvent *event)
{
    const bool done = QWidget::event(event);
    if (event->type() == QEvent::LayoutRequest)
        place(width(), true);
    return done;
}

// ---------------------------------------------------------------- Stage

Stage::Stage()
{
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::NoFocus);
    auto *body = new QWidget;
    column_ = new QVBoxLayout(body);
    column_->setContentsMargins(0, 0, 12, 0);
    column_->setSpacing(10);
    setWidget(body);
}

void Stage::setHearts(Hearts *hearts)
{
    hearts_ = hearts;
}

void Stage::resizeEvent(QResizeEvent *event)
{
    QScrollArea::resizeEvent(event);
    if (!hearts_)
        return;
    const int width = viewport()->width();
    const bool compact = viewport()->height() < 400;
    const int least = compact ? 100 : 140;
    hearts_->setCompact(compact);
    hearts_->fit(width - column_->contentsMargins().right());
    hearts_->setArtHeight(least);
    column_->invalidate();
    const int rest = column_->totalHeightForWidth(width) - least;
    hearts_->setArtHeight(std::clamp(viewport()->height() - rest - 4, least, 280));
}

} // namespace recabblood
