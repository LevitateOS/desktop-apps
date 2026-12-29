#include "widgets.h"

#include "blood/blood.h"
#include "parts.h"

#include <QApplication>
#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

namespace {

QColor mix(const QColor &a, const QColor &b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

QFont bold(const QFont &font, qreal scale = 1.0)
{
    QFont f = font;
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * scale);
    return f;
}

// A closed or open padlock, 13 by 15.
void padlock(QPainter &painter, const QPointF &at, bool locked, const QColor &ink)
{
    painter.save();
    painter.translate(at);
    painter.scale(0.65, 0.68);
    painter.setPen(QPen(ink, 2.8));
    painter.setBrush(locked ? QBrush(ink) : QBrush(Qt::NoBrush));
    painter.drawRoundedRect(QRectF(2, 10, 16, 10), 1.5, 1.5);
    painter.setBrush(Qt::NoBrush);
    QPainterPath shackle;
    shackle.moveTo(5, 10);
    shackle.lineTo(5, 7);
    shackle.arcTo(QRectF(5, 2, 10, 10), 180, locked ? -180 : -160);
    if (locked)
        shackle.lineTo(15, 10);
    painter.drawPath(shackle);
    painter.restore();
}

} // namespace

QColor bandColour(const QPalette &palette)
{
    // A look from a checkout names the OS's own band colour; a desktop's
    // palette has none, so it is taken between the window and the highlight.
    const QColor named = qApp->property("levitate.band").value<QColor>();
    return named.isValid() ? named : mix(palette.color(QPalette::Window), palette.color(QPalette::Highlight), 0.3);
}

QColor chosenColour(const QPalette &palette)
{
    return mix(palette.color(QPalette::Base), palette.color(QPalette::Highlight), 0.12);
}

Bands::Bands(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(196);
    setMinimumWidth(480);
    setAccessibleName(tr("A and B"));
}

void Bands::setModel(const BandsModel &model)
{
    model_ = model;
    setAccessibleDescription(words());
    update();
}

QString Bands::words() const
{
    QStringList all;
    for (const LaneModel &lane : model_.lanes)
        all << lane.letter << lane.word << lane.note << lane.side;
    all.removeAll(QString());
    return all.join(QLatin1Char('\n'));
}

void Bands::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette &p = palette();
    const QColor ink = p.color(QPalette::WindowText), accent = p.color(QPalette::Highlight);
    const qreal w = width() - 1;
    // Where the bands turn away from each other: after the words on the left.
    const qreal from = qBound(250.0, w * 0.354, 300.0), to = from + 80;
    const qreal lift = model_.apart ? 24 : 0;
    // One that cannot be started now stands back.
    const auto edge = [&](const LaneModel &lane) {
        return lane.heart == Heart::Dark ? p.color(QPalette::Mid) : lane.heart == Heart::Half ? mix(p.color(QPalette::Mid), accent, 0.5) : accent;
    };

    for (int i = 0; i < 2; ++i) {
        const LaneModel &lane = model_.lanes[i];
        const bool up = i == 0;
        const qreal t = up ? 28 : 98, b = t + 70, u = t + (up ? -lift : lift), v = u + 70;
        QPainterPath path;
        path.moveTo(1, t);
        path.lineTo(from, t);
        path.cubicTo(from + 45, t, from + 35, u, to, u);
        path.lineTo(w, u);
        path.lineTo(w, v);
        path.lineTo(to, v);
        path.cubicTo(from + 35, v, from + 45, b, from, b);
        path.lineTo(1, b);
        path.closeSubpath();
        const QColor fill = lane.booted ? bandColour(p) : p.color(QPalette::Window);
        painter.setBrush(fill);
        painter.setPen(QPen(lane.booted ? fill : edge(lane), 1.5));
        painter.drawPath(path);
    }

    for (int i = 0; i < 2; ++i) {
        const LaneModel &lane = model_.lanes[i];
        const bool up = i == 0;
        const qreal top = up ? 28 : 98;
        painter.setPen(lane.booted ? ink : lane.heart == Heart::Lit ? accent : mix(p.color(QPalette::Mid), ink, lane.heart == Heart::Half ? 0.7 : 0.4));
        QFont big = bold(font());
        big.setPixelSize(44);
        painter.setFont(big);
        painter.drawText(QRectF(20, top, 36, 70), Qt::AlignCenter, lane.letter);

        const QFontMetricsF plain(font());
        const qreal line = plain.height(), wide = from - 66;
        // What stands under the letter can need a second line.
        const int noteFlags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
        const qreal noteHigh = plain.boundingRect(QRectF(0, 0, wide, 200), noteFlags, lane.note).height();
        const qreal y = top + 35 - (line + noteHigh) / 2;
        padlock(painter, QPointF(72, y + (line - 15) / 2), lane.booted, ink);
        painter.setPen(ink);
        painter.setFont(bold(font()));
        painter.drawText(QRectF(92, y, from - 92, line), Qt::AlignVCenter, lane.word);
        painter.setFont(font());
        if (!lane.booted && lane.heart != Heart::Lit)
            painter.setPen(moodColour(p, Mood::Warn));
        painter.drawText(QRectF(72, y + line, wide, noteHigh), noteFlags, lane.note);

        if (!model_.apart)
            continue;
        const qreal middle = top + (up ? -lift : lift) + 35;
        painter.setPen(ink);
        painter.setFont(bold(font()));
        const QFontMetricsF strongMetrics(painter.font());
        const qreal sideWidth = strongMetrics.horizontalAdvance(lane.side);
        const qreal right = w - 20;
        painter.drawText(QRectF(right - sideWidth - 2, middle - line / 2, sideWidth + 2, line),
                         Qt::AlignVCenter | Qt::AlignRight, lane.side);

        // A dot for each change, or none when they do not all fit: the number is written beside them.
        const qreal start = to + 20;
        const int room = qMax(0, int((right - sideWidth - 16 - start) / 36));
        const int dots = lane.full + lane.ring <= room ? lane.full + lane.ring : 0;
        for (int d = 0; d < dots; ++d) {
            const qreal x = start + d * 36;
            painter.fillRect(QRectF(x, middle - 1, 22, 2), accent);
            painter.setPen(QPen(accent, 2));
            painter.setBrush(d < lane.full ? QBrush(accent) : QBrush(Qt::NoBrush));
            painter.drawEllipse(QRectF(x + 23, middle - 6, 12, 12));
        }
    }
}

Spinner::Spinner(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(120, 8);
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        step_ = (step_ + 4) % 160;
        update();
    });
    timer->start(40);
}

void Spinner::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(palette().color(QPalette::Light));
    painter.setBrush(palette().color(QPalette::AlternateBase));
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.drawRoundedRect(box, 3, 3);
    painter.setClipRect(box.adjusted(0.5, 0.5, -0.5, -0.5));
    painter.fillRect(QRectF(step_ - 40 + 28, 1, 40, 6), palette().color(QPalette::Highlight));
}

CopyBar::CopyBar(QWidget *parent)
    : QProgressBar(parent)
{
    setFixedHeight(22);
    setRange(0, 100);
    setTextVisible(false);
    setAccessibleName(tr("Copying"));
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (minimum() == maximum()) {
            step_ = (step_ + 1) % 100;
            update();
        }
    });
    timer->start(40);
}

void CopyBar::setPercent(int percent)
{
    if (percent < 0) {
        setRange(0, 0);
    } else {
        setRange(0, 100);
        setValue(qMin(percent, 100));
    }
}

void CopyBar::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(palette().color(QPalette::Light));
    painter.setBrush(palette().color(QPalette::AlternateBase));
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.drawRoundedRect(box, 3, 3);
    painter.setClipRect(box.adjusted(0.5, 0.5, -0.5, -0.5));
    const qreal full = width() - 2;
    if (minimum() == maximum())
        painter.fillRect(QRectF(step_ / 100.0 * (full + 90) - 90, 1, 90, height() - 2), palette().color(QPalette::Highlight));
    else
        painter.fillRect(QRectF(1, 1, full * qMax(0, value()) / 100.0, height() - 2), palette().color(QPalette::Highlight));
}

Mark::Mark(const QString &letter, bool byHand, QWidget *parent)
    : QWidget(parent)
    , letter_(letter.left(1).toUpper())
    , byHand_(byHand)
{
    setFixedSize(32, 32);
}

void Mark::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(chosenColour(palette()));
    painter.drawRoundedRect(rect(), 7, 7);
    const QColor accent = palette().color(QPalette::Link);
    painter.setPen(QPen(accent, 1.6));
    painter.setBrush(Qt::NoBrush);
    if (!byHand_) {
        painter.setFont(bold(font()));
        painter.setPen(accent);
        painter.drawText(rect(), Qt::AlignCenter, letter_);
        return;
    }
    painter.translate(8, 7);
    painter.drawPolygon(QPolygonF{{2, 1.5}, {9.5, 1.5}, {14, 6}, {14, 16.5}, {2, 16.5}});
    painter.drawPolyline(QPolygonF{{9.5, 1.5}, {9.5, 6}, {14, 6}});
    painter.drawLine(QPointF(5, 9.5), QPointF(11, 9.5));
    painter.drawLine(QPointF(5, 12.5), QPointF(11, 12.5));
}

Triangle::Triangle(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(40, 40);
}

void Triangle::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor amber(0xf0, 0xb8, 0x66), dark(0x1c, 0x13, 0x00);
    painter.setPen(QPen(amber, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(amber);
    painter.drawPolygon(QPolygonF{{20, 4}, {38, 36}, {2, 36}});
    painter.setPen(QPen(dark, 3.4));
    painter.drawLine(QPointF(20, 15), QPointF(20, 26));
    painter.drawLine(QPointF(20, 30), QPointF(20, 33));
}

MiddleLabel::MiddleLabel(const QString &words, QWidget *parent)
    : QLabel(words, parent)
{
    setTextFormat(Qt::PlainText);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    setToolTip(richPlain(words));
}

void MiddleLabel::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setPen(palette().color(QPalette::WindowText));
    painter.setFont(font());
    painter.drawText(rect(), Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(text(), Qt::ElideMiddle, width()));
}

BootScreen::BootScreen(QWidget *parent)
    : QWidget(parent)
{
    parent->installEventFilter(this);
    setFocusPolicy(Qt::StrongFocus);
    hide();
}

void BootScreen::start(const QString &letter, const QString &promise)
{
    letter_ = letter;
    promise_ = promise;
    setAccessibleName(words());
    setGeometry(parentWidget()->rect());
    show();
    raise();
    setFocus();
}

QString BootScreen::words() const
{
    return tr("Starting %1").arg(letter_) + QLatin1Char('\n') + promise_;
}

bool BootScreen::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget() && event->type() == QEvent::Resize)
        setGeometry(parentWidget()->rect());
    return false;
}

void BootScreen::paintEvent(QPaintEvent *)
{
    if (bloodLook()) {
        paintBlood();
        return;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), palette().color(QPalette::AlternateBase));
    const qreal middle = height() / 2.0;
    QFont big = bold(font());
    big.setPixelSize(90);
    painter.setFont(big);
    painter.setPen(palette().color(QPalette::Highlight));
    painter.drawText(QRectF(0, middle - 100, width(), 100), Qt::AlignCenter, letter_);
    QFont title = bold(font(), 1.55);
    title.setWeight(QFont::DemiBold);
    painter.setFont(title);
    painter.setPen(palette().color(QPalette::WindowText));
    painter.drawText(QRectF(0, middle + 8, width(), 30), Qt::AlignCenter, tr("Starting %1").arg(letter_));
    painter.setFont(font());
    painter.drawText(QRectF(20, middle + 46, width() - 40, 44), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, promise_);
}
