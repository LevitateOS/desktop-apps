#include "install.h"

#include "blood/blood.h"
#include "parts.h"
#include "run.h"
#include "words.h"

#include <QHBoxLayout>
#include <climits>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

void InstallPage::follow(Run *run, const InstallWords &words)
{
    words_ = words;
    run_ = run;
    run_->setParent(this);
    run_->setEventsOnStdout(true);
    finished_ = done_ = restartNeeded_ = upToDate_ = false;
    buttons_ = nullptr;
    reason_.clear();
    version_.clear();
    reached_ = 0;
    marks_.clear();
    stepWords_.clear();
    lines_.clear();

    column_ = fresh();
    if (bloodLook()) {
        followBlood();
    } else {
        column_->addWidget(heading(words.title));
        if (!words.subtitle.isEmpty())
            column_->addWidget(dim(text(words.subtitle, true)));
        // Only a run that takes `--stop-on-stdin-close` can be stopped once the
        // helper has run it as root; any other run (a read, or the Updater's
        // before recupdate learns the flag) has no Stop button.
        if (run_->stopByInput()) {
            makeStop();
            auto *stopRow = new QHBoxLayout;
            stopRow->addStretch();
            stopRow->addWidget(stop_);
            column_->addLayout(stopRow);
            column_->addWidget(stopNote_);
        }
        steps_ = new QVBoxLayout;
        steps_->setSpacing(6);
        column_->addLayout(steps_);
        bar_ = progressBar();
        column_->addWidget(bar_);
        amount_ = dim(text(QString(), true));
        column_->addWidget(amount_);
        where_ = nullptr;
        column_->addStretch();
    }

    connect(run_, &Run::event, this, &InstallPage::onEvent);
    connect(run_, &Run::output, this, [this](const QString &line) { lines_ << line; });
    connect(run_, &Run::finished, this, [this](bool ok) {
        Run *run = run_;
        run_ = nullptr;
        run->deleteLater();
        // A `done` or `failed` line says how it ended; the exit code has the last word on success.
        if (ok && done_) {
            finish(true, QString(), version_, restartNeeded_);
            return;
        }
        QString reason = run->failure()["error"].toString();
        if (reason.isEmpty())
            reason = run->problem();
        if (reason.isEmpty())
            reason = ok ? tr("The command ended without saying that it was done.") : tr("The command stopped without saying why.");
        // pkexec's answer when the person closed the password dialog.
        if (run->exitCode() == 126 && !words_.declined.isEmpty())
            reason = words_.declined;
        finish(false, reason, QString(), false);
    });
    run_->start();
}

void InstallPage::makeStop()
{
    stop_ = new QPushButton(tr("Stop"));
    connect(stop_, &QPushButton::clicked, this, [this] {
        if (!run_ || stop_->text() != tr("Stop"))
            return;
        stop_->setText(tr("Stopping…"));
        stop_->setEnabled(false);
        if (stopNote_)
            stopNote_->setText(tr("It stops after the current step."));
        run_->stop();
    });
    stopNote_ = dim(text(tr("It stops after the current step. What is already done stays."), true));
    connect(run_, &Run::stoppabilityChanged, this, &InstallPage::showStoppability);
}

void InstallPage::onEvent(const QJsonObject &e)
{
    const QString kind = e["event"].toString();
    if (kind == QLatin1String("step")) {
        addStep(e["n"].toInt(), e["of"].toInt(), e["text"].toString());
    } else if (kind == QLatin1String("progress")) {
        const qint64 done = qint64(e["done"].toDouble()), total = qint64(e["total"].toDouble());
        if (total > 0 && bar_) {
            // Bytes can pass 2 GiB: the bar counts in KiB.
            bar_->setRange(0, int(qMin<qint64>(total / 1024, INT_MAX)));
            bar_->setValue(int(qMin<qint64>(qMin(done, total) / 1024, INT_MAX)));
            if (amount_)
                amount_->setText(tr("%1 of %2").arg(bytesText(done), bytesText(total)));
        }
    } else if (kind == QLatin1String("done")) {
        done_ = true;
        restartNeeded_ = e["restart_needed"].toBool();
        upToDate_ = e["up_to_date"].toBool();
        version_ = e["version"].toString();
    } else if (kind == QLatin1String("note")) {
        addLine(e["text"].toString());
    } else if (kind == QLatin1String("failed")) {
        reason_ = e["error"].toString();
    }
}

void InstallPage::showStoppability()
{
    if (!stop_ || !run_)
        return;
    if (stop_->text() == tr("Stopping…"))
        return; // asked already: it takes effect at the next safe point
    if (run_->stoppable()) {
        stop_->setEnabled(true);
        if (stopNote_)
            stopNote_->setText(tr("It stops after the current step. What is already done stays."));
    } else {
        stop_->setEnabled(false);
        if (stopNote_ && !run_->stopPart().isEmpty())
            stopNote_->setText(tr("%1 cannot be stopped once begun. It takes up to %2 s.")
                                   .arg(run_->stopPart())
                                   .arg(run_->stopSeconds()));
    }
}

void InstallPage::addStep(int n, int of, const QString &words)
{
    if (!steps_)
        return;
    // The step before is over.
    if (!marks_.isEmpty())
        marks_.last()->setState(StepMark::Done);
    reached_ = n;
    if (bloodLook())
        steps_->addWidget(rule());
    auto *row = new QHBoxLayout;
    auto *mark = new StepMark(n);
    mark->setState(StepMark::Running);
    marks_ << mark;
    row->addWidget(mark);
    const QString line = of > 0 ? tr("Step %1 of %2: %3").arg(n).arg(of).arg(words) : words;
    stepWords_ << line;
    if (bloodLook()) {
        QLabel *name = strong(line);
        name->setWordWrap(true);
        row->addWidget(name, 1);
    } else {
        row->addWidget(text(line, true), 1);
    }
    steps_->addLayout(row);
    // A new step starts with no figure for how far it is.
    if (bar_) {
        bar_->setRange(0, 0);
        if (amount_)
            amount_->clear();
    }
}

void InstallPage::addLine(const QString &line)
{
    if (!steps_ || line.isEmpty())
        return;
    stepWords_ << line;
    steps_->addWidget(dim(text(line, true)));
}

QPushButton *InstallPage::addAction(const QString &words)
{
    if (!buttons_)
        return nullptr;
    auto *button = new QPushButton(words);
    // Just before "Back" (or "Later"), the last in the row.
    buttons_->insertWidget(buttons_->count() - 1, button);
    return button;
}

void InstallPage::finish(bool ok, const QString &reason, const QString &version, bool restartNeeded)
{
    finished_ = true;
    reason_ = ok ? QString() : (reason.isEmpty() ? reason_ : reason);
    if (stop_) {
        stop_->hide();
        if (stopNote_)
            stopNote_->hide();
    }
    if (!marks_.isEmpty())
        marks_.last()->setState(ok ? StepMark::Done : StepMark::Failed);
    bar_->hide();
    amount_->hide();
    if (bloodLook()) {
        const bool same = upToDate_ && !words_.upToDateTitle.isEmpty();
        const QString title = !ok ? words_.failedTitle : same ? words_.upToDateTitle : words_.doneTitle;
        const QString said = !ok ? reason_ : same ? words_.upToDateText : words_.doneText;
        finishBlood(ok, title.contains(QLatin1String("%1")) ? title.arg(version) : title,
                    ok && said.contains(QLatin1String("%1")) ? said.arg(version) : said,
                    restartNeeded && !words_.restartButton.isEmpty());
        emit ended(ok, restartNeeded, version);
        return;
    }
    QWidget *verdict = nullptr;
    if (ok) {
        auto *v = new Panel;
        const bool same = upToDate_ && !words_.upToDateTitle.isEmpty();
        const QString title = same ? words_.upToDateTitle : words_.doneTitle;
        const QString said = same ? words_.upToDateText : words_.doneText;
        v->column()->addWidget(strong(title.contains(QLatin1String("%1")) ? title.arg(version) : title));
        v->column()->addWidget(text(said.contains(QLatin1String("%1")) ? said.arg(version) : said, true));
        verdict = v;
    } else {
        auto *v = new Verdict;
        v->setFrameShape(QFrame::NoFrame);
        v->column()->addWidget(strong(words_.failedTitle));
        v->column()->addWidget(text(reason_, true));
        if (!words_.failedNote.isEmpty() && reached_ >= words_.failedNoteFromStep)
            v->column()->addWidget(text(words_.failedNote, true));
        verdict = v;
    }
    column_->insertWidget(column_->indexOf(bar_), verdict);
    auto *buttons = new QHBoxLayout;
    buttons_ = buttons;
    if (!ok)
        buttons->addWidget(copyForAgentButton([this] { return outputText(); }));
    buttons->addStretch();
    if (ok && restartNeeded && !words_.restartButton.isEmpty()) {
        auto *restart = new QPushButton(words_.restartButton);
        restart->setDefault(true);
        connect(restart, &QPushButton::clicked, this, &InstallPage::restartNow);
        buttons->addWidget(restart);
    }
    auto *leave = new QPushButton(ok && restartNeeded ? tr("Later") : tr("Back"));
    if (!(ok && restartNeeded && !words_.restartButton.isEmpty()))
        leave->setDefault(true);
    connect(leave, &QPushButton::clicked, this, &InstallPage::back);
    buttons->addWidget(leave);
    column_->addLayout(buttons);
    emit ended(ok, restartNeeded, version);
}

QString InstallPage::outputText() const
{
    QStringList parts;
    if (!reason_.isEmpty())
        parts << reason_;
    if (!stepWords_.isEmpty())
        parts << stepWords_.join(QLatin1Char('\n'));
    if (!lines_.isEmpty())
        parts << lines_.join(QLatin1Char('\n'));
    return parts.join(QStringLiteral("\n\n"));
}

QString InstallPage::pageText() const
{
    QStringList all;
    for (QLabel *label : findChildren<QLabel *>())
        if (label->isVisibleTo(const_cast<InstallPage *>(this)))
            all << label->text();
    for (QPushButton *button : findChildren<QPushButton *>())
        if (button->isVisibleTo(const_cast<InstallPage *>(this)))
            all << button->text();
    return all.join(QLatin1Char('\n'));
}
