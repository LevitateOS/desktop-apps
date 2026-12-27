// Runs one command and reads its events. Shared by the front ends.
#pragma once

#include <QJsonObject>
#include <QObject>

#include <functional>

class QProcess;
class QTimer;

// One running command that changes something (`recipe`, `recab`).
// It reports the JSON events the command writes to stderr, one object per
// line; any other line is passed on as output.
//
// A run through the root helper cannot be signalled once the helper has run
// the command as root, so a run that takes `--stop-on-stdin-close` is stopped
// by closing its standard input instead: setStopByInput(true) keeps the write
// end open, and stop() (or the end of this object) closes it. The command
// stops at its next safe point, which is how closing the window and logging
// out end it too.
class Run : public QObject {
    Q_OBJECT
public:
    Run(const QString &program, const QStringList &arguments, QObject *parent);
    // Text the command reads on its standard input, then end of input.
    void setInput(const QByteArray &input) { input_ = input; }
    // Keep the write end of standard input open, and close it to ask the
    // command to stop (its `--stop-on-stdin-close`). The client adds the flag
    // itself, only for commands that take it. Set before `start()`.
    void setStopByInput(bool on) { stopByInput_ = on; }
    bool stopByInput() const { return stopByInput_; }
    // The process id while it runs, else 0.
    qint64 pid() const;
    // Whether the process is going.
    bool running() const;
    // The exit code of the process once it has finished.
    int exitCode() const { return exitCode_; }
    // For commands that write their JSON lines on standard output (`recupdate`,
    // `recab update`): events are read from there, line by line, as they come, and
    // `answer()` stays empty. Set before `start()`. The default is the events on
    // standard error, as `recipe` and `recab copy` write them.
    void setEventsOnStdout(bool on) { eventsOnStdout_ = on; }
    // Give up after this many seconds: the run is stopped (then killed after
    // 5 s), and the finished run carries `timedOutText`. When the process is
    // still there 3 s after the kill (a command run as root through pkexec
    // cannot be signalled by us, and one that does not watch its standard
    // input never ends by itself), the run is ended as failed anyway
    // (`finished(false)`, `timedOut()`), and the process is let go: it may
    // still be running and finish, which is not heard. A command that changes
    // something should therefore give a `timedOutText` that says it may still
    // be running and that the state is to be read again before repeating it.
    // A command that finishes successfully after the limit, before it is
    // given up on, is a success (`timedOut()` false). 0 (the default) waits
    // without a limit. Set before `start()`.
    void setTimeLimit(int seconds, const QString &timedOutText = QString())
    {
        timeLimit_ = seconds;
        timedOutText_ = timedOutText;
    }
    // The run reached its time limit.
    bool timedOut() const { return timedOut_; }
    void start();
    // Asks it to end: SIGTERM, which still reaches a run without the helper
    // and one waiting for the password, and then the closed standard input,
    // which reaches a privileged command through the helper. Safe to call twice.
    void stop();
    ~Run() override;
    QJsonObject failure() const { return failure_; }
    // Why it failed, in one text: the reason it gave, else what it wrote
    // that was not an event, else that it could not be started.
    QString problem() const;
    // What the command wrote on its standard output, complete once finished.
    QByteArray answer() const { return answer_; }
    // The person asked it to end and it is ending or ended. `stopped()` is
    // true once it has ended carrying the stopped class (recipe's `cancelled`
    // failure, recab's and recupdate's `stopped` class or code 23), or killed
    // before the command itself ran (SIGTERM reaches the password prompt and
    // the person's own runs). While `stopping()` and not `stopped()` the run
    // finished on its own first: the page shows that real result instead.
    bool stopping() const { return stopping_; }
    bool stopped() const { return stopped_; }
    // Whether the command can be stopped now. It says so itself with
    // `{"event":"stoppable","value":false,"part":"…","seconds":N}` zones;
    // the default is true. `stopPart()` and `stopSeconds()` are the last
    // zone's words for the note on the disabled Stop button.
    bool stoppable() const { return stoppable_; }
    // For a run that can never be stopped from here: it has no stop part. Set before `start()`.
    void setStoppable(bool on) { stoppable_ = on; }
    QString stopPart() const { return stopPart_; }
    int stopSeconds() const { return stopSeconds_; }

signals:
    void event(const QJsonObject &event);
    void output(const QString &line);
    void finished(bool ok);
    // The command entered or left a part that cannot be stopped at once.
    void stoppabilityChanged();

private:
    void drain();
    void drainOut();
    void lines(QByteArray &pending);
    void onFinished(int code, int status);
    void onTimeout();
    void giveUp();
    void letGo();

    QProcess *process_;
    QByteArray pending_, pendingOut_, input_, answer_;
    bool eventsOnStdout_ = false, stopByInput_ = false;
    QJsonObject failure_;
    QStringList said_;
    int exitCode_ = -1;
    bool stopping_ = false, stopped_ = false;
    bool stoppable_ = true;
    QString stopPart_;
    int stopSeconds_ = 0;
    int timeLimit_ = 0;
    QString timedOutText_;
    bool timedOut_ = false, timeoutReason_ = false, killed_ = false;
    QTimer *killTimer_ = nullptr;
};
