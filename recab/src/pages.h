// The two pages of the window: the two roots with their three actions, and
// the output of what was run.
#pragma once

#include "page.h"
#include "release.h"
#include "status.h"

class QHBoxLayout;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class Run;

// A setting of this computer that hides a file a release ships, as the last
// `recab update` said it (`hidden_settings`). `kind`: "file", "whiteout", "opaque".
struct HiddenSetting {
    QString path, kind, version;
};

// The release saved settings belong to, in words: "1.2" when the installed
// release has that serial, else "release serial 3".
QString savedBefore(const Status::Saved &saved, const ReleaseState &release);
// A path under /etc as recab's requests write it ("fstab"), from "/etc/fstab" or "fstab".
QString etcRelative(const QString &path);

class RootsPage : public Page {
    Q_OBJECT
public:
    using Page::Page;
    // The two roots as recab said them.
    void show(const Status &status);
    // recab could not be read. `asAdministrator`: only the administrator's password is
    // missing, so the page offers to read and shows no error (`problem` is not used).
    void showProblem(const QString &problem, bool asAdministrator);
    // "Check for updates" on this page: the answer it shows, and what the person
    // installed from it (`version`, said as `note`) that does not run yet.
    void setUpdates(ReleaseCheck *check) { updates_ = check; }
    void setUpdateInstalled(const QString &version, const QString &note)
    {
        doneVersion_ = version;
        doneNote_ = note;
    }
    ReleaseCard *updateCard() const { return card_; }
    // Settings that hide what the release the last update installed ships.
    void setHidden(const QList<HiddenSetting> &hidden) { hidden_ = hidden; }

    // For a check: the buttons as drawn, and the one-line reason under a disabled one.
    QPushButton *copyButton() const { return copy_; }
    QPushButton *startButton() const { return start_; }
    QPushButton *restartButton() const { return restart_; }
    // "Keep this root" (when the booted root is held back or not the boot
    // default) and "Pick anyway" (when the other root's checks found a problem); may be null.
    QPushButton *keepButton() const { return keep_; }
    QPushButton *anywayButton() const { return anyway_; }
    QString startReason() const;
    QString pageText() const;

signals:
    void copyOther();
    void startOther();
    // "Pick anyway": `recab boot-other --unchecked`.
    void startOtherAnyway();
    void doNotStartOther();
    // "Keep this root": `recab keep`.
    void keepThisRoot();
    void restartNow();
    void readAgain();
    void readAsAdministrator();
    void installUpdate();
    // "Reinstall <version>": the up-to-date release again.
    void reinstallUpdate();
    // "Reset setting" for a path under /etc; "Restore settings saved before <version>".
    void resetSetting(const QString &path);
    void restoreSettings(const QString &name);

private:
    void settingsSection(QVBoxLayout *column, const Status &status);
    // What this boot's start said, and the root that is not kept yet.
    void startupNotice(QVBoxLayout *column, const Status &status);
    // What the other root's checks found.
    void otherSection(QVBoxLayout *column, const Status &status);
    QPushButton *copy_ = nullptr, *start_ = nullptr, *restart_ = nullptr, *keep_ = nullptr, *anyway_ = nullptr;
    QList<HiddenSetting> hidden_;
    QLabel *reason_ = nullptr;
    ReleaseCheck *updates_ = nullptr;
    ReleaseCard *card_ = nullptr;
    QString doneVersion_, doneNote_;
};

// What a command wrote while it ran, and how it ended.
class OutputPage : public Page {
    Q_OBJECT
public:
    using Page::Page;
    // Starts showing a run: `title` over it, the lines it writes as they come.
    void begin(const QString &title, const QString &subtitle);
    // A changing run (copy) that can really be stopped: shows Stop with its
    // note while it runs, and says so when it is pressed. Only for a run that
    // takes `--stop-on-stdin-close`.
    void watchStop(Run *run);
    void add(const QString &line);
    // It ended well: `result` is what it said.
    void succeeded(const QString &result);
    // It ended badly: `reason` is what it said.
    void failed(const QString &title, const QString &reason);
    // What "Copy for agent" copies: the reason, then the whole output.
    QString outputText() const;
    bool finished() const { return finished_; }
    // Once it has ended: one more button, before "Back" (a choice recab's answer opens).
    QPushButton *offer(const QString &words);
    QString pageText() const;

signals:
    void back();
    void stop();

private:
    void ended(const QString &title, const QString &words, bool bad);
    QVBoxLayout *column_ = nullptr;
    QProgressBar *bar_ = nullptr;
    QLabel *state_ = nullptr, *stopNote_ = nullptr;
    QPushButton *stop_ = nullptr;
    QPlainTextEdit *output_ = nullptr;
    QHBoxLayout *buttons_ = nullptr;
    QString reason_;
    bool finished_ = false;
};
