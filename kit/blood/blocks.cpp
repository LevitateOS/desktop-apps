#include "blocks.h"

#include "../parts.h"

#include <QApplication>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QStandardPaths>
#include <QStyle>
#include <QSvgRenderer>
#include <QTextLayout>
#include <QTimer>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWindow>

#include <climits>
#include <cmath>

namespace blood {

void frame(QPainter *painter, const QRect &rect, const QColor &colour, int width)
{
    for (int i = 0; i < width; ++i) {
        const QRect r = rect.adjusted(i, i, -i, -i);
        painter->fillRect(r.left(), r.top(), r.width(), 1, colour);
        painter->fillRect(r.left(), r.bottom(), r.width(), 1, colour);
        painter->fillRect(r.left(), r.top(), 1, r.height(), colour);
        painter->fillRect(r.right(), r.top(), 1, r.height(), colour);
    }
}

namespace {

void ink(QWidget *widget, const QColor &colour)
{
    QPalette p = widget->palette();
    p.setColor(QPalette::WindowText, colour);
    widget->setPalette(p);
}

QBoxLayout *bare(QBoxLayout *layout, int spacing)
{
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(spacing);
    return layout;
}

} // namespace

// ---------------------------------------------------------------- Buttons

QPushButton *button(const QString &words, Kind kind, int height)
{
    auto *made = new QPushButton(words);
    setKind(made, kind, height);
    return made;
}

void setKind(QPushButton *button, Kind kind, int height)
{
    button->setProperty(kindProperty, int(kind));
    if (height > 0)
        button->setProperty(heightProperty, height);
    button->updateGeometry();
    button->update();
}

QIcon lineIcon(const QString &name, const QColor &colour)
{
    QIcon made;
    for (qreal ratio : {1.0, 2.0, 3.0})
        made.addPixmap(icon(name, 20, colour, ratio));
    return made;
}

QHBoxLayout *buttonRow(const QList<QWidget *> &buttons, const QString &after)
{
    auto *row = new QHBoxLayout;
    bare(row, 12);
    for (QWidget *button : buttons)
        row->addWidget(button);
    if (after.isEmpty())
        row->addStretch();
    else
        row->addWidget(note(after), 1);
    return row;
}

// ---------------------------------------------------------------- Words

Name::Name(const QString &words, qreal px, const QColor &colour, QWidget *parent)
    : QLabel(words, parent)
{
    setTextFormat(Qt::PlainText);
    setFont(mono(px));
    ink(this, colour);
}

QSize Name::minimumSizeHint() const
{
    const QSize size = QLabel::minimumSizeHint();
    return wordWrap() ? size : QSize(qMin(size.width(), 72), size.height());
}

bool Name::event(QEvent *event)
{
    // The whole of what an ellipsis cut off.
    if (event->type() == QEvent::ToolTip && toolTip().isEmpty() && !wordWrap()
        && fontMetrics().horizontalAdvance(text()) > contentsRect().width()) {
        QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(), richPlain(text()), this);
        return true;
    }
    return QLabel::event(event);
}

void drawName(QLabel *label)
{
    QPainter painter(label);
    painter.setFont(label->font());
    painter.setPen(label->palette().color(label->isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
    const QRect in = label->contentsRect();
    const QString words = small(label->text());
    const int at = int(QStyle::visualAlignment(label->layoutDirection(), label->alignment()));
    if (label->wordWrap() || words.contains(QLatin1Char('\n')))
        painter.drawText(in, at | Qt::TextWordWrap, words);
    else
        painter.drawText(in, at, label->fontMetrics().elidedText(words, Qt::ElideRight, in.width()));
}

void Name::paintEvent(QPaintEvent *event)
{
    if (textFormat() == Qt::PlainText)
        drawName(this);
    else
        QLabel::paintEvent(event);
}

namespace {
QLabel *worded(const QString &words, const QFont &font, const QColor &colour)
{
    QLabel *label = text(words, true);
    label->setFont(font);
    ink(label, colour);
    return label;
}
} // namespace

QLabel *value(const QString &words, qreal px, const QColor &colour)
{
    return worded(words, mono(px), colour);
}

QLabel *sentence(const QString &words, qreal px)
{
    return worded(words, read(px), soft);
}

QLabel *note(const QString &words, qreal px)
{
    return worded(words, read(px), grey);
}

// ---- The headline

namespace {

constexpr qreal Capital = 1416.0 / 1240; // the height of a capital of the font, in its size
constexpr qreal Stretch = 2;

QFont headlineFont(qreal px)
{
    QFont font = tall(px);
    font.setStyleStrategy(QFont::StyleStrategy(QFont::NoFontMerging | QFont::PreferAntialias));
    return font;
}

QFont otherFont(qreal px)
{
    QFont font({QStringLiteral("Playfair Display"), QStringLiteral("Noto Serif"), QStringLiteral("serif")});
    font.setPointSizeF(px * 0.75);
    return font;
}

// In capitals, without the invisible places where a long word may break.
QString shownWords(const QString &words)
{
    return QString(words).remove(QChar(0x200b)).simplified().toUpper();
}

// The runs of a line that the headline's font has, and those it has not.
struct Part {
    QString words;
    bool ours;
};

QList<Part> parts(const QString &line, const QFontMetricsF &has)
{
    QList<Part> out;
    for (qsizetype i = 0; i < line.size();) {
        const bool pair = line[i].isHighSurrogate() && i + 1 < line.size();
        const bool ours = !pair && has.inFont(line[i]);
        if (out.isEmpty() || out.last().ours != ours)
            out << Part{QString(), ours};
        out.last().words += line.mid(i, pair ? 2 : 1);
        i += pair ? 2 : 1;
    }
    return out;
}

qreal wide(const QString &line, qreal px)
{
    const QFontMetricsF ours(headlineFont(px)), other(otherFont(px));
    qreal all = 0;
    for (const Part &part : parts(line, ours))
        all += (part.ours ? ours : other).horizontalAdvance(part.words);
    return all;
}

int lineHeight(qreal px)
{
    return int(std::lround(px * Capital)) + 10;
}

QStringList wrapped(const QString &words, qreal px, int width, bool *whole)
{
    QStringList lines;
    *whole = true;
    for (const QString &word : words.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        if (!lines.isEmpty() && wide(lines.last() + QLatin1Char(' ') + word, px) <= width)
            lines.last() += QLatin1Char(' ') + word;
        else
            lines << word;
        if (wide(word, px) > width)
            *whole = false;
    }
    return lines;
}

} // namespace

Headline::Headline(const QString &words, int px, QWidget *parent)
    : QLabel(words, parent)
    , px_(px)
{
    setTextFormat(Qt::PlainText);
    setAccessibleName(words);
    setWordWrap(true); // it does so by itself: fit()
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

void Headline::setSize(int px)
{
    px_ = px;
    updateGeometry();
    update();
}

Headline::Fit Headline::fit(int width) const
{
    const QString words = shownWords(text());
    if (words.isEmpty())
        return {qreal(px_), {}};
    const qreal one = wide(words, px_);
    if (one <= width)
        return {qreal(px_), {words}};
    // A little smaller keeps it on one line; more than that, and it takes more lines.
    if (const qreal px = std::floor(px_ * width / one); px >= px_ * 0.68)
        return {px, {words}};
    QStringList lines;
    bool whole = true;
    qreal px = std::round(px_ * 0.76);
    for (; px > 18; px -= 2) {
        lines = wrapped(words, px, width, &whole);
        if (whole && lines.size() <= 2)
            break;
    }
    return {px, lines};
}

int Headline::heightForWidth(int width) const
{
    const Fit now = fit(width);
    return qMax(1, int(now.lines.size())) * lineHeight(now.px);
}

QSize Headline::sizeHint() const
{
    return {int(std::ceil(wide(shownWords(text()), px_))) + 2, lineHeight(px_)};
}

QSize Headline::minimumSizeHint() const
{
    return {120, lineHeight(px_ * 0.68)};
}

void Headline::changeEvent(QEvent *event)
{
    QLabel::changeEvent(event);
    if (event->type() == QEvent::FontChange)
        updateGeometry();
}

void Headline::resizeEvent(QResizeEvent *event)
{
    QLabel::resizeEvent(event);
    update();
}

void Headline::paintEvent(QPaintEvent *)
{
    const Fit now = fit(width());
    QPainter painter(this);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setPen(palette().color(QPalette::WindowText));
    const QFont ours = headlineFont(now.px), other = otherFont(now.px);
    const QFontMetricsF oursWide(ours), otherWide(other);
    const int high = lineHeight(now.px);
    qreal y = (high + now.px * Capital) / 2;
    if (alignment() & Qt::AlignVCenter)
        y += qMax(0, (height() - int(now.lines.size()) * high) / 2);
    for (const QString &line : now.lines) {
        qreal x = alignment() & Qt::AlignHCenter ? (width() - wide(line, now.px)) / 2 : 0;
        for (const Part &part : parts(line, oursWide)) {
            if (part.ours) {
                painter.setFont(ours);
                painter.drawText(QPointF(x, y), part.words);
                x += oursWide.horizontalAdvance(part.words);
            } else {
                painter.save();
                painter.translate(x, y);
                painter.scale(1, Stretch);
                painter.setFont(other);
                painter.drawText(QPointF(0, 0), part.words);
                painter.restore();
                x += otherWide.horizontalAdvance(part.words);
            }
        }
        y += high;
    }
}

// ---------------------------------------------------------------- The pulse

namespace {

// One heartbeat around `x` on the line at `y`; the path ends behind it.
void beat(QPainterPath &path, qreal x, qreal y, qreal k)
{
    path.lineTo(x - 30 * k, y);
    path.quadTo(x - 23 * k, y - 7 * k, x - 16 * k, y);
    path.lineTo(x - 9 * k, y);
    path.lineTo(x - 6 * k, y + 5 * k);
    path.lineTo(x, y - 30 * k);
    path.lineTo(x + 6 * k, y + 11 * k);
    path.lineTo(x + 10 * k, y);
    path.lineTo(x + 18 * k, y);
    path.quadTo(x + 27 * k, y - 9 * k, x + 36 * k, y);
}

} // namespace

Pulse::Pulse(QWidget *parent)
    : QProgressBar(parent)
    , timer_(new QTimer(this))
{
    setTextVisible(false);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    timer_->setInterval(66);
    connect(timer_, &QTimer::timeout, this, &Pulse::tick);
}

void Pulse::setCalm(const QList<qreal> &beats, const QList<Changes> &changes)
{
    calm_ = true;
    beats_ = beats;
    changes_ = changes;
    update();
}

bool Pulse::seen() const
{
    const QWindow *window = this->window()->windowHandle();
    return window && window->isExposed() && !visibleRegion().isEmpty();
}

void Pulse::tick()
{
    // Only a line whose end is not known moves; the others are drawn when they change.
    if (calm_ || minimum() != maximum() || !seen())
        return;
    phase_ += 5;
    update();
}

void Pulse::showEvent(QShowEvent *event)
{
    QProgressBar::showEvent(event);
    if (!still())
        timer_->start();
}

void Pulse::hideEvent(QHideEvent *event)
{
    QProgressBar::hideEvent(event);
    timer_->stop();
}

void Pulse::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal w = width(), k = qMin(1.0, height() / 60.0), y = std::round(height() * 0.68);
    const QPen trace(red, 2, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin);
    painter.setBrush(Qt::NoBrush);

    if (calm_) {
        QPainterPath path(QPointF(0, y));
        for (qreal at : beats_)
            beat(path, at * w, y, k);
        path.lineTo(w, y);
        painter.setPen(trace);
        painter.drawPath(path);
        for (const Changes &changes : changes_) {
            const int step = changes.count < 0 ? -1 : 1;
            for (int i = 0; i < std::abs(changes.count); ++i) {
                const qreal x = changes.at * w + step * i * 44 * k;
                if (x < 0 || x + 28 * k > w)
                    break;
                QPainterPath one(QPointF(x, y));
                one.lineTo(x + 4 * k, y + 4 * k);
                one.lineTo(x + 13 * k, y - 23 * k);
                one.lineTo(x + 22 * k, y + 8 * k);
                one.lineTo(x + 28 * k, y);
                painter.setPen(QPen(black, 6));
                painter.drawLine(QPointF(x, y), QPointF(x + 28 * k, y));
                painter.setPen(QPen(bone, 2.5));
                painter.drawPath(one);
            }
        }
        return;
    }

    painter.fillRect(QRectF(0, y - 0.5, w, 1), line);
    const bool known = maximum() > minimum();
    const qreal gap = 160 * k;
    qreal from = 0, to = 0;
    if (known) {
        to = (w - 9) * (qMax(value(), minimum()) - minimum()) / qreal(maximum() - minimum());
    } else {
        // A piece of the trace that crosses the line and comes in again.
        const qreal piece = qMax(w * 0.45, 140.0);
        to = still() ? piece : std::fmod(phase_, w + piece);
        from = qMax(0.0, to - piece);
        to = qMin(to, w);
    }
    if (to > from) {
        QPainterPath path(QPointF(0, y));
        for (qreal x = gap * 0.62; x + 36 * k < w; x += gap)
            beat(path, x, y, k);
        path.lineTo(w, y);
        painter.save();
        painter.setClipRect(QRectF(from, 0, to - from, height()));
        painter.setPen(trace);
        painter.drawPath(path);
        painter.restore();
    }
    if (known)
        painter.fillRect(QRectF(std::round(to), y - 4.5 + 0.5, 9, 9), bone);
}

// ---------------------------------------------------------------- Lines and rows

QWidget *thinLine()
{
    return rule();
}

Row::Row(const QString &name, const QString &under, const QString &iconName, int height)
{
    setMinimumHeight(height);
    auto *all = new QHBoxLayout(this);
    all->setContentsMargins(0, 8, 0, 7);
    all->setSpacing(16);
    if (!iconName.isEmpty()) {
        auto *mark = new QLabel;
        mark->setPixmap(icon(iconName, 20, grey, devicePixelRatioF()));
        mark->setFixedWidth(20);
        all->addWidget(mark);
    }
    words_ = new QVBoxLayout;
    bare(words_, 2);
    words_->addStretch();
    if (!name.isEmpty()) {
        auto *said = new Name(name);
        said->setWordWrap(true);
        words_->addWidget(said);
    }
    if (!under.isEmpty())
        words_->addWidget(note(under, 15));
    words_->addStretch();
    all->addLayout(words_, 1);
    right_ = new QHBoxLayout;
    bare(right_, 12);
    all->addLayout(right_);
}

void Row::setMarked(bool on)
{
    marked_ = on;
    update();
}

void Row::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    if (marked_)
        painter.fillRect(rect(), raised);
    painter.fillRect(0, 0, width(), 1, line);
}

Facts::Facts(int wordWidth)
    : column_(new QVBoxLayout(this))
    , width_(wordWidth)
{
    bare(column_, 0);
}

QLabel *Facts::add(const QString &word, const QString &words)
{
    QLabel *label = value(words, 16, bone);
    add(word, label);
    return label;
}

void Facts::add(const QString &word, QWidget *widget)
{
    column_->addWidget(thinLine());
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 9, 0, 9);
    row->setSpacing(14);
    auto *name = new Name(word, 16, grey);
    name->setWordWrap(true);
    name->setFixedWidth(width_);
    row->addWidget(name, 0, Qt::AlignTop);
    row->addWidget(widget, 1);
    column_->addLayout(row);
}

Box::Box(bool strong)
    : column_(new QVBoxLayout(this))
    , strong_(strong)
{
    column_->setContentsMargins(18, 16, 18, 16);
    column_->setSpacing(10);
}

void Box::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    frame(&painter, rect(), strong_ ? grey : line);
}

Box *outputBox(QPlainTextEdit *view, QLabel *title)
{
    auto *box = new Box;
    box->column()->setSpacing(6);
    box->column()->addWidget(title ? title : new Name(QObject::tr("Output"), 15, grey));
    view->setFrameShape(QFrame::NoFrame);
    view->setFont(mono(15));
    QPalette p = view->palette();
    p.setColor(QPalette::Text, soft);
    view->setPalette(p);
    box->column()->addWidget(view, 1);
    return box;
}

// ---------------------------------------------------------------- Choosing

ChoiceBox::ChoiceBox(const QString &name, const QString &words, QWidget *parent)
    : QRadioButton(name, parent)
    , words_(words)
{
    setAccessibleDescription(words);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    setFont(mono(17));
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

int ChoiceBox::heightForWidth(int width) const
{
    const int name = QFontMetrics(font()).height();
    if (words_.isEmpty())
        return 28 + name;
    const QRect said = QFontMetrics(read(16)).boundingRect(QRect(0, 0, qMax(60, width - 62), INT_MAX / 2), Qt::TextWordWrap, words_);
    return 28 + name + 4 + said.height();
}

QSize ChoiceBox::sizeHint() const
{
    return {300, heightForWidth(300)};
}

void ChoiceBox::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    const bool on = isChecked();
    if (underMouse() && !on && isEnabled())
        painter.fillRect(rect(), raised);
    frame(&painter, rect(), on || hasFocus() ? bone : line, hasFocus() ? 2 : 1);
    const int name = QFontMetrics(font()).height();
    const QRect mark(16, 14 + (name - 18) / 2, 18, 18);
    frame(&painter, mark, on ? bone : grey);
    if (on)
        painter.fillRect(mark.adjusted(4, 4, -4, -4), bone);
    painter.setPen(isEnabled() ? bone : grey);
    painter.setFont(font());
    painter.drawText(QRect(46, 14, width() - 62, name), Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetrics(font()).elidedText(small(text()), Qt::ElideRight, width() - 62));
    painter.setPen(isEnabled() ? soft : grey);
    painter.setFont(read(16));
    painter.drawText(QRect(46, 14 + name + 4, width() - 62, height()), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, words_);
}

Segments::Segments(const QStringList &names, int chosenNow, QWidget *parent)
    : QWidget(parent)
{
    auto *row = new QHBoxLayout(this);
    bare(row, 0);
    auto *group = new QButtonGroup(this);
    for (int i = 0; i < names.size(); ++i) {
        QPushButton *one = button(names[i]);
        one->setCheckable(true);
        one->setChecked(i == chosenNow);
        one->setProperty(joinedProperty, i > 0);
        group->addButton(one, i);
        row->addWidget(one);
    }
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(group, &QButtonGroup::idClicked, this, &Segments::chosen);
}

int Segments::current() const
{
    return findChild<QButtonGroup *>()->checkedId();
}

void Segments::setCurrent(int index)
{
    if (QAbstractButton *one = findChild<QButtonGroup *>()->button(index))
        one->setChecked(true);
}

// ---------------------------------------------------------------- Pictures

namespace {

void centred(QPainter *painter, const QRect &in, const QPixmap &picture)
{
    const QSizeF size = picture.deviceIndependentSize();
    const qreal ratio = picture.devicePixelRatio();
    // On whole device pixels, so that nothing is smoothed.
    const QPointF at(std::round((in.x() + (in.width() - size.width()) / 2) * ratio) / ratio,
                     std::round((in.y() + (in.height() - size.height()) / 2) * ratio) / ratio);
    painter->drawPixmap(at, picture);
}

// An icon of the theme "Blood" (blood/desktop/icons): dots on a 48 grid.
QString themeIcon(const QString &name)
{
    if (name.isEmpty() || name.contains(QLatin1Char('/')))
        return {};
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("icons/Blood/dots/48/%1.svg").arg(name));
}

QPixmap svgDots(const QString &file, int px, qreal ratio)
{
    const QString key = QStringLiteral("blood-svg/%1/%2/%3").arg(file).arg(px).arg(ratio);
    QPixmap picture;
    if (QPixmapCache::find(key, &picture))
        return picture;
    QSvgRenderer svg(file);
    if (!svg.isValid())
        return picture;
    const int side = qMax(1, int(px * ratio / 48)) * 48;
    picture = QPixmap(side, side);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    painter.setRenderHint(QPainter::Antialiasing, false);
    svg.render(&painter);
    painter.end();
    picture.setDevicePixelRatio(ratio);
    QPixmapCache::insert(key, picture);
    return picture;
}

// A letter on a grid of 24, each cell a dot.
QPixmap letterDots(const QString &letter, int px, qreal ratio)
{
    constexpr int grid = 24;
    QImage small(grid, grid, QImage::Format_ARGB32_Premultiplied);
    small.fill(Qt::transparent);
    {
        QPainter painter(&small);
        QFont font = mono(16, true);
        font.setPixelSize(22);
        font.setStyleStrategy(QFont::PreferAntialias);
        painter.setFont(font);
        painter.setPen(bone);
        painter.drawText(small.rect(), Qt::AlignCenter, letter);
    }
    const int cell = qMax(1, int(px * ratio / grid));
    QPixmap picture(grid * cell, grid * cell);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    const int dot = cell > 2 ? cell - 1 : cell;
    for (int y = 0; y < grid; ++y)
        for (int x = 0; x < grid; ++x)
            if (qAlpha(small.pixel(x, y)) > 110)
                painter.fillRect(x * cell, y * cell, dot, dot, bone);
    painter.end();
    picture.setDevicePixelRatio(ratio);
    return picture;
}

} // namespace

Dots::Dots(const QString &art, int px, bool dimmed, QWidget *parent)
    : QWidget(parent)
    , art_(art)
    , dimmed_(dimmed)
{
    setFixedSize(px, px);
}

void Dots::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setOpacity(dimmed_ ? 0.55 : 1);
    centred(&painter, rect(), dots(art_, width(), devicePixelRatioF()));
}

ProgramPicture::ProgramPicture(const QString &name, const QString &category, const QString &iconFile, int px, QWidget *parent)
    : QWidget(parent)
    , name_(name)
    , category_(category)
    , file_(iconFile)
{
    setFixedSize(px, px);
}

void ProgramPicture::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    const qreal ratio = devicePixelRatioF();
    const int px = width();
    // The art of this very program, its icon in the theme, then what stands for its kind.
    QPixmap picture = dots(programArt(name_), px, ratio);
    if (picture.isNull())
        if (const QString icon = themeIcon(name_.toLower()); !icon.isEmpty())
            picture = svgDots(icon, px, ratio);
    if (picture.isNull())
        picture = dots(programArt(QString(), category_), px, ratio);
    if (!picture.isNull()) {
        centred(&painter, rect(), picture);
        return;
    }
    drawLetter(&painter, rect(), file_, name_);
}

void drawLetter(QPainter *painter, const QRect &all, const QString &iconFile, const QString &letter)
{
    if (!iconFile.isEmpty()) {
        const int air = all.width() / 8;
        const QRect in = all.adjusted(air, air, -air, -air);
        if (QSvgRenderer svg(iconFile); svg.isValid()) {
            painter->setRenderHint(QPainter::Antialiasing);
            svg.setAspectRatioMode(Qt::KeepAspectRatio);
            svg.render(painter, in);
            return;
        }
        const QImage image = QImageReader(iconFile).read();
        if (!image.isNull()) {
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            const QSize size = image.size().scaled(in.size(), Qt::KeepAspectRatio);
            painter->drawImage(QRect(in.center() - QPoint(size.width() / 2, size.height() / 2), size), image);
            return;
        }
    }
    centred(painter, all, letterDots(letter.left(1).toLower(), all.width(), painter->device()->devicePixelRatio()));
}

namespace {
const QImage &large(const QString &name)
{
    static QHash<QString, QImage> read;
    auto at = read.find(name);
    if (at == read.end())
        at = read.insert(name, QImage(QStringLiteral(":/blood/art/%1.png").arg(name)).convertToFormat(QImage::Format_ARGB32_Premultiplied));
    return *at;
}
} // namespace

Art::Art(const QString &name, int height, Dim dim, const QString &says, QWidget *parent)
    : QWidget(parent)
    , name_(name)
    , dim_(dim)
{
    setAccessibleName(says);
    const QImage &art = large(name);
    const int width = art.isNull() ? height : int(std::lround(art.width() * qreal(height) / art.height()));
    setMaximumSize(width, height);
    setMinimumSize(width / 2, height / 2);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void Art::setDim(Dim dim)
{
    dim_ = dim;
    update();
}

void Art::paintEvent(QPaintEvent *)
{
    const QImage &art = large(name_);
    if (art.isNull())
        return;
    const qreal ratio = devicePixelRatioF();
    const QSize size = art.size().scaled(this->size() * ratio, Qt::KeepAspectRatio);
    const QString key = QStringLiteral("blood-art/%1/%2").arg(name_).arg(size.width());
    QPixmap picture;
    if (!QPixmapCache::find(key, &picture)) {
        picture = QPixmap::fromImage(art.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        QPixmapCache::insert(key, picture);
    }
    picture.setDevicePixelRatio(ratio);
    QPainter painter(this);
    centred(&painter, rect(), picture);
    if (dim_ != None) {
        QColor shade = black;
        shade.setAlphaF(0.68f);
        const int part = int(width() * 0.44);
        painter.fillRect(dim_ == Right ? QRect(width() - part, 0, part, height()) : QRect(0, 0, part, height()), shade);
    }
}

Roots::Roots(const QStringList &a, const QStringList &b, int height, Art::Dim dim, const QString &art)
{
    auto *row = new QHBoxLayout(this);
    bare(row, 12);
    auto side = [](const QString &letter, const QStringList &lines, Qt::Alignment at) {
        auto *column = new QVBoxLayout;
        bare(column, 4);
        column->addStretch();
        auto *name = new QLabel(letter);
        name->setTextFormat(Qt::PlainText);
        name->setFont(mono(44));
        name->setAlignment(at);
        column->addWidget(name);
        for (int i = 0; i < lines.size(); ++i) {
            auto *said = new Name(lines[i], 16, i == 0 ? soft : grey);
            said->setAlignment(at);
            column->addWidget(said);
        }
        column->addStretch();
        return column;
    };
    row->addLayout(side(QStringLiteral("A"), a, Qt::AlignLeft), 1);
    row->addWidget(new Art(art, height, dim), 3);
    row->addLayout(side(QStringLiteral("B"), b, Qt::AlignRight), 1);
    setMaximumHeight(height);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
}

QList<qreal> Roots::beats(int width, int height)
{
    if (width <= 0)
        return {0.35, 0.65};
    return {0.5 - 0.61 * height / width, 0.5 + 0.55 * height / width};
}

// ---------------------------------------------------------------- Something went wrong

Failure::Failure(const QString &headline, const QString &words, const QString &drop)
{
    const bool large = drop == QLatin1String("drop-shrug");
    auto *row = new QHBoxLayout(this);
    bare(row, large ? 40 : 34);
    drop_ = new Art(drop, large ? 300 : 220);
    row->addWidget(drop_, 2);
    auto *all = new QVBoxLayout;
    bare(all, 16);
    row->addLayout(all, 4);
    all->addStretch();
    all->addWidget(new Headline(headline, large ? 84 : 66));
    column_ = new QVBoxLayout;
    bare(column_, 12);
    if (!words.isEmpty())
        column_->addWidget(sentence(words, 18));
    all->addLayout(column_);
    all->addSpacing(2);
    buttons_ = new QHBoxLayout;
    bare(buttons_, 12);
    all->addLayout(buttons_);
    note_ = note(QString());
    note_->hide();
    all->addWidget(note_);
    all->addStretch();
}

Facts *Failure::facts()
{
    if (!facts_) {
        facts_ = new Facts;
        column_->addWidget(facts_);
    }
    return facts_;
}

void Failure::setNote(const QString &words)
{
    note_->setText(words);
    note_->setVisible(!words.isEmpty());
}

void Failure::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    // In a narrow window the words need the room.
    drop_->setVisible(width() >= 560);
}

// ---------------------------------------------------------------- Cells, scrolling

Cells::Cells(int narrowest, int height, QWidget *parent)
    : QWidget(parent)
    , narrowest_(narrowest)
    , height_(height)
{
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

void Cells::add(QWidget *cell)
{
    cell->setParent(this);
    cells_ << cell;
    if (isVisible())
        cell->show();
}

QList<QWidget *> Cells::shown() const
{
    QList<QWidget *> list;
    for (QWidget *cell : cells_)
        if (!(cell->isHidden() && cell->testAttribute(Qt::WA_WState_ExplicitShowHide)))
            list << cell;
    return list;
}

int Cells::beside(int width) const
{
    return qMax(1, (width - 1) / narrowest_);
}

int Cells::heightForWidth(int width) const
{
    const int count = int(shown().size()), columns = beside(width);
    return count == 0 ? 0 : (count + columns - 1) / columns * height_ + 1;
}

void Cells::arrange()
{
    const QList<QWidget *> list = shown();
    const int columns = beside(width());
    for (int i = 0; i < list.size(); ++i) {
        const int column = i % columns;
        const int left = column * (width() - 1) / columns, right = (column + 1) * (width() - 1) / columns;
        list[i]->setGeometry(left + 1, i / columns * height_ + 1, right - left - 1, height_ - 1);
    }
    updateGeometry();
    update();
}

void Cells::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    arrange();
}

void Cells::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    for (const QWidget *cell : shown())
        frame(&painter, cell->geometry().adjusted(-1, -1, 1, 1), line);
}

QVBoxLayout *section(QBoxLayout *into, const QString &name, bool lined)
{
    into->addSpacing(8);
    auto *title = new Name(name, 16, grey);
    title->setWordWrap(true);
    into->addWidget(title);
    if (lined)
        into->addWidget(thinLine());
    auto *column = new QVBoxLayout;
    bare(column, lined ? 10 : 0);
    into->addLayout(column);
    return column;
}

QVBoxLayout *scrolled(QBoxLayout *into, int spacing)
{
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *body = new QWidget;
    auto *column = new QVBoxLayout(body);
    column->setContentsMargins(0, 0, 12, 0);
    column->setSpacing(spacing);
    area->setWidget(body);
    into->addWidget(area, 1);
    return column;
}

} // namespace blood
