// "Check for updates": what the system release is and whether a newer one
// exists, as `recupdate` says it. One shared piece for the four apps.
//
// Where the computer and the channel stand are the two words `computer_state`
// and `channel_state` (tools/recupdate docs/states.md); nothing here works them
// out again.
//
//  - `ReleaseCheck` holds the answer. `readFile()` asks `recupdate check
//    --offline --json` (no network, no privileges), so what the daily check
//    found shows without any network; `check()` runs `recupdate check --json`
//    and replaces it. It also asks again when recupdate writes in its folder,
//    as an update that ends outside the app does.
//  - `ReleaseCard` shows the answer: the computer's sentence first, then the
//    channel's. "Up to date" needs both. The app that can install adds one
//    button to it, which finishes an unfinished update before anything else.
//    A stale
//    channel (not re-signed before its expiry, or older than one seen before)
//    adds a warning with the link that explains it. A daily check the person
//    turned off (`"automatic": false`) says "Automatic checks are off", with the
//    line that turns it back on, and its file's release is said to have been
//    found by that check before the switch, not hidden.
//
// Nothing here installs anything.
#pragma once

#include "parts.h"

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QObject>
#include <QPointer>

class QPushButton;
class Run;

struct ReleaseState {
    // From `channel_state`. NotChecked also before any answer; Checking while a check runs;
    // UnknownChannel is a word this app does not know; Failed: the command gave no report.
    enum Kind { NotChecked, Checking, UpToDate, Available, NotReached, Refused, UnknownChannel, Failed };
    // From `computer_state`.
    enum Computer { Settled, Installing, CutOffFiles, CutOffBoot, PartlyInstalled, FallbackKernel, RestartDue, UnknownComputer };
    Kind kind = NotChecked;
    Computer computer = Settled;
    QString channelWord, computerWord; // as answered
    QString os;                 // "levitateos"
    QString installedVersion;   // "1.0"
    qint64 installedSerial = 0;
    // `available`: a newer release, or the installed one while only partly installed.
    QString version, date, notes;
    qint64 serial = 0, downloadBytes = 0;
    // The programs of the installed release that still have to be updated
    // (`available.unfinished` in the answer).
    QStringList unfinished;
    QDateTime checkedAt;        // invalid when the answer did not say
    bool fromFile = false;      // the daily check's answer, not one asked for now
    // The daily check runs (`"automatic"` in the answer). False when the person turned it
    // off with `check = off` in /etc/recupdate.conf: "Check for updates" still asks now.
    bool automatic = true;
    // The release an unfinished `recupdate apply` is of (`interrupted` in the answer).
    QString interruptedVersion;
    // Boot entry name when a mutable install booted an older kernel than installed.
    QString fallbackKernel;
    // A/B staged release in the other root (`staged_in_other`), if any.
    QString stagedSlot;
    qint64 stagedSerial = 0;
    QDateTime attemptedAt;      // the last look that got no answer
    QString error;              // Failed and Refused: the reason
    // The update channel looks out of date (`channel.stale.message` in the
    // answer): a warning shown with the release, never a failure. Empty when
    // the channel is fresh. A channel that downloaded and was refused
    // (`channel.error`) is a Refused answer instead.
    QString staleMessage;
    // The support end of this release line (`support_end`/`support_state` in
    // the answer): "ending" (30 days or less left) or "ended" draws a
    // warning beside the stale-channel one. Empty when the variant declares
    // no support end, or the answer predates the fields.
    QString supportEnd, supportState;

    // A release above the installed one is known.
    bool newerFound() const
    {
        return (kind == Available || kind == NotReached) && !version.isEmpty() && unfinished.isEmpty();
    }
    bool cutOff() const { return computer == CutOffFiles || computer == CutOffBoot; }
    // Something of the installed release, or of an update, still has to be finished.
    bool toFinish() const { return cutOff() || computer == PartlyInstalled; }
    // There is something to install.
    bool installable() const { return computer != Installing && (toFinish() || newerFound()); }
    // Nothing on this computer stands in the way of "up to date".
    bool whole() const { return computer == Settled || computer == RestartDue; }

    // "LevitateOS 1.0"; "release 1.0" when the system is not named.
    QString installedWords() const;
    // "These programs still have to be updated: desktop-libs, plasma and 3 more."
    QString unfinishedWords() const;
};

class ReleaseCheck : public QObject {
    Q_OBJECT
public:
    explicit ReleaseCheck(QObject *parent = nullptr);

    const ReleaseState &state() const { return state_; }
    bool checking() const { return run_ != nullptr; }
    // What the daily check's file said when it was last read.
    const ReleaseState &cached() const { return cached_; }

    // Runs `recupdate check --json` (RECUPDATE_BIN names the program). Ignored while one runs.
    void check();
    // Asks `recupdate check --offline --json` and reads the release this system
    // runs (RECUPDATE_RELEASE_FILE, else /usr/lib/levitate/release.json). Called
    // at start, on F5, when the window comes back, and when recupdate writes in
    // RECUPDATE_STATE_DIR. `fileRead()` follows, whatever was found.
    void readFile();
    // After an install: the answer known until now is not true any more, so the
    // next `readFile()` is believed whatever its date.
    void forget() { state_ = cached_ = ReleaseState(); }
    // The release this system runs, as the release file says it (empty version: unknown).
    const ReleaseState &installed() const { return installed_; }
    // What "Copy for agent" copies for a failed check.
    QString forAgent() const;

    // The answer of `recupdate check --json`; an empty `error` means it was understood.
    static ReleaseState parse(const QByteArray &json, QString *error);
    static QString program();
    static QString stateDir();
    static QString releaseFilePath();

signals:
    void changed();
    // The files were read (and used, when they said anything).
    void fileRead();

private:
    void useOffline(bool ok, const QByteArray &answer, const QString &problem);
    ReleaseState state_, cached_, installed_;
    Run *run_ = nullptr;
    Run *reading_ = nullptr;
    bool readAgain_ = false;
    QDateTime askedAt_; // when `check()` was last answered
    QFileSystemWatcher watcher_;
};

// The program that installs a release on this system: the Recab app on an A/B
// system, the Updater on a mutable one. A/B is decided by recab's marker in the
// root (`/usr/lib/recab/immutable`) or its installation record
// (`/var/lib/recab/installation.json`), never by whether `/usr/bin/recab`
// exists: every system's base carries recab.
// LEVITATE_AB overrides the look: "1" is an A/B system, "0" a mutable one.
enum class ReleaseInstaller { Recab, Updater };
ReleaseInstaller releaseInstaller();

class ReleaseCard : public Card {
    Q_OBJECT
public:
    explicit ReleaseCard(ReleaseCheck *check, QWidget *parent = nullptr);

    // A button shown while a newer release is there (the app that installs puts
    // "Install 1.1 into the other root" on it); `words` containing %1 get the
    // version. While an update is unfinished it says "Finish the update". Empty
    // `words` is no button.
    void setAction(const QString &words);
    // A plain line under the release, shown with it ("Installed from the Recab app.").
    void setNote(const QString &words);
    // A "Restart now" button while a restart is due (`restartAsked`).
    void offerRestart() { restartOffered_ = true; draw(); }
    // A newer release that is already installed somewhere that is not running yet
    // (into the other root): while the answer is that release, `note` is said in
    // place of the action button.
    void setInstalledNotRunning(const QString &version, const QString &note);
    // While something else is going (an install), the buttons are off.
    void setBusy(bool busy);
    QPushButton *checkButton() const { return check_; }
    QPushButton *actionButton() const { return action_; }
    // For a check: every label and button of the card.
    QString pageText() const;

signals:
    void actionClicked();
    void restartAsked();

private:
    void draw();
    ReleaseCheck *model_;
    QWidget *body_ = nullptr;
    QPushButton *check_ = nullptr, *action_ = nullptr;
    QString actionWords_, note_, doneVersion_, doneNote_;
    bool busy_ = false, restartOffered_ = false;
};
