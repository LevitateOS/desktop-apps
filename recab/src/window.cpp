#include "window.h"

#include "closeguard.h"
#include "pages.h"
#include "refresh.h"
#include "words.h"

#include <QCloseEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTime>
#include <QToolButton>

Window::Window(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("Recab"));

    stack_ = new QStackedWidget;
    roots_ = new RootsPage;
    output_ = new OutputPage;
    before_ = new BeforePage;
    install_ = new InstallPage;
    updates_ = new ReleaseCheck(this);
    roots_->setUpdates(updates_);
    for (QWidget *page : {static_cast<QWidget *>(roots_), static_cast<QWidget *>(output_), static_cast<QWidget *>(before_),
                          static_cast<QWidget *>(install_)})
        stack_->addWidget(page);
    setCentralWidget(stack_);

    connect(roots_, &RootsPage::copyOther, this, [this] { copyOther(); });
    connect(roots_, &RootsPage::startOther, this, &Window::startOther);
    connect(roots_, &RootsPage::doNotStartOther, this, &Window::doNotStartOther);
    connect(roots_, &RootsPage::startOtherAnyway, this, [this] { startOtherAnyway(); });
    connect(roots_, &RootsPage::keepThisRoot, this, [this] { keepRoot(); });
    connect(roots_, &RootsPage::restartNow, this, [this] { restart(); });
    connect(roots_, &RootsPage::readAgain, this, [this] { reload(); });
    connect(roots_, &RootsPage::readAsAdministrator, this, [this] {
        asRoot_ = true;
        reload();
    });
    connect(output_, &OutputPage::back, this, &Window::showRoots);
    connect(roots_, &RootsPage::installUpdate, this, [this] { installUpdate(); });
    connect(roots_, &RootsPage::reinstallUpdate, this, [this] { reinstallUpdate(); });
    connect(roots_, &RootsPage::resetSetting, this, [this](const QString &path) { resetSetting(path); });
    connect(roots_, &RootsPage::restoreSettings, this, [this](const QString &name) { restoreSettings(name); });
    connect(install_, &InstallPage::back, this, &Window::showRoots);
    connect(install_, &InstallPage::restartNow, this, [this] { restart(); });
    connect(install_, &InstallPage::ended, this, [this](bool ok, bool, const QString &version) {
        installing_ = false;
        if (closeAfterStop_) {
            closing_ = true;
            close();
            return;
        }
        if (ok && install_->upToDate()) {
            // Nothing was changed; the same release can still be put in on purpose.
            note_ = tr("Release %1 is up to date. Nothing was changed.").arg(version);
            const QString again = version.isEmpty() ? updateVersion_ : version;
            if (QPushButton *b = install_->addAction(tr("Reinstall %1").arg(again)))
                connect(b, &QPushButton::clicked, this, [this, again] { runUpdate(true, again, true, false); });
        } else if (ok) {
            handChanged_ = false;
            const QString root = updateRoot_.isEmpty() ? status_.other : updateRoot_;
            installedVersion_ = version;
            if (updateNextBoot_ == QLatin1String("choose-in-menu")) {
                installedNote_ = tr("Release %1 is already in root %2. It was not picked for the next boot: %3")
                                     .arg(version, root, updateMenu_);
                note_ = tr("Release %1 is in root %2. Choose it in the boot menu at the next start.").arg(version, root);
            } else {
                installedNote_ = tr("Release %1 is already in root %2. The next start uses it.").arg(version, root);
                note_ = tr("Release %1 is in root %2. It starts at the next boot, once.").arg(version, root);
            }
        } else if (RecabClient::waitsForKeep(updateExit_, updateSaid_)) {
            // recab writes nothing into the other root while the booted root is not kept.
            if (QPushButton *b = install_->addAction(tr("Keep this root")))
                connect(b, &QPushButton::clicked, this, [this] { keepRoot(true); });
        } else if (RecabClient::changedByHand(updateExit_, updateSaid_)) {
            handChanged_ = true;
            handKey_ = handKey(status_);
            // recab would not overwrite a root changed by hand: discarding those changes is a choice of its own.
            const QString again = updateVersion_;
            const bool reinstall = updateReinstall_;
            if (QPushButton *b = install_->addAction(tr("Discard the changes")))
                connect(b, &QPushButton::clicked, this, [this, again, reinstall] { runUpdate(true, again, reinstall, true); });
        }
        reload();
    });

    // The Before page: Cancel leaves everything as it was; the button does it.
    connect(before_, &BeforePage::cancelled, this, [this] {
        go_ = nullptr;
        showRoots();
    });
    connect(before_, &BeforePage::confirmed, this, [this] {
        const auto go = std::move(go_);
        go_ = nullptr;
        if (go)
            go();
    });

    // F5, and coming back to the window after a while: a terminal may have
    // changed the roots in the meantime.
    refresher_ = new Refresher(this, 20);
    connect(refresher_, &Refresher::asked, this, [this](bool byHand) {
        if (byHand || showingRoots())
            refresh();
        // What the daily check found, read again with the roots.
        if (!installing_)
            updates_->readFile();
    });
    auto *again = new QToolButton;
    again->setText(tr("Read again"));
    again->setToolTip(tr("Read the two roots again (F5)"));
    again->setAutoRaise(true);
    connect(again, &QToolButton::clicked, this, &Window::refresh);
    statusBar()->addPermanentWidget(again);

    updates_->readFile();
    reload();
}

bool Window::showingInstall() const { return stack_->currentWidget() == install_; }
bool Window::showingRoots() const { return stack_->currentWidget() == roots_; }
bool Window::showingOutput() const { return stack_->currentWidget() == output_; }
bool Window::showingBefore() const { return stack_->currentWidget() == before_; }
QString Window::statusLine() const { return statusBar()->currentMessage(); }

void Window::refresh()
{
    // The sentences of the Before page and of a run's output are true of what
    // was read when they were shown.
    if (busy() || !showingRoots())
        return;
    note_.clear();
    reload();
}

void Window::reload(std::function<void()> then)
{
    if (reading_)
        return;
    reading_ = client_.read(asRoot_);
    if (!read_) {
        roots_->showLoading(tr("Reading the two roots"), tr("Asking recab which root is booted and which is the other."));
        stack_->setCurrentWidget(roots_);
    }
    statusBar()->showMessage(tr("Reading the two roots…"));
    connect(reading_, &Run::finished, this, [this, then](bool ok) {
        Run *run = reading_;
        reading_ = nullptr;
        run->deleteLater();
        QString problem;
        Status status;
        bool permission = false;
        if (!client_.understand(run, ok, &status, &problem, &permission)) {
            // Not a fault: the password is still to be asked, or the person closed
            // the dialog that asked for it (pkexec's exit 126).
            const bool ask = client_.asksPassword() && (asRoot_ ? run->exitCode() == 126 : permission);
            if (ask)
                statusBar()->clearMessage();
            else
                statusBar()->showMessage(tr("The two roots could not be read"));
            roots_->showProblem(problem, ask);
            asRoot_ = false; // a refused password is not asked for again unasked
            return;
        }
        status_ = status;
        // The refusal was about the other root as it was then: a different holds, serial or written time (someone
        // copied in a terminal) and it is no longer about this one.
        if (handChanged_ && handKey(status_) != handKey_)
            handChanged_ = false;
        status_.otherChanged = status_.otherChanged || handChanged_;
        read_ = true;
        refresher_->fresh();
        const QString at = tr("Read at %1").arg(QLocale().toString(QTime::currentTime(), QLocale::ShortFormat));
        statusBar()->showMessage(note_.isEmpty() ? at : tr("%1 · %2").arg(note_, at));
        // A run's output or a Before page being read is left as it is; the roots page is drawn from the status.
        if (showingRoots()) {
            roots_->setUpdateInstalled(installedVersion_, installedNote_);
            roots_->setHidden(hidden_);
            roots_->show(status_);
        }
        if (then)
            then();
    });
    reading_->start();
}

void Window::showRoots()
{
    roots_->setUpdateInstalled(installedVersion_, installedNote_);
    roots_->setHidden(hidden_);
    roots_->show(status_);
    stack_->setCurrentWidget(roots_);
}

void Window::askBefore(const BeforePage::Content &content, std::function<void()> go)
{
    go_ = std::move(go);
    before_->show(content);
    stack_->setCurrentWidget(before_);
}

// Runs one command with its output shown as it comes; the roots are read
// again when it has ended, and `then` is told how it ended.
void Window::work(Run *run, const QString &title, const QString &subtitle,
                  std::function<void(bool, const QString &)> then)
{
    run_ = run;
    output_->begin(title, subtitle);
    if (run->stopByInput()) {
        output_->watchStop(run);
        connect(output_, &OutputPage::stop, this, [this, run] {
            if (run_ == run)
                run->stop();
        });
    }
    stack_->setCurrentWidget(output_);
    connect(run, &Run::output, output_, &OutputPage::add);
    connect(run, &Run::finished, this, [this, run, then](bool ok) {
        run_ = nullptr;
        lastExit_ = run->exitCode();
        lastStopped_ = run->stopped();
        lastTimedOut_ = run->timedOut();
        const QString said = ok ? QString::fromUtf8(run->answer()).trimmed() : run->problem();
        run->deleteLater();
        then(ok, said);
        if (closeAfterStop_) {
            closing_ = true;
            close();
            return;
        }
        reload();
    });
    run->start();
}

QString Window::handKey(const Status &s)
{
    return s.otherHolds + QLatin1Char('|') + QString::number(s.otherSerial) + QLatin1Char('|') + s.otherRecorded;
}

QStringList Window::otherRootFacts() const
{
    QStringList facts;
    if (status_.otherHolds == QLatin1String("previous"))
        facts << tr("Root %1 holds the previous system. After this there is no previous system to start.").arg(status_.other);
    if (status_.otherChanged)
        facts << tr("Root %1 was changed by hand after recab or Recipe last wrote it. recab stops before it overwrites those "
                    "changes, and this window then asks whether to discard them.")
                     .arg(status_.other);
    return facts;
}

void Window::copyOther(bool askFirst, bool discardChanges)
{
    if (busy() || !read_)
        return;
    auto go = [this, discardChanges] {
        const QString other = status_.other, booted = status_.booted;
        work(client_.copy(discardChanges), tr("Making root %1 a copy of root %2").arg(other, booted),
             tr("Root %1 is being overwritten. Root %2 is not changed.").arg(other, booted),
             [this, other](bool ok, const QString &said) {
                 if (ok) {
                     handChanged_ = false;
                     output_->succeeded(said.isEmpty() ? tr("Root %1 is now a copy of the booted root.").arg(other) : said);
                     return;
                 }
                 if (lastStopped_) {
                     // Asked to stop, and it did: nothing is claimed about
                     // where it got to. The next copy overwrites the other root.
                     output_->failed(tr("The copy was stopped"),
                                     tr("Root %1 was not finished. The next copy overwrites it.").arg(other));
                     return;
                 }
                 output_->failed(tr("The copy stopped"), said.isEmpty() ? tr("recab stopped without saying why.") : said);
                 // The booted root is not kept yet: keeping it is the way on.
                 if (RecabClient::waitsForKeep(lastExit_, said))
                     if (QPushButton *b = output_->offer(tr("Keep this root")))
                         connect(b, &QPushButton::clicked, this, [this] { keepRoot(true); });
                 // recab would not overwrite a root changed by hand: discarding those changes is a choice of its own.
                 if (RecabClient::changedByHand(lastExit_, said))
                     handChanged_ = true, handKey_ = handKey(status_);
                 if (RecabClient::changedByHand(lastExit_, said))
                     if (QPushButton *b = output_->offer(tr("Discard the changes")))
                         connect(b, &QPushButton::clicked, this, [this] { copyOther(true, true); });
             });
    };
    if (!askFirst) {
        go();
        return;
    }
    BeforePage::Content c;
    c.happensTitle = tr("What happens");
    if (discardChanges) {
        c.title = tr("Discard the changes made to root %1 by hand?").arg(status_.other);
        c.happens << tr("Root %1 was changed after recab or Recipe last wrote it. Those changes are lost. "
                        "'recab compare' lists them.")
                         .arg(status_.other);
        c.happens << tr("Root %1 is overwritten with a fresh copy of root %2.").arg(status_.other, status_.booted);
        if (status_.otherHolds == QLatin1String("previous"))
            c.happens << tr("Root %1 holds the previous system. After this there is no previous system to start.").arg(status_.other);
    } else {
        c.title = tr("Make root %1 a copy of root %2?").arg(status_.other, status_.booted);
        c.happens << tr("Root %1 is overwritten with a fresh copy of root %2. Changes made there by hand are lost. "
                        "Programs waiting only in root %1 are written into it again at the next system change.")
                         .arg(status_.other, status_.booted);
        c.happens << otherRootFacts();
    }
    c.happens << tr("Root %1 cannot be started until the copy has finished.").arg(status_.other);
    c.happens << tr("Root %1 is not changed.").arg(status_.booted);
    c.happens << (client_.asksPassword() ? tr("You are asked for the administrator password.")
                                         : tr("It runs as you, so no password is asked."));
    c.tableTitle = tr("The command that runs");
    c.table = {{tr("Command"), client_.commandWords(RecabClient::copyArguments(discardChanges))}};
    c.go = discardChanges ? tr("Discard the changes and overwrite root %1").arg(status_.other)
                          : tr("Overwrite root %1").arg(status_.other);
    askBefore(c, go);
}

QString Window::rollbackPromise(const QString &previous) const
{
    return tr("If it does not finish starting, the computer starts root %1 again on its own. If it finishes starting with a "
              "service failing that worked on root %1, it stays running but is not kept: the next start goes back to root %1, "
              "unless you choose to keep it.")
        .arg(previous);
}

void Window::startOther()
{
    pickOther(false);
}

void Window::startOtherAnyway(bool askFirst)
{
    if (busy() || !read_)
        return;
    if (!askFirst) {
        pickOther(true);
        return;
    }
    const QString other = status_.other, booted = status_.booted;
    BeforePage::Content c;
    c.title = tr("Start root %1 at the next boot although its checks found a problem?").arg(other);
    c.happensTitle = tr("What happens");
    if (status_.otherProblems.isEmpty())
        c.happens << tr("The checks of root %1 at this boot found a problem.").arg(other);
    else
        c.happens << tr("The checks of root %1 found:").arg(other) << status_.otherProblems;
    c.happens << tr("Root %1 is picked for the next start, once, without checking it again.").arg(other);
    c.happens << rollbackPromise(booted);
    c.happens << tr("Making root %1 a copy of root %2 fixes the problems instead.").arg(other, booted);
    c.happens << (client_.asksPassword() ? tr("You are asked for the administrator password.")
                                         : tr("It runs as you, so no password is asked."));
    c.tableTitle = tr("The command that runs");
    c.table = {{tr("Command"), client_.commandWords(RecabClient::bootOtherArguments(false, true))}};
    c.go = tr("Pick root %1 anyway").arg(other);
    askBefore(c, [this] { pickOther(true); });
}

void Window::pickOther(bool unchecked)
{
    if (busy() || !read_)
        return;
    const QString other = status_.other, booted = status_.booted;
    const bool bootable = status_.otherBootable;
    work(client_.bootOther(false, unchecked), tr("Starting root %1 at the next boot").arg(other), QString(),
         [this, other, booted, bootable](bool ok, const QString &said) {
             if (ok) {
                 note_ = tr("Root %1 starts at the next boot, once.").arg(other);
                 QStringList notes;
                 for (const QJsonValue &n : QJsonDocument::fromJson(said.toUtf8()).object()["notes"].toArray())
                     if (!n.toString().isEmpty())
                         notes << n.toString();
                 if (notes.isEmpty()) {
                     showRoots();
                     return;
                 }
                 // What recab noted about the other root is said before going back.
                 output_->succeeded(tr("Root %1 starts at the next boot, once. %2").arg(other, rollbackPromise(booted))
                                    + QStringLiteral("\n\n") + notes.join(QLatin1Char('\n')));
                 return;
             }
             const QString reason = said.isEmpty() ? tr("recab stopped without saying why.") : said;
             if (lastTimedOut_) {
                 // No answer: the command may still finish, so no offer that would repeat it.
                 output_->failed(failedHeading(QString()), reason);
                 return;
             }
             if (lastExit_ == 20) {
                 // The firmware variables cannot be changed here: recab's words say how to pick it in the boot menu.
                 output_->failed(tr("Root %1 cannot be picked from here").arg(other), reason);
                 return;
             }
             if (RecabClient::otherRefused(lastExit_, said)) {
                 output_->failed(tr("Root %1 should not be started").arg(other), reason);
                 if (bootable)
                     if (QPushButton *b = output_->offer(tr("Pick anyway")))
                         connect(b, &QPushButton::clicked, this, [this] { startOtherAnyway(true); });
                 if (QPushButton *b = output_->offer(tr("Make root %1 a copy").arg(other)))
                     connect(b, &QPushButton::clicked, this, [this] { copyOther(true); });
                 return;
             }
             output_->failed(failedHeading(tr("It stopped")), reason);
         });
}

void Window::keepRoot(bool askFirst)
{
    if (busy() || !read_)
        return;
    const QString booted = status_.booted, other = status_.other;
    auto go = [this, booted] {
        work(client_.keep(), tr("Keeping root %1").arg(booted), tr("Root %1 becomes the boot default.").arg(booted),
             [this, booted](bool ok, const QString &said) {
                 if (ok) {
                     output_->succeeded(said.isEmpty() ? tr("Root %1 is now the boot default.").arg(booted) : said);
                     note_ = tr("Root %1 is kept: it is the boot default.").arg(booted);
                 } else {
                     output_->failed(failedHeading(tr("Root %1 was not kept").arg(booted)),
                                     said.isEmpty() ? tr("recab stopped without saying why.") : said);
                 }
             });
    };
    if (!askFirst) {
        go();
        return;
    }
    BeforePage::Content c;
    c.title = tr("Keep root %1?").arg(booted);
    c.happensTitle = tr("What happens");
    c.happens << tr("Root %1 becomes the boot default now: it starts at every boot from now on.").arg(booted);
    if (status_.startup == QLatin1String("held_back") && !status_.newFailures.isEmpty())
        c.happens << tr("These failed at this start and worked on root %1: %2. Keeping root %3 does not repair them.")
                         .arg(other, status_.newFailures.join(QStringLiteral(", ")), booted);
    else if (status_.startup == QLatin1String("starting"))
        c.happens << tr("Root %1 has not finished starting. It is kept whatever its start shows.").arg(booted);
    c.happens << tr("Root %1 becomes the previous system. Making the other root a copy or installing an update overwrites it.")
                     .arg(other);
    c.happens << tr("Making the other root a copy, installing an update and Recipe's system changes can run again.");
    c.happens << (client_.asksPassword() ? tr("You are asked for the administrator password.")
                                         : tr("It runs as you, so no password is asked."));
    c.tableTitle = tr("The command that runs");
    c.table = {{tr("Command"), client_.commandWords({"keep"})}};
    c.go = tr("Keep root %1").arg(booted);
    askBefore(c, go);
}

void Window::doNotStartOther()
{
    if (busy() || !read_)
        return;
    work(client_.bootOther(true), tr("Not starting the other root at the next boot"), QString(),
         [this](bool ok, const QString &said) {
             if (ok) {
                 showRoots();
                 note_ = tr("The other root is not picked for the next boot.");
             } else {
                 output_->failed(failedHeading(tr("It stopped")), said.isEmpty() ? tr("recab stopped without saying why.") : said);
             }
         });
}

void Window::restart(bool askFirst)
{
    if (busy() || !read_)
        return;
    auto go = [this] {
        work(client_.reboot(), tr("Restarting"), tr("The computer restarts now."),
             [this](bool ok, const QString &said) {
                 if (ok) {
                     showRoots();
                     note_ = tr("The computer is restarting…");
                 } else {
                     output_->failed(tr("The computer did not restart"),
                                     said.isEmpty() ? tr("The restart stopped without saying why.") : said);
                 }
             });
    };
    if (!askFirst) {
        go();
        return;
    }
    BeforePage::Content c;
    c.title = tr("Restart now?");
    c.happensTitle = tr("What happens");
    c.happens << tr("The computer restarts at once. Anything unsaved is lost.");
    c.happens << (status_.startsNext().isEmpty() ? tr("The boot loader's own choice starts.")
                                                 : status_.nextOnce.isEmpty()
                                                       ? tr("Root %1, the boot default, starts.").arg(status_.startsNext())
                                                       : tr("Root %1, picked for this one boot, starts.").arg(status_.startsNext()));
    c.happens << (client_.asksPassword() ? tr("You are asked for the administrator password.")
                                         : tr("It runs as you, so no password is asked."));
    c.go = tr("Restart now");
    askBefore(c, go);
}

void Window::installUpdate(bool askFirst)
{
    const ReleaseState &release = updates_->state();
    if (release.kind != ReleaseState::Available)
        return;
    runUpdate(askFirst, release.version, false, false);
}

void Window::reinstallUpdate(bool askFirst)
{
    const ReleaseState &release = updates_->state();
    if (release.kind != ReleaseState::UpToDate || release.installedVersion.isEmpty())
        return;
    runUpdate(askFirst, release.installedVersion, true, false);
}

void Window::runUpdate(bool askFirst, const QString &version, bool reinstall, bool discardChanges)
{
    if (busy() || !read_)
        return;
    const QString other = status_.other, booted = status_.booted;
    auto go = [this, version, other, booted, reinstall, discardChanges] {
        InstallWords words;
        words.title = reinstall ? tr("Reinstalling release %1 into root %2").arg(version, other)
                                : tr("Installing release %1 into root %2").arg(version, other);
        words.subtitle = tr("Root %1 is overwritten and updated. Root %2 is not changed.").arg(other, booted);
        words.doneTitle = tr("Release %1 is installed in root %2").arg(version, other);
        words.doneText = tr("Root %1 holds release %2 now. Root %3 keeps running until you restart.")
                             .arg(other, QStringLiteral("%1"), booted);
        words.upToDateTitle = tr("Release %1 is up to date");
        words.upToDateText = tr("This computer already runs release %1. Nothing was changed, and root %2 was not touched.")
                                 .arg(QStringLiteral("%1"), other);
        words.restartButton = tr("Restart now");
        words.failedTitle = tr("The update stopped");
        words.failedNote = tr("The running system was not changed, and the next start still uses it. "
                              "Root %1 may be half changed; the next try overwrites it.")
                               .arg(other);
        updateVersion_ = version;
        updateReinstall_ = reinstall;
        updateSaid_.clear();
        updateExit_ = -1;
        updateNextBoot_.clear();
        updateMenu_.clear();
        updateRoot_.clear();
        updatePrevious_.clear();
        updateClass_.clear();
        Run *run = client_.update(reinstall, discardChanges);
        // Connected before the page's own: what recab said is known when the page says it ended.
        connect(run, &Run::event, this, [this, other, booted](const QJsonObject &e) {
            const QString kind = e["event"].toString();
            if (kind == QLatin1String("done")) {
                updateNextBoot_ = e["next_boot"].toString();
                updateMenu_ = e["menu"].toString();
                updateRoot_ = e["root"].toString(other);
                updatePrevious_ = e["previous"].toString(booted);
                if (e["up_to_date"].toBool())
                    return;
                if (updateNextBoot_ == QLatin1String("choose-in-menu"))
                    install_->addLine(updateMenu_.isEmpty()
                                          ? tr("Root %1 was not picked for the next boot: choose it in the boot menu.").arg(updateRoot_)
                                          : tr("Root %1 was not picked for the next boot: %2").arg(updateRoot_, updateMenu_));
                else
                    install_->addLine(tr("Root %1 starts at the next boot, once.").arg(updateRoot_));
                install_->addLine(rollbackPromise(updatePrevious_));
            } else if (kind == QLatin1String("failed")) {
                const QString error = e["error"].toString();
                updateSaid_ += error + QLatin1Char('\n');
                updateClass_ = e["class"].toString();
                if (updateClass_ == QLatin1String("partial_update"))
                    install_->addLine(tr("Root %1 is half-written and cannot be started. Run the copy or the update again: "
                                         "either one overwrites it.")
                                          .arg(other));
                else if (updateClass_ == QLatin1String("permission"))
                    install_->addLine(tr("recab did not have the administrator's rights, so nothing was changed. Try again and "
                                         "give the administrator password."));
                else if (updateClass_ == QLatin1String("backend_unavailable"))
                    install_->addLine(tr("recab could not use this computer's boot settings (the reason is above). Root %1 "
                                         "keeps starting.")
                                          .arg(booted));
                else if (updateClass_ == QLatin1String("state_or_detection")
                         && RecabClient::waitsForKeep(e["code"].toInt(), error))
                    install_->addLine(tr("Root %1 is not kept yet, so nothing was written into root %2. Keep root %1, then "
                                         "install the update.")
                                          .arg(booted, other));
            } else if (kind == QLatin1String("hidden_settings")) {
                const QString release = e["version"].toString();
                hidden_.clear();
                for (const QJsonValue &value : e["entries"].toArray()) {
                    const QJsonObject entry = value.toObject();
                    hidden_ << HiddenSetting{entry["path"].toString(), entry["kind"].toString(), release};
                }
                if (hidden_.isEmpty())
                    return;
                install_->addLine(tr("%n of your settings hide files release %1 ships:", nullptr, int(hidden_.size())).arg(release));
                for (const HiddenSetting &h : hidden_)
                    install_->addLine(tr("%1 (%2). Way back: \"Reset setting\" on the first page, or 'recab settings reset %1'.")
                                          .arg(h.path,
                                               h.kind == QLatin1String("whiteout") ? tr("you removed it")
                                               : h.kind == QLatin1String("opaque") ? tr("your folder hides the files in it")
                                                                                   : tr("your version hides the shipped one")));
            }
        });
        connect(run, &Run::output, this, [this](const QString &line) { updateSaid_ += line + QLatin1Char('\n'); });
        connect(run, &Run::finished, this, [this, run](bool) { updateExit_ = run->exitCode(); });
        installing_ = true;
        install_->follow(run, words);
        stack_->setCurrentWidget(install_);
    };
    if (!askFirst) {
        go();
        return;
    }
    const ReleaseState &release = updates_->state();
    const bool partly = release.kind == ReleaseState::Available && release.version == version && !release.unfinished.isEmpty();
    BeforePage::Content c;
    c.happensTitle = tr("What happens");
    if (discardChanges) {
        c.title = tr("Discard the changes made to root %1 by hand?").arg(other);
        c.happens << tr("Root %1 was changed after recab or Recipe last wrote it. Those changes are lost. "
                        "'recab compare' lists them.")
                         .arg(other);
    } else if (reinstall) {
        c.title = tr("Reinstall release %1 into the other root?").arg(version);
        c.happens << tr("This computer already runs release %1. It is downloaded, checked and installed again.").arg(version);
    } else {
        c.title = partly ? tr("Finish installing release %1?").arg(version)
                         : tr("Install release %1 into the other root?").arg(version);
        if (partly)
            c.happens << tr("The system itself is release %1 already. %2 What is missing is downloaded and checked.")
                             .arg(version, release.unfinishedWords());
        else if (release.kind == ReleaseState::Available && release.version == version && release.downloadBytes > 0)
            c.happens << tr("Release %1 is downloaded (%2) and checked.").arg(version, bytesText(release.downloadBytes));
        else
            c.happens << tr("Release %1 is downloaded and checked.").arg(version);
    }
    c.happens << tr("Your settings in /etc are saved first, so they can be restored if the new release does not suit them.");
    c.happens << tr("Root %1 is overwritten with a fresh copy of root %2, and release %3 is installed into it. Changes made "
                    "there by hand are lost. Programs waiting only in root %1 are written into it again at the next system change.")
                     .arg(other, booted, version);
    if (discardChanges) {
        if (status_.otherHolds == QLatin1String("previous"))
            c.happens << tr("Root %1 holds the previous system. After this there is no previous system to start.").arg(other);
    } else {
        c.happens << otherRootFacts();
    }
    c.happens << tr("Root %1 is not changed.").arg(booted);
    c.happens << tr("At the end root %1 is picked for the next start, once. Where the firmware settings cannot be changed, "
                    "you choose it in the boot menu instead; the end of the update says how.")
                     .arg(other);
    c.happens << rollbackPromise(booted);
    if (status_.waitsForKeep())
        c.happens << tr("Root %1 is not kept yet: recab refuses to write root %2 until you keep root %1.").arg(booted, other);
    c.happens << (client_.asksPassword() ? tr("You are asked for the administrator password.")
                                         : tr("It runs as you, so no password is asked."));
    c.tableTitle = tr("The command that runs");
    c.table = {{tr("Command"), client_.commandWords(RecabClient::updateArguments(reinstall, discardChanges))}};
    c.go = discardChanges ? tr("Discard the changes and install %1").arg(version)
           : reinstall    ? tr("Reinstall release %1").arg(version)
           : partly       ? tr("Finish the update")
                          : tr("Install release %1").arg(version);
    askBefore(c, go);
}

// The heading of a failed command: one that gave no answer in time may still
// finish, so it is not said to have failed or stopped.
QString Window::failedHeading(const QString &normal) const
{
    return lastTimedOut_ ? tr("recab gave no answer") : normal;
}

void Window::request(Run *run, const QString &title, const QString &note)
{
    work(run, title, QString(), [this, note](bool ok, const QString &said) {
        const QString later = tr("It takes effect at the next restart.");
        if (ok) {
            output_->succeeded(said.isEmpty() ? later : tr("%1\n\n%2").arg(said, later));
            note_ = note;
        } else {
            output_->failed(failedHeading(tr("It stopped")), said.isEmpty() ? tr("recab stopped without saying why.") : said);
        }
    });
}

void Window::resetSetting(const QString &path, bool askFirst)
{
    if (busy() || !read_)
        return;
    const QString shown = QStringLiteral("/etc/") + etcRelative(path);
    auto go = [this, path, shown] {
        request(client_.settingsReset(path), tr("Resetting %1 at the next restart").arg(shown),
                tr("%1 is reset at the next restart.").arg(shown));
    };
    if (!askFirst) {
        go();
        return;
    }
    BeforePage::Content c;
    c.title = tr("Reset %1?").arg(shown);
    c.happensTitle = tr("What happens");
    c.happens << tr("At the next restart your change to %1 is taken away, and what the root ships is used again.").arg(shown);
    c.happens << tr("Your version is not deleted: it is set aside in /var/lib/recab/etc/set-aside/. Only the newest few set-aside copies are kept; older ones are removed.");
    c.happens << tr("Nothing changes before the next restart. It takes effect at the next restart, whichever root starts.");
    c.happens << (client_.asksPassword() ? tr("You are asked for the administrator password.")
                                         : tr("It runs as you, so no password is asked."));
    c.tableTitle = tr("The command that runs");
    c.table = {{tr("Command"), client_.commandWords({"settings", "reset", path})}};
    c.go = tr("Reset at the next restart");
    askBefore(c, go);
}

void Window::restoreSettings(const QString &name, bool askFirst)
{
    if (busy() || !read_)
        return;
    QString version = name, path;
    for (const Status::Saved &saved : status_.saved)
        if (saved.name == name) {
            version = savedBefore(saved, updates_->state());
            path = saved.path;
        }
    auto go = [this, name, version] {
        request(client_.settingsRestore(name), tr("Restoring the settings saved before %1").arg(version),
                tr("The settings saved before %1 are put back at the next restart.").arg(version));
    };
    if (!askFirst) {
        go();
        return;
    }
    BeforePage::Content c;
    c.title = tr("Restore the settings saved before %1?").arg(version);
    c.happensTitle = tr("What happens");
    c.happens << (path.isEmpty() ? tr("At the next restart the settings in /etc are put back as they were before %1 was installed.").arg(version)
                                 : tr("At the next restart the settings in /etc are put back as they were before %1 was installed "
                                      "(saved in %2).")
                                       .arg(version, path));
    c.happens << tr("You give up every change to settings made since that update. A password changed after it is the old one again.");
    c.happens << tr("The settings you have now are not deleted: at that restart they are set aside in "
                    "/var/lib/recab/etc/set-aside/, where they can be read. Only the newest few set-aside copies are kept; older ones are removed.");
    c.happens << tr("Nothing changes before the next restart. It takes effect at the next restart, whichever root starts.");
    c.happens << (client_.asksPassword() ? tr("You are asked for the administrator password.")
                                         : tr("It runs as you, so no password is asked."));
    c.tableTitle = tr("The command that runs");
    c.table = {{tr("Command"), client_.commandWords({"settings", "restore", name, "--yes"})}};
    c.go = tr("Restore at the next restart");
    askBefore(c, go);
}

// ---------------------------------------------------------------- Closing the window

// The run that is changing something, if any: copy and the rest through
// `work`, or the update on the install page.
Run *Window::changingRun() const
{
    if (run_)
        return run_;
    return install_ ? install_->run() : nullptr;
}

void Window::closeEvent(QCloseEvent *event)
{
    if (closing_ || !changingRun()) {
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
    Run *run = changingRun();
    if (!run)
        return;
    auto *box = closeWhileRunningBox(
        this, installing_ ? tr("Installing the release is still running.") : tr("A change to the other root is still running."),
        installing_ ? tr("If you stop it, it ends after the current step. The running root is not changed.")
                    : tr("If you stop it, it ends after the current step. The booted root is not changed."),
        QString(), run->stoppable(), run->stopPart(), run->stopSeconds());
    closeBox_ = box;
    connect(closeBoxAcceptButton(box), &QAbstractButton::clicked, this, [this] { stopAndClose(); });
    box->open();
}

// The person said to stop it (or to close when it is done): the window closes
// when the change has ended. No forced close: a privileged change ends at its
// next safe point, inside a short no-stop part at the latest.
void Window::stopAndClose()
{
    Run *run = changingRun();
    if (!run) {
        closing_ = true;
        close();
        return;
    }
    closeAfterStop_ = true;
    statusBar()->showMessage(run->stoppable() ? tr("Stopping it, then closing…") : tr("Closing when it is done…"));
    run->stop();
}
