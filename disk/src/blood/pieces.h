// What the pages of this app are made of in the BloodLoss look, beyond the
// blocks of the kit: textures, their legend, the size squares and share bars of
// the lists, and the page shown while something is read.
#pragma once

#include "../textures.h"

#include <QIcon>
#include <QList>
#include <QString>
#include <QWidget>

class QAbstractItemDelegate;
class QBoxLayout;
class QLabel;
class QLayout;
class QPainter;
class QRect;
class QStyledItemDelegate;
class QTreeWidget;
class QVBoxLayout;

namespace diskblood {

// Fills `in` with black and the texture, in whole pixels at every scale.
void paintTexture(QPainter &painter, const QRect &in, Texture texture);
// A small square of it for a row; black on bone when the row is chosen.
QIcon swatchIcon(Texture texture);

struct Part {
    qint64 bytes = 0;
    Texture texture = Texture::Few;
};
// One bar of textured parts in a frame; what they leave of `whole` stays empty.
QWidget *bar(const QList<Part> &parts, qint64 whole, int height, const QColor &ink = QColor());

struct Key {
    Texture texture;
    QString words;
};
// A layout from the left that goes on to the next line when one is full.
QLayout *flow(int apart = 10);

// Swatches with their words, on as many lines as it takes.
QWidget *legend(const QList<Key> &keys);

QLabel *headline(const QString &words, int px = 60);
// Something is being read: the headline, a sentence, the pulse.
void reading(QVBoxLayout *column, const QString &title, const QString &words);

// Browse's share of the folder.
QStyledItemDelegate *shareDelegate(QTreeWidget *list);

// The mess list: two lines to a place and one square to each `unit` bytes.
// What the delegate reads besides the columns' words.
inline constexpr int firstRole = Qt::UserRole + 8, secondRole = Qt::UserRole + 9;
QStyledItemDelegate *squaresDelegate(QTreeWidget *list);
// Sets the unit so that `biggest` fits a column `width` wide, and returns it.
// A column that takes the height the window has, and never asks it for more.
QVBoxLayout *still(QBoxLayout *into, int spacing);
// The height of the whole list, so that it needs no scrolling of its own.
int squaresHeight(const QTreeWidget *list);
qint64 setSquares(QAbstractItemDelegate *delegate, qint64 biggest, int width);

} // namespace diskblood
