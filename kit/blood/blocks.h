// What pages of the BloodLoss look are made of. All of it is in the namespace
// `blood`; ../README.md has a line on each and an example.
#pragma once

#include "blood.h"

#include <QAbstractButton>
#include <QFrame>
#include <QIcon>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>

class QBoxLayout;
class QHBoxLayout;
class QPlainTextEdit;
class QTimer;
class QVBoxLayout;

namespace blood {

// ---- Buttons
enum class Kind {
    Line,  // outlined: the usual one
    Main,  // red: the one main button of a page
    Bone,  // filled: another prominent one
    Quiet, // words only
};
inline constexpr char kindProperty[] = "blood-kind", heightProperty[] = "blood-height", joinedProperty[] = "blood-joined";
// 48 high in a page's row of buttons, 44 inside rows.
QPushButton *button(const QString &words, Kind kind = Kind::Line, int height = 44);
void setKind(QPushButton *button, Kind kind, int height = 0);
QIcon lineIcon(const QString &name, const QColor &colour = grey);

// ---- Words. Their text() is what was given; Name draws it through small(). What must be
// read exactly as it is on the disk (a file, a folder) is a value().
// A name, a value, a heading over a group: mono. Ends in an ellipsis when it does not fit.
class Name : public QLabel {
public:
    explicit Name(const QString &words, qreal px = 17, const QColor &colour = bone, QWidget *parent = nullptr);
    QSize minimumSizeHint() const override;
protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
};
// Draws a plain label's words the way Name does; for a label class of the kit's own.
void drawName(QLabel *label);
QLabel *value(const QString &words, qreal px = 16, const QColor &colour = soft); // as it is, wraps, can be selected
QLabel *sentence(const QString &words, qreal px = 17);                           // reading text, wraps
QLabel *note(const QString &words, qreal px = 16);                               // the same in grey

// The one big line of a page, in tall capitals. It takes the width it gets: one
// line, smaller letters when that is what it takes, then more lines. Letters the
// font has not are drawn as tall from another font. `px`: 60 on most pages.
class Headline : public QLabel {
public:
    explicit Headline(const QString &words, int px = 60, QWidget *parent = nullptr);
    void setSize(int px);
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
private:
    struct Fit {
        qreal px;
        QStringList lines;
    };
    Fit fit(int width) const;
    int px_;
};

// ---- The pulse, a QProgressBar: range 0,0 moves (the end is not known), any other range
// is the share done, with a square at its end; `setCalm` makes it a line at rest. Still
// when animations are off, in pictures, and while nobody can see it.
class Pulse : public QProgressBar {
    Q_OBJECT
public:
    explicit Pulse(QWidget *parent = nullptr);
    // At rest: a red beat at each of `beats`, 0 to 1 of the width, and small bone beats, one for
    // each change, that start at `at` and go on to the right (count > 0) or to the left (< 0).
    struct Changes {
        qreal at;
        int count;
    };
    void setCalm(const QList<qreal> &beats = {0.2, 0.5, 0.8}, const QList<Changes> &changes = {});
    QSize sizeHint() const override { return {400, 60}; }
    QSize minimumSizeHint() const override { return {60, 40}; }
protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
private:
    void tick();
    bool seen() const;
    QTimer *timer_;
    bool calm_ = false;
    QList<qreal> beats_;
    QList<Changes> changes_;
    int phase_ = 0;
};

// ---- Lines and rows
QWidget *thinLine();
// A row under a thin line: an icon if any, a name, a line under it, then what `right()` holds.
class Row : public QWidget {
public:
    explicit Row(const QString &name, const QString &under = QString(), const QString &icon = QString(), int height = 60);
    QHBoxLayout *right() const { return right_; } // values and buttons, in order
    QVBoxLayout *words() const { return words_; } // the name and what is under it
    void setMarked(bool on);                      // the row in use
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QHBoxLayout *right_;
    QVBoxLayout *words_;
    bool marked_ = false;
};
// Facts under thin lines: a grey word and what it is.
class Facts : public QWidget {
public:
    explicit Facts(int wordWidth = 150);
    QLabel *add(const QString &word, const QString &value);
    void add(const QString &word, QWidget *value);
private:
    QVBoxLayout *column_;
    int width_;
};
// A box of one-pixel lines around `column()`; `strong`: the brighter line.
class Box : public QFrame {
public:
    explicit Box(bool strong = false);
    QVBoxLayout *column() const { return column_; }
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QVBoxLayout *column_;
    bool strong_;
};
// A command's output in a box with its word above it. Takes the view the page already has.
Box *outputBox(QPlainTextEdit *view, QLabel *title = nullptr);

// ---- Choosing
// One of two or three: a box with a square, a name and a sentence. A QRadioButton, so
// boxes with the same parent exclude each other.
class ChoiceBox : public QRadioButton {
public:
    ChoiceBox(const QString &name, const QString &words, QWidget *parent = nullptr);
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return {160, heightForWidth(260)}; }
protected:
    void paintEvent(QPaintEvent *event) override;
    bool hitButton(const QPoint &at) const override { return rect().contains(at); }
private:
    QString words_;
};
// Buttons side by side of which one is chosen (bone).
class Segments : public QWidget {
    Q_OBJECT
public:
    explicit Segments(const QStringList &names, int chosen = 0, QWidget *parent = nullptr);
    int current() const;
    void setCurrent(int index); // says nothing
signals:
    void chosen(int index); // the person's choice
};

// ---- Pictures
// Pixel art from art/ in a square of `px` (the drawings: 96 and 48 for small art, 120 for doors, 144 for the
// large ones). `dimmed`: something closed or not there.
class Dots : public QWidget {
public:
    explicit Dots(const QString &art, int px, bool dimmed = false, QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QString art_;
    bool dimmed_;
};
// The picture of a program: its art by name or category, the icon of the theme "Blood",
// the recipe's own icon file, or its first letter in dots.
class ProgramPicture : public QWidget {
public:
    ProgramPicture(const QString &name, const QString &category, const QString &iconFile, int px, QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QString name_, category_, file_;
};
// What a program without art gets: its own icon file, else its first letter in dots.
void drawLetter(QPainter *painter, const QRect &in, const QString &iconFile, const QString &letter);
// Large art, drawn smoothly at `height`: "hearts", "hearts-broken-a", "hearts-broken-b",
// "drop-shrug", "drop-plaster" (the drop: failures only).
class Art : public QWidget {
public:
    enum Dim { None, Left, Right };
    Art(const QString &name, int height, Dim dim = None, const QString &says = QString(), QWidget *parent = nullptr);
    void setDim(Dim dim);
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QString name_;
    Dim dim_;
};
// The two hearts between A and what is said of it, and B and what is said of it.
class Roots : public QWidget {
public:
    Roots(const QStringList &a, const QStringList &b, int height = 230, Art::Dim dim = Art::None,
          const QString &art = QStringLiteral("hearts"));
    // Where each heart's middle is across this widget, 0 to 1: the places of a Pulse's beats under it.
    static QList<qreal> beats(int width, int height);
};

// ---- Something went wrong: the drop, the headline, what is true now, facts and buttons.
class Failure : public QWidget {
public:
    explicit Failure(const QString &headline, const QString &words, const QString &drop = QStringLiteral("drop-shrug"));
    QVBoxLayout *column() const { return column_; } // more, before the facts
    Facts *facts();                                 // made when first asked for
    QHBoxLayout *buttons() const { return buttons_; }
    void setNote(const QString &words); // under the buttons
protected:
    void resizeEvent(QResizeEvent *event) override;
private:
    QVBoxLayout *column_;
    QHBoxLayout *buttons_;
    QLabel *note_;
    Facts *facts_ = nullptr;
    Art *drop_;
};

// ---- Cells that share their lines, as many beside each other as fit.
class Cells : public QWidget {
public:
    explicit Cells(int narrowest, int height, QWidget *parent = nullptr);
    void add(QWidget *cell);
    // Lays out the cells that are not hidden; call it after hiding or showing some.
    void arrange();
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override { return {narrowest_ * 3, height_}; }
    QSize minimumSizeHint() const override { return {narrowest_, height_}; }
protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
private:
    QList<QWidget *> shown() const;
    int beside(int width) const;
    int narrowest_, height_;
    QList<QWidget *> cells_;
};

// A group on a page: its name in grey, a thin line, and the column its content goes in.
// `lined`: false for Rows and Facts, which bring their own lines.
QVBoxLayout *section(QBoxLayout *into, const QString &name, bool lined = true);
// A row of buttons, from the left; `after`: grey words beside them.
QHBoxLayout *buttonRow(const QList<QWidget *> &buttons, const QString &after = QString());
// What a page scrolls when it is taller than the window; put it in the page's column.
QVBoxLayout *scrolled(QBoxLayout *into, int spacing = 18);
// A frame of one device-independent pixel (or `width`), sharp.
void frame(QPainter *painter, const QRect &rect, const QColor &colour, int width = 1);

} // namespace blood
