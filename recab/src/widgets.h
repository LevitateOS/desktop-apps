// What only Recab draws: the two bands A and B, the moving and the filling bar,
// the mark in front of a change, and the screen while the computer restarts.
#pragma once

#include "states.h"

#include <QLabel>
#include <QProgressBar>
#include <QWidget>

// What the bands say: the word beside the lock, what stands under the letter (`note`), and
// at the right end the number of dots or what a copy gives it (`side`). `lanes[0]` is A (on top), `lanes[1]` is B.
struct LaneModel {
    QString letter, word, note, side;
    bool booted = false;
    Heart heart = Heart::Lit;
    int full = 0, ring = 0; // the dots: changes in the booted root, in the other
};

struct BandsModel {
    LaneModel lanes[2];
    bool apart = false; // the roots differ: the bands part
};

// The two bands. They touch where the roots are one, and part when they differ.
class Bands : public QWidget {
public:
    explicit Bands(QWidget *parent = nullptr);
    void setModel(const BandsModel &model);
    QString words() const; // for a check

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    BandsModel model_;
};

// The colour of the booted band, and of a thing that is chosen.
QColor bandColour(const QPalette &palette);
QColor chosenColour(const QPalette &palette);

// A short bar that moves while something is being looked for.
class Spinner : public QWidget {
public:
    explicit Spinner(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int step_ = 0;
};

// The copy's bar: filled as far as recab says, moving while it says nothing.
class CopyBar : public QProgressBar {
    Q_OBJECT
public:
    explicit CopyBar(QWidget *parent = nullptr);
    void setPercent(int percent); // below 0: not known

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int step_ = 0;
};

// The mark in front of a change: its first letter, or a sheet of paper for a
// change made by hand.
class Mark : public QWidget {
public:
    Mark(const QString &letter, bool byHand, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString letter_;
    bool byHand_;
};

// The large warning triangle of the dialog.
class Triangle : public QWidget {
public:
    explicit Triangle(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
};

// One line that gives way in the middle (a long path); the whole text is its tooltip.
class MiddleLabel : public QLabel {
public:
    explicit MiddleLabel(const QString &words, QWidget *parent = nullptr);
    QSize minimumSizeHint() const override { return {0, QLabel::minimumSizeHint().height()}; }

protected:
    void paintEvent(QPaintEvent *event) override;
};

// The whole window while the computer restarts into the other root.
class BootScreen : public QWidget {
public:
    explicit BootScreen(QWidget *parent);
    void start(const QString &letter, const QString &promise);
    QString words() const;

protected:
    void paintBlood(); // blood/pages.cpp
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QString letter_, promise_;
};
