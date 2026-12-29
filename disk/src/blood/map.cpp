// The map in the BloodLoss look: textures for the kinds, names on black (or on
// bone). The blocks are drawn once into a picture and kept until the layout, the
// size or the scale changes; only the chosen place is drawn over it each time.
#include "../map.h"

#include "pieces.h"
#include "words.h"

#include "blood/blocks.h"

#include <QPainter>

#include <cmath>

using namespace blood;

namespace {

QRect whole(const QRectF &r)
{
    const int left = int(std::lround(r.left())), top = int(std::lround(r.top()));
    return QRect(left, top, int(std::lround(r.right())) - left, int(std::lround(r.bottom())) - top);
}

// A name, and a size under it when there is room, on a patch of the ground.
void label(QPainter &painter, const QRect &block, const QString &name, const QString &size, bool onBone)
{
    const QFontMetrics metrics(painter.font());
    const int high = metrics.height();
    const QRect room = block.adjusted(5, 4, -5, -4);
    if (room.width() < 30 || room.height() < high)
        return;
    const QString first = metrics.elidedText(name, Qt::ElideMiddle, room.width() - 8);
    const bool both = !size.isEmpty() && room.height() >= 2 * high && room.width() - 8 >= metrics.horizontalAdvance(size);
    const int wide = qMax(metrics.horizontalAdvance(first), both ? metrics.horizontalAdvance(size) : 0) + 8;
    const QRect patch(room.left(), room.top(), wide, (both ? 2 : 1) * high + 2);
    painter.fillRect(patch, onBone ? bone : black);
    painter.setPen(onBone ? black : bone);
    painter.drawText(patch.adjusted(4, 1, -4, -1), Qt::AlignLeft | Qt::AlignTop, both ? first + QLatin1Char('\n') + size : first);
}

} // namespace

void DiskMap::paintBlood()
{
    const qreal ratio = devicePixelRatioF();
    if (cache_.isNull() || cache_.size() != size() * ratio) {
        cache_ = QPixmap(size() * ratio);
        cache_.setDevicePixelRatio(ratio);
        cache_.fill(black);
        QPainter painter(&cache_);
        painter.setFont(mono(14));
        for (const Tile &tile : tiles_) {
            const QRect block = whole(tile.rect).adjusted(0, 0, -1, -1);
            if (block.width() < 2 || block.height() < 2) {
                painter.fillRect(block, line);
                continue;
            }
            const Texture texture = textureOf(tile.node);
            diskblood::paintTexture(painter, block, texture);
            frame(&painter, block, line);
            const bool mess = loud(tile.node);
            if (block.width() > 70 && block.height() > (mess ? 26 : 44))
                label(painter, block, tile.node->name, bytesText(sizeOf(tile.node)), texture == Texture::Solid);
            decorate(painter, tile.node, block);
        }
        for (const Tile &title : titles_) {
            const QRect room = whole(title.rect).adjusted(0, 0, -1, -1);
            painter.fillRect(room, black);
            const QFontMetrics metrics(painter.font());
            const QString size = bytesText(sizeOf(title.node));
            // A size is written whole or not at all.
            const bool fits = room.width() - 8 >= metrics.horizontalAdvance(size);
            const int sizeWidth = fits ? metrics.horizontalAdvance(size) + 10 : 0;
            QString name = title.node->name;
            if (title.depth == 1 && !name.section(QLatin1Char('/'), -1).isEmpty())
                name = name.section(QLatin1Char('/'), -1);
            painter.setPen(bone);
            painter.drawText(room.adjusted(4, 0, -4, 0), Qt::AlignLeft | Qt::AlignVCenter,
                             metrics.elidedText(name, Qt::ElideMiddle, room.width() - 8 - sizeWidth));
            painter.setPen(grey);
            if (fits)
                painter.drawText(room.adjusted(4, 0, -4, 0), Qt::AlignRight | Qt::AlignVCenter, size);
        }
    }
    QPainter painter(this);
    painter.drawPixmap(0, 0, cache_);
    if (selected_ && where_.contains(selected_)) {
        const QRect at = whole(where_.value(selected_)).adjusted(0, 0, -1, -1);
        // A block drawn as one is filled; a folder of blocks is framed.
        bool one = false;
        for (const Tile &tile : tiles_)
            one = one || tile.node == selected_;
        if (one) {
            painter.fillRect(at, bone);
            painter.setFont(mono(14));
            label(painter, at, selected_->name, bytesText(sizeOf(selected_)), true);
        } else {
            frame(&painter, at, bone, 3);
            frame(&painter, at.adjusted(3, 3, -3, -3), black, 2);
        }
    }
}
