// What the pages of this app lay out in the BLOODLOSS look, beside the building blocks of
// ../../../kit/blood: used only behind `if (bloodLook())`.
#pragma once

#include <QLayout>
#include <QWidget>

class QBoxLayout;
class QPlainTextEdit;
class QPushButton;
class QVBoxLayout;

namespace blood {

class Facts;

// Widgets from the left, on as many lines as the width asks for.
class Flow : public QLayout {
public:
    explicit Flow(int gap = 12);
    ~Flow() override;
    void addItem(QLayoutItem *item) override { items_ << item; }
    int count() const override { return int(items_.size()); }
    QLayoutItem *itemAt(int index) const override { return items_.value(index); }
    QLayoutItem *takeAt(int index) override;
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return place(QRect(0, 0, width, 0), false); }
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override;
    void setGeometry(const QRect &rect) override;

private:
    int place(const QRect &in, bool move) const;
    QList<QLayoutItem *> items_;
    int gap_;
};

// Two columns side by side, under each other where the page is narrow.
class Columns : public QWidget {
public:
    explicit Columns(int narrowest = 680);
    QVBoxLayout *left() const { return left_; }
    QVBoxLayout *right() const { return right_; }
    void alone(); // nothing in the right one: the left takes the width

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    QBoxLayout *row_;
    QWidget *second_ = nullptr;
    QVBoxLayout *left_ = nullptr, *right_ = nullptr;
    int narrowest_;
};

// `buttons` of `row` side by side, under one another once the row is narrower than `narrowest`.
void stackWhenNarrow(QWidget *row, QBoxLayout *buttons, int narrowest = 640);

// The picture of a program without the empty dots left and right of it, for beside a headline.
QWidget *snugPicture(const QString &name, const QString &category, int px);

// A line of Storage: a name with its size and button on the first line, and under them what it is.
// `part`: one program's share of the line above it.
QWidget *storedRow(const QString &name, const QString &words, const QString &size, QPushButton *button, bool part = false);
// Something done, and under it when.
QWidget *doneRow(const QString &what, const QString &when);

// Something went wrong: the drop at the left of the headline, at the top of the page; then what is
// true now, the facts as rows, and `last` for what is long. The buttons go in a `foot`.
class Broken : public QWidget {
public:
    Broken(const QString &headline, const QString &words, const QString &drop = QStringLiteral("drop-shrug"));
    QVBoxLayout *column() const { return column_; }
    void addFact(const QString &word, const QString &value);
    void addLast(const QString &words); // grey, under everything, can be selected

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    QVBoxLayout *column_;
    QWidget *drop_;
    Facts *facts_ = nullptr;
};

// The buttons of a page under what scrolls, always in sight. `after`: grey words under them.
void foot(QBoxLayout *page, const QList<QPushButton *> &buttons, const QString &after = QString());

// One red button on a page: every Main button in `inside` after the first is an outlined one.
void oneMain(QWidget *inside);

} // namespace blood
