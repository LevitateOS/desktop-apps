// What the pages of the BloodLoss look of this app share.
#pragma once

#include "blood/blocks.h"

#include <QScrollArea>
#include <QStringList>
#include <QWidget>

class QHBoxLayout;
class QLabel;

namespace recabblood {

// A path may break after any of its slashes.
QString breakable(QString words);

// The two hearts, A at the left and B at the right, what is said of each beside its heart, and
// the pulse under them: a red beat under each heart and a bone beat for each change.
struct Side {
    QStringList lines; // under the letter
    QString icon;      // "lock" or "open", beside the letter; empty: none
    int changes = 0;
};

class Hearts : public QWidget {
public:
    // `dim`: the heart of one that is older or being written; `pulse`: false for none.
    Hearts(const Side &a, const Side &b, blood::Art::Dim dim = blood::Art::None, bool pulse = true);
    void setArtHeight(int height);
    // In a short window: smaller letters and a lower pulse.
    void setCompact(bool on);
    // Lays out the two sides for this width: as wide as their longest line where there is room.
    void fit(int width);
protected:
    void resizeEvent(QResizeEvent *event) override;
    bool event(QEvent *event) override;
private:
    void beats();
    QWidget *a_;
    blood::Art *art_;
    QWidget *b_;
    QList<QLabel *> letters_;
    blood::Pulse *pulse_ = nullptr;
    int changesA_, changesB_;
    int longest_ = 0; // the width of the longest line of either side
};

// Widgets in a row that goes on in the next line when the room ends. With `column` above 0,
// each takes an equal share of the width, and as many stand beside each other as are at
// least that wide.
class Flow : public QWidget {
public:
    explicit Flow(int column = 0, int gap = 12);
    void add(QWidget *widget);
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
protected:
    void resizeEvent(QResizeEvent *event) override;
    bool event(QEvent *event) override;
private:
    int place(int width, bool move) const;
    QList<QWidget *> widgets_;
    int column_, gap_;
};

// A scrolled column in which the hearts, if any, take the height the rest leaves them.
class Stage : public QScrollArea {
public:
    Stage();
    QVBoxLayout *column() const { return column_; }
    void setHearts(Hearts *hearts); // add it to column() where it belongs
protected:
    void resizeEvent(QResizeEvent *event) override;
private:
    QVBoxLayout *column_;
    Hearts *hearts_ = nullptr;
};

} // namespace recabblood
