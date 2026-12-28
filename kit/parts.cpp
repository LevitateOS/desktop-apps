#include "parts.h"

#include "blood/blocks.h"

#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFormLayout>
#include <QHash>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QStyleOptionFocusRect>
#include <QSvgRenderer>
#include <QTextDocument>
#include <QUrl>
#include <QVBoxLayout>

#include <tuple>

namespace {
// Words from recipes and commands are shown as they are, never read as markup.
QLabel *plain(QLabel *label)
{
    label->setTextFormat(Qt::PlainText);
    return label;
}
} // namespace

QString richPlain(const QString &words)
{
    return words.isEmpty() ? words : Qt::convertFromPlainText(words, Qt::WhiteSpaceNormal);
}

bool safeLink(const QString &url)
{
    const QUrl parsed(url);
    return parsed.isValid() && (parsed.scheme() == QLatin1String("https") || parsed.scheme() == QLatin1String("http"));
}

namespace {

// Words that wrap have a height for each width. QLabel lays them out anew each time it is asked, and layouts
// inside layouts ask many times over for the same few widths, so the answers are kept while they are true.
class Words : public QLabel {
public:
    using QLabel::QLabel;
    int heightForWidth(int width) const override
    {
        const auto now = std::make_tuple(text(), font(), textFormat(), textInteractionFlags(), wordWrap(), margin(), indent(),
                                         alignment(), contentsMargins(), frameWidth(), logicalDpiY(), devicePixelRatio());
        if (now != of_) {
            of_ = now;
            heights_.clear();
        }
        const auto known = heights_.constFind(width);
        return known != heights_.cend() ? *known : *heights_.insert(width, QLabel::heightForWidth(width));
    }
private:
    mutable std::tuple<QString, QFont, Qt::TextFormat, Qt::TextInteractionFlags, bool, int, int, Qt::Alignment, QMargins, int, int, qreal> of_;
    mutable QHash<int, int> heights_;
};

} // namespace

QLabel *text(const QString &words, bool wrap)
{
    auto *label = plain(new Words(words));
    label->setWordWrap(wrap);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (bloodLook()) {
        QPalette palette = label->palette();
        palette.setColor(QPalette::WindowText, blood::soft);
        label->setPalette(palette);
    }
    return label;
}

QLabel *dim(QLabel *label)
{
    QPalette palette = label->palette();
    if (bloodLook()) {
        palette.setColor(QPalette::WindowText, blood::grey);
        label->setPalette(palette);
        return label;
    }
    QColor colour = palette.color(QPalette::WindowText);
    colour.setAlphaF(0.66f);
    palette.setColor(QPalette::WindowText, colour);
    label->setPalette(palette);
    return label;
}

QLabel *strong(const QString &words)
{
    if (bloodLook())
        return new blood::Name(words);
    auto *label = plain(new QLabel(words));
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

QLabel *heading(const QString &words)
{
    if (bloodLook())
        return new blood::Headline(words);
    auto *label = plain(new QLabel(words));
    QFont font = label->font();
    font.setPointSizeF(font.pointSizeF() * 1.55);
    font.setWeight(QFont::DemiBold);
    label->setFont(font);
    return label;
}

namespace {
const QColor wrong(0xc2, 0x3b, 0x33);

class Rule : public QWidget {
public:
    Rule() { setFixedHeight(1); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QColor colour = palette().color(QPalette::WindowText);
        colour.setAlphaF(0.13f);
        QPainter(this).fillRect(rect(), bloodLook() ? blood::line : colour);
    }
};
} // namespace

QWidget *rule()
{
    return new Rule;
}

QFont fixedFont()
{
    return bloodLook() ? blood::mono(15) : QFontDatabase::systemFont(QFontDatabase::FixedFont);
}

QProgressBar *progressBar(int widest)
{
    if (bloodLook())
        return new blood::Pulse;
    auto *bar = new QProgressBar;
    bar->setRange(0, 0);
    bar->setTextVisible(false);
    bar->setFixedHeight(8);
    if (widest > 0)
        bar->setMaximumWidth(widest);
    return bar;
}

Card::Card(Tone tone, QWidget *parent)
    : Panel(parent)
    , tone_(tone)
{
    if (tone != Plain)
        setFrameShape(QFrame::NoFrame);
}

void Card::paintEvent(QPaintEvent *event)
{
    Panel::paintEvent(event);
    if (tone_ == Plain)
        return;
    QPainter painter(this);
    if (bloodLook()) {
        blood::frame(&painter, rect(), tone_ == Wrong ? blood::wrong : tone_ == Open ? blood::grey : blood::bone);
        return;
    }
    painter.setRenderHint(QPainter::Antialiasing);
    QPen pen(palette().color(QPalette::Highlight), 1.5);
    if (tone_ == Open)
        pen = QPen(QColor(0xd9, 0x9a, 0x2b), 1.5, Qt::DashLine);
    else if (tone_ == Ready)
        pen.setColor(QColor(0x4f, 0xa8, 0x66));
    else if (tone_ == Wrong)
        pen.setColor(wrong);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75), 4, 4);
}

void Verdict::paintEvent(QPaintEvent *event)
{
    Panel::paintEvent(event);
    QPainter painter(this);
    if (bloodLook()) {
        blood::frame(&painter, rect(), blood::wrong);
        return;
    }
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(wrong, 1.5));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75), 4, 4);
}

Panel::Panel(QWidget *parent)
    : QFrame(parent)
{
    setFrameShape(QFrame::StyledPanel);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 14, 18, 14);
    layout->setSpacing(10);
}

QVBoxLayout *Panel::column()
{
    return static_cast<QVBoxLayout *>(layout());
}

ClickLabel::ClickLabel(const QString &words, QWidget *parent)
    : QLabel(words, parent)
{
    setTextFormat(Qt::PlainText);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    if (bloodLook()) {
        setFont(blood::mono(17));
        setAttribute(Qt::WA_Hover);
    }
}

void ClickLabel::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && rect().contains(event->pos()))
        emit clicked();
}

void ClickLabel::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space)
        emit clicked();
    else
        QLabel::keyPressEvent(event);
}

void ClickLabel::focusInEvent(QFocusEvent *event)
{
    if (bloodLook()) { // the frame around it says where the keyboard is
        QLabel::focusInEvent(event);
        return;
    }
    QFont underlined = font();
    underlined.setUnderline(true);
    setFont(underlined);
    QLabel::focusInEvent(event);
}

void ClickLabel::focusOutEvent(QFocusEvent *event)
{
    if (bloodLook()) {
        QLabel::focusOutEvent(event);
        return;
    }
    // A link keeps the underline that makes it one.
    QFont plain = font();
    plain.setUnderline(link_);
    setFont(plain);
    QLabel::focusOutEvent(event);
}

void ClickLabel::setLinkLook()
{
    link_ = true;
    if (bloodLook()) {
        setFont(blood::mono(16));
        return;
    }
    QFont font = this->font();
    font.setUnderline(true);
    setFont(font);
    QPalette palette = this->palette();
    palette.setColor(QPalette::WindowText, palette.color(QPalette::Link));
    setPalette(palette);
}

void ClickLabel::paintEvent(QPaintEvent *event)
{
    if (bloodLook() && textFormat() == Qt::PlainText) {
        blood::drawName(this);
        QPainter painter(this);
        if (hasFocus())
            blood::frame(&painter, rect(), blood::bone);
        else if (underMouse())
            painter.fillRect(contentsRect().left(), rect().bottom(), qMin(width(), sizeHint().width()), 1, blood::grey);
        return;
    }
    QLabel::paintEvent(event);
    // Without a frame the underline would be all that tells where Tab is.
    if (link_ && hasFocus()) {
        QPainter painter(this);
        QStyleOptionFocusRect focus;
        focus.initFrom(this);
        focus.rect = rect();
        focus.backgroundColor = palette().color(QPalette::Window);
        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, &painter, this);
    }
}

ClickLabel *linkLabel(const QString &words)
{
    auto *label = new ClickLabel(words);
    label->setLinkLook();
    return label;
}

Tile::Tile(const QString &name, const QString &iconPath, int size, QWidget *parent)
    : QWidget(parent)
    , letter_(name.left(1))
    , iconPath_(QFileInfo::exists(iconPath) ? iconPath : QString())
{
    setFixedSize(size, size);
}

void Tile::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    if (bloodLook()) {
        blood::drawLetter(&painter, rect(), iconPath_, letter_);
        return;
    }
    painter.setRenderHint(QPainter::Antialiasing);
    if (!iconPath_.isEmpty()) {
        QSvgRenderer(iconPath_).render(&painter, rect());
        return;
    }
    QColor ground = palette().color(QPalette::WindowText);
    ground.setAlphaF(0.09f);
    painter.setPen(Qt::NoPen);
    painter.setBrush(ground);
    painter.drawRoundedRect(rect(), width() / 4.5, width() / 4.5);
    QFont font = painter.font();
    font.setPixelSize(width() * 0.44);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(palette().color(QPalette::Link));
    painter.drawText(rect(), Qt::AlignCenter, letter_);
}

QPushButton *copyForAgentButton(const std::function<QString()> &text, QWidget *parent)
{
    auto *button = new QPushButton(QObject::tr("Copy for agent"), parent);
    button->setToolTip(QObject::tr("Copies the full text to the clipboard, to paste into your own agent"));
    QObject::connect(button, &QPushButton::clicked, button, [text] { QApplication::clipboard()->setText(text()); });
    return button;
}

StepMark::StepMark(int number, QWidget *parent)
    : QWidget(parent)
    , number_(number)
{
    setFixedSize(26, 26);
}

void StepMark::setState(State state)
{
    state_ = state;
    update();
}

void StepMark::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    if (bloodLook()) {
        // A tick, a red square for the one under way, an empty one for what comes, a cross.
        const QRect mark(8, 8, 10, 10);
        if (state_ == Running)
            painter.fillRect(mark, blood::red);
        else if (state_ == Pending)
            blood::frame(&painter, mark, blood::grey);
        else if (state_ == Skipped)
            painter.fillRect(8, 13, 10, 1, blood::grey);
        else
            painter.drawPixmap(3, 3, blood::icon(state_ == Done ? QStringLiteral("check") : QStringLiteral("x"), 20,
                                                 state_ == Done ? blood::soft : blood::wrong, devicePixelRatioF()));
        return;
    }
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF circle = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    const QColor accent = palette().color(QPalette::Highlight);
    QColor quiet = palette().color(QPalette::WindowText);
    quiet.setAlphaF(0.5f);

    QColor line = quiet, fill = Qt::transparent, ink = quiet;
    QString mark = QString::number(number_);
    switch (state_) {
    case Pending:
        break;
    case Running:
        line = accent;
        ink = palette().color(QPalette::WindowText);
        break;
    case Done:
        line = fill = accent;
        ink = palette().color(QPalette::HighlightedText);
        mark.clear();
        break;
    case Skipped:
        mark = QStringLiteral("–");
        break;
    case Failed:
        line = fill = wrong;
        ink = Qt::white;
        mark.clear();
        break;
    }
    painter.setPen(QPen(line, state_ == Running ? 2.0 : 1.2));
    painter.setBrush(fill);
    painter.drawEllipse(circle);
    QFont font = painter.font();
    font.setPixelSize(12);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(ink);
    if (!mark.isEmpty()) {
        painter.drawText(rect(), Qt::AlignCenter, mark);
        return;
    }
    // Drawn, not typed: the desktop's font may have no tick or cross.
    painter.setPen(QPen(ink, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF c = circle.center();
    if (state_ == Done)
        painter.drawPolyline(QPolygonF{c + QPointF(-5, 0.5), c + QPointF(-1.5, 4), c + QPointF(5, -3.5)});
    else {
        painter.drawLine(c + QPointF(-4, -4), c + QPointF(4, 4));
        painter.drawLine(c + QPointF(4, -4), c + QPointF(-4, 4));
    }
}

QColor moodColour(const QPalette &palette, Mood mood)
{
    if (bloodLook())
        return mood == Mood::Bad ? blood::wrong : mood == Mood::Plain ? blood::grey : blood::bone;
    const bool dark = palette.color(QPalette::Window).lightness() < 128;
    switch (mood) {
    case Mood::Warn:
        return dark ? QColor(0xf0, 0xb8, 0x66) : QColor(0x8a, 0x5a, 0x00);
    case Mood::Ok:
        return dark ? QColor(0x9f, 0xd3, 0xa8) : QColor(0x2f, 0x6b, 0x3f);
    case Mood::Bad:
        return dark ? QColor(0xf0, 0xa4, 0x97) : QColor(0xb2, 0x2f, 0x27);
    case Mood::Plain:
        break;
    }
    QColor colour = palette.color(QPalette::WindowText);
    colour.setAlphaF(0.66f);
    return colour;
}

ElidedLabel::ElidedLabel(const QString &words, QWidget *parent)
    : QLabel(words, parent)
{
    setTextFormat(Qt::PlainText);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    if (bloodLook()) {
        QPalette p = palette();
        p.setColor(QPalette::WindowText, blood::soft);
        setPalette(p);
    }
    setToolTip(richPlain(words));
}

void ElidedLabel::setMood(Mood mood)
{
    QPalette p = palette();
    p.setColor(QPalette::WindowText, moodColour(p, mood));
    setPalette(p);
}

void ElidedLabel::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setPen(palette().color(QPalette::WindowText));
    painter.setFont(font());
    painter.drawText(rect(), bloodLook() ? alignment() : Qt::AlignVCenter | Qt::AlignLeft,
                     fontMetrics().elidedText(bloodLook() && blood::isMono(font()) ? blood::small(text()) : text(), Qt::ElideRight, width()));
}
