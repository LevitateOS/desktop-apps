#include "disk.h"

#include "parts.h"
#include "words.h"

#include "blood/blood.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QVBoxLayout>

#include <sys/statvfs.h>

namespace {

qint64 numberOf(const QJsonValue &value)
{
    // lsblk --bytes writes numbers; older versions wrote them as strings.
    return value.isString() ? value.toString().toLongLong() : value.toInteger();
}

void collect(const QJsonObject &node, DiskLayout &layout, const QString &homeDevice, const QString &homeMount, bool *holdsHome)
{
    for (const QJsonValue &value : node["children"].toArray()) {
        const QJsonObject child = value.toObject();
        Partition part;
        part.path = child["path"].toString(QStringLiteral("/dev/") + child["name"].toString());
        part.type = child["type"].toString();
        part.fstype = child["fstype"].toString();
        part.label = child["label"].toString();
        part.partlabel = child["partlabel"].toString();
        part.parttype = child["parttype"].toString().toLower();
        part.size = numberOf(child["size"]);
        QJsonArray mounts = child["mountpoints"].toArray();
        if (mounts.isEmpty() && child["mountpoint"].isString())
            mounts.append(child["mountpoint"]);
        for (const QJsonValue &mount : mounts)
            if (mount.isString() && !mount.toString().startsWith(QLatin1Char('['))) {
                part.mount = mount.toString();
                break;
            }
        if ((!homeDevice.isEmpty() && part.path == homeDevice) || (!homeMount.isEmpty() && part.mount == homeMount))
            *holdsHome = true;
        layout.parts << part;
        collect(child, layout, homeDevice, homeMount, holdsHome);
    }
}

// A bar of coloured parts on a track, drawn from the palette and the colours given.
class Shares : public QWidget {
public:
    Shares(const QList<Slice> &slices, qint64 whole, int height, QWidget *parent = nullptr)
        : QWidget(parent)
        , slices_(slices)
        , whole_(whole)
    {
        setFixedHeight(height);
        setMinimumWidth(60);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QColor track = palette().color(QPalette::WindowText);
        track.setAlphaF(0.12f);
        painter.setPen(Qt::NoPen);
        painter.setBrush(track);
        painter.drawRoundedRect(rect(), 3, 3);
        if (whole_ <= 0)
            return;
        painter.setClipRect(rect());
        double left = 0;
        for (const Slice &slice : slices_) {
            if (slice.bytes <= 0)
                continue;
            // A part too small to see is still drawn, so nothing is left out of the bar.
            const double width = qMax(2.0, width_() * double(slice.bytes) / double(whole_));
            painter.setBrush(slice.colour);
            painter.drawRoundedRect(QRectF(left, 0, width, height()), 3, 3);
            left += width + 2;
        }
    }

private:
    double width_() const { return width() - 2.0 * qMax<qsizetype>(0, slices_.size() - 1); }
    QList<Slice> slices_;
    qint64 whole_;
};

QPushButton *small(const QString &words, bool primary = false)
{
    auto *button = new QPushButton(words);
    button->setDefault(primary);
    return button;
}

} // namespace

bool nearlyFull(const Space &space)
{
    return space.known && (space.free < (5ll << 30) || space.free * 10 < space.total);
}

Described describePartition(const Partition &part, const DiskInfo &info)
{
    const QString device = part.path;
    if (!device.isEmpty() && device == info.runningDevice)
        return {QObject::tr("Root %1 — booted, locked").arg(info.bootedRoot), QObject::tr("The root you are using now · %1").arg(device),
                QString()};
    if (!device.isEmpty() && device == info.otherDevice) {
        QString note = device;
        if (info.compared && device == info.otherDeviceCompared)
            note += QObject::tr(" · its files took %1 when compared on %2")
                        .arg(bytesText(info.otherFilesBytes), QLocale().toString(info.comparedWhen.date(), QLocale::ShortFormat));
        return {QObject::tr("Root %1 — other, unlocked").arg(info.otherRoot), note, QStringLiteral("compare")};
    }
    const bool homeHere = (!info.homeDevice.isEmpty() && device == info.homeDevice) || (!info.homeMount.isEmpty() && part.mount == info.homeMount);
    if (homeHere)
        return {QObject::tr("Your files and what programs keep"),
                QObject::tr("Your home folder is here · mounted at %1 · %2").arg(part.mount.isEmpty() ? QObject::tr("?") : part.mount, device),
                QStringLiteral("browse")};
    if (part.fstype == QLatin1String("swap"))
        return {QObject::tr("Swap space"), QObject::tr("Used as swap, not for files · %1").arg(device), QString()};
    if (part.parttype == QLatin1String("c12a7328-f81f-11d2-ba4b-00a0c93ec93b") || part.mount.endsWith(QLatin1String("/boot/efi")))
        return {QObject::tr("Start-up files"), QObject::tr("The EFI system partition · %1").arg(device), QString()};
    if (part.mount == QLatin1String("/boot"))
        return {QObject::tr("Start-up files"), QObject::tr("Mounted at /boot · %1").arg(device), QString()};
    if (part.mount == QLatin1String("/"))
        return {QObject::tr("The running system"), QObject::tr("Mounted at / · %1").arg(device), QString()};
    // What cannot be named is said by what it carries, not guessed.
    const QString name = !part.label.isEmpty() ? part.label : part.partlabel;
    QStringList facts;
    if (!part.fstype.isEmpty())
        facts << QObject::tr("%1 filesystem").arg(part.fstype);
    facts << (part.mount.isEmpty() ? QObject::tr("not mounted") : QObject::tr("mounted at %1").arg(part.mount));
    if (name.isEmpty() && part.fstype.isEmpty())
        facts << QObject::tr("nothing on it that lsblk can read");
    facts << device;
    return {name.isEmpty() ? QObject::tr("A partition without a name") : QObject::tr("Partition “%1”").arg(name),
            facts.join(QObject::tr(" · ")), QString()};
}

Leftovers leftoversOf(const QList<Finding> &found)
{
    Leftovers left;
    QStringList kinds;
    QSet<int> seen;
    for (const Finding &finding : found) {
        left.bytes += finding.bytes;
        if (rulingOf(finding) == Ruling::Safe)
            left.safe += finding.bytes;
        if (!seen.contains(finding.kind)) {
            seen << finding.kind;
            // Lower case, except Recipe's name.
            kinds << messKinds().at(finding.kind).title.toLower().replace(QStringLiteral("recipe"), QStringLiteral("Recipe"));
        }
    }
    left.kinds = kinds.size() > 1 ? kinds.mid(0, kinds.size() - 1).join(QObject::tr(", ")) + QObject::tr(" and ") + kinds.last()
                                  : kinds.value(0);
    return left;
}

Space spaceAt(const QString &path)
{
    Space space;
    struct statvfs st;
    if (::statvfs(path.toLocal8Bit().constData(), &st) != 0) {
        space.problem = QObject::tr("%1 could not be measured").arg(path);
        return space;
    }
    space.known = true;
    space.total = qint64(st.f_blocks) * qint64(st.f_frsize);
    space.free = qint64(st.f_bavail) * qint64(st.f_frsize);
    space.used = qint64(st.f_blocks - st.f_bfree) * qint64(st.f_frsize);
    return space;
}

DiskLayout layoutFromLsblk(const QJsonObject &answer, const QString &homeDevice, const QString &homeMount)
{
    DiskLayout best;
    for (const QJsonValue &value : answer["blockdevices"].toArray()) {
        const QJsonObject disk = value.toObject();
        if (disk["type"].toString() != QLatin1String("disk"))
            continue;
        DiskLayout layout;
        bool holdsHome = false;
        collect(disk, layout, homeDevice, homeMount, &holdsHome);
        if ((!homeDevice.isEmpty() && disk["path"].toString() == homeDevice) || (!homeMount.isEmpty() && !disk["mountpoints"].toArray().isEmpty()
                                                                                   && disk["mountpoints"].toArray().contains(homeMount)))
            holdsHome = true;
        if (!holdsHome)
            continue;
        layout.found = true;
        layout.disk = disk["path"].toString(QStringLiteral("/dev/") + disk["name"].toString());
        layout.size = numberOf(disk["size"]);
        best = layout;
        break;
    }
    if (!best.found) {
        best.problem = QObject::tr("lsblk does not list the disk the home folder is on (%1).")
                           .arg(homeDevice.isEmpty() ? homeMount : homeDevice);
        return best;
    }
    for (Partition &part : best.parts) {
        if (part.mount.isEmpty())
            continue;
        const Space space = spaceAt(part.mount);
        if (space.known) {
            part.total = space.total;
            part.used = space.used;
            part.free = space.free;
        }
    }
    return best;
}

QList<Slice> composition(Node *tree, const QList<Finding> &found, const QString &home)
{
    qint64 files = 0, programs = 0, others = 0, leftovers = 0;
    // The top-level piece of a root a finding lies in: hidden ones are what programs keep.
    auto top = [&](Node *node) -> Node * {
        while (node->parent && node->parent->parent && node->parent->parent->parent)
            node = node->parent;
        return node;
    };
    for (const auto &root : tree->children) {
        if (root->name == home) {
            for (const auto &child : root->children)
                (child->name.startsWith(QLatin1Char('.')) ? programs : files) += child->bytes;
        } else {
            others += root->bytes;
        }
    }
    for (const Finding &finding : found) {
        leftovers += finding.bytes;
        Node *root = finding.node;
        while (root->parent && root->parent->parent)
            root = root->parent;
        if (root->name != home) {
            others -= finding.bytes;
        } else {
            const Node *piece = top(finding.node);
            (piece->name.startsWith(QLatin1Char('.')) ? programs : files) -= finding.bytes;
        }
    }
    return {{QObject::tr("Your files"), qMax<qint64>(0, files), QColor(0x4f, 0x93, 0xd6)},
            {QObject::tr("What programs keep (hidden folders of the home folder)"), qMax<qint64>(0, programs), QColor(0x9a, 0x8f, 0x86)},
            {QObject::tr("Known leftovers"), leftovers, QColor(0xe0, 0xa0, 0x3a)},
            {QObject::tr("Other folders read"), qMax<qint64>(0, others), QColor(0x5c, 0xb3, 0x7a)}};
}

void DiskPage::show(const DiskInfo &info)
{
    shown_ = info;
    // ---- The heading: true of what statvfs says, never of the list.
    QString sentence;
    Mood mood = Mood::Plain;
    if (!info.home.known) {
        heading_ = tr("The place for your files could not be measured");
        sentence = info.home.problem;
    } else {
        heading_ = tr("%1 free").arg(bytesText(info.home.free));
        mood = nearlyFull(info.home) ? Mood::Warn : Mood::Plain;
        sentence = (nearlyFull(info.home) ? tr("Nearly full.") : tr("There is room.")) + QLatin1Char(' ')
                   + tr("%1 of the %2 for your files is used.").arg(bytesText(info.home.used), bytesText(info.home.total));
        // What the filesystem keeps for the administrator is neither free nor used; say so
        // where it shows (1% or more), or the figures do not add up.
        const qint64 held = info.home.total - info.home.used - info.home.free;
        if (info.home.used >= 0 && info.home.free >= 0 && held > 0 && held >= info.home.total / 100)
            sentence += QLatin1Char(' ') + tr("%1 is held back for the system.").arg(bytesText(held));
    }
    if (bloodLook()) {
        drawBlood(fresh(), sentence);
        return;
    }
    // The page can be taller than the window (many partitions, many rows), so it scrolls.
    QVBoxLayout *outer = fresh();
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget;
    scroll->setWidget(content);
    outer->addWidget(scroll);
    auto *column = new QVBoxLayout(content);
    column->setContentsMargins(28, 20, 28, 16);
    column->setSpacing(12);

    auto *header = new QHBoxLayout;
    auto *top = new QVBoxLayout;
    top->setSpacing(1);
    QLabel *head = heading(heading_);
    if (info.home.known) {
        QFont font = head->font();
        font.setPointSizeF(font.pointSizeF() * 1.75);
        head->setFont(font);
    }
    if (mood != Mood::Plain) {
        QPalette palette = head->palette();
        palette.setColor(QPalette::WindowText, moodColour(palette, mood));
        head->setPalette(palette);
    }
    top->addWidget(head);
    top->addWidget(dim(text(sentence, true)));
    header->addLayout(top, 1);
    auto *again = small(tr("Look again"));
    connect(again, &QPushButton::clicked, this, &DiskPage::lookAgain);
    header->addWidget(again, 0, Qt::AlignBottom);
    column->addLayout(header);
    if (info.home.known) {
        const QColor colour = mood == Mood::Plain ? palette().color(QPalette::Active, QPalette::Highlight) : moodColour(palette(), mood);
        auto *bar = new Shares({{QString(), info.home.used, colour}}, info.home.total, 16);
        bar->setObjectName(QStringLiteral("home-bar"));
        bar->setAccessibleName(tr("%1 used of %2").arg(bytesText(info.home.used), bytesText(info.home.total)));
        column->addWidget(bar);
    }

    // ---- What can be freed.
    auto *freeable = new Card(nearlyFull(info.home) ? Card::Open : Card::Plain);
    QVBoxLayout *rows = freeable->column();
    rows->setContentsMargins(14, 6, 14, 6);
    rows->setSpacing(0);
    auto addRow = [&](qint64 bytes, const QString &name, const QString &words, QPushButton *button) {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 7, 0, 7);
        row->setSpacing(12);
        QLabel *size = strong(bytesText(bytes));
        size->setMinimumWidth(78);
        row->addWidget(size);
        auto *what = text(QStringLiteral("<b>%1</b> <span style=\"color:%3\">%2</span>")
                              .arg(name.toHtmlEscaped(), words.toHtmlEscaped(), palette().color(QPalette::PlaceholderText).name()),
                          true);
        what->setTextFormat(Qt::RichText);
        row->addWidget(what, 1);
        row->addWidget(button);
        if (rows->count())
            rows->addWidget(rule());
        rows->addLayout(row);
    };
    int rowsShown = 0;
    if (!info.scanning && !info.found.isEmpty()) {
        auto *go = small(tr("Look at the list"), true);
        connect(go, &QPushButton::clicked, this, &DiskPage::showMess);
        const Leftovers left = leftoversOf(info.found);
        addRow(left.bytes, tr("Known leftovers"),
               tr("in %1: %2.").arg(counted(info.found.size(), tr("%1 place"), tr("%1 places")), left.kinds) + QLatin1Char(' ')
                   + tr("%1 of it is safe to remove.").arg(bytesText(left.safe)),
               go);
        ++rowsShown;
    }
    if (info.scanning) {
        rows->addWidget(dim(text(tr("Looking for leftovers: %1 so far…").arg(bytesText(info.scanBytes)))));
    } else if (!rowsShown) {
        rows->addWidget(dim(text(tr("Nothing that is known to be a leftover was found."))));
    }
    column->addWidget(freeable);

    // ---- Every partition of the disk.
    column->addWidget(strong(tr("Every partition of this disk")));
    if (!info.layoutRead) {
        column->addWidget(dim(text(tr("Asking lsblk what is on the disk…"))));
    } else if (!info.layout.found) {
        column->addWidget(dim(text(info.layout.problem, true)));
        if (info.home.known)
            column->addWidget(dim(text(tr("The home folder is on %1. %2 free of %3.")
                                           .arg(info.homeDevice.isEmpty() ? tr("a device lsblk was not asked about") : info.homeDevice,
                                                bytesText(info.home.free), bytesText(info.home.total)),
                                       true)));
    } else {
        auto *table = new Panel;
        auto *tableBody = new QWidget;
        table->column()->setContentsMargins(0, 0, 0, 0);
        table->column()->addWidget(tableBody);
        auto *grid = new QGridLayout(tableBody);
        grid->setContentsMargins(14, 6, 14, 6);
        grid->setHorizontalSpacing(14);
        grid->setVerticalSpacing(0);
        grid->setColumnStretch(0, 1);
        grid->setColumnMinimumWidth(1, 70);
        grid->setColumnMinimumWidth(2, 190);
        grid->setColumnMinimumWidth(3, 80);
        const QStringList titles{tr("What it holds"), tr("Size"), tr("Used"), tr("Free")};
        for (int c = 0; c < titles.size(); ++c)
            grid->addWidget(dim(text(titles[c])), 0, c);
        int row = 1;
        const QString hint = palette().color(QPalette::PlaceholderText).name();
        for (const Partition &part : info.layout.parts) {
            const Described what = describePartition(part, info);
            grid->addWidget(rule(), row++, 0, 1, 5);
            auto *label = new QLabel(QStringLiteral("<b>%1</b><br><span style=\"color:%3\">%2</span>")
                                         .arg(what.title.toHtmlEscaped(), what.note.toHtmlEscaped(), hint));
            label->setTextFormat(Qt::RichText);
            label->setWordWrap(true);
            label->setMinimumHeight(40);
            grid->addWidget(label, row, 0);
            grid->addWidget(dim(text(bytesText(part.size))), row, 1);
            if (part.used >= 0 && part.size > 0) {
                const bool tight = part.free * 10 < part.total;
                // Active: KDE dims the Inactive highlight to the track's shade.
                QColor colour = palette().color(QPalette::Active, QPalette::Highlight);
                if (tight)
                    colour = moodColour(palette(), Mood::Bad);
                auto *bar = new Shares({{QString(), part.used, colour}}, part.total, 8);
                bar->setToolTip(tr("%1 used of %2").arg(bytesText(part.used), bytesText(part.total)));
                grid->addWidget(bar, row, 2, Qt::AlignVCenter);
                QLabel *free = text(bytesText(part.free));
                if (tight) {
                    QPalette palette = free->palette();
                    palette.setColor(QPalette::WindowText, moodColour(palette, Mood::Bad));
                    free->setPalette(palette);
                }
                grid->addWidget(free, row, 3);
            } else {
                grid->addWidget(dim(text(part.mount.isEmpty() ? tr("not mounted, so not read") : tr("could not be read"))), row, 2, 1, 2);
            }
            if (what.action == QLatin1String("browse")) {
                auto *go = small(tr("Browse…"));
                connect(go, &QPushButton::clicked, this, &DiskPage::showBrowse);
                grid->addWidget(go, row, 4, Qt::AlignRight);
            } else if (what.action == QLatin1String("compare")) {
                auto *go = small(tr("Compare the two roots…"));
                connect(go, &QPushButton::clicked, this, &DiskPage::showSystems);
                grid->addWidget(go, row, 4, Qt::AlignRight);
            }
            ++row;
        }
        column->addWidget(table);
    }

    // ---- Whose room it is, from the scan.
    auto *whose = new QHBoxLayout;
    whose->addWidget(strong(tr("Whose room it is, in what was read")));
    whose->addStretch();
    if (info.unreadable > 0) {
        QLabel *unread = dim(text(tr("%1 could not be read; their size is not known.")
                                      .arg(counted(info.unreadable, tr("%1 folder"), tr("%1 folders")))));
        whose->addWidget(unread);
    }
    column->addLayout(whose);
    if (info.scanning) {
        column->addWidget(dim(text(tr("Still reading: %1 so far.").arg(bytesText(info.scanBytes)))));
    } else if (info.scannedBytes <= 0) {
        column->addWidget(dim(text(tr("Nothing was read."))));
    } else {
        column->addWidget(new Shares(info.slices, info.scannedBytes, 16));
        // One label that wraps: a long legend never widens the page.
        QStringList entries;
        for (const Slice &slice : info.slices)
            if (slice.bytes > 0)
                entries << QStringLiteral("<span style=\"color:%1\">&#9632;</span> %2")
                               .arg(slice.colour.name(), tr("%1, %2").arg(slice.label, bytesText(slice.bytes)).toHtmlEscaped());
        auto *legend = text(entries.join(QStringLiteral(" &nbsp;&nbsp; ")), true);
        legend->setTextFormat(Qt::RichText);
        column->addWidget(legend);
        // The disk's own count of used room covers more than the folders read; say so only
        // where lengths and room taken are counted alike.
        if (info.home.known && !info.apparent) {
            const qint64 used = info.home.used;
            if (used > info.scannedBytes)
                column->addWidget(dim(text(tr("The disk counts %1 as used; %2 of that is outside the folders that were read.")
                                               .arg(bytesText(used), bytesText(used - info.scannedBytes)),
                                           true)));
        }
    }
    column->addStretch();
}
