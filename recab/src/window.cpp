#include "window.h"

#include "closeguard.h"
#include "firewall.h"
#include "look.h"
#include "refresh.h"
#include "words.h"

#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDateTime>
#include <QDesktopServices>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStackedWidget>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace {

QString changesWords(qsizetype count)
{
    return count == 1 ? QObject::tr("1 change") : QObject::tr("%1 changes").arg(count);
}

QString changeName(const Change &c)
{
    if (c.kind == QLatin1String("files"))
        return QObject::tr("%1 files in %2").arg(c.count).arg(c.name);
    if (c.kind == QLatin1String("release"))
        return QObject::tr("System release");
    return c.name;
}

QString changeWords(const Change &c)
{
    const bool gone = c.action == QLatin1String("removed");
    if (c.byHand)
        return gone ? QObject::tr("removed by hand")
                    : c.action == QLatin1String("added") || c.action == QLatin1String("installed")
                          ? QObject::tr("added by hand")
                          : QObject::tr("changed by hand");
    if (gone)
        return QObject::tr("removed");
    if (c.action == QLatin1String("installed"))
        return c.to.isEmpty() ? QObject::tr("installed") : QObject::tr("%1 installed").arg(c.to);
    if (c.action == QLatin1String("updated"))
        return c.to.isEmpty() ? QObject::tr("updated") : QObject::tr("updated to %1").arg(c.to);
    return c.action == QLatin1String("added") ? QObject::tr("added") : QObject::tr("changed");
}

QString changeKey(const Change &c)
{
    return c.root + QLatin1Char('|') + c.kind + QLatin1Char('|') + c.name;
}

// A unit that failed, as a person would call it: "Bluetooth".
QString serviceName(QString unit)
{
    if (unit.endsWith(QLatin1String(".service")))
        unit.chop(8);
    if (!unit.isEmpty())
        unit[0] = unit[0].toUpper();
    return unit;
}

QString when(const QString &rfc3339)
{
    const QDateTime at = QDateTime::fromString(rfc3339, Qt::ISODate);
    return at.isValid() ? QLocale(QLocale::English).toString(at.toLocalTime(), QStringLiteral("d MMMM, HH:mm")) : rfc3339;
}

// What a setting is about, for the few a person knows by another name.
QString settingName(const QString &relative)
{
    static const QList<QPair<QString, const char *>> known = {
        {QStringLiteral("ssh/"), QT_TRANSLATE_NOOP("QObject", "Remote login")},
        {QStringLiteral("NetworkManager/conf.d/wifi"), QT_TRANSLATE_NOOP("QObject", "Wi-Fi")},
        {QStringLiteral("NetworkManager/"), QT_TRANSLATE_NOOP("QObject", "Network")},
        {QStringLiteral("locale.conf"), QT_TRANSLATE_NOOP("QObject", "Language")},
        {QStringLiteral("vconsole.conf"), QT_TRANSLATE_NOOP("QObject", "Keyboard")},
        {QStringLiteral("localtime"), QT_TRANSLATE_NOOP("QObject", "Time zone")},
        {QStringLiteral("hostname"), QT_TRANSLATE_NOOP("QObject", "Computer name")}};
    for (const auto &one : known)
        if (relative.startsWith(one.first))
            return QObject::tr(one.second);
    return relative.section(QLatin1Char('/'), -1);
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

// polkit keeps the password of `changes` for five minutes; a little less is counted on.
constexpr qint64 PasswordKept = 270 * 1000;

// Whether `text` names a command to type: that is for an agent, not for the person here.
bool namesCommand(const QString &text)
{
    static const QRegularExpression command(QStringLiteral("'(recab|recipe|recupdate)\\b|`(recab|recipe|recupdate)\\b|"
                                                           "\\brecab (status|changes|copy|keep|boot-other|update|compare|settings)\\b|"
                                                           "(^|\\s|')--[a-z]"));
    return command.match(text).hasMatch();
}

// `text` without the sentences that name a command.
QString plain(const QString &text)
{
    if (!namesCommand(text))
        return text;
    static const QRegularExpression end(QStringLiteral("(?<=[.!?])\\s+|\\n+"));
    QStringList kept;
    for (const QString &sentence : text.split(end, Qt::SkipEmptyParts))
        if (!namesCommand(sentence) && !sentence.endsWith(QLatin1Char(':')))
            kept << sentence;
    return kept.join(QLatin1Char(' '));
}

QStringList plain(const QStringList &lines)
{
    QStringList kept;
    for (const QString &line : lines)
        if (const QString words = plain(line); !words.isEmpty())
            kept << words;
    return kept;
}

// pkexec's answer when the person closed the password dialog.
bool declined(const Run *run)
{
    return run->exitCode() == 126;
}

bool hasRelease(const QList<Change> &changes)
{
    return std::any_of(changes.cbegin(), changes.cend(), [](const Change &c) { return c.kind == QLatin1String("release"); });
}

} // namespace

Window::Window(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("Recab"));
    setMinimumSize(800, 600);

    home_ = new HomePage;
    settings_ = new SettingsPage;
    release_ = new ReleaseCheck(this);
    updates_ = new UpdatesPage(release_);
    output_ = new OutputPage;
    stack_ = new QStackedWidget;
    for (QWidget *page : {static_cast<QWidget *>(home_), static_cast<QWidget *>(settings_),
                          static_cast<QWidget *>(updates_), static_cast<QWidget *>(output_)})
        stack_->addWidget(page);

    frame_ = new Frame(Frame::Recab);
    frame_->setContent(stack_);
    frame_->addEntry("home", tr("A and B"));
    frame_->addEntry("settings", tr("Settings of both"));
    if (FirewallPage::available()) {
        firewall_ = new FirewallPage(client_.rootHelper());
        stack_->addWidget(firewall_);
        frame_->addEntry("firewall", tr("Firewall"));
    }
    frame_->select("home");
    setCentralWidget(frame_);
    dialog_ = new WarnDialog(this);
    boot_ = new BootScreen(this);

    connect(frame_, &Frame::chosen, this, [this](const QString &key) {
        // While something runs, the page that shows it stays.
        if (run_) {
            frame_->select("home");
            return;
        }
        if (key == QLatin1String("firewall")) {
            showPage(firewall_);
            firewall_->leave();
            firewall_->refresh();
        } else if (key == QLatin1String("settings")) {
            showPage(settings_);
            drawSettings();
            if (!client_.asksPassword())
                startCompare();
        } else {
            showPage(home_);
            draw();
        }
    });
    connect(frame_, &Frame::updatesAsked, this, [this] {
        if (run_)
            return;
        frame_->select("home");
        showPage(updates_);
        drawUpdates();
        release_->check();
    });
    connect(updates_, &UpdatesPage::back, this, [this] {
        showPage(home_);
        draw();
    });
    connect(updates_, &UpdatesPage::install, this, [this] {
        startUpdate(false);
    });
    connect(updates_, &UpdatesPage::reinstall, this, [this] { startUpdate(true); });
    connect(release_, &ReleaseCheck::changed, this, [this] {
        if (stack_->currentWidget() == updates_)
            drawUpdates();
        else if (stack_->currentWidget() == settings_)
            drawSettings();
    });
    connect(output_, &OutputPage::back, this, [this] {
        showPage(home_);
        draw();
    });
    connect(dialog_, &QDialog::rejected, this, [this] {
        warn_ = Warn::None;
        settingGo_ = nullptr;
    });
    // F5, and coming back to the window after a while: a terminal may have
    // changed A or B in the meantime.
    refresher_ = new Refresher(this, 20);
    connect(refresher_, &Refresher::asked, this, [this](bool byHand) {
        if (byHand) {
            look_ = compare_ = Look::Idle;
            hiddenKnown_ = false;
            refresh();
        } else if (stack_->currentWidget() == home_ && view_ == View::Auto && warn_ == Warn::None) {
            refresh();
        }
        if (!run_)
            release_->readFile();
        if (firewall_ && shownPage() == firewall_)
            firewall_->refresh();
    });

    release_->readFile();
    reload();
}

QWidget *Window::shownPage() const { return stack_->currentWidget(); }

// Escape leaves what has not started yet.
void Window::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && !run_ && shownPage() == home_ && view_ == View::Choose) {
        view_ = View::Auto;
        draw();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void Window::showPage(QWidget *page)
{
    stack_->setCurrentWidget(page);
}

// ---------------------------------------------------------------- Reading

void Window::refresh()
{
    if (busy())
        return;
    reload();
}

bool Window::passwordKept() const
{
    return !client_.asksPassword() || (password_.isValid() && password_.elapsed() < PasswordKept);
}

void Window::reload(bool compare)
{
    if (reading_)
        return;
    if (compare)
        asked_.start();
    reading_ = compare ? client_.changes() : client_.read();
    if (!read_) {
        home_->showLoading(tr("Reading A and B"), tr("Asking recab which one you are using and what differs."));
        if (shownPage() != updates_)
            showPage(home_);
        frame_->setStatus(tr("Reading A and B..."));
    }
    connect(reading_, &Run::finished, this, [this, compare](bool ok) {
        Run *run = reading_;
        reading_ = nullptr;
        run->deleteLater();
        QString problem;
        Status status;
        bool permission = false;
        const bool understood = client_.understand(run, ok, &status, &problem, &permission);
        // Not every account is told whether the other root can be started.
        const bool untold = understood && !compare && !status.otherBootable && client_.asksPassword();
        if (understood && !untold) {
            if (compare && !passwordKept())
                password_ = asked_;
            take(status);
            return;
        }
        // Not a fault: only the administrator may read here, and the password
        // is still to be asked, or the person closed the dialog that asked.
        const bool ask = untold || (client_.asksPassword() && (compare ? declined(run) : permission));
        if (ask && !compare && passwordKept()) {
            QMetaObject::invokeMethod(this, [this] { reload(true); }, Qt::QueuedConnection);
            return;
        }
        if (ask && read_) {
            // What is shown stays; "Look" asks when the person wants it.
            status_.byHandChecked = false;
            draw();
            return;
        }
        frame_->setStatus(ask ? QString() : tr("A and B could not be read"));
        read_ = false;
        view_ = View::Auto;
        closeDialog();
        const QString shown = ok ? problem : tr("recab did not answer. \u201cCopy for agent\u201d copies what it said.");
        home_->showProblem(shown, problem, ask, [this, ask] { reload(ask); });
        // The firewall and the releases can be seen whatever recab says.
        if ((!firewall_ || shownPage() != firewall_) && shownPage() != updates_)
            showPage(home_);
    });
    reading_->start();
}

void Window::take(const Status &status)
{
    status_ = status;
    read_ = true;
    refresher_->fresh();
    if (status_.byHandChecked) {
        look_ = Look::Idle;
        // The paths of grouped files come from the full answer.
        for (Change &change : status_.changes) {
            for (const Change &full : std::as_const(full_))
                if (change.paths.isEmpty() && changeKey(change) == changeKey(full))
                    change.paths = full.paths, change.more = full.more;
        }
        full_ = status_.changes;
    } else {
        full_.clear();
    }
    frame_->setStatus(waitingFor_.isEmpty() ? usualStatus() : waitingFor_);
    // Looked for without being asked only while that needs no password.
    if (!status_.byHandChecked && status_.unfinished.isEmpty() && look_ == Look::Idle && passwordKept() && !run_)
        startLook();
    draw();
}

QString Window::usualStatus() const
{
    return tr("You are using %1. It is locked, and %2 is open.").arg(booted(), other());
}

void Window::wait(const QString &what)
{
    waitingFor_ = what;
    stack_->setEnabled(what.isEmpty());
    if (!what.isEmpty())
        frame_->flash(QString());
    frame_->setStatus(what.isEmpty() ? usualStatus() : what);
}

void Window::startLook(bool afterFailure)
{
    if (lookRun_ || compareRun_)
        return;
    if (afterFailure)
        look_ = Look::Idle;
    lookProblem_.clear();
    asked_.start();
    lookRun_ = client_.changes();
    Run *run = lookRun_;
    connect(run, &Run::finished, this, [this, run](bool ok) {
        lookDone(ok);
        run->deleteLater();
        const auto waiting = std::exchange(waiting_, {});
        for (const auto &then : waiting)
            then();
    });
    run->start();
}

void Window::lookDone(bool ok)
{
    Run *run = std::exchange(lookRun_, nullptr);
    if (run->stopping() && !ok)
        return; // stopped for something the person asked for
    Status status;
    QString problem;
    if (client_.understand(run, ok, &status, &problem)) {
        if (!passwordKept())
            password_ = asked_;
        status_ = status;
        full_ = status_.byHandChecked ? status_.changes : QList<Change>();
        look_ = Look::Idle;
        // It could be read but the files not compared, and no unfinished change explains that.
        if (!status_.byHandChecked && status_.unfinished.isEmpty()) {
            look_ = Look::Failed;
            lookProblem_ = tr("recab could not compare the files.");
            lookSaid_ = QString::fromUtf8(run->answer());
        }
    } else if (declined(run)) {
        look_ = Look::Declined;
        lookProblem_ = tr("The administrator password was not given.");
    } else {
        look_ = Look::Failed;
        lookProblem_ = tr("recab could not compare the files.");
        lookSaid_ = problem;
    }
    draw();
}

void Window::startCompare()
{
    if (compareRun_ || hiddenKnown_ || compare_ != Look::Idle || !read_)
        return;
    if (lookRun_) {
        waiting_ << [this] {
            if (stack_->currentWidget() == settings_)
                startCompare();
        };
        return;
    }
    compareRun_ = client_.compare();
    Run *run = compareRun_;
    connect(run, &Run::finished, this, [this, run](bool ok) {
        compareRun_ = nullptr;
        run->deleteLater();
        const QJsonObject answer = QJsonDocument::fromJson(run->answer()).object();
        if (ok && answer["hidden_settings"].isArray()) {
            hidden_ = hiddenSettings(answer["hidden_settings"]);
            hiddenKnown_ = true;
        } else if (!(run->stopping() && !ok)) {
            compare_ = declined(run) ? Look::Declined : Look::Failed;
            compareProblem_ = declined(run) ? tr("The administrator password was not given.")
                                            : tr("recab could not say which settings were changed.");
            compareSaid_ = ok ? QString::fromUtf8(run->answer()) : run->problem();
        }
        drawSettings();
        const auto waiting = std::exchange(waiting_, {});
        for (const auto &then : waiting)
            then();
    });
    run->start();
    drawSettings();
}

void Window::afterLooking(std::function<void()> then)
{
    Run *run = lookRun_ ? lookRun_ : compareRun_;
    if (!run) {
        then();
        return;
    }
    // Of two things asked for while it ends, the last one is done.
    waiting_ = {std::move(then)};
    run->stop();
}

// ---------------------------------------------------------------- Drawing

void Window::draw()
{
    drawDialog();
    if (!read_)
        return;
    if (stack_->currentWidget() == settings_)
        drawSettings();
    else if (stack_->currentWidget() == updates_)
        drawUpdates();
    else if (stack_->currentWidget() == home_)
        drawHome();
}

void Window::drawHome()
{
    HomeModel m;
    const QList<Change> mine = status_.changesOf(booted()), its = status_.changesOf(other());
    const bool fork = !mine.isEmpty() && !its.isEmpty();
    const bool choosing = view_ == View::Choose;
    m.bands.apart = !mine.isEmpty() || !its.isEmpty();
    for (int i = 0; i < 2; ++i) {
        LaneModel &lane = m.bands.lanes[i];
        lane.letter = i == 0 ? QStringLiteral("A") : QStringLiteral("B");
        lane.booted = lane.letter == booted();
        const QList<Change> &own = lane.booted ? mine : its;
        const bool old = !lane.booted && !mine.isEmpty();
        lane.word = lane.booted ? tr("Locked") : tr("Open");
        lane.note = lane.booted ? tr("You are using this one") : old ? tr("The system from before") : tr("Changes go in here");
        if (choosing && !lane.booted && !plan_.cannotTell()) {
            for (const CopyItem &item : std::as_const(plan_.items)) {
                if (item.fate == QLatin1String("put_back"))
                    ++lane.ring;
                else if (item.fate == QLatin1String("clash"))
                    ++(picks_.value(item.id, booted()) == booted() ? lane.full : lane.ring);
                else
                    ++lane.full;
            }
            lane.side = tr("Will have all of this");
        } else {
            (lane.booted ? lane.full : lane.ring) = int(own.size());
            lane.side = !own.isEmpty() ? (fork ? tr("%1 of its own").arg(changesWords(own.size())) : changesWords(own.size()))
                        : lane.booted    ? tr("No changes")
                        : mine.isEmpty() ? QString()
                                         : tr("Missing %1").arg(changesWords(mine.size()));
            lane.warn = old;
            // Not compared, and nothing listed: what it lacks or has is not known.
            if (!lane.booted && own.isEmpty() && status_.relation == QLatin1String("unknown") && !status_.byHandChecked) {
                lane.note = tr("Changes go in here");
                lane.side = tr("Not compared");
                lane.warn = false;
            }
        }
    }

    // A root that a change did not finish in is not A or B yet.
    if (view_ != View::Job && (status_.otherCannotStart() || status_.copyUnfinished())) {
        m.bands.apart = true;
        for (LaneModel &lane : m.bands.lanes) {
            lane.full = lane.ring = 0;
            lane.side = lane.booted ? QString() : tr("Not finished");
            lane.warn = !lane.booted;
            if (!lane.booted)
                lane.note = tr("Cannot be started yet");
        }
    }

    if (view_ == View::Job)
        jobModel(m);
    else if (choosing)
        chooseModel(m);
    else
        listModel(m);
    home_->show(m);
}

RowModel Window::row(const Change &c)
{
    RowModel r;
    r.key = changeKey(c);
    r.letter = changeName(c);
    r.name = changeName(c);
    r.what = changeWords(c);
    r.byHand = c.byHand;
    r.where = tr("Only in %1").arg(c.root);
    if (c.kind == QLatin1String("files")) {
        r.open = open_.contains(r.key) && !c.paths.isEmpty();
        r.openLabel = r.open ? tr("Hide") : tr("Show files");
        for (const QString &path : c.paths)
            r.lines << qMakePair(QString(), path);
        if (c.more > 0)
            r.lines << qMakePair(QString(), tr("and %1 more").arg(c.more));
        const QString key = r.key;
        const bool listed = !c.paths.isEmpty();
        r.toggle = [this, key, listed] {
            if (!open_.remove(key))
                open_.insert(key);
            // The names are not known yet: recab is asked for them.
            if (!listed)
                startLook(true);
            draw();
        };
    }
    return r;
}

void Window::notices(HomeModel &m)
{
    const Status &s = status_;
    if (!s.setAside.fstab.isEmpty())
        m.notices << NoticeModel{
            tr("Your change to /etc/fstab was set aside"),
            {tr("It was set aside %1: %2.").arg(s.setAside.thisBoot ? tr("at this start") : tr("at an earlier start"), s.setAside.fstab),
             tr("Mounts belong to A and B each. Put the line into %1/etc/fstab and restart into %2.")
                 .arg(s.otherMount.isEmpty() ? QStringLiteral("/run/recab/other") : s.otherMount, other())},
            true,
            {}};
    if ((s.unfinished == QLatin1String("recipe") && !s.otherCannotStart()) || (s.unfinished.isEmpty() && s.otherWriting))
        m.notices << NoticeModel{tr("A change into %1 is not finished").arg(other()),
                                 {tr("Recipe is still writing into %1, or was interrupted. Wait for it, or ask for the change again.")
                                      .arg(other())},
                                 true,
                                 {}};
    if (s.otherUnhealthy()) {
        QStringList words = plain(s.otherProblems);
        if (words.isEmpty())
            words << tr("The checks at this start found a problem.");
        words << tr("Copying %1 to %2 may fix this.").arg(booted(), other());
        m.notices << NoticeModel{tr("%1 should not be started").arg(other()), words, true, {}};
    }
    if (const QStringList notes = plain(s.otherNotes); !notes.isEmpty())
        m.notices << NoticeModel{tr("About %1").arg(other()), notes, false, {}};
    if (s.notDefault() && s.startup != QLatin1String("held_back")) {
        const bool starting = s.startup == QLatin1String("starting");
        m.notices << NoticeModel{
            starting ? tr("%1 is still starting").arg(booted()) : tr("The next start does not use %1").arg(booted()),
            {starting ? tr("When it has started well it stays. You can also keep it now.")
                      : tr("It goes back to %1, unless you keep %2.").arg(s.bootDefault.isEmpty() ? other() : s.bootDefault, booted()),
             },
            true,
            {{tr("Keep %1").arg(booted()), [this] { keep(); }}}};
    }
    if (s.nextOnce == other())
        m.notices << NoticeModel{tr("%1 is used at the next start, once").arg(other()), {}, false,
                                 {{tr("Do not start %1").arg(other()), [this] {
                                       afterLooking([this] {
                                           command(client_.cancelBootOther(), [this](Run *run, bool ok, const QString &said) {
                                               if (!ok && !declined(run))
                                                   showOutput(tr("It stopped"), said, {}, true);
                                           });
                                       });
                                   }}}};
    if (!menu_.isEmpty())
        m.notices << NoticeModel{tr("Release %1 is in %2").arg(menuVersion_, other()), {menu_}, true, {}};
    if (!upToDate_.isEmpty()) {
        const QString version = upToDate_;
        m.notices << NoticeModel{tr("Release %1 is up to date").arg(version),
                                 {tr("This computer already runs it. Nothing was changed, and %1 was not touched.").arg(other())},
                                 false,
                                 {{tr("Reinstall %1").arg(version), [this] { startUpdate(true); }}}};
    }
    if (releaseRemoved_)
        m.notices << NoticeModel{tr("The release that was waiting in %1 was removed").arg(other()),
                                 {tr("\u201cCheck for updates\u201d puts it in again.")},
                                 false,
                                 {}};
    if (hiddenKnown_ && !installed_.isEmpty() && !hidden_.isEmpty())
        m.notices << NoticeModel{
            hidden_.size() == 1 ? tr("1 of your settings hides a file release %1 ships").arg(installed_)
                                : tr("%1 of your settings hide files release %2 ships").arg(hidden_.size()).arg(installed_),
            {tr("You can use the original under Settings of both.")},
            true,
            {{tr("Settings of both"), [this] { frame_->choose("settings"); }}}};
    if (!s.byHandChecked && s.unfinished.isEmpty() && !s.otherCannotStart() && !lookRun_) {
        // recab still lists what its last look found: more may have changed since.
        const bool listed = std::any_of(s.changes.cbegin(), s.changes.cend(), [](const Change &c) { return c.byHand; });
        NoticeModel n{listed                ? tr("There may be more changes made by hand")
                      : look_ == Look::Idle ? tr("Changes made by hand were not looked for yet")
                                            : tr("Changes made by hand were not looked for"),
                      {},
                      look_ != Look::Idle,
                      {{look_ == Look::Failed ? tr("Try again") : tr("Look"),
                        [this] {
                            startLook(true);
                            draw();
                        },
                        false, true, client_.asksPassword() ? tr("It asks for the administrator password") : QString()}}};
        if (look_ != Look::Idle)
            n.words << lookProblem_;
        if (look_ == Look::Failed) {
            const QString said = lookSaid_;
            n.actions << Act{tr("Copy for agent"), [said] { QApplication::clipboard()->setText(said); }};
        }
        m.notices << n;
    }
}

// Why the two roots cannot be compared; empty when recab gave no reason.
QString Window::whyUnknown() const
{
    // recab's words for this only say to run the command again.
    if (status_.unfinished == QLatin1String("recipe"))
        return tr("A change into %1 did not finish.").arg(other());
    return plain(status_.relationNote);
}

void Window::listModel(HomeModel &m)
{
    const Status &s = status_;
    const QList<Change> mine = s.changesOf(booted()), its = s.changesOf(other());
    const bool split = !mine.isEmpty() || !its.isEmpty();
    const bool held = s.startup == QLatin1String("held_back");
    const bool unknown = s.relation == QLatin1String("unknown");
    const Act startOlder{tr("Start %1...").arg(other()), [this] { warn(Warn::Start); }, false, !s.otherCannotStart()};
    const Act copy{tr("Copy %1 to %2").arg(booted(), other()), [this] { startCopy(); }};
    Act suggestedCopy = copy;
    suggestedCopy.def = true;

    if (held) {
        m.title = tr("%1 is running, but not everything started").arg(booted());
        m.body = tr("The next start goes back to %1, unless you keep %2.").arg(other(), booted());
        QStringList failed;
        for (const QString &unit : s.newFailures)
            failed << serviceName(unit);
        const QString title = failed.isEmpty() ? tr("A service did not start")
                                               : tr("%1 did not start").arg(failed.join(tr(" and ")));
        const QString words = tr("It did start on %1. All other services are running.").arg(other());
        const QString agent = tr("%1 on root %2.\n%3 It did not happen on root %4. Failed units: %5.")
                                  .arg(title, booted(), words, other(), s.newFailures.join(QStringLiteral(", ")));
        m.notices << NoticeModel{title, {words}, true,
                                 {{tr("Copy for agent"), [agent] { QApplication::clipboard()->setText(agent); }}}};
        m.held = true;
        Act quietCopy = copy;
        quietCopy.tone = Act::Quiet;
        m.actions = {quietCopy,
                     {tr("Keep %1").arg(booted()), [this] { keep(); }},
                     {tr("Restart into %1").arg(other()),
                      [this] { restart(other(), QString()); }, true, true, {}, Act::Line}};
        return;
    }

    notices(m);
    for (const Change &change : mine)
        m.rows << row(change);
    for (const Change &change : its)
        m.rows << row(change);
    m.looking = lookRun_ != nullptr;

    const Act files{tr("Open the files of %1").arg(other()), [this] { openFiles(); }, false, !s.otherMount.isEmpty(),
                    s.otherMount.isEmpty() ? tr("%1 is not mounted").arg(other()) : s.otherMount};
    if (s.copyUnfinished() || s.otherCannotStart()) {
        m.title = tr("%1 is not finished").arg(other());
        m.body = tr("Copy %1 to %2 to finish it.").arg(booted(), other());
        m.notices.prepend({s.unfinished == QLatin1String("recipe") ? tr("A change into %1 did not finish").arg(other())
                                                                   : tr("A copy or update into %1 did not finish").arg(other()),
                           {tr("%1 cannot be started until this is finished. %2, which you are using, is untouched.")
                                .arg(other(), booted())},
                           true,
                           {}});
        m.actions = {suggestedCopy};
    } else if (!split && m.looking) {
        m.title = tr("Looking at %1").arg(other());
        m.body = tr("recab compares the files of %1 with how they were when A and B were last the same.").arg(other());
        m.actions = {copy};
    } else if (unknown) {
        m.title = tr("recab cannot tell how A and B compare");
        const QString why = whyUnknown();
        m.body = why.isEmpty() ? tr("There is no record yet of when they were last the same. Copy %1 to %2 once, and recab "
                                    "can tell from then on.")
                                     .arg(booted(), other())
                               : why;
        Act quietFiles = files;
        quietFiles.tone = Act::Quiet;
        m.actions = {quietFiles, startOlder, suggestedCopy};
    } else if (!split) {
        m.title = s.byHandChecked ? tr("A and B are the same") : tr("A and B have the same programs");
        m.body = tr("You are using %1. Changes go into %2, so there is always one that works.").arg(booted(), other());
        Act boneFiles = files;
        boneFiles.tone = files.enabled ? Act::Bone : Act::Auto;
        m.actions = {boneFiles, copy,
                     {tr("Put the newest release in %1").arg(other()), [this] { startUpdate(false); }, true, true, {},
                      files.enabled ? Act::Line : Act::Auto}};
        if (m.notices.isEmpty()) {
            m.panel = HomeModel::Empty;
            m.emptyTitle = tr("Nothing is different");
            m.emptyWords = tr("Ask your AI for a change, or change files in %1 yourself. Whatever is different shows up here.")
                               .arg(other());
        }
    } else if (!mine.isEmpty() && !its.isEmpty()) {
        m.title = tr("A and B each have changes the other does not");
        m.body = hasRelease(its)
                     ? tr("%1 holds another release, waiting to be started. Copying %2 to %1 removes that release.")
                           .arg(other(), booted())
                     : tr("Copying %1 to %2 can keep what only %2 has.").arg(booted(), other());
        m.actions = {startOlder, suggestedCopy};
    } else if (!its.isEmpty()) {
        m.title = tr("%1 has %2 to try").arg(other(), changesWords(its.size()));
        m.body = tr("Restart to use %1. If it does not start, this computer starts %2 again by itself.").arg(other(), booted());
        m.actions = {copy, {tr("Restart into %1").arg(other()), [this] { boot(false, false); }, true, true, {},
                            // Not red while the page says it should not be started.
                            s.otherUnhealthy() ? Act::Auto : Act::Main}};
    } else {
        m.title = tr("%1 is older than %2").arg(other(), booted());
        m.body = tr("It is your way back, until you copy %1 to it.").arg(booted());
        m.actions = {startOlder, suggestedCopy};
    }
}

void Window::chooseModel(HomeModel &m)
{
    m.choosing = true;
    const bool cannotTell = plan_.cannotTell();
    if (cannotTell) {
        m.title = tr("Overwrite %1?").arg(other());
        m.body = tr("recab cannot tell what %1 has of its own. Copying %2 to %1 overwrites what is in %1.")
                     .arg(other(), booted());
        m.panel = HomeModel::Empty;
        m.emptyTitle = tr("What only %1 has cannot be listed").arg(other());
        m.emptyWords = tr("If something in %1 matters, look at its files first.").arg(other());
    } else {
        m.title = tr("%1 and %2 changed the same thing").arg(booted(), other());
        m.body = tr("Keep one of each. The rest of what %1 has of its own stays.").arg(other());
    }
    for (const CopyItem &item : std::as_const(plan_.items)) {
        if (item.fate != QLatin1String("clash") || item.id == QLatin1String("root"))
            continue;
        const Change &c = item.change;
        RowModel r = row(c);
        r.key = QStringLiteral("clash ") + item.id;
        r.what = c.byHand ? tr("changed by hand in both") : tr("changed in both");
        r.open = false;
        r.openLabel.clear();
        r.lines.clear();
        const QString picked = picks_.value(item.id, booted());
        // What recab says of a side can be a sentence, with a path in it.
        const bool stacked = !c.byHand && std::max(item.a.words.size(), item.b.words.size()) > 20;
        for (const QString &letter : {booted(), other()}) {
            const ClashSide &side = letter == QLatin1String("A") ? item.a : item.b;
            const QString words = stacked                             ? tr("From %1").arg(letter)
                                  : c.byHand || side.words.isEmpty() ? tr("from %1").arg(letter)
                                                                     : tr("%1 from %2").arg(side.words, letter);
            const QString id = item.id;
            r.sides << RowModel::Side{words, picked == letter, [this, id, letter] {
                                          picks_[id] = letter;
                                          draw();
                                      },
                                      stacked ? side.words : QString()};
            for (const QString &line : side.lines)
                r.lines << qMakePair(letter, line);
        }
        if (!r.lines.isEmpty()) {
            r.open = open_.contains(r.key);
            r.openLabel = r.open ? tr("Hide") : tr("Compare");
            const QString key = r.key;
            r.toggle = [this, key] {
                if (!open_.remove(key))
                    open_.insert(key);
                draw();
            };
        }
        m.rows << r;
    }
    // What the other root has of its own, then what comes with the copy.
    for (const char *fate : {"put_back", "copied", "same"})
        for (const CopyItem &item : std::as_const(plan_.items)) {
            if (item.fate != QLatin1String(fate))
                continue;
            RowModel r = row(item.change);
            r.where = item.fate == QLatin1String("copied")     ? tr("Copied from %1").arg(booted())
                      : item.fate == QLatin1String("put_back") ? tr("Only in %1").arg(other())
                                                               : tr("The same in both");
            m.rows << r;
        }

    m.actions = {{tr("Cancel"), [this] {
                      view_ = View::Auto;
                      draw();
                  }, false, true, {}, Act::Quiet}};
    const auto go = [this] {
        RecabClient::Takes takes;
        for (const QString &id : plan_.clashes())
            takes << qMakePair(picks_.value(id, booted()), id);
        if (planForUpdate_)
            runUpdate(planReinstall_, takes);
        else
            runCopy(takes);
    };
    m.actions << Act{cannotTell ? tr("Overwrite %1").arg(other())
                     : planForUpdate_ ? tr("Put the release in %1").arg(other())
                                      : tr("Copy %1 to %2").arg(booted(), other()),
                     go, true, true, {}, cannotTell ? Act::Main : Act::Auto};
}

void Window::jobModel(HomeModel &m)
{
    m.title = job_.title;
    m.body = job_.body;
    m.panel = HomeModel::Copy;
    m.copyWords = job_.words;
    m.copyStep = job_.words;
    m.percent = job_.percent;
    m.copyNotes = job_.notes;
    if (!run_)
        return;
    const bool stopping = run_->stopping();
    QString tip = tr("It stops after the current step.");
    if (!run_->stoppable() && !run_->stopPart().isEmpty())
        tip = tr("%1 cannot be stopped once begun. It takes up to %2 s.").arg(run_->stopPart()).arg(run_->stopSeconds());
    m.actions = {{stopping ? tr("Stopping...") : tr("Stop"),
                  [this] {
                      if (run_) {
                          run_->stop();
                          draw();
                      }
                  },
                  false, !stopping && run_->stoppable(), tip}};
}

void Window::drawSettings()
{
    if (!read_)
        return;
    const Status &s = status_;
    SettingsModel m;
    if (s.settings == QLatin1String("temporary"))
        m.notes << tr("This start uses the settings the system ships. Changes made now are lost at the next start.")
                       + (s.settingsReason.isEmpty() ? QString() : QLatin1Char(' ') + plain(s.settingsReason));
    else if (s.settings == QLatin1String("locked"))
        m.notes << tr("The settings are locked at this start%1. The accounts you made are not here. Restart; if they stay "
                      "locked, ask your agent.")
                       .arg(s.settingsReason.isEmpty() ? QString() : QStringLiteral(": ") + plain(s.settingsReason));
    else if (s.settings.isEmpty())
        m.notes << tr("This start did not say how the settings are kept.");
    QStringList aside;
    for (const QString &path : s.setAside.paths)
        if (path != QLatin1String("fstab"))
            aside << QStringLiteral("/etc/") + path;
    if (!aside.isEmpty())
        m.notes << tr("Set aside %1, because A and B each have their own: %2. They are in %3.")
                       .arg(s.setAside.thisBoot ? tr("at this start") : tr("at an earlier start"), aside.join(QStringLiteral(", ")),
                            s.setAside.folder);

    const QString later = tr("Happens at the next start");
    QSet<QString> shown; // requests said on a row
    for (const Status::SavePoint &point : s.savePoints) {
        const QString name = point.name, date = when(point.savedAt);
        SettingRow r{tr("Saved by you"), date, tr("Bring back"), nullptr};
        if (s.requested(QStringLiteral("restore ") + name)) {
            shown << QStringLiteral("restore ") + name;
            r.words = later;
            r.label.clear();
        } else {
            r.go = [this, name, date] {
                settingBar_ = tr("Bring back the settings");
                settingHead_ = tr("Changes to settings since %1 are given up").arg(date);
                settingBody_ = tr("At the next start the settings are as they were then, a changed password too. The settings you "
                                  "have now are set aside, not deleted.");
                settingGoWords_ = tr("Bring back");
                settingGo_ = [this, name] { settingsRequest(tr("The settings were not brought back"), [this, name] { return client_.settingsRestore(name); }); };
                warn(Warn::Setting);
            };
        }
        m.saved << r;
    }
    const ReleaseState &installed = release_->state();
    for (qsizetype i = 0; i < s.saved.size(); ++i) {
        const Status::Saved &saved = s.saved[i];
        const bool current = saved.serial > 0 && saved.serial == installed.installedSerial && !installed.installedVersion.isEmpty();
        const QString release = current ? tr("release %1").arg(installed.installedVersion) : tr("release serial %1").arg(saved.serial);
        const QString name = saved.name;
        SettingRow r{i == 0 ? tr("Before the last release") : tr("Before %1").arg(release),
                     tr("Saved before %1 was installed").arg(release), tr("Bring back"), nullptr};
        if (s.requested(QStringLiteral("restore ") + name)) {
            shown << QStringLiteral("restore ") + name;
            r.words = later;
            r.label.clear();
        } else {
            r.go = [this, name, release] {
                settingBar_ = tr("Bring back the settings");
                settingHead_ = tr("Changes to settings since %1 was installed are given up").arg(release);
                settingBody_ = tr("At the next start the settings are as they were before it, a changed password too. The settings "
                                  "you have now are set aside, not deleted.");
                settingGoWords_ = tr("Bring back");
                settingGo_ = [this, name] { settingsRequest(tr("The settings were not brought back"), [this, name] { return client_.settingsRestore(name); }); };
                warn(Warn::Setting);
            };
        }
        m.saved << r;
    }
    m.savedEmpty = tr("No settings are saved yet.");

    for (const HiddenSetting &h : std::as_const(hidden_)) {
        if (!hiddenKnown_)
            break;
        const QString relative = etcRelative(h.path), path = h.path;
        SettingRow r{settingName(relative),
                     h.kind == QLatin1String("whiteout") ? tr("%1 (you removed it)").arg(relative)
                     : h.kind == QLatin1String("opaque") ? tr("%1 (your folder hides the files in it)").arg(relative)
                                                         : relative,
                     tr("Use the original"), nullptr};
        if (s.requested(QStringLiteral("reset ") + relative)) {
            shown << QStringLiteral("reset ") + relative;
            r.words = later;
            r.label.clear();
        } else {
            r.go = [this, path, relative] {
                settingBar_ = tr("Use the original");
                settingHead_ = tr("Your version of %1 is set aside").arg(relative);
                settingBody_ = tr("At the next start the file the system ships is used again. Your version is kept in "
                                  "/var/lib/recab/etc/set-aside, not deleted.");
                settingGoWords_ = tr("Use the original");
                settingGo_ = [this, path] { settingsRequest(tr("The setting was not changed"), [this, path] { return client_.settingsReset(path); }); };
                warn(Warn::Setting);
            };
        }
        m.changed << r;
    }
    for (const QString &request : s.requests) {
        if (shown.contains(request))
            continue;
        if (request.startsWith(QLatin1String("reset ")))
            m.notes << tr("At the next start your change to /etc/%1 is taken away.").arg(request.mid(6));
        else
            m.notes << tr("At the next start: %1").arg(request);
    }
    m.looking = compareRun_ != nullptr;
    m.changedEmpty = hiddenKnown_                  ? tr("Nothing you changed hides a file the system ships.")
                     : compare_ == Look::Idle ? tr("Not looked for yet.")
                                              : compareProblem_;
    if (!hiddenKnown_ && !compareRun_) {
        m.changedActions << Act{compare_ == Look::Failed ? tr("Try again") : tr("Look"), [this] {
                                    compare_ = Look::Idle;
                                    startCompare();
                                    drawSettings();
                                }};
        if (compare_ == Look::Failed) {
            const QString problem = compareSaid_;
            m.changedActions << Act{tr("Copy for agent"), [problem] { QApplication::clipboard()->setText(problem); }};
        }
    }
    m.save = {tr("Save the settings now"), [this] {
                  afterLooking([this] {
                      command(client_.settingsSave(), [this](Run *run, bool ok, const QString &said) {
                          if (declined(run))
                              return;
                          if (!ok) {
                              showOutput(tr("The settings were not saved"), said, {}, true);
                              return;
                          }
                          QStringList notes;
                          for (const QJsonValue &note : QJsonDocument::fromJson(run->answer()).object()["notes"].toArray())
                              notes << note.toString();
                          notes = plain(notes);
                          frame_->flash(notes.isEmpty() ? tr("The settings were saved.") : notes.join(QLatin1Char(' ')));
                      });
                  });
              },
              true, !run_};
    settings_->show(m);
}

void Window::drawUpdates()
{
    updates_->show(read_ ? other() : tr("the other root"), installed_, installedNote_, run_ != nullptr);
}

void Window::drawDialog()
{
    if (warn_ == Warn::None)
        return;
    WarnModel w;
    if (warn_ == Warn::Setting) {
        w.bar = settingBar_;
        w.head = settingHead_;
        w.body = settingBody_;
        w.actions = {{settingGoWords_, [this] {
                          const auto go = std::exchange(settingGo_, nullptr);
                          closeDialog();
                          if (go)
                              go();
                      }}};
        dialog_->show(w);
        return;
    }
    for (const Change &c : status_.changesOf(booted()))
        w.missing << qMakePair(changeName(c), changeWords(c));
    w.waiting = lookRun_ != nullptr || compareRun_ != nullptr;
    if (!w.waiting && look_ != Look::Idle) {
        w.problem = lookProblem_;
        w.again = [this] {
            startLook(true);
            drawDialog();
        };
    }
    // recab has looked and could not list everything: the choice is still the person's.
    w.partial = !w.waiting && look_ != Look::Declined && !status_.byHandChecked && !status_.otherCannotStart()
                && !status_.copyUnfinished();
    const bool unknown = status_.relation == QLatin1String("unknown");
    const QString why = unknown || w.partial ? whyUnknown() : QString();
    const QString reason = why.isEmpty() ? QString() : QLatin1Char(' ') + why;
    w.bar = tr("Start %1").arg(other());
    w.head = tr("%1 is older than %2").arg(other(), booted());
    w.body = tr("These are in %1, but not in %2. If you start %2 now, you will not have them until you go back to %1.")
                 .arg(booted(), other());
    if (unknown) {
        w.head = tr("%1 may be older than %2").arg(other(), booted());
        w.body = (w.missing.isEmpty()
                      ? tr("recab cannot list what %1 lacks.").arg(other())
                      : tr("These are in %1, but may not be in %2. If you start %2 now, you may not have them until you go "
                           "back to %1.")
                            .arg(booted(), other()))
                 + reason;
    }
    w.booted = booted();
    w.other = other();
    w.actions = {{tr("Start the older %1").arg(other()), [this] {
                      closeDialog();
                      boot(true, false);
                  }},
                 {tr("Copy %1 to %2 first").arg(booted(), other()), [this] {
                      closeDialog();
                      startCopy();
                  }, true}};
    dialog_->show(w);
}

// ---------------------------------------------------------------- Doing

void Window::warn(Warn kind)
{
    if (run_ || !read_)
        return;
    warn_ = kind;
    if (kind == Warn::Start) {
        // What is missing is looked for again, now: files may have changed since.
        look_ = Look::Idle;
        // Comparing settings holds recab's lock: it is ended first.
        if (compareRun_)
            afterLooking([this] {
                if (warn_ != Warn::None && !status_.otherCannotStart())
                    startLook(true);
                drawDialog();
            });
        else if (!status_.otherCannotStart())
            startLook(true);
    }
    drawDialog();
}

void Window::closeDialog()
{
    warn_ = Warn::None;
    settingGo_ = nullptr;
    dialog_->hide();
}

void Window::command(Run *run, std::function<void(Run *, bool, const QString &)> then)
{
    run_ = run;
    connect(run, &Run::finished, this, [this, run, then](bool ok) {
        run_ = nullptr;
        run->deleteLater();
        QString said = ok ? QString::fromUtf8(run->answer()).trimmed() : run->problem();
        if (!ok && said.isEmpty())
            said = tr("recab stopped without saying why.");
        then(run, ok, said);
        if (closeAfterStop_) {
            closing_ = true;
            close();
            return;
        }
        reload();
        if (stack_->currentWidget() != output_)
            draw();
    });
    run->start();
}

void Window::showOutput(const QString &title, const QString &said, QStringList lines, bool failed, const QString &after,
                        bool stopped)
{
    QString words = said;
    if (failed && namesCommand(said)) {
        lines << said.split(QLatin1Char('\n'));
        words = plain(said);
        if (words.isEmpty())
            words = tr("recab did not go on.");
        words += QLatin1Char(' ') + tr("What recab said is under Output.");
    }
    if (!after.isEmpty())
        words += QStringLiteral("\n\n") + after;
    boot_->hide();
    output_->show(title, words, lines, failed, stopped);
    frame_->select("home");
    showPage(output_);
}

void Window::openFiles()
{
    opened_ = status_.otherMount;
    // A picture run does not open the person's file manager.
    if (!pictureMode() && !QDesktopServices::openUrl(QUrl::fromLocalFile(opened_)))
        frame_->flash(tr("No file manager opened. The files of %1 are in %2.").arg(other(), opened_));
}

void Window::startCopy()
{
    runCopy({});
}

void Window::startUpdate(bool reinstall)
{
    if (read_) {
        runUpdate(reinstall, {});
        return;
    }
    // Which root takes it is not known yet: both are read, with the password, and then it goes in.
    showPage(home_);
    reload(true);
    if (reading_)
        connect(reading_, &Run::finished, this, [this, reinstall] { runUpdate(reinstall, {}); });
}

void Window::runCopy(const RecabClient::Takes &takes)
{
    if (run_ || !read_)
        return;
    Job job;
    job.kind = QStringLiteral("copy");
    job.title = tr("Copying %1 to %2").arg(booted(), other());
    job.body = tr("You can keep using %1. %2 cannot be started until this is finished.").arg(booted(), other());
    job.words = tr("%1 goes into %2").arg(booted(), other());
    releaseWaiting_ = hasRelease(status_.changesOf(other()));
    releaseRemoved_ = false;
    showPage(home_);
    afterLooking([this, job, takes] { startJob(client_.copy(takes), job); });
}

void Window::runUpdate(bool reinstall, const RecabClient::Takes &takes)
{
    if (run_ || !read_)
        return;
    Job job;
    job.kind = QStringLiteral("update");
    job.reinstall = reinstall;
    job.title = reinstall ? tr("Reinstalling the release in %1").arg(other())
                          : tr("Putting the newest release in %1").arg(other());
    job.body = tr("You can keep using %1. %2 cannot be started until this is finished.").arg(booted(), other());
    job.words = tr("Then the release goes into %1").arg(other());
    upToDate_.clear();
    menu_.clear();
    releaseRemoved_ = false;
    showPage(home_);
    afterLooking([this, job, reinstall, takes] { startJob(client_.update(reinstall, takes), job); });
}

void Window::startJob(Run *run, const Job &job)
{
    closeDialog();
    job_ = job;
    run_ = run;
    view_ = View::Job;
    frame_->select("home");
    showPage(home_);
    connect(run, &Run::event, this, &Window::jobEvent);
    connect(run, &Run::output, this, [this](const QString &line) {
        job_.output << line;
        // recab's own words, under the bar.
        if (const QString words = plain(line.startsWith(QLatin1String("recab: ")) ? line.mid(7) : line); !words.isEmpty())
            job_.notes = {words};
        home_->progress(job_.percent, job_.words, job_.notes);
    });
    connect(run, &Run::stoppabilityChanged, this, &Window::draw);
    connect(run, &Run::finished, this, [this, run](bool ok) { jobDone(run, ok); });
    run->start();
    draw();
}

void Window::jobEvent(const QJsonObject &e)
{
    const QString kind = e["event"].toString();
    if (kind == QLatin1String("progress")) {
        const double done = e["done"].toDouble(), total = e["total"].toDouble();
        if (total > 0) {
            const int part = int(qMin(done, total) * 100 / total);
            // In a numbered step it fills that step's share; a step may fetch several files, so the bar does not go back.
            job_.percent = job_.of > 0 ? qMax(job_.percent, ((job_.n - 1) * 100 + part) / job_.of) : part;
        }
    } else if (kind == QLatin1String("plan")) {
        job_.plan.clear();
        for (const QJsonValue &step : e["steps"].toArray())
            job_.plan << qMakePair(step.toArray().at(0).toString(), step.toArray().at(1).toString());
    } else if (kind == QLatin1String("step") && e.contains("n")) {
        // `update`: "Step 2 of 5: ..."
        const int n = e["n"].toInt(), of = e["of"].toInt();
        const QString line = of > 0 ? tr("Step %1 of %2: %3").arg(n).arg(of).arg(e["text"].toString()) : e["text"].toString();
        job_.output << line;
        job_.notes = {line};
        job_.n = n;
        job_.of = of;
        job_.percent = of > 0 ? (n - 1) * 100 / of : -1;
    } else if (kind == QLatin1String("step")) {
        // `copy` says which step runs, not how far it is: the bar only moves.
        for (qsizetype i = 0; i < job_.plan.size(); ++i)
            if (job_.plan[i].first == e["step"].toString() && e["status"].toString() == QLatin1String("running")) {
                const QString line = tr("Step %1 of %2: %3").arg(i + 1).arg(job_.plan.size()).arg(job_.plan[i].second);
                job_.output << line;
                job_.notes = {line};
            }
    } else if (kind == QLatin1String("output")) {
        job_.output << e["line"].toString();
        job_.notes = plain(QStringList{e["line"].toString()});
    } else if (kind == QLatin1String("note")) {
        job_.output << e["text"].toString();
        job_.notes = plain(QStringList{e["text"].toString()});
    } else if (kind == QLatin1String("hidden_settings")) {
        hidden_ = hiddenSettings(e["entries"]);
        hiddenKnown_ = true;
        installed_ = e["version"].toString();
        for (const HiddenSetting &h : std::as_const(hidden_))
            job_.output << tr("Your setting %1 hides a file release %2 ships.").arg(h.path, installed_);
    } else if (kind == QLatin1String("done")) {
        job_.done = e;
    } else if (kind == QLatin1String("failed")) {
        const QString error = e.contains("error") ? e["error"].toString() : e["message"].toString();
        if (!error.isEmpty() && !job_.said.contains(error))
            job_.said += error + QLatin1Char('\n');
    }
    home_->progress(job_.percent, job_.words, job_.notes);
}

void Window::jobDone(Run *run, bool ok)
{
    run_ = nullptr;
    run->deleteLater();
    view_ = View::Auto;
    look_ = Look::Idle;
    full_.clear();
    QString reason = job_.said.trimmed();
    if (reason.isEmpty())
        reason = run->failure()["error"].toString();
    if (reason.isEmpty())
        reason = run->problem();
    if (reason.isEmpty())
        reason = tr("recab stopped without saying why.");
    if (closeAfterStop_) {
        closing_ = true;
        close();
        return;
    }
    if (ok) {
        if (job_.kind == QLatin1String("copy")) {
            releaseRemoved_ = releaseWaiting_;
            // What the release that is gone ships no longer counts, and it is not in the other root any more.
            if (releaseRemoved_) {
                hiddenKnown_ = false;
                installed_.clear();
                installedNote_.clear();
                menu_.clear();
                menuVersion_.clear();
            }
            // Nothing to do: recab says why.
            const QJsonObject answer = QJsonDocument::fromJson(run->answer()).object();
            QStringList notes;
            for (const QJsonValue &note : answer["notes"].toArray())
                notes << note.toString();
            notes = plain(notes);
            if (!notes.isEmpty() && answer["changed"].isBool() && !answer["changed"].toBool())
                frame_->flash(notes.join(QLatin1Char(' ')));
        }
        if (job_.kind == QLatin1String("update")) {
            const QString version = job_.done["version"].toString();
            if (job_.done["up_to_date"].toBool()) {
                upToDate_ = version;
            } else {
                installed_ = version;
                installedNote_ = tr("Release %1 is already in %2.").arg(version, other());
                if (job_.done["next_boot"].toString() == QLatin1String("choose-in-menu")) {
                    menuVersion_ = version;
                    menu_ = plain(job_.done["menu"].toString());
                    if (menu_.isEmpty())
                        menu_ = tr("It was not picked for the next start. Restart, and choose it in the boot menu.");
                }
            }
        }
        draw();
        reload();
        return;
    }
    if (declined(run)) {
        frame_->flash(tr("The administrator password was not given. Nothing was changed."));
        draw();
        reload();
        return;
    }
    QStringList output = job_.output;
    const int code = run->exitCode();
    // Clashes stopped it before anything was written: the error carries the plan.
    if (code == 21 && run->failure()["plan"].isObject()) {
        QString problem;
        const CopyPlan plan = CopyPlan::fromJson(run->failure()["plan"].toObject(), &problem);
        if (!plan.clashes().isEmpty()) {
            plan_ = plan;
            planForUpdate_ = job_.kind == QLatin1String("update");
            planReinstall_ = job_.reinstall;
            picks_.clear();
            open_.clear();
            view_ = View::Choose;
            showPage(home_);
            draw();
            reload();
            return;
        }
    }
    const bool copying = job_.kind == QLatin1String("copy");
    const QString title = run->stopped() ? tr("It was stopped") : copying ? tr("The copy stopped") : tr("The update stopped");
    // The programs a copy could not put back, as recab names them; the booted root's answer
    // leaves one out.
    QStringList left;
    if (copying && code == 22) {
        static const QRegularExpression named(QStringLiteral("^(\\S+) was not carried over: "),
                                              QRegularExpression::MultilineOption);
        for (auto it = named.globalMatch(reason); it.hasNext();)
            left << it.next().captured(1);
        left.removeDuplicates();
    }
    const QString untouched = tr("%1, which you are using, was not changed.").arg(booted());
    if (run->stopped()) {
        // How far it got is not known here: the reload says whether the other root is unfinished.
        showOutput(title, untouched + QLatin1Char(' ') + tr("Go back to see how %1 is now.").arg(other()), output, true, {}, true);
        reload();
        return;
    }
    if (copying && code == 22) {
        // No program named: something else stopped it, and recab says what.
        QString words = left.isEmpty()
            ? reason
            : tr("%1 could not be put back into %2, so %2 cannot be started yet. Its changes are saved, and %3, which "
                 "you are using, was not changed.")
                  .arg(left.join(tr(" and ")), other(), booted());
        QStringList offers;
        for (const QString &name : std::as_const(left))
            offers << tr("\u201cLeave out %1\u201d finishes without it.").arg(name);
        offers << tr("\u201cFinish copying\u201d tries again.");
        words += QStringLiteral("\n\n") + offers.join(QLatin1Char(' '));
        output << reason.split(QLatin1Char('\n'));
        showOutput(title, words, output, true);
        for (const QString &name : std::as_const(left)) {
            const QString id = QStringLiteral("package:") + name;
            if (QPushButton *b = output_->offer(tr("Leave out %1").arg(name)))
                connect(b, &QPushButton::clicked, this, [this, id] { runCopy({qMakePair(booted(), id)}); }, Qt::QueuedConnection);
        }
        if (QPushButton *b = output_->offer(tr("Finish copying")))
            connect(b, &QPushButton::clicked, this, [this] { runCopy({}); }, Qt::QueuedConnection);
        reload();
        return;
    }
    QString shown = reason;
    // A clash that was not asked about when this was started.
    if (code == 21 && reason.contains(QLatin1String("--take"))) {
        output << reason.split(QLatin1Char('\n'));
        shown = tr("A and B changed the same thing differently, so nothing was written. Try again to choose which to keep.");
    }
    showOutput(title, shown, output, true, untouched + QLatin1Char(' ') + tr("Go back and try again, or copy this for your agent."));
    reload();
}

void Window::boot(bool older, bool unchecked)
{
    if (run_ || !read_)
        return;
    const QString letter = other(), back = booted();
    // The page stays while the password is asked for; "Starting B" comes once B is picked.
    wait(client_.asksPassword() ? tr("Waiting for the administrator password to start %1...").arg(letter)
                                : tr("Picking %1...").arg(letter));
    showPage(home_);
    draw();
    afterLooking([this, older, unchecked, letter, back] {
        draw();
        command(client_.bootOther(older, unchecked), [this, older, letter, back](Run *run, bool ok, const QString &said) {
            if (ok) {
                // Picked: now restart, once this run is over.
                const QString promise = tr("If %1 does not start, this computer starts %2 again by itself.").arg(letter, back);
                QMetaObject::invokeMethod(this, [this, letter, promise] { restart(letter, promise); }, Qt::QueuedConnection);
                return;
            }
            wait(QString());
            if (declined(run))
                return;
            if (run->timedOut()) {
                showOutput(tr("recab gave no answer"), said, {}, true);
                return;
            }
            if (run->exitCode() == 20) {
                showOutput(tr("%1 cannot be picked from here").arg(letter), said, {}, true);
                return;
            }
            showOutput(tr("%1 was not started").arg(letter), said, {}, true);
            if (RecabClient::otherRefused(run->exitCode(), said)) {
                if (QPushButton *b = output_->offer(tr("Start it anyway")))
                    connect(b, &QPushButton::clicked, this, [this, older] { boot(older, true); }, Qt::QueuedConnection);
                if (QPushButton *b = output_->offer(tr("Copy %1 to %2").arg(back, letter)))
                    connect(b, &QPushButton::clicked, this, [this] { startCopy(); }, Qt::QueuedConnection);
            }
        });
    });
}

void Window::restart(const QString &letter, const QString &promise)
{
    if (run_)
        return;
    Run *login = client_.loginReboot();
    if (!login) {
        restartAsRoot(letter, promise);
        return;
    }
    wait(QString());
    boot_->start(letter, promise);
    afterLooking([this, login, letter, promise] {
        command(login, [this, letter, promise](Run *, bool ok, const QString &) {
            if (ok)
                return; // the screen stays: the computer is going down
            // Not shown: the restart as root is still to be tried.
            boot_->hide();
            wait(client_.asksPassword() ? tr("Waiting for the administrator password to restart the computer...")
                                        : tr("Restarting the computer..."));
            QMetaObject::invokeMethod(this, [this, letter, promise] { restartAsRoot(letter, promise); }, Qt::QueuedConnection);
        });
    });
}

void Window::restartAsRoot(const QString &letter, const QString &promise)
{
    if (run_)
        return;
    wait(client_.asksPassword() ? tr("Waiting for the administrator password to restart the computer...")
                                : tr("Restarting the computer..."));
    showPage(home_);
    draw();
    afterLooking([this, letter, promise] {
        command(client_.reboot(), [this, letter, promise](Run *run, bool ok, const QString &said) {
            wait(QString());
            if (ok) {
                boot_->start(letter, promise); // the computer is going down
                return;
            }
            if (!declined(run))
                showOutput(tr("The computer did not restart"), said, {}, true);
        });
    });
}

void Window::keep()
{
    if (run_ || !read_)
        return;
    showPage(home_);
    afterLooking([this] {
        command(client_.keep(), [this](Run *run, bool ok, const QString &said) {
            if (declined(run))
                return;
            if (!ok) {
                showOutput(tr("%1 was not kept").arg(booted()), said, {}, true);
                return;
            }
            showPage(home_);
        });
    });
}

void Window::settingsRequest(const QString &title, std::function<Run *()> run)
{
    afterLooking([this, title, run] {
        command(run(), [this, title](Run *r, bool ok, const QString &said) {
            if (!ok && !declined(r))
                showOutput(title, said, {}, true);
            else if (ok)
                frame_->flash(tr("It takes effect at the next start."));
        });
    });
}

// ---------------------------------------------------------------- Closing the window

void Window::closeEvent(QCloseEvent *event)
{
    if (closing_ || !run_ || view_ != View::Job) {
        QMainWindow::closeEvent(event);
        return;
    }
    // Closing would end the change without a word: ask first, with what is true.
    event->ignore();
    askClose();
}

void Window::askClose()
{
    if (closeBox_) {
        closeBox_->raise();
        return;
    }
    auto *box = closeWhileRunningBox(this, job_.title + tr(" is still running."),
                                     tr("If you stop it, it ends after the current step. %1 is not changed.").arg(booted()),
                                     QString(), run_->stoppable(), run_->stopPart(), run_->stopSeconds());
    closeBox_ = box;
    connect(closeBoxAcceptButton(box), &QAbstractButton::clicked, this, [this] { stopAndClose(); });
    box->open();
}

// The window closes when the change has ended: a privileged change ends at its
// next safe point.
void Window::stopAndClose()
{
    if (!run_) {
        closing_ = true;
        close();
        return;
    }
    closeAfterStop_ = true;
    frame_->setStatus(run_->stoppable() ? tr("Stopping it, then closing...") : tr("Closing when it is done..."));
    run_->stop();
}
