// The one window: A and B, what differs between them, and what can be done about it.
#pragma once

#include "client.h"
#include "dialog.h"
#include "frame.h"
#include "pages.h"
#include "release.h"
#include "status.h"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QMap>
#include <QPointer>
#include <QSet>

#include <functional>
#include <optional>

class FirewallPage;
class QCloseEvent;
class QMessageBox;
class QStackedWidget;
class Refresher;

class Window : public QMainWindow {
    Q_OBJECT
public:
    explicit Window(QWidget *parent = nullptr);

    // Reads A and B again, as F5 does.
    void refresh();
    // A release into the other root, which keeps its own changes; asks first about what both changed.
    void startUpdate(bool reinstall);

    // For the checks.
    const Status &status() const { return status_; }
    HomePage *homePage() const { return home_; }
    SettingsPage *settingsPage() const { return settings_; }
    UpdatesPage *updatesPage() const { return updates_; }
    OutputPage *outputPage() const { return output_; }
    // Null when recfirewall is not on this computer.
    FirewallPage *firewallPage() const { return firewall_; }
    WarnDialog *dialog() const { return dialog_; }
    BootScreen *bootScreen() const { return boot_; }
    Frame *frame() const { return frame_; }
    ReleaseCheck *releaseCheck() const { return release_; }
    QWidget *shownPage() const;
    // Something that was asked for is running (reading or changing).
    bool busy() const { return reading_ || run_; }
    // Files or settings are being compared in the background.
    bool looking() const { return lookRun_ || compareRun_; }
    // As when the few minutes the password is kept have passed.
    void forgetPassword() { password_.invalidate(); }
    QString statusLine() const { return frame_->statusText(); }
    QString openedFolder() const { return opened_; }

protected:
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    enum class View { Auto, Choose, Job };
    // What the comparing of files is at.
    enum class Look { Idle, Declined, Failed };
    // What the warning dialog is about.
    enum class Warn { None, Start, Setting };

    // A long change with the two bands and a bar: copy, update.
    struct Job {
        QString kind; // "copy", "update"
        QString title, words, step;
        int percent = -1;
        int n = 0, of = 0; // the numbered step an update is in
        QStringList notes, output;
        QList<QPair<QString, QString>> plan; // the steps a `plan` event named: id, words
        QString said;     // every error it reported
        bool reinstall = false;
        // The `done` line of an update.
        QJsonObject done;
    };

    // ---- reading
    // Reads with `status`; with `compare` by `changes`, which asks for the password.
    void reload(bool compare = false);
    void take(const Status &status);
    // `changes` runs without asking for the password again.
    bool passwordKept() const;
    void startLook(bool afterFailure = false);
    void lookDone(bool ok);
    void startCompare();
    // Ends the comparing (it holds recab's lock), then does `then`.
    void afterLooking(std::function<void()> then);

    // ---- drawing
    void draw();
    void drawHome();
    void drawSettings();
    void drawUpdates();
    void drawDialog();
    RootFacts facts() const;
    Act act(Do what, const StatePage &page, const RootFacts &facts);
    QString agentText(const StatePage &page) const;
    QString triedWords() const;
    // Why the two roots cannot be compared, without commands.
    QString whyUnknown() const;
    void chooseModel(HomeModel &m);
    void lossModel(HomeModel &m);
    void jobModel(HomeModel &m);
    void notices(HomeModel &m, const StatePage &page);
    RowModel row(const Change &change);
    // `said`: recab's words. Its commands are left to Output; `after` follows in the window's own.
    void showOutput(const QString &title, const QString &said, QStringList lines, bool failed, const QString &after = QString(), bool stopped = false);
    void showPage(QWidget *page);

    // ---- doing
    void warn(Warn kind);
    void closeDialog();
    // The Copy button: copies, or first shows what that erases.
    void startCopy();
    void askLoss(const CopyLoss &loss);
    // `yes`: what it erases was shown.
    void runCopy(bool yes);
    void runUpdate(bool reinstall, const RecabClient::Takes &takes);
    void startJob(Run *run, const Job &job);
    void jobEvent(const QJsonObject &event);
    void jobDone(Run *run, bool ok);
    void startOther();
    // Picks the other root for one start and restarts. `older`, `unchecked`: the flags.
    void boot(bool older, bool unchecked);
    // Restarts as the person; where that does not work, as root.
    void restart(const QString &letter, const QString &promise);
    void restartAsRoot(const QString &letter, const QString &promise);
    // While a password may be asked for: the page stays, nothing on it can be
    // pressed, and the status line says `what`. Empty: the wait is over.
    void wait(const QString &what);
    QString usualStatus() const;
    void keep();
    // A short command: `then` is told how it ended and what it said.
    void command(Run *run, std::function<void(Run *, bool, const QString &)> then);
    void settingsRequest(const QString &title, std::function<Run *()> run);
    void openFiles();
    void askClose();
    void stopAndClose();

    QString booted() const { return status_.booted; }
    QString other() const { return status_.other; }

    RecabClient client_;
    Status status_;
    bool read_ = false;   // A and B were read at least once
    QElapsedTimer password_; // since `changes` last had to ask
    QElapsedTimer asked_;    // since the running one started
    Run *reading_ = nullptr, *run_ = nullptr, *lookRun_ = nullptr, *compareRun_ = nullptr;

    Look look_ = Look::Idle, compare_ = Look::Idle;
    QString lookProblem_, compareProblem_;
    QString lookSaid_, compareSaid_; // recab's own words, for "Copy for agent"
    QList<Change> full_; // the last answer of `recab changes`, with the paths of the files
    QList<HiddenSetting> hidden_;
    bool hiddenKnown_ = false;
    QList<std::function<void()>> waiting_; // for the comparing to end

    View view_ = View::Auto;
    Job job_;
    CopyPlan plan_; // of an update that has clashes
    std::optional<CopyLoss> loss_; // of a copy; set while its question is shown
    bool planReinstall_ = false;
    bool releaseWaiting_ = false; // the running copy removes a release that waits in the other root
    bool releaseRemoved_ = false; // it did: said until the next one
    QMap<QString, QString> picks_; // clash id to letter
    QSet<QString> open_;           // rows that are open

    Warn warn_ = Warn::None;
    std::function<void()> settingGo_;
    QString settingBar_, settingHead_, settingBody_, settingGoWords_;

    // What the last update said.
    QString upToDate_, menu_, menuVersion_, installed_, installedNote_;
    QString opened_;
    QString waitingFor_; // see wait()

    Refresher *refresher_;
    ReleaseCheck *release_;
    Frame *frame_;
    QStackedWidget *stack_;
    HomePage *home_;
    SettingsPage *settings_;
    UpdatesPage *updates_;
    OutputPage *output_;
    FirewallPage *firewall_ = nullptr;
    WarnDialog *dialog_;
    BootScreen *boot_;
    QPointer<QMessageBox> closeBox_;
    bool closing_ = false, closeAfterStop_ = false;
};
