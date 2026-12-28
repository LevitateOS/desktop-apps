#include "storage.h"

#include "blood/blocks.h"
#include "blood/views.h"
#include "parts.h"
#include "words.h"

#include <QDateTime>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>

namespace {

QString whenWords(qint64 seconds)
{
    const QDateTime when = QDateTime::fromSecsSinceEpoch(seconds);
    const QString time = QLocale().toString(when.time(), QLocale::ShortFormat);
    if (when.date() == QDate::currentDate())
        return QObject::tr("today at %1").arg(time);
    return QObject::tr("%1 at %2").arg(QLocale().toString(when.date(), QLocale::ShortFormat), time);
}

// Where a change for everyone went: "in root B" on an A/B computer, "in /path" for a root that is a
// folder; the running root of one-root computer ("/") is where everything goes and is not said.
QString rootWords(const QString &root)
{
    if (root.isEmpty() || root == QLatin1String("/"))
        return {};
    return root.contains(QLatin1Char('/')) ? QObject::tr("in %1").arg(root) : QObject::tr("in root %1").arg(root);
}

QString placeWords(Place place)
{
    return place == Place::Me ? QObject::tr("for me") : QObject::tr("for everyone");
}

} // namespace

QString historySentence(const Catalog &catalog, const HistoryEntry &entry, Place place)
{
    const QString what = entry.what;
    const QString name = catalog.shownName(entry.package, place);
    if (what == QLatin1String("install")) {
        QString words = QObject::tr("Installed %1 %2").arg(name, entry.to);
        // `from` is set when it was installed over an installed version.
        if (!entry.from.isEmpty() && entry.from != entry.to)
            words = QObject::tr("Installed %1 %2, over %3").arg(name, entry.to, entry.from);
        return entry.source.isEmpty() ? words : QObject::tr("%1, from %2").arg(words, entry.source);
    }
    if (what == QLatin1String("update")) {
        const QString words = entry.from.isEmpty() || entry.from == entry.to
                                  ? QObject::tr("Updated %1 to %2").arg(name, entry.to)
                                  : QObject::tr("Updated %1 from %2 to %3").arg(name, entry.from, entry.to);
        return entry.source.isEmpty() ? words : QObject::tr("%1, from %2").arg(words, entry.source);
    }
    if (what == QLatin1String("remove"))
        return QObject::tr("Removed %1 %2").arg(name, entry.from);
    // A kind of change this window does not know: say it as `recipe` did.
    return entry.package.isEmpty() ? entry.what : QObject::tr("%1 %2").arg(entry.what, entry.package);
}

void StoragePage::show(const Catalog &catalog, const Places &places)
{
    QVBoxLayout *column = fresh();
    lines_.clear();

    // The places a store stands behind, in the order the window names them.
    QList<Place> stores;
    for (Place place : {Place::Me, Place::Computer})
        if (catalog.stores[int(place)].has)
            stores << place;

    Q_UNUSED(places);
    qint64 total = 0;
    for (Place place : stores) {
        const StorageInfo &info = catalog.stores[int(place)].storage;
        qint64 summed = 0;
        for (const StorageKind &kind : info.kinds)
            summed += kind.bytes;
        total += info.totalBytes ? info.totalBytes : summed;
    }

    auto *header = new QHBoxLayout;
    auto *top = new QVBoxLayout;
    top->setSpacing(bloodLook() ? 8 : 1);
    if (stores.isEmpty()) {
        top->addWidget(heading(tr("Recipe could not say what it keeps")));
        top->addWidget(dim(text(tr("`recipe storage` gave no answer for any place."), true)));
    } else {
        top->addWidget(heading(tr("Recipe holds %1 on this computer").arg(bytesText(total))));
        top->addWidget(dim(text(tr("One line for each kind of what it keeps, with a way to remove it."), true)));
    }
    header->addLayout(top, 1);
    column->addLayout(header);

    auto *inner = new QWidget;
    auto *body = new QVBoxLayout(inner);
    body->setContentsMargins(0, 0, 2, 0);
    body->setSpacing(14);

    // One panel for each store: a line for each kind `recipe storage` names.
    auto addStore = [&](Place place) {
        const StorageInfo &info = catalog.stores[int(place)].storage;
        auto *panel = new Panel;
        if (bloodLook()) {
            // Lines alone, without a box around them.
            panel->setFrameShape(QFrame::NoFrame);
            panel->setBackgroundRole(QPalette::Window); // so that grey words are grey
            panel->column()->setContentsMargins(0, 4, 0, 0);
        }
        auto *head = new QHBoxLayout;
        QString title = catalog.twoPlaces ? placeTitle(place) : tr("What Recipe keeps");
        QLabel *titled = strong(title);
        titled->setWordWrap(bloodLook()); // a narrow window: a second line, not half the words
        head->addWidget(titled);
        head->addStretch();
        qint64 notInstalled = 0;
        for (const char *kind : {"downloaded", "built", "kept", "unfinished"})
            notInstalled += info.bytesOf(QLatin1String(kind));
        auto *all = new QPushButton(tr("Clean up everything not installed"));
        all->setToolTip(tr("Deletes every program's downloads and build material. Installed programs stay."));
        all->setEnabled(notInstalled > 0);
        connect(all, &QPushButton::clicked, this, [this, place] { emit cleanupAll(place); });
        head->addWidget(all);
        if (bloodLook()) {
            // Beside each other where there is room, over a line for each kind.
            auto *over = new QWidget;
            head->setContentsMargins(0, 0, 0, 10);
            head->setStretch(1, 0);
            head->setStretch(0, 1);
            all->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
            over->setLayout(head);
            blood::stackWhenNarrow(over, head, 560);
            panel->column()->addWidget(over);
            panel->column()->setSpacing(0);
        } else {
            panel->column()->addLayout(head);
        }

        auto *grid = new QGridLayout;
        grid->setHorizontalSpacing(14);
        grid->setVerticalSpacing(6);
        grid->setColumnStretch(0, 1);
        panel->column()->addLayout(grid);
        int row = 0;
        for (const StorageKind &kind : info.kinds) {
            QString name, words;
            std::optional<Cleanup> programs; // removes one program's part of this kind
            if (kind.kind == QLatin1String("installed")) {
                name = tr("Installed programs");
                words = tr("The files of what is installed. A program is removed from Installed.");
            } else if (kind.kind == QLatin1String("downloaded")) {
                name = tr("Downloaded");
                words = tr("Downloads of programs that are not installed.");
                programs = Cleanup::Downloads;
            } else if (kind.kind == QLatin1String("built")) {
                name = tr("Built");
                words = tr("Build material and results of programs that are not installed.");
                programs = Cleanup::Build;
            } else if (kind.kind == QLatin1String("kept")) {
                name = tr("Kept by choice");
                words = tr("Downloads and build material of installed programs that have the keep option.");
                programs = Cleanup::Everything;
            } else if (kind.kind == QLatin1String("unfinished")) {
                name = tr("Unfinished runs");
                words = tr("What a run that was interrupted left behind.");
                programs = Cleanup::Build;
            } else if (kind.kind == QLatin1String("build_image")) {
                name = tr("Build image");
                words = tr("The cached compiler image. It is fetched again when a recipe needs it.");
            } else if (kind.kind == QLatin1String("logs")) {
                name = tr("Logs");
                words = tr("Diagnostic logs of runs.");
            } else {
                name = kind.kind;
            }
            if (!kind.path.isEmpty())
                words += tr(" In %1.").arg(kind.path);
            QPushButton *remove = nullptr;
            if (kind.kind == QLatin1String("installed")) {
                remove = new QPushButton(tr("Show what is installed"));
                connect(remove, &QPushButton::clicked, this, &StoragePage::openInstalled);
            } else if (kind.kind == QLatin1String("build_image")) {
                remove = new QPushButton(tr("Remove"));
                remove->setEnabled(kind.removable && kind.bytes > 0);
                if (!kind.removable)
                    remove->setToolTip(tr("This image was installed with the system"));
                connect(remove, &QPushButton::clicked, this, [this, place] { emit removeBuildImage(place); });
            } else if (kind.kind == QLatin1String("logs")) {
                remove = new QPushButton(tr("Remove"));
                remove->setEnabled(kind.removable && kind.bytes > 0);
                connect(remove, &QPushButton::clicked, this, [this, place] { emit cleanupLogs(place); });
            }
            if (bloodLook()) {
                panel->column()->addWidget(blood::storedRow(name, words, bytesText(kind.bytes), remove));
            } else {
                if (row)
                    grid->addWidget(rule(), row++, 0, 1, 3);
                auto *label = new QVBoxLayout;
                label->setSpacing(1);
                label->addWidget(strong(name));
                if (!words.isEmpty())
                    label->addWidget(dim(text(words, true)));
                grid->addLayout(label, row, 0);
                grid->addWidget(text(bytesText(kind.bytes)), row, 1, Qt::AlignRight | Qt::AlignTop);
                if (remove)
                    grid->addWidget(remove, row, 2, Qt::AlignRight | Qt::AlignTop);
                ++row;
            }
            if (programs) {
                const Cleanup what = *programs;
                for (const auto &program : kind.programs) {
                    const QString programName = program.first;
                    if (!bloodLook()) {
                        grid->addWidget(dim(text(tr("    %1").arg(catalog.shownName(programName, place)))), row, 0);
                        grid->addWidget(dim(text(bytesText(program.second))), row, 1, Qt::AlignRight);
                    }
                    // Staging a crash left behind names no program; only `cleanup --build` without a name removes it.
                    const bool unnamed = programName.startsWith(QLatin1String(".pending-"));
                    auto *each = new QPushButton(unnamed ? tr("Remove with all builds") : tr("Remove"));
                    if (unnamed)
                        each->setToolTip(tr("Also deletes every program's kept build. Installed programs stay."));
                    each->setEnabled(kind.removable);
                    const QString target = unnamed ? QString() : programName;
                    connect(each, &QPushButton::clicked, this, [this, target, place, what] { emit cleanup(target, place, what); });
                    if (bloodLook()) {
                        panel->column()->addWidget(blood::storedRow(catalog.shownName(programName, place), QString(),
                                                                    bytesText(program.second), each, true));
                    } else {
                        grid->addWidget(each, row, 2, Qt::AlignRight);
                        ++row;
                    }
                }
            }
        }
        body->addWidget(panel);
    };
    for (Place place : stores)
        addStore(place);
    if (stores.isEmpty()) {
        // Nothing to list; the heading says why.
    }
    int other = 0;
    for (const InstalledItem &item : catalog.installed)
        other += item.place == Place::Other;
    if (other || (!stores.isEmpty() && !catalog.stores[int(Place::Computer)].has && catalog.twoPlaces)) {
        auto *rooms = new Panel;
        if (bloodLook()) {
            rooms->setFrameShape(QFrame::NoFrame);
            rooms->setBackgroundRole(QPalette::Window); // so that grey words are grey
            rooms->column()->setContentsMargins(0, 8, 0, 0);
        }
        rooms->column()->addWidget(strong(tr("Software of the system")));
        rooms->column()->addWidget(dim(text(other ? tr("%1 only in %2, active when it is started. Recipe reports no size for the system's own software.")
                                                          .arg(counted(other, tr("%1 program"), tr("%1 programs")), catalog.otherWords())
                                                  : tr("Recipe reports no size for the system's own software."),
                                              true)));
        body->addWidget(rooms);
    }

    // What was done, newest first across the stores, and what was done for everyone
    // (`recipe --system history`), which has no store of its own.
    struct Line {
        HistoryEntry entry;
        Place place;
    };
    QList<Line> done;
    bool known = false;
    for (Place place : {Place::Me, Place::Computer}) {
        const Store &from = catalog.stores[int(place)];
        if (!from.has && !from.historyKnown)
            continue;
        known = known || from.historyKnown;
        for (const HistoryEntry &entry : from.history)
            done << Line{entry, place};
    }
    std::stable_sort(done.begin(), done.end(), [](const Line &a, const Line &b) { return a.entry.at > b.entry.at; });
    auto *history = new Panel;
    if (bloodLook()) {
        history->setFrameShape(QFrame::NoFrame);
        history->setBackgroundRole(QPalette::Window); // so that grey words are grey
        history->column()->setContentsMargins(0, 8, 0, 0);
        history->column()->setSpacing(0);
    }
    auto *historyTitle = new QVBoxLayout;
    historyTitle->setSpacing(0);
    historyTitle->addWidget(strong(tr("What was done")));
    historyTitle->addWidget(dim(text(tr("Newest first. Recipe keeps the newest entries of this record."), bloodLook())));
    if (bloodLook())
        historyTitle->setContentsMargins(0, 0, 0, 10);
    history->column()->addLayout(historyTitle);
    if (done.isEmpty()) {
        history->column()->addWidget(dim(text(known ? tr("Nothing has been done to the installed software yet")
                                                    : tr("Recipe could not say what was done."), true)));
    } else {
        auto *entries = new QGridLayout;
        entries->setHorizontalSpacing(16);
        entries->setVerticalSpacing(6);
        entries->setColumnStretch(0, 1);
        int at = 0;
        for (const Line &each : done) {
            const QString sentence = historySentence(catalog, each.entry, each.place);
            lines_ << sentence;
            QStringList where{whenWords(each.entry.at)};
            if (catalog.twoPlaces)
                where << placeWords(each.place);
            if (const QString root = rootWords(each.entry.root); !root.isEmpty())
                where << root;
            if (bloodLook()) {
                history->column()->addWidget(blood::doneRow(sentence, where.join(tr(" · "))));
                continue;
            }
            entries->addWidget(text(sentence, true), at, 0);
            entries->addWidget(dim(text(where.join(tr(" · ")))), at, 1);
            ++at;
        }
        history->column()->addLayout(entries);
    }
    if (!catalog.systemHistoryProblem.isEmpty())
        history->column()->addWidget(
            dim(text(tr("What was done for everyone could not be read: %1").arg(catalog.systemHistoryProblem), true)));
    body->addWidget(history);
    body->addStretch();

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    if (bloodLook())
        body->setContentsMargins(0, 0, 14, 0);
    scroll->setWidget(inner);
    column->addWidget(scroll, 1);
}
