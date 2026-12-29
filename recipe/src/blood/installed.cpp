// Installed in the BLOODLOSS look: the person's own programs as cards, the system's as rows, with
// what can be done on each. Pressing one opens the rest of what is known about it. What is said,
// and what every button does, is as in ../pages.cpp.
#include "../pages.h"

#include "../installed.h"
#include "blood/blocks.h"
#include "parts.h"
#include "views.h"
#include "words.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>
#include <memory>

using namespace blood;

namespace {

// One installed program: a card in a box, or a row under a line. A press beside its buttons opens
// what else is known about it; Up, Down, Home and End go from one to the next.
class Entry : public QWidget {
public:
    Entry(const QString &name, Place place, bool card)
        : card_(card)
        , all_(new QVBoxLayout(this))
    {
        setProperty("program", name);
        setProperty("place", int(place));
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        all_->setContentsMargins(card ? 16 : 0, card ? 14 : 8, card ? 16 : 0, card ? 14 : 8);
        all_->setSpacing(12);
        if (!card)
            setMinimumHeight(64);
    }
    QVBoxLayout *all() const { return all_; }
    void setBright(bool on) { bright_ = on; }
    // `at` goes to the end of `line` where there is room beside the words, else under them.
    void setSide(QWidget *at, QHBoxLayout *line, QVBoxLayout *words, int taken)
    {
        side_ = at;
        line_ = line;
        words_ = words;
        taken_ = taken;
        under();
    }

    std::function<void(QVBoxLayout *)> fill;    // makes what opens
    std::function<void(Entry *, bool)> pressed; // open or closed by the person
    std::function<void(Entry *, int)> step;     // to the next, the previous, the first or the last
    std::function<void(Entry *)> reached;       // the keyboard is on it

    bool open() const { return more_ && !more_->isHidden(); }
    void setOpen(bool on)
    {
        if (on && !more_) {
            more_ = new QWidget;
            // A press in what is read there closes nothing.
            more_->setAttribute(Qt::WA_NoMousePropagation);
            more_->setCursor(Qt::ArrowCursor);
            auto *column = new QVBoxLayout(more_);
            column->setContentsMargins(0, 0, 0, 6);
            column->setSpacing(8);
            fill(column);
            all_->addWidget(more_);
        }
        if (more_)
            more_->setVisible(on);
        update();
    }

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()))
            pressed(this, !open());
    }
    void keyPressEvent(QKeyEvent *event) override
    {
        switch (event->key()) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Space:
            pressed(this, !open());
            return;
        case Qt::Key_Down:
            step(this, 1);
            return;
        case Qt::Key_Up:
            step(this, -1);
            return;
        case Qt::Key_Home:
            step(this, -1000000);
            return;
        case Qt::Key_End:
            step(this, 1000000);
            return;
        default:
            QWidget::keyPressEvent(event);
        }
    }
    void focusInEvent(QFocusEvent *event) override
    {
        QWidget::focusInEvent(event);
        update();
        // A press opens it, which shows it whole; the page does not move under the pointer.
        if (event->reason() == Qt::TabFocusReason || event->reason() == Qt::BacktabFocusReason || event->reason() == Qt::OtherFocusReason)
            reached(this);
    }
    void focusOutEvent(QFocusEvent *event) override
    {
        QWidget::focusOutEvent(event);
        update();
    }
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        if (!side_)
            return;
        const bool beside = width() >= taken_ + side_->sizeHint().width();
        if (beside == beside_)
            return;
        beside_ = beside;
        if (beside) {
            words_->removeWidget(side_);
            line_->insertWidget(line_->count() - (last_ ? 1 : 0), side_);
        } else {
            line_->removeWidget(side_);
            under();
        }
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        if (underMouse())
            painter.fillRect(rect(), raised);
        if (card_)
            blood::frame(&painter, rect(), bright_ ? grey : blood::line);
        else
            painter.fillRect(0, 0, width(), 1, blood::line);
        if (hasFocus())
            blood::frame(&painter, rect(), bone, card_ ? 2 : 1);
    }

public:
    void setLast(bool on) { last_ = on; } // a Remove stands at the end of the line

private:
    // Under the words, before the room that keeps them in the middle.
    void under() { words_->insertWidget(words_->count() - 1, side_, 0, Qt::AlignLeft); }
    bool card_, bright_ = false, beside_ = false, last_ = false;
    QVBoxLayout *all_, *words_ = nullptr;
    QHBoxLayout *line_ = nullptr;
    QWidget *side_ = nullptr, *more_ = nullptr;
    int taken_ = 0;
};

// Cards side by side, two at most; one under another where the page is narrow.
class Cards : public QWidget {
public:
    explicit Cards(const QList<QWidget *> &cards)
        : grid_(new QGridLayout(this))
        , cards_(cards)
    {
        grid_->setContentsMargins(0, 0, 0, 0);
        grid_->setSpacing(14);
        arrange(1);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        arrange(width() >= 620 ? qMin(2, int(cards_.size())) : 1);
    }

private:
    void arrange(int columns)
    {
        if (columns == columns_)
            return;
        columns_ = columns;
        while (QLayoutItem *item = grid_->takeAt(0))
            delete item;
        for (int i = 0; i < cards_.size(); ++i)
            grid_->addWidget(cards_[i], i / columns, i % columns);
        for (int column = 0; column < 2; ++column)
            grid_->setColumnStretch(column, column < columns ? 1 : 0);
    }
    QGridLayout *grid_;
    QList<QWidget *> cards_;
    int columns_ = 0;
};

QLabel *mark(const QString &words)
{
    auto *label = new Name(words, 15, bone);
    label->setWordWrap(true);
    return label;
}

} // namespace

void InstalledPage::drawBlood(QVBoxLayout *column, const Catalog &catalog, const QString &selectedName, int selectedPlace)
{
    QVBoxLayout *page = scrolled(column, 12);
    QScrollArea *scroll = nullptr;
    for (QWidget *at = page->parentWidget(); at && !scroll; at = at->parentWidget())
        scroll = qobject_cast<QScrollArea *>(at);
    auto shared = std::make_shared<Catalog>(catalog);

    const installed::UpdateAll all = installed::updateAllOf(catalog);
    const qsizetype together = all.forEveryone.size() + all.forMe.size();

    // The count, and what is about all of them.
    auto *head = new QWidget;
    auto *top = new QHBoxLayout(head);
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(20);
    top->addWidget(new Headline(catalog.updates.isEmpty() ? tr("Installed")
                                                          : counted(int(catalog.updates.size()), tr("%1 update"), tr("%1 updates"))),
                   1);
    auto *asks = new QHBoxLayout;
    asks->setSpacing(12);
    if (together) {
        QPushButton *every = blood::button(tr("Update all"), together > 1 ? Kind::Main : Kind::Line);
        every->setToolTip(tr("Updates every program whose recipe names a newer version: one run for everyone, then one for you. Nothing else is changed."));
        connect(every, &QPushButton::clicked, this, [this, all] { emit updateAll(all.forEveryone, all.forMe); });
        asks->addWidget(every);
    }
    QPushButton *check = blood::button(tr("Check for updates"));
    check->setToolTip(tr("Asks upstream, over the network, for each program's newest version. Nothing is installed."));
    connect(check, &QPushButton::clicked, this, &InstalledPage::checkUpstream);
    asks->addWidget(check);
    if (catalog.twoPlaces) {
        QPushButton *system = blood::button(tr("Look for system updates"));
        system->setToolTip(tr("Asks, over the network, for newer versions of the system's programs. It asks for the administrator password. Nothing is installed."));
        connect(system, &QPushButton::clicked, this, &InstalledPage::lookForSystemUpdates);
        asks->addWidget(system);
    }
    asks->addStretch();
    auto *low = new QVBoxLayout;
    low->addStretch();
    low->addLayout(asks);
    top->addLayout(low);
    stackWhenNarrow(head, top, 620);
    page->addWidget(head);

    auto *notes = new QVBoxLayout;
    notes->setSpacing(4);
    QStringList said = installed::summary(catalog);
    if (catalog.twoPlaces)
        said[0] += QLatin1Char(' ') + tr("Check for updates asks about software \u201cFor me\u201d only.");
    for (const QString &words : said + all.notes())
        notes->addWidget(note(words, 15));
    page->addLayout(notes);

    // Every program in the order it stands on the page, for the keyboard.
    auto entries = std::make_shared<QList<Entry *>>();
    auto openNow = std::make_shared<QPointer<Entry>>();
    // The one red button: Update all when several go together, else the one update.
    bool red = together > 1;

    auto show = [scroll](Entry *entry) { scroll->ensureWidgetVisible(entry, 0, 6); };
    auto make = [&](const InstalledItem &item, bool card) {
        const QString name = item.name;
        const Place place = item.place;
        const QString shown = shared->shownName(name, place);
        const Recipe *recipe = shared->recipe(name, place);
        const UpdateItem *update = item.base ? nullptr : shared->update(name, place);
        const bool cannot = update && !shared->unavailable(name, place).isEmpty();
        const bool more = update && update->changesKnown && update->asksMore();
        const QStringList with = installed::comesWith(*shared, item), blockers = installed::blockers(*shared, item);

        auto *entry = new Entry(name, place, card);
        entry->setBright(update);
        auto *line = new QHBoxLayout;
        line->setSpacing(card ? 18 : 14);
        entry->all()->addLayout(line);
        if (card)
            entry->all()->addStretch();
        line->addWidget(new ProgramPicture(name, recipe ? recipe->category : QString(), QString(), card ? 96 : 48), 0, Qt::AlignTop);
        auto *words = new QVBoxLayout;
        words->setSpacing(4);
        line->addLayout(words, 1);
        if (!card)
            words->addStretch();

        const QString title = item.base ? shared->baseWords(item) : shown;
        auto *named = new Name(title, card ? 20 : 17);
        named->setWordWrap(true);
        words->addWidget(named);
        QStringList facts;
        if (!item.base && !item.partOfSystem)
            facts << item.version;
        const QString updateMark = item.base ? QString() : installed::updateMark(update);
        if (!updateMark.isEmpty())
            facts << updateMark;
        if (item.sizeBytes)
            facts << (bytesText(item.sizeBytes) + (item.onDisk.total() > 0 ? tr(" + %1").arg(bytesText(item.onDisk.total())) : QString()))
                         .replace(QLatin1Char(' '), QChar(0xa0)); // a number and its unit stay on one line
        // A system program has a version and no size: it stands at the end of the line.
        const bool atEnd = !card && facts.size() == 1;
        if (!atEnd && !facts.isEmpty()) {
            auto *fact = new Name(facts.join(tr(", ")), card ? 16 : 15, update ? bone : grey);
            fact->setWordWrap(true);
            words->addWidget(fact);
        }
        if (const QString up = installed::upstreamMark(*shared, item); !up.isEmpty())
            words->addWidget(mark(up));
        // What a person should know without opening it.
        QStringList known;
        if (item.partOfSystem)
            known << tr("part of the system");
        else if (!with.isEmpty())
            known << tr("comes with %1").arg(shared->shownNames(with).join(tr(", ")));
        if (!recipe && !item.partOfSystem && !item.base)
            known << tr("its recipe is gone");
        if (cannot)
            known << tr("This system cannot run the newer recipe.");
        else if (more)
            known << tr("It asks for more than the installed one.");
        else if (update && !update->changesKnown)
            known << tr("Recipe does not know what changed.");
        for (const QString &each : known)
            words->addWidget(note(each, 15));

        // Its buttons. Update or why not, Open, and Remove at the end.
        QList<QPushButton *> does;
        if (update) {
            QPushButton *go = blood::button(cannot ? tr("See why\u2026") : more ? tr("See what it asks\u2026") : tr("Update"));
            go->setAccessibleName(cannot ? tr("See why %1 cannot be updated").arg(shown)
                                  : more ? tr("See what the update of %1 asks").arg(shown)
                                         : tr("Update %1").arg(shown));
            if (cannot || more) {
                connect(go, &QPushButton::clicked, this, [this, name, place] { emit openPage(name, place); });
            } else {
                connect(go, &QPushButton::clicked, this, [this, name, place] { emit this->update(name, place); });
                if (!red)
                    setKind(go, Kind::Main);
                red = true;
            }
            does << go;
        }
        // A command-line tool has nothing to open; only software in a store that is in effect has programs to start.
        if (!item.menu.isEmpty() && item.inStore && place != Place::Other) {
            QPushButton *open = blood::button(tr("Open"));
            open->setAccessibleName(tr("Open %1").arg(shown));
            connect(open, &QPushButton::clicked, this, [this, name, place] { emit this->open(name, place); });
            does << open;
        }
        QPushButton *remove = nullptr;
        if (blockers.isEmpty() && !item.base && !item.partOfSystem && !item.leavesOther) {
            remove = blood::button(tr("Remove\u2026"), Kind::Quiet);
            remove->setAccessibleName(tr("Remove %1").arg(shown));
            connect(remove, &QPushButton::clicked, this, [this, name, place] { emit this->remove(name, place); });
        }
        for (QPushButton *each : does)
            each->setCursor(Qt::ArrowCursor);
        if (remove) {
            remove->setCursor(Qt::ArrowCursor);
            // Words alone: they stand at the edge they are under.
            if (card)
                remove->setFixedWidth(QFontMetrics(mono(16)).horizontalAdvance(small(remove->text())) + 8);
        }
        if (card) {
            auto *row = new Flow(10);
            for (QPushButton *each : does)
                row->addWidget(each);
            if (remove)
                row->addWidget(remove);
            words->addSpacing(6);
            words->addLayout(row);
            words->addStretch();
        } else {
            words->addStretch();
            int taken = 62 + 200;
            if (atEnd) {
                auto *version = new Name(facts.first(), 15, grey);
                line->addWidget(version);
                taken += version->sizeHint().width() + 14;
            }
            if (remove) {
                line->addWidget(remove);
                taken += remove->sizeHint().width() + 14;
                entry->setLast(true);
            }
            if (!does.isEmpty()) {
                auto *side = new QWidget;
                auto *row = new QHBoxLayout(side);
                row->setContentsMargins(0, 0, 0, 0);
                row->setSpacing(10);
                for (QPushButton *each : does)
                    row->addWidget(each);
                entry->setSide(side, line, words, taken + 14);
            }
        }

        QStringList read{item.base || item.partOfSystem ? title : tr("%1 %2").arg(title, item.version)};
        if (!updateMark.isEmpty())
            read << updateMark;
        entry->setAccessibleName(read.join(tr(", ")));
        entry->setAccessibleDescription(known.join(QLatin1Char(' ')));

        // What opens: all that is known besides.
        entry->fill = [this, shared, name, place](QVBoxLayout *into) {
            const InstalledItem *item = shared->installedItem(name, place);
            if (!item)
                return;
            if (item->base) {
                // The system itself: replaced as a whole by a newer release, so no Update or Remove.
                into->addWidget(sentence(installed::baseAbout(), 15));
                QPushButton *release = blood::button(tr("Check for updates"));
                connect(release, &QPushButton::clicked, this, &InstalledPage::openRelease);
                into->addWidget(release, 0, Qt::AlignLeft);
                return;
            }
            QString about = installed::about(*shared, *item);
            if (item->onDisk.total() > 0)
                about += tr(" It also holds %1 of downloads and build material (the size adds it after a plus).")
                             .arg(bytesText(item->onDisk.total()));
            into->addWidget(sentence(about, 15));
            if (item->installedOn.isValid())
                into->addWidget(note(tr("Installed on %1.").arg(QLocale().toString(item->installedOn, "d MMM yyyy")), 15));
            if (const UpdateItem *update = shared->update(name, place)) {
                QString words = update->sameVersion ? tr("Update: the recipe has changed for the installed version %1.").arg(item->version)
                                                    : tr("Update: the recipe installs %1.").arg(update->to);
                if (update->changesKnown && !update->asksMore() && shared->unavailable(name, place).isEmpty())
                    words += QLatin1Char(' ') + tr("It asks for nothing more than the installed one.");
                if (place != Place::Me && shared->ab)
                    words += QLatin1Char(' ')
                             + tr("For everyone, into %1.").arg(shared->otherRoot.isEmpty() ? tr("the other root") : tr("root %1").arg(shared->otherRoot));
                into->addWidget(sentence(words, 15));
            }
            installed::addUpstream(into, *shared, name, place);
            if (!shared->recipe(name, place) && !item->partOfSystem) {
                QPushButton *receipt = blood::button(tr("Its receipt"));
                connect(receipt, &QPushButton::clicked, this, [this, name, place] { emit openPage(name, place); });
                into->addWidget(receipt, 0, Qt::AlignLeft);
            }
        };
        entry->pressed = [this, openNow, name, place, show](Entry *entry, bool on) {
            if (*openNow && *openNow != entry)
                (*openNow)->setOpen(false);
            entry->setOpen(on);
            *openNow = on ? entry : nullptr;
            emit selected(on ? name : QString(), place);
            if (on)
                QTimer::singleShot(0, entry, [entry, show] { show(entry); });
        };
        entry->reached = show;
        entry->step = [entries](Entry *entry, int by) {
            const int at = int(entries->indexOf(entry));
            (*entries)[qBound(0, at + by, int(entries->size()) - 1)]->setFocus(Qt::OtherFocusReason);
        };
        *entries << entry;
        // The one last chosen is open; the page still begins at its top.
        if (name == selectedName && (selectedPlace < 0 || int(place) == selectedPlace) && !*openNow) {
            entry->setOpen(true);
            *openNow = entry;
        }
        return entry;
    };

    // What a place means under its name, over the programs in it.
    auto titled = [&](QVBoxLayout *into, Place place, const QList<const InstalledItem *> &here) {
        if (!catalog.twoPlaces)
            return;
        const QString title = installed::groupTitle(catalog, place, here), part = tr(" \u00b7 ");
        const qsizetype at = title.indexOf(part);
        auto *name = new Name(title.left(at), 16, soft);
        name->setWordWrap(true);
        into->addWidget(name);
        into->addWidget(note(title.mid(at + part.size()), 15));
        into->addSpacing(8);
    };
    QMap<int, QList<const InstalledItem *>> places;
    for (const InstalledItem &item : catalog.installed)
        places[int(item.place)] << &item;

    // The person's own, or all there is in the one store: cards while they are few, else rows.
    const Place first = catalog.twoPlaces || places.contains(int(Place::Me)) ? Place::Me : Place::Computer;
    if (const auto mine = places.take(int(first)); !mine.isEmpty()) {
        auto *column = new QVBoxLayout;
        column->setSpacing(0);
        titled(column, first, mine);
        if (mine.size() <= 8) {
            QList<QWidget *> cards;
            for (const InstalledItem *item : mine)
                cards << make(*item, true);
            column->addWidget(new Cards(cards));
        } else {
            for (const InstalledItem *item : mine)
                column->addWidget(make(*item, false));
        }
        page->addSpacing(6);
        page->addLayout(column);
    }
    if (!places.isEmpty()) {
        page->addSpacing(10);
        // Two roots side by side; one alone takes the page.
        auto *columns = new Columns;
        QVBoxLayout *into = columns->left();
        for (auto at = places.cbegin(); at != places.cend(); ++at) {
            into->setSpacing(0);
            titled(into, Place(at.key()), at.value());
            for (const InstalledItem *item : at.value())
                into->addWidget(make(*item, false));
            into->addStretch(1);
            into = columns->right();
        }
        if (places.size() == 1)
            columns->alone();
        page->addWidget(columns);
    }
    page->addStretch(1);
}
