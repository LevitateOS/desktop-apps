// "The disk" in the BloodLoss look: the free space in large letters, one bar
// whose parts differ by texture, the leftovers, and every partition of the disk.
#include "../disk.h"

#include "pieces.h"
#include "parts.h"
#include "words.h"

#include "blood/blocks.h"

#include <QHBoxLayout>
#include <QSet>
#include <QVBoxLayout>

using namespace blood;
using diskblood::Part;

namespace {

// Beside each other, or under each other where the window is narrow.
class Sideways : public QWidget {
public:
    Sideways()
        : line(new QBoxLayout(QBoxLayout::LeftToRight, this))
    {
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(18);
    }
    QBoxLayout *line;

protected:
    void resizeEvent(QResizeEvent *) override
    {
        const auto way = width() < 620 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
        if (line->direction() != way)
            line->setDirection(way);
        // The picture beside the words has no place under each other.
        if (QWidget *art = line->itemAt(0)->widget())
            art->setVisible(way == QBoxLayout::LeftToRight);
    }
};

} // namespace

void DiskPage::drawBlood(QVBoxLayout *outer, const QString &said)
{
    const DiskInfo &info = shown_;
    outer->setContentsMargins(32, 12, 20, 14);
    QVBoxLayout *column = scrolled(outer, 12);

    auto *head = new Headline(heading_, info.home.known ? 96 : 60);
    if (info.home.known && nearlyFull(info.home)) {
        QPalette palette = head->palette();
        palette.setColor(QPalette::WindowText, wrong);
        head->setPalette(palette);
    }
    column->addWidget(head);
    auto *under = new QHBoxLayout;
    under->setSpacing(16);
    under->addWidget(sentence(said, 19), 1);
    auto *again = blood::button(tr("Look again"));
    connect(again, &QPushButton::clicked, this, &DiskPage::lookAgain);
    under->addWidget(again, 0, Qt::AlignTop);
    column->addLayout(under);

    // ---- The bars. The kinds the scan tells apart share one bar with the free room only when
    // both count room taken alike and what was read is inside what the disk counts as used.
    const bool read = !info.scanning && info.scannedBytes > 0;
    const bool together = read && info.home.known && !info.apparent && info.home.used >= info.scannedBytes;
    QList<Part> slices;
    QList<diskblood::Key> keys;
    const Texture textures[] = {Texture::Solid, Texture::Half, Texture::Quarter, Texture::Few};
    for (int i = 0; i < info.slices.size() && i < 4; ++i) {
        if (info.slices[i].bytes <= 0)
            continue;
        slices << Part{info.slices[i].bytes, textures[i]};
        keys << diskblood::Key{textures[i], tr("%1, %2").arg(info.slices[i].label, bytesText(info.slices[i].bytes))};
    }
    if (info.home.known) {
        QList<Part> parts = together ? slices : QList<Part>{{info.home.used, Texture::Solid}};
        if (together && info.home.used > info.scannedBytes)
            parts << Part{info.home.used - info.scannedBytes, Texture::Slash};
        QWidget *bar = diskblood::bar(parts, info.home.total, 56);
        bar->setObjectName(QStringLiteral("home-bar"));
        bar->setAccessibleName(tr("%1 used of %2").arg(bytesText(info.home.used), bytesText(info.home.total)));
        column->addWidget(bar);
    }
    column->addWidget(new Name(tr("Whose room it is, in what was read"), 15, grey));
    if (info.scanning) {
        column->addWidget(note(tr("Still reading: %1 so far.").arg(bytesText(info.scanBytes)), 15));
    } else if (info.scannedBytes <= 0) {
        column->addWidget(note(tr("Nothing was read."), 15));
    } else {
        if (!together)
            column->addWidget(diskblood::bar(slices, info.scannedBytes, 28));
        column->addWidget(diskblood::legend(keys));
        if (info.home.known && !info.apparent && info.home.used > info.scannedBytes) {
            if (together)
                column->addWidget(diskblood::legend({{Texture::Slash, tr("outside the folders read")}}));
            column->addWidget(note(tr("The disk counts %1 as used; %2 of that is outside the folders that were read.")
                                       .arg(bytesText(info.home.used), bytesText(info.home.used - info.scannedBytes)),
                                   15));
        }
    }
    if (info.unreadable > 0)
        column->addWidget(note(tr("%1 could not be read; their size is not known.")
                                   .arg(counted(info.unreadable, tr("%1 folder"), tr("%1 folders"))),
                               15));

    // ---- What can be freed.
    auto *held = new Sideways;
    QBoxLayout *freeable = held->line;
    freeable->addWidget(new Dots(QStringLiteral("dish"), 96), 0, Qt::AlignVCenter);
    auto *words = new QVBoxLayout;
    words->setSpacing(3);
    words->addStretch();
    if (info.scanning) {
        words->addWidget(sentence(tr("Looking for leftovers: %1 so far…").arg(bytesText(info.scanBytes))));
        words->addWidget(progressBar());
    } else if (info.found.isEmpty()) {
        words->addWidget(sentence(tr("Nothing that is known to be a leftover was found.")));
    } else {
        const Leftovers left = leftoversOf(info.found);
        auto *title = new Name(tr("Known leftovers") + QStringLiteral(", ") + bytesText(left.bytes), 20);
        title->setWordWrap(true);
        words->addWidget(title);
        words->addWidget(sentence(tr("in %1: %2.").arg(counted(info.found.size(), tr("%1 place"), tr("%1 places")), left.kinds)
                                      + QLatin1Char(' ') + tr("%1 of it is safe to remove.").arg(bytesText(left.safe)),
                                  16));
    }
    words->addStretch();
    freeable->addLayout(words, 1);
    if (!info.scanning && !info.found.isEmpty()) {
        auto *go = blood::button(tr("Look at the list"), Kind::Bone, 48);
        connect(go, &QPushButton::clicked, this, &DiskPage::showMess);
        freeable->addWidget(go, 0, Qt::AlignLeft | Qt::AlignVCenter);
    }
    column->addWidget(held);

    // ---- Every partition of the disk.
    column->addStretch();
    column->addWidget(thinLine());
    column->addWidget(new Name(tr("Every partition of this disk"), 16, grey));
    if (!info.layoutRead) {
        column->addWidget(note(tr("Asking lsblk what is on the disk…")));
        return;
    }
    if (!info.layout.found) {
        column->addWidget(sentence(info.layout.problem, 16));
        if (info.home.known)
            column->addWidget(note(tr("The home folder is on %1. %2 free of %3.")
                                       .arg(info.homeDevice.isEmpty() ? tr("a device lsblk was not asked about") : info.homeDevice,
                                            bytesText(info.home.free), bytesText(info.home.total))));
        return;
    }
    auto *cells = new Cells(250, 196);
    for (const Partition &part : info.layout.parts) {
        const Described what = describePartition(part, info);
        auto *cell = new QWidget;
        auto *inside = new QVBoxLayout(cell);
        inside->setContentsMargins(12, 10, 12, 10);
        inside->setSpacing(5);
        auto *title = new Name(what.title, 16);
        title->setWordWrap(true);
        inside->addWidget(title);
        if (part.used >= 0 && part.size > 0) {
            const bool tight = part.free * 10 < part.total;
            QWidget *bar = diskblood::bar({{part.used, Texture::Solid}}, part.total, 9, tight ? wrong : soft);
            bar->setToolTip(tr("%1 used of %2").arg(bytesText(part.used), bytesText(part.total)));
            inside->addWidget(bar);
            auto *room = value(tr("%1, %2 used, %3 free").arg(bytesText(part.size), bytesText(part.used), bytesText(part.free)), 14,
                               tight ? wrong : soft);
            inside->addWidget(room);
        } else {
            inside->addWidget(note(part.mount.isEmpty() ? tr("not mounted, so not read") : tr("could not be read"), 14));
            inside->addWidget(value(bytesText(part.size), 14));
        }
        inside->addWidget(note(what.note, 13));
        inside->addStretch();
        if (!what.action.isEmpty()) {
            const bool browse = what.action == QLatin1String("browse");
            auto *go = blood::button(browse ? tr("Browse…") : tr("Compare the two roots…"), Kind::Line, 34);
            connect(go, &QPushButton::clicked, this, browse ? &DiskPage::showBrowse : &DiskPage::showSystems);
            inside->addWidget(go, 0, Qt::AlignLeft);
        }
        cells->add(cell);
    }
    column->addWidget(cells);
}
