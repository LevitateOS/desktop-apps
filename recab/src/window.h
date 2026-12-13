// The one window: the two roots and what can be done with them.
#pragma once

#include "before.h"
#include "pages.h"
#include "client.h"
#include "install.h"
#include "release.h"
#include "status.h"

#include <QMainWindow>

#include <QPointer>

#include <functional>

class QMessageBox;
class QCloseEvent;

class OutputPage;
class QStackedWidget;
class Refresher;
class RootsPage;

class Window : public QMainWindow {
    Q_OBJECT
public:
    explicit Window(QWidget *parent = nullptr);

    // Each of these shows the Before page first, which says what will happen;
    // `askFirst = false` does it at once (the checks' direct calls).
    // `discardChanges`: the choice "Discard the changes", after recab refused to
    // overwrite an other root that was changed by hand (`--discard-changes`).
    void copyOther(bool askFirst = true, bool discardChanges = false);
    void restart(bool askFirst = true);
    // "Install <version> into the other root": `recab update`, with its steps and
    // progress shown as they come; it asks first (the Before page).
    void installUpdate(bool askFirst = true);
    // "Reinstall <version>": `recab update --reinstall`, the release that is up to date again.
    void reinstallUpdate(bool askFirst = true);
    // "Reset setting": `recab settings reset PATH`, at the next restart.
    void resetSetting(const QString &path, bool askFirst = true);
    // "Restore settings saved before <version>": `recab settings restore NAME --yes`, at the next restart.
    void restoreSettings(const QString &name, bool askFirst = true);
    // Starts the other root at the next boot, once; and takes that back.
    void startOther();
    void doNotStartOther();
    // "Pick anyway": `recab boot-other --unchecked`, after its checks found a problem.
    void startOtherAnyway(bool askFirst = true);
    // "Keep this root": `recab keep`, the booted root becomes the boot default now.
    void keepRoot(bool askFirst = true);

    // Reads the two roots again, as F5 does.
    void refresh();

    // For the checks.
    const Status &status() const { return status_; }
    RootsPage *rootsPage() const { return roots_; }
    OutputPage *outputPage() const { return output_; }
    BeforePage *beforePage() const { return before_; }
    InstallPage *installPage() const { return install_; }
    ReleaseCheck *releaseCheck() const { return updates_; }
    bool showingInstall() const;
    bool showingRoots() const;
    bool showingOutput() const;
    bool showingBefore() const;
    bool busy() const { return run_ != nullptr || reading_ != nullptr || installing_; }
    // The status line, as read.
    QString statusLine() const;

private:
    // Reads the roots without holding the window up, then does `then`. When
    // they cannot be read, the page says why and `then` is not done.
    void reload(std::function<void()> then = nullptr);
    void showRoots();
    // Runs a command: its words are the output page's, and `then` runs when it has ended.
    void work(Run *run, const QString &title, const QString &subtitle, std::function<void(bool, const QString &)> then);
    void askBefore(const BeforePage::Content &content, std::function<void()> go);
    // `recab update`, as asked: `version` is the release, `reinstall` and `discardChanges` its flags.
    void runUpdate(bool askFirst, const QString &version, bool reinstall, bool discardChanges);
    // The lines of the Before page that are true of the other root whatever is put into it.
    static QString handKey(const Status &s);
    QStringList otherRootFacts() const;
    // `recab boot-other`, checked or not.
    void pickOther(bool unchecked);
    // What is promised about an updated or picked root `root`, with `previous` as the root to go back to.
    QString rollbackPromise(const QString &previous) const;
    // "Reset setting" and "Restore settings": a request recab writes for the next boot.
    void request(Run *run, const QString &title, const QString &note);
    void closeEvent(QCloseEvent *event) override;
    // Closing while a change runs: the question, and ending the change first.
    void askClose();
    void stopAndClose();
    // The run that is changing something, if any: through `work`, or the
    // update on the install page.
    Run *changingRun() const;

    RecabClient client_;
    Status status_;
    Run *run_ = nullptr, *reading_ = nullptr;
    bool read_ = false;    // the roots were read at least once
    // recab's status never says a root was changed by hand (its flag is only what recab recorded itself); a
    // refusal that says so is remembered here until a copy or an update of that root went through.
    bool handChanged_ = false;
    QString handKey_; // what the status said of the other root at that refusal; another answer forgets it
    bool asRoot_ = false;  // reading needs the administrator's rights here
    QString note_;         // what the last action did, said in the status line until the next read by hand
    Refresher *refresher_;
    ReleaseCheck *updates_;
    bool installing_ = false;
    QString installedVersion_, installedNote_; // a release put into the other root, not running yet
    QList<HiddenSetting> hidden_;  // what the last update said hides files its release ships
    int lastExit_ = -1;            // the exit code of the last command run by `work`
    bool lastTimedOut_ = false;    // it gave no answer in its time limit
    bool lastStopped_ = false;     // it ended carrying the stopped class
    // The heading for a failed run: `normal`, or the timed-out/stopped wording.
    QString failedHeading(const QString &normal) const;
    // The update that runs or ran last: its release and flags, and what it said (for the refusal).
    QString updateVersion_;
    bool updateReinstall_ = false;
    QString updateSaid_;
    int updateExit_ = -1;
    // From the update's `done` line: how the updated root starts ("picked",
    // "choose-in-menu"), the boot-menu way, and the two roots. From `failed`: its class.
    QString updateNextBoot_, updateMenu_, updateRoot_, updatePrevious_, updateClass_;

    QStackedWidget *stack_;
    RootsPage *roots_;
    OutputPage *output_;
    BeforePage *before_;
    InstallPage *install_;
    std::function<void()> go_;
    QPointer<QMessageBox> closeBox_;
    bool closing_ = false, closeAfterStop_ = false;
};
