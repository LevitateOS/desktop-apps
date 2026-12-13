#include "run.h"

#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

Run::Run(const QString &program, const QStringList &arguments, QObject *parent)
    : QObject(parent)
    , process_(new QProcess(this))
{
    process_->setProgram(program);
    process_->setArguments(arguments);
    connect(process_, &QProcess::readyReadStandardError, this, &Run::drain);
    connect(process_, &QProcess::readyReadStandardOutput, this, [this] {
        if (eventsOnStdout_)
            drainOut();
        else
            answer_ += process_->readAllStandardOutput();
    });
    connect(process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        onFinished(code, status == QProcess::NormalExit ? 0 : 1);
    });
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        failure_ = QJsonObject{{"reason", tr("%1 could not be started").arg(process_->program())}};
        emit finished(false);
    });
}

qint64 Run::pid() const
{
    return process_ ? process_->processId() : 0;
}

bool Run::running() const
{
    return process_ && process_->state() != QProcess::NotRunning;
}

Run::~Run()
{
    // A command whose object goes is not heard any more: its end must not call
    // into pages that are going too. One that is still going is ended here
    // (without Qt's warning), bounded so the window never hangs on close: the
    // closed standard input stops a privileged command at its next safe point,
    // while the person's own command is signalled. When it still runs after
    // the wait, its QProcess is let go (never deleted while running, which would
    // block; see letGo()); the root command sees the closed pipe and ends on
    // its own.
    if (!process_)
        return;
    QObject::disconnect(process_, nullptr, this, nullptr);
    QObject::disconnect(this, nullptr, nullptr, nullptr);
    if (process_->state() == QProcess::NotRunning)
        return;
    process_->closeWriteChannel();
    if (!stopByInput_) {
        process_->terminate();
        process_->waitForFinished(500);
        if (process_->state() != QProcess::NotRunning)
            process_->kill();
    }
    process_->waitForFinished(2000);
    if (process_->state() != QProcess::NotRunning)
        letGo();
}

// Lets go of a QProcess that still runs, so that nothing here depends on it
// any more: no signal reaches this object, and the process is no child of it.
// It is never deleted while running (that blocks); it deletes itself once it
// has ended, or ends with the app.
void Run::letGo()
{
    QProcess *process = process_;
    process_ = nullptr;
    QObject::disconnect(process, nullptr, this, nullptr);
    process->setParent(nullptr);
    process->disconnect();
    QObject::connect(process, &QProcess::finished, process, &QObject::deleteLater);
}

QString Run::problem() const
{
    const QString reason = failure_["reason"].toString();
    if (!reason.isEmpty())
        return reason;
    return said_.join(QLatin1Char('\n')).trimmed();
}

void Run::start()
{
    process_->start();
    if (!input_.isEmpty())
        process_->write(input_);
    // With stop-by-input the write end stays open: closing it (in stop() or
    // the destructor) is what asks a privileged command to stop. The bytes
    // written above, if any, are reserved and carry no meaning.
    if (!stopByInput_)
        process_->closeWriteChannel();
    if (timeLimit_ > 0) {
        QTimer::singleShot(timeLimit_ * 1000, this, [this] {
            if (running())
                onTimeout();
        });
    }
}

void Run::stop()
{
    if (!running() || stopping_)
        return;
    stopping_ = true;
    // Both ways at once: SIGTERM still reaches a run without the helper and
    // one waiting for the password prompt, while the closed standard input
    // reaches a privileged command through the helper. Both feed the same
    // stop latch in the command.
    process_->terminate();
    process_->closeWriteChannel();
}

void Run::onTimeout()
{
    timedOut_ = true;
    if (!failure_.contains("reason")) {
        failure_["reason"] = timedOutText_.isEmpty()
                                 ? tr("It gave no answer in %1 seconds.").arg(timeLimit_)
                                 : timedOutText_;
        timeoutReason_ = true;
    }
    stop();
    // A command that does not answer to SIGTERM is killed after 5 s. When even
    // that does not end it after 3 s more, it is a root command behind pkexec:
    // once the password is accepted the process is root's, so our terminate()
    // and kill() fail with EPERM, and one that does not watch its standard
    // input never ends by itself. The run gives up on it then (giveUp()).
    killTimer_ = new QTimer(this);
    killTimer_->setSingleShot(true);
    connect(killTimer_, &QTimer::timeout, this, [this] {
        if (!running())
            return;
        if (killed_) {
            giveUp();
            return;
        }
        killed_ = true;
        process_->kill();
        killTimer_->start(3000);
    });
    killTimer_->start(5000);
}

// Ends the run as failed while its process still runs: the process could not
// be ended from here. It may still be running and finish later; that is not
// heard any more.
void Run::giveUp()
{
    if (!running())
        return;
    if (killTimer_)
        killTimer_->stop();
    letGo();
    stopped_ = false;
    exitCode_ = -1;
    // Last: what listens may delete this object (deleteLater or even at once).
    emit finished(false);
}

void Run::onFinished(int code, int status)
{
    drain();
    if (eventsOnStdout_) {
        drainOut();
        // A last line the command ended without a newline.
        if (!pendingOut_.isEmpty()) {
            pendingOut_ += '\n';
            lines(pendingOut_);
        }
    } else {
        answer_ += process_->readAllStandardOutput();
    }
    exitCode_ = status == 0 ? code : -1;
    const bool ok = status == 0 && code == 0;
    if (killTimer_)
        killTimer_->stop();
    if (ok) {
        // It finished after the time limit fired, before it was given up on:
        // a success, as it stands.
        timedOut_ = false;
        if (timeoutReason_)
            failure_.remove("reason");
    }
    if (stopping_ && !ok) {
        // "Stopped" only when the exit carries the stopped class: recipe's
        // `cancelled` failure, recab's and recupdate's `stopped` class or
        // code 23, or recipe's 143. A run killed while it waited for the
        // password or ran as the person never started the change, so that
        // counts as stopped too.
        const QJsonObject failed = failure_;
        stopped_ = failed["category"] == QLatin1String("cancelled")
                   || failed["class"] == QLatin1String("stopped") || failed["code"].toInt() == 23
                   || exitCode_ == 23 || exitCode_ == 143 || status != 0;
    }
    emit finished(ok);
}

void Run::drain()
{
    if (!process_)
        return;
    pending_ += process_->readAllStandardError();
    lines(pending_);
}

void Run::drainOut()
{
    if (!process_)
        return;
    pendingOut_ += process_->readAllStandardOutput();
    lines(pendingOut_);
}

// Every complete line in `pending` is an event or a line of output.
void Run::lines(QByteArray &pending)
{
    // A line leaves `pending` before it is told: what listens may open a
    // dialog, and its event loop reads on into `pending` here again.
    int end;
    while ((end = pending.indexOf('\n')) >= 0) {
        const QByteArray line = pending.left(end);
        pending.remove(0, end + 1);
        const QJsonObject object = line.startsWith('{') ? QJsonDocument::fromJson(line).object() : QJsonObject();
        if (object.isEmpty()) {
            // `recipe` colours its lines even into a pipe.
            static const QRegularExpression colour(QStringLiteral("\x1b\\[[0-9;]*[A-Za-z]"));
            const QString words = QString::fromUtf8(line).remove(colour);
            if (words.startsWith(QLatin1String("Error:")) && !failure_.contains("reason"))
                failure_["reason"] = words.mid(6).trimmed();
            if (!words.trimmed().isEmpty()) {
                said_ << words;
                if (said_.size() > 40)
                    said_.removeFirst();
                emit output(words);
            }
            continue;
        }
        // A part that cannot be stopped at once, or its end.
        if (object["event"] == QLatin1String("stoppable")) {
            stoppable_ = object["value"].toBool(true);
            stopPart_ = object["part"].toString();
            stopSeconds_ = object["seconds"].toInt();
            emit stoppabilityChanged();
            continue;
        }
        // The last word on a failure. What an earlier event said of the recipe
        // and the step stays where this one names none.
        if (object["event"] == QLatin1String("failed")) {
            for (auto field = object.begin(); field != object.end(); ++field)
                if (!field.value().isNull() || !failure_.contains(field.key()))
                    failure_[field.key()] = field.value();
        }
        // recab's own error: one JSON object with a class, a code and a message.
        if (!object.contains("event") && object.contains("message")) {
            failure_ = object;
            failure_["reason"] = object["message"];
            continue;
        }
        // recipe's `step` event: `recipe`, `step`, `status` (other commands' `step` events name no recipe).
        if (object["event"] == QLatin1String("step") && object.contains("recipe") && object["status"] == QLatin1String("failed")) {
            failure_["recipe"] = object["recipe"];
            failure_["step"] = object["step"];
        }
        if (object["event"] == QLatin1String("output"))
            emit output(object["line"].toString());
        else
            emit event(object);
    }
}
