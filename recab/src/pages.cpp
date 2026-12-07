#include "pages.h"

#include "parts.h"

#include <QDateTime>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLocale>
#include <QScrollArea>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

// One root: its letter, whether it is booted, and what is true of it.
Card *rootCard(const QString &letter, bool booted, const QStringList &lines)
{
    auto *card = new Card(booted ? Card::On : Card::Plain);
    QVBoxLayout *inside = card->column();
    inside->setSpacing(6);
    QLabel *name = heading(QObject::tr("Root %1").arg(letter));
    inside->addWidget(name);
    inside->addWidget(strong(booted ? QObject::tr("Booted — locked") : QObject::tr("Other — unlocked")));
    for (const QString &line : lines)
        inside->addWidget(text(line, true));
    inside->addStretch();
    return card;
}

QPushButton *action(const QString &words)
{
    auto *button = new QPushButton(words);
    button->setMinimumHeight(34);
    return button;
}

} // namespace

QString savedBefore(const Status::Saved &saved, const ReleaseState &release)
{
    if (saved.serial > 0 && saved.serial == release.installedSerial && !release.installedVersion.isEmpty())
        return release.installedVersion;
    return QObject::tr("release serial %1").arg(saved.serial);
}

QString etcRelative(const QString &path)
{
    QString relative = path;
    if (relative.startsWith(QLatin1String("/etc/")))
        relative = relative.mid(5);
    while (relative.startsWith(QLatin1Char('/')))
        relative = relative.mid(1);
    return relative;
}

namespace {

// When recab recorded something, in the person's words.
QString when(const QString &rfc3339)
{
    const QDateTime at = QDateTime::fromString(rfc3339, Qt::ISODate);
    return at.isValid() ? QLocale().toString(at.toLocalTime(), QLocale::ShortFormat) : rfc3339;
}

// A line with a button at its end.
QPushButton *row(QVBoxLayout *column, const QString &words, const QString &button)
{
    auto *line = new QHBoxLayout;
    line->addWidget(text(words, true), 1);
    QPushButton *b = nullptr;
    if (!button.isEmpty()) {
        b = new QPushButton(button);
        line->addWidget(b, 0, Qt::AlignTop);
    }
    column->addLayout(line);
    return b;
}

} // namespace

void RootsPage::show(const Status &s)
{
    // The page can be longer than the window: it scrolls.
    QVBoxLayout *outer = fresh();
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *inside = new QWidget;
    auto *column = new QVBoxLayout(inside);
    column->setContentsMargins(28, 20, 28, 16);
    column->setSpacing(14);
    scroll->setWidget(inside);
    outer->addWidget(scroll);

    column->addWidget(heading(tr("The two roots")));

    // A change to /etc/fstab cannot be a shared setting: it is said first.
    if (!s.setAside.fstab.isEmpty()) {
        auto *notice = new Card(Card::Open);
        notice->column()->setSpacing(6);
        notice->column()->addWidget(strong(tr("Your change to /etc/fstab was set aside")));
        notice->column()->addWidget(
            text(tr("Your change to /etc/fstab was set aside %1: %2. On an A/B system, mounts are part of the root. "
                    "Put the line into /run/recab/other/etc/fstab and start that root ('recab boot-other').")
                     .arg(s.setAside.thisBoot ? tr("at this boot") : tr("at an earlier boot"), s.setAside.fstab),
                 true));
        notice->column()->addWidget(text(tr("The set-aside file: %1").arg(s.setAside.fstab), true));
        notice->column()->addWidget(text(tr("Where the line goes: /run/recab/other/etc/fstab"), true));
        column->addWidget(notice);
    }

    QStringList booted, other;
    if (s.startsNext() == s.booted)
        booted << (s.nextOnce.isEmpty() ? tr("Starts at the next boot.") : tr("Starts at the next boot, once."));
    if (s.startsNext() == s.other)
        other << (s.nextOnce.isEmpty() ? tr("Starts at the next boot.") : tr("Starts at the next boot, once."));
    other << (s.otherMount.isEmpty() ? tr("Not mounted.") : tr("Mounted at %1.").arg(s.otherMount));
    if (!s.otherBootable)
        other << tr("It cannot be started: a copy into it did not finish.");
    if (s.otherHolds == QLatin1String("copy"))
        other << tr("Holds a copy of the booted root.");
    else if (s.otherHolds == QLatin1String("update"))
        other << (s.otherSerial > 0 ? tr("Holds an update (release serial %1) that has not run yet.").arg(s.otherSerial)
                                    : tr("Holds an update that has not run yet."));
    else if (s.otherHolds == QLatin1String("previous"))
        other << tr("Holds the previous system: the one that ran before this one.");
    if (!s.otherHolds.isEmpty() && !s.otherRecorded.isEmpty())
        other << tr("Recorded %1.").arg(when(s.otherRecorded));
    if (s.otherChanged)
        other << tr("Changed by hand since recab or Recipe last wrote it.");

    auto *roots = new QHBoxLayout;
    roots->setSpacing(14);
    // The booted root first, whichever letter it has.
    roots->addWidget(rootCard(s.booted, true, booted), 1);
    roots->addWidget(rootCard(s.other, false, other), 1);
    column->addLayout(roots);
    if (s.startsNext().isEmpty())
        column->addWidget(dim(text(tr("Neither root is the boot default."), true)));

    column->addSpacing(6);
    copy_ = action(tr("Make the other root a copy of the booted root"));
    connect(copy_, &QPushButton::clicked, this, &RootsPage::copyOther);
    column->addWidget(copy_);

    const bool once = !s.nextOnce.isEmpty();
    start_ = action(once ? tr("Do not start the other root at the next boot") : tr("Start the other root at the next boot"));
    connect(start_, &QPushButton::clicked, this, [this, once] { emit(once ? doNotStartOther() : startOther()); });
    // Taking the pick back is always possible; picking needs a root that can be started.
    start_->setEnabled(once || s.otherBootable);
    column->addWidget(start_);
    reason_ = dim(text(tr("Root %1 cannot be started: a copy into it did not finish. Make it a copy of the booted root first.")
                           .arg(s.other)));
    reason_->setVisible(!start_->isEnabled());
    column->addWidget(reason_);

    restart_ = action(tr("Restart now"));
    connect(restart_, &QPushButton::clicked, this, &RootsPage::restartNow);
    column->addWidget(restart_);

    settingsSection(column, s);

    card_ = nullptr;
    if (updates_) {
        column->addSpacing(6);
        column->addWidget(strong(tr("Updates")));
        card_ = new ReleaseCard(updates_);
        card_->setAction(tr("Install %1 into the other root"));
        card_->setInstalledNotRunning(doneVersion_, doneNote_);
        connect(card_, &ReleaseCard::actionClicked, this, &RootsPage::installUpdate);
        column->addWidget(card_);
        const ReleaseState &release = updates_->state();
        if (release.kind == ReleaseState::UpToDate && !release.installedVersion.isEmpty()) {
            // Up to date: the same release can still be put into the other root, on purpose.
            QPushButton *again = action(tr("Reinstall %1").arg(release.installedVersion));
            again->setMaximumWidth(460);
            connect(again, &QPushButton::clicked, this, &RootsPage::reinstallUpdate);
            column->addWidget(again);
        }
    }
    column->addStretch();
    // Buttons that read like one column are not stretched across the window.
    for (QPushButton *button : {copy_, start_, restart_})
        button->setMaximumWidth(460);
}

void RootsPage::settingsSection(QVBoxLayout *column, const Status &s)
{
    column->addSpacing(6);
    column->addWidget(strong(tr("Settings in /etc")));
    if (s.settings == QLatin1String("shared"))
        column->addWidget(text(tr("Shared by both roots. They are stored in /var/lib/recab/etc/upper."), true));
    else if (s.settings == QLatin1String("temporary"))
        column->addWidget(text(tr("Temporary: this boot started with the settings the root ships. Changes are lost at restart.")
                                   + (s.settingsReason.isEmpty() ? QString() : QLatin1Char(' ') + s.settingsReason),
                               true));
    else if (s.settings == QLatin1String("locked"))
        column->addWidget(text(s.settingsReason.isEmpty() ? tr("Locked: they cannot be changed at this boot.")
                                                          : tr("Locked: %1").arg(s.settingsReason),
                               true));
    else
        column->addWidget(text(tr("This boot did not say how they are kept."), true));

    // What the start-up moved out of the stored settings, besides fstab (said above).
    QStringList aside;
    for (const QString &path : s.setAside.paths)
        if (path != QLatin1String("fstab"))
            aside << QStringLiteral("/etc/") + path;
    if (!aside.isEmpty())
        column->addWidget(text(tr("Set aside %1, because they belong to the root: %2. They are in %3.")
                                   .arg(s.setAside.thisBoot ? tr("at this boot") : tr("at an earlier boot"),
                                        aside.join(QStringLiteral(", ")), s.setAside.folder),
                               true));

    // Waiting for the next boot.
    for (const QString &request : s.requests) {
        if (request.startsWith(QLatin1String("reset ")))
            column->addWidget(text(tr("At the next restart: your change to /etc/%1 is taken away.").arg(request.mid(6)), true));
        else if (request.startsWith(QLatin1String("restore "))) {
            const QString name = request.mid(8);
            QString words = name;
            for (const Status::Saved &saved : s.saved)
                if (saved.name == name && updates_)
                    words = savedBefore(saved, updates_->state());
            column->addWidget(text(tr("At the next restart: the settings saved before %1 are put back.").arg(words), true));
        } else {
            column->addWidget(text(tr("At the next restart: %1").arg(request), true));
        }
    }

    // Settings that hide what the release just installed ships, each with its way back.
    if (!hidden_.isEmpty()) {
        column->addWidget(text(tr("Your settings hide files release %1 ships:").arg(hidden_.first().version), true));
        for (const HiddenSetting &h : hidden_) {
            const QString words = h.kind == QLatin1String("whiteout") ? tr("%1: you removed it; the release ships it.").arg(h.path)
                                  : h.kind == QLatin1String("opaque")
                                      ? tr("%1: your folder hides every file the release ships in it.").arg(h.path)
                                      : tr("%1: your version hides the one the release ships.").arg(h.path);
            const bool asked = s.requested(QStringLiteral("reset ") + etcRelative(h.path));
            QPushButton *reset = row(column, words, asked ? QString() : tr("Reset setting"));
            if (reset) {
                const QString path = h.path;
                connect(reset, &QPushButton::clicked, this, [this, path] { emit resetSetting(path); });
            }
        }
    }

    // Settings saved by an update, each a way back.
    for (const Status::Saved &saved : s.saved) {
        const QString version = updates_ ? savedBefore(saved, updates_->state()) : saved.name;
        const bool asked = s.requested(QStringLiteral("restore ") + saved.name);
        QPushButton *restore = row(column, tr("Saved before %1 was installed: %2").arg(version, saved.path),
                                   asked ? QString() : tr("Restore settings saved before %1").arg(version));
        if (restore) {
            const QString name = saved.name;
            connect(restore, &QPushButton::clicked, this, [this, name] { emit restoreSettings(name); });
        }
    }
}

void RootsPage::showProblem(const QString &problem, bool asAdministrator)
{
    copy_ = start_ = restart_ = nullptr;
    reason_ = nullptr;
    card_ = nullptr;
    QVBoxLayout *column = fresh();
    column->addWidget(heading(tr("The two roots could not be read")));
    column->addWidget(text(problem, true));
    auto *buttons = new QHBoxLayout;
    auto *again = new QPushButton(tr("Try again"));
    connect(again, &QPushButton::clicked, this, &RootsPage::readAgain);
    buttons->addWidget(again);
    if (asAdministrator) {
        // recab reads the boot entries, which this person may not.
        auto *root = new QPushButton(tr("Read it as administrator"));
        root->setDefault(true);
        connect(root, &QPushButton::clicked, this, &RootsPage::readAsAdministrator);
        buttons->addWidget(root);
    } else {
        again->setDefault(true);
    }
    buttons->addWidget(copyForAgentButton([problem] { return problem; }));
    buttons->addStretch();
    column->addLayout(buttons);
    column->addStretch();
}

QString RootsPage::startReason() const
{
    return reason_ && !reason_->isHidden() ? reason_->text() : QString();
}

QString RootsPage::pageText() const
{
    QStringList all;
    for (QLabel *label : findChildren<QLabel *>())
        if (label->isVisibleTo(const_cast<RootsPage *>(this)))
            all << label->text();
    for (QPushButton *button : findChildren<QPushButton *>())
        if (button->isVisibleTo(const_cast<RootsPage *>(this)))
            all << button->text();
    return all.join(QLatin1Char('\n'));
}

// ---------------------------------------------------------------- Output

void OutputPage::begin(const QString &title, const QString &subtitle)
{
    finished_ = false;
    buttons_ = nullptr;
    reason_.clear();
    column_ = fresh();
    column_->addWidget(heading(title));
    column_->addWidget(dim(text(subtitle, true)));
    bar_ = new QProgressBar;
    bar_->setRange(0, 0);
    bar_->setTextVisible(false);
    bar_->setFixedHeight(8);
    column_->addWidget(bar_);
    state_ = dim(text(tr("Starting"), true));
    column_->addWidget(state_);
    auto *head = new QHBoxLayout;
    head->addWidget(strong(tr("Output")));
    head->addStretch();
    head->addWidget(copyForAgentButton([this] { return outputText(); }));
    column_->addLayout(head);
    output_ = new QPlainTextEdit;
    output_->setReadOnly(true);
    output_->setMaximumBlockCount(5000);
    output_->setLineWrapMode(QPlainTextEdit::NoWrap);
    output_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    column_->addWidget(output_, 1);
}

void OutputPage::add(const QString &line)
{
    if (!output_ || finished_)
        return;
    output_->appendPlainText(line);
    state_->setText(line);
}

void OutputPage::succeeded(const QString &result)
{
    ended(tr("It is done"), result, false);
}

void OutputPage::failed(const QString &title, const QString &reason)
{
    reason_ = reason;
    // A page that was not begun (the command never started) is made now.
    if (!output_)
        begin(title, QString());
    ended(title, reason, true);
}

void OutputPage::ended(const QString &title, const QString &words, bool bad)
{
    finished_ = true;
    bar_->hide();
    state_->hide();
    QWidget *verdict = nullptr;
    if (bad) {
        auto *v = new Verdict;
        v->setFrameShape(QFrame::NoFrame);
        v->column()->addWidget(strong(title));
        v->column()->addWidget(text(words, true));
        verdict = v;
    } else {
        auto *v = new Panel;
        v->column()->addWidget(strong(title));
        v->column()->addWidget(text(words, true));
        verdict = v;
    }
    column_->insertWidget(1, verdict);
    auto *buttons = new QHBoxLayout;
    buttons_ = buttons;
    auto *leave = new QPushButton(tr("Back"));
    leave->setDefault(true);
    connect(leave, &QPushButton::clicked, this, &OutputPage::back);
    buttons->addStretch();
    buttons->addWidget(leave);
    column_->addLayout(buttons);
}

QPushButton *OutputPage::offer(const QString &words)
{
    if (!buttons_)
        return nullptr;
    auto *button = new QPushButton(words);
    buttons_->insertWidget(buttons_->count() - 1, button);
    return button;
}

QString OutputPage::outputText() const
{
    const QString lines = output_ ? output_->toPlainText() : QString();
    return reason_.isEmpty() ? lines : tr("%1\n\n%2").arg(reason_, lines);
}

QString OutputPage::pageText() const
{
    QStringList all;
    for (QLabel *label : findChildren<QLabel *>())
        if (label->isVisibleTo(const_cast<OutputPage *>(this)))
            all << label->text();
    for (QPushButton *button : findChildren<QPushButton *>())
        if (button->isVisibleTo(const_cast<OutputPage *>(this)))
            all << button->text();
    return all.join(QLatin1Char('\n'));
}
