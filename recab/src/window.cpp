#include "window.h"

#include "blood/blood.h"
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

// Units that failed, as a person would call them: "Bluetooth and Cups".
QString serviceNames(const QStringList &units)
{
    QStringList names;
    for (QString unit : units) {
        if (unit.endsWith(QLatin1String(".service")))
            unit.chop(8);
        if (!unit.isEmpty())
            unit[0] = unit[0].toUpper();
        names << unit;
    }
    return names.join(QObject::tr(" and "));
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
        if (understood) {
            if (compare && !passwordKept())
                password_ = asked_;
            take(status);
            return;
        }
        // Not a fault: only the administrator may read here, and the password
        // is still to be asked, or the person closed the dialog that asked.
        const bool ask = client_.asksPassword() && (compare ? declined(run) : permission);
        if (ask && !compare && passwordKept()) {
            QMetaObject::invokeMethod(this, [this] { reload(true); }, Qt::QueuedConnection);
            return;
        }
        if (ask && read_) {
            // What is shown stays; "Look" asks when the person wants it.
            status_.notLooked();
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
    if (!status_.byHandChecked && canLook(status_.otherState) && look_ == Look::Idle && passwordKept() && !run_)
        startLook();
    draw();
}

QString Window::usualStatus() const
{
    return status_.otherMount.isEmpty() ? tr("You are using %1. It is locked, and %2 is not mounted.").arg(booted(), other())
                                        : tr("You are using %1. It is locked, and %2 is open.").arg(booted(), other());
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
        // It could be read but the files not compared, and the state does not explain that.
        if (!status_.byHandChecked && canLook(status_.otherState)) {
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
    compareRun_ = client_.settingsHidden();
    Run *run = compareRun_;
    connect(run, &Run::finished, this, [this, run](bool ok) {
        compareRun_ = nullptr;
        run->deleteLater();
        const QJsonObject answer = QJsonDocument::fromJson(run->answer()).object();
        const QJsonValue entries = answer["entries"].isArray() ? answer["entries"] : answer["hidden_settings"];
        if (ok && entries.isArray()) {
            hidden_ = hiddenSettings(entries);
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

// What the table (states.h) needs besides the two states, in words for a person.
RootFacts Window::facts() const
{
    const Status &s = status_;
    RootFacts f;
    f.booted = booted();
    f.other = other();
    f.goesToOther = s.bootDefault == other();
    f.mine = int(s.changesOf(booted()).size());
    f.its = int(s.changesOf(other()).size());
    f.mounted = !s.otherMount.isEmpty();
    f.release = hasRelease(s.changesOf(other()));
    f.looking = lookRun_ != nullptr;
    f.failed = s.newFailures.isEmpty() ? tr("Something did not start.")
                                       : tr("%1 did not start.").arg(serviceNames(s.newFailures));
    if (f.goesToOther)
        f.failed += QLatin1Char(' ') + tr("It did start on %1.").arg(other());
    if (s.write) {
        f.what = s.write->what;
        f.running = s.write->running;
        f.version = s.write->release;
    }
    f.found = plain(s.otherProblems).join(QLatin1Char(' '));
    if (f.found.isEmpty())
        f.found = tr("The checks at this start found a problem.");
    f.tried = triedWords();
    f.why = whyUnknown();
    if (view_ == View::Job) {
        // What this window writes: `status` is read again when it is done.
        f.what = job_.kind == QLatin1String("update") ? WriteKind::Update : WriteKind::Copy;
        f.running = true;
        f.version.clear();
        f.again = job_.reinstall;
    }
    return f;
}

// What failed when the other one was started, and when.
QString Window::triedWords() const
{
    if (!status_.tried)
        return QString();
    const Status::Tried &t = *status_.tried;
    const QString names = serviceNames(t.failures), at = when(t.foundAt);
    if (t.restarted)
        return names.isEmpty() ? tr("It did not finish starting (%1).").arg(at)
                               : tr("It did not finish starting (%1). Not started: %2.").arg(at, names);
    return names.isEmpty() ? tr("Something did not start there (%1).").arg(at)
                           : tr("%1 did not start there (%2).").arg(names, at);
}

// The request for an agent: what the page says, then what recab said, as it said it.
QString Window::agentText(const StatePage &page) const
{
    const Status &s = status_;
    QStringList all{page.headline + QLatin1Char('.'), page.line};
    if (page.beside)
        all << page.beside->title + QLatin1String(". ") + page.beside->words;
    all << QString();
    all << tr("Root in use: %1. The other root: %2, %3.")
               .arg(booted(), other(), s.otherMount.isEmpty() ? tr("not mounted") : tr("mounted at %1").arg(s.otherMount));
    if (!s.newFailures.isEmpty())
        all << tr("Failed units on root %1: %2.").arg(booted(), s.newFailures.join(QStringLiteral(", ")));
    if (s.tried)
        all << tr("Root %1 was tried, found at %2. %3: %4.")
                   .arg(other(), s.tried->foundAt, s.tried->restarted ? tr("Its start did not finish, units") : tr("Failed units"),
                        s.tried->failures.isEmpty() ? tr("none named") : s.tried->failures.join(QStringLiteral(", ")));
    if (s.write && !s.write->since.isEmpty())
        all << tr("The write into root %1 began at %2.").arg(other(), s.write->since);
    if (s.write && !s.write->by.isEmpty())
        all << tr("What wrote: %1").arg(s.write->by);
    all += s.otherProblems;
    if (!s.relationNote.isEmpty())
        all << s.relationNote;
    return all.join(QLatin1Char('\n')).trimmed();
}

Act Window::act(Do what, const StatePage &page, const RootFacts &f)
{
    Act a{labelOf(what, f), nullptr};
    switch (what) {
    case Do::CopyForAgent: {
        const QString words = agentText(page);
        a.go = [words] { QApplication::clipboard()->setText(words); };
        break;
    }
    case Do::Copy:
        a.go = [this] { startCopy(); };
        if (page.beside && !page.beside->warn)
            a.tip = page.beside->title + QLatin1String(". ") + page.beside->words;
        break;
    case Do::Restart:
    case Do::StartAgain:
        a.go = [this] { startOther(); };
        break;
    case Do::StartOlder:
        a.go = [this] { warn(Warn::Start); };
        break;
    case Do::Files:
        a.go = [this] { openFiles(); };
        a.tip = status_.otherMount;
        break;
    case Do::Look:
        a.go = [this] {
            startLook(true);
            draw();
        };
        a.enabled = !lookRun_;
        a.tip = client_.asksPassword() ? tr("It asks for the administrator password") : QString();
        break;
    case Do::NewestRelease:
        a.go = [this] { startUpdate(false); };
        break;
    case Do::Keep:
        a.go = [this] { keep(); };
        break;
    }
    return a;
}

void Window::drawHome()
{
    HomeModel m;
    const RootFacts f = facts();
    const bool job = view_ == View::Job, choosing = view_ == View::Choose;
    const StatePage page = pageFor(status_.bootedState, job ? OtherState::BeingWritten : status_.otherState, f);
    m.bands.apart = !page.together;
    for (int i = 0; i < 2; ++i) {
        LaneModel &lane = m.bands.lanes[i];
        lane.letter = i == 0 ? QStringLiteral("A") : QStringLiteral("B");
        lane.booted = lane.letter == booted();
        const Under &under = lane.booted ? page.booted : page.other;
        lane.word = lane.booted ? tr("Locked") : f.mounted ? tr("Open") : tr("Not mounted");
        lane.note = under.words;
        lane.heart = under.heart;
        if (choosing && !lane.booted && !loss_ && !plan_.cannotTell()) {
            // What it will have.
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
            (lane.booted ? lane.full : lane.ring) = under.beats;
            // The words under the other letter have its number already.
            if (lane.booted && under.beats > 0)
                lane.side = changesWords(under.beats);
        }
    }
    if (choosing) {
        if (loss_)
            lossModel(m);
        else
            chooseModel(m);
        home_->show(m);
        return;
    }

    m.title = page.headline;
    m.body = page.line;
    m.failure = page.failure;
    if (page.beside) {
        NoticeModel n{page.beside->title, {page.beside->words}, page.beside->warn, {}};
        if (!run_)
            for (const Do what : page.beside->acts)
                n.actions << act(what, page, f);
        m.notices << n;
    }
    if (job) {
        jobModel(m);
        home_->show(m);
        return;
    }
    if (page.offered)
        notices(m, page);
    if (page.writing) {
        m.panel = HomeModel::Copy;
        m.copyWords = status_.write && !status_.write->since.isEmpty() ? tr("It began on %1.").arg(when(status_.write->since))
                                                                      : tr("It is not finished yet.");
        m.copyStep = m.copyWords;
    }
    if (page.listed) {
        for (const QString &letter : {booted(), other()})
            for (const Change &change : status_.changesOf(letter))
                m.rows << row(change);
        m.looking = f.looking;
    }
    // Nothing differs, and nothing else is to be said.
    if (page.together && status_.byHandChecked && !page.listed && m.notices.isEmpty()) {
        m.panel = HomeModel::Empty;
        m.emptyTitle = tr("Nothing is different");
        m.emptyWords = tr("Ask your AI for a change, or change files in %1 yourself. Whatever is different shows up here.")
                           .arg(other());
    }
    if (page.main) {
        Act main = act(*page.main, page, f);
        main.def = true;
        main.tone = page.red ? Act::Main : Act::Bone;
        m.actions << main;
    }
    for (qsizetype i = 0; i < page.also.size(); ++i) {
        Act one = act(page.also[i], page, f);
        one.tone = i == 2 || page.also[i] == Do::Files ? Act::Quiet : Act::Line;
        m.actions << one;
    }
    // The usual look has the main button at the right end.
    if (!bloodLook())
        std::reverse(m.actions.begin(), m.actions.end());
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

// The facts that change no state, each on its own.
void Window::notices(HomeModel &m, const StatePage &page)
{
    const Status &s = status_;
    if (s.settings == QLatin1String("temporary"))
        m.notices << NoticeModel{tr("This start uses the settings the system ships"),
                                 {tr("Changes to settings made now are lost at the next start.")},
                                 true,
                                 {}};
    if (s.startup == QLatin1String("inconclusive") && s.bootDefault == booted())
        m.notices << NoticeModel{tr("%1 did not finish starting").arg(booted()),
                                 {tr("The next start uses it all the same.")},
                                 true,
                                 {}};
    if (s.tried && s.tried->changedSince)
        m.notices << NoticeModel{tr("%1 did not start well before this change").arg(other()), {triedWords()}, false, {}};
    if (!s.setAside.fstab.isEmpty())
        m.notices << NoticeModel{
            tr("Your change to /etc/fstab was set aside"),
            {tr("It was set aside %1: %2.").arg(s.setAside.thisBoot ? tr("at this start") : tr("at an earlier start"), s.setAside.fstab),
             tr("Mounts belong to A and B each. Put the line into %1/etc/fstab and restart into %2.")
                 .arg(s.otherMount.isEmpty() ? QStringLiteral("/run/recab/other") : s.otherMount, other())},
            true,
            {}};
    if (const QStringList notes = plain(s.otherNotes); !notes.isEmpty())
        m.notices << NoticeModel{tr("About %1").arg(other()), notes, false, {}};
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
    else if ((s.startup == QLatin1String("made_default") || s.startup == QLatin1String("held_back"))
             && s.hiddenSettingsCount > 0)
        m.notices << NoticeModel{
            s.hiddenSettingsCount == 1 ? tr("1 of your settings hides a file this system ships")
                                       : tr("%1 of your settings hide files this system ships").arg(s.hiddenSettingsCount),
            {tr("You can use the original under Settings of both.")},
            true,
            {{tr("Settings of both"), [this] { frame_->choose("settings"); }}}};
    if ((s.bootedState == BootedState::HeldBack || s.otherState == OtherState::DidNotStart)
        && !s.saved.isEmpty())
        m.notices << NoticeModel{
            tr("Settings from before the last release are saved"),
            {tr("If a setting change caused the problem or clashes after going back, you can bring them back under Settings of both.")},
            false,
            {{tr("Settings of both"), [this] { frame_->choose("settings"); }}}};
    if (s.byHandChecked || !canLook(s.otherState) || lookRun_)
        return;
    NoticeModel n;
    n.warn = look_ != Look::Idle;
    if (page.main == Do::Look) {
        // The page says it, and has the button: only how the last look ended is left.
        if (look_ == Look::Idle)
            return;
        n.title = lookProblem_;
    } else {
        // recab still lists what its last look found: more may have changed since.
        const bool listed = std::any_of(s.changes.cbegin(), s.changes.cend(), [](const Change &c) { return c.byHand; });
        n.title = listed                ? tr("There may be more changes made by hand")
                  : look_ == Look::Idle ? tr("Changes made by hand were not looked for yet")
                                        : tr("Changes made by hand were not looked for");
        if (look_ != Look::Idle)
            n.words << lookProblem_;
        Act again = act(Do::Look, page, facts());
        if (look_ == Look::Failed)
            again.label = tr("Try again");
        n.actions << again;
    }
    if (look_ == Look::Failed) {
        const QString said = lookSaid_;
        n.actions << Act{tr("Copy for agent"), [said] { QApplication::clipboard()->setText(said); }};
    }
    m.notices << n;
}

// Why the two roots cannot be compared, and what makes it possible again.
QString Window::whyUnknown() const
{
    if (status_.relationNote.isEmpty())
        return tr("There is no record yet of when they were last the same. Copy %1 to %2 once, and recab can tell from then on.")
            .arg(booted(), other());
    const QString why = plain(status_.relationNote);
    // Where recab names a command for it, that is the button.
    if (why == status_.relationNote)
        return why;
    const QString way = !status_.byHandChecked && look_ == Look::Idle
        ? tr("\u201cLook\u201d reads both, and then recab can tell.")
        : tr("Copy %1 to %2, and recab can tell from then on.").arg(booted(), other());
    return why.isEmpty() ? way : why + QLatin1Char(' ') + way;
}

// What a copy erases, before it does.
void Window::lossModel(HomeModel &m)
{
    m.choosing = true;
    m.title = tr("Overwrite %1?").arg(other());
    if (loss_->unknown.isEmpty()) {
        m.body = tr("%1 becomes exactly %2. This is only in %1, and it will be gone:").arg(other(), booted());
        for (const Change &change : std::as_const(loss_->changes))
            m.rows << row(change);
    } else {
        m.body = tr("recab cannot tell what %1 has of its own. Copying %2 to %1 overwrites what is in %1.")
                     .arg(other(), booted());
        m.panel = HomeModel::Empty;
        m.emptyTitle = tr("What only %1 has cannot be listed").arg(other());
        m.emptyWords = tr("If something in %1 matters, look at its files first.").arg(other());
    }
    m.actions = {{tr("Cancel"), [this] {
                      view_ = View::Auto;
                      draw();
                  }, false, true, {}, Act::Quiet},
                 Act{tr("Overwrite %1").arg(other()), [this] { runCopy(true); }, true, true, {}, Act::Main}};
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
        runUpdate(planReinstall_, takes);
    };
    m.actions << Act{cannotTell ? tr("Overwrite %1").arg(other())
                                 : tr("Put the release in %1").arg(other()),
                     go, true, true, {}, cannotTell ? Act::Main : Act::Auto};
}

void Window::jobModel(HomeModel &m)
{
    m.output = true;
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
    w.partial = !w.waiting && look_ != Look::Declined && !status_.byHandChecked && canLook(status_.otherState);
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
    // Its checks found something: that is said here, and starting it from here is starting it all the same.
    const RootFacts f = facts();
    const bool found = status_.otherState == OtherState::ShouldNotStart;
    if (found) {
        w.head = tr("%1 should not be started").arg(other());
        w.body = f.found + (w.missing.isEmpty() ? QString() : QLatin1Char(' ') + tr("These are in %1, but not in %2.").arg(booted(), other()));
    }
    w.booted = booted();
    w.other = other();
    const StatePage page = pageFor(status_.bootedState, status_.otherState, f);
    w.underBooted = page.booted;
    w.underOther = page.other;
    w.mounted = f.mounted;
    w.actions = {{found ? tr("Start %1 anyway").arg(other()) : tr("Start the older %1").arg(other()), [this, found] {
                      closeDialog();
                      boot(true, found);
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
                if (warn_ != Warn::None && canLook(status_.otherState))
                    startLook(true);
                drawDialog();
            });
        else if (canLook(status_.otherState))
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
    if (run_ || !read_)
        return;
    showPage(home_);
    // With everything known the question needs no password. Else recab looks, and says what goes.
    afterLooking([this] {
        const QList<Change> its = status_.changesOf(other());
        const bool told = status_.byHandChecked && status_.relation != QLatin1String("unknown");
        if (told && !its.isEmpty())
            askLoss({its, {}});
        else
            runCopy(false);
    });
}

void Window::askLoss(const CopyLoss &loss)
{
    closeDialog();
    loss_ = loss;
    open_.clear();
    view_ = View::Choose;
    showPage(home_);
    draw();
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

void Window::runCopy(bool yes)
{
    if (run_ || !read_)
        return;
    Job job;
    job.kind = QStringLiteral("copy");
    job.title = tr("Copying %1 to %2").arg(booted(), other());
    job.words = tr("%1 goes into %2").arg(booted(), other());
    releaseWaiting_ = hasRelease(status_.changesOf(other()));
    releaseRemoved_ = false;
    showPage(home_);
    afterLooking([this, job, yes] { startJob(client_.copy(yes), job); });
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
    // It would erase something, and nothing was written: the error says what.
    if (code == 21 && run->failure()["loss"].isObject()) {
        askLoss(CopyLoss::fromJson(run->failure()["loss"].toObject()));
        reload();
        return;
    }
    // Clashes stopped an update before anything was written: the error carries the plan.
    if (code == 21 && run->failure()["plan"].isObject()) {
        QString problem;
        const CopyPlan plan = CopyPlan::fromJson(run->failure()["plan"].toObject(), &problem);
        if (!plan.clashes().isEmpty()) {
            plan_ = plan;
            loss_.reset();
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
    const QString untouched = tr("%1, which you are using, was not changed.").arg(booted());
    if (run->stopped()) {
        // How far it got is not known here: the reload says whether the other root is unfinished.
        showOutput(title, untouched + QLatin1Char(' ') + tr("Go back to see how %1 is now.").arg(other()), output, true, {}, true);
        reload();
        return;
    }
    if (copying && code == 22) {
        output << reason.split(QLatin1Char('\n'));
        showOutput(title, reason + QStringLiteral("\n\n") + tr("\u201cFinish copying\u201d tries again."), output, true);
        if (QPushButton *b = output_->offer(tr("Finish copying")))
            connect(b, &QPushButton::clicked, this, [this] { runCopy(false); }, Qt::QueuedConnection);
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

// "Restart into B", "Start B again".
void Window::startOther()
{
    if (status_.bootDefault == other())
        restart(other(), QString()); // the next start goes there by itself
    else if (!status_.changesOf(booted()).isEmpty() || status_.relation == QLatin1String("unknown"))
        warn(Warn::Start);
    else
        boot(false, false);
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
