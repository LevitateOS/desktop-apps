// A running release install in the BLOODLOSS look: the pulse, the steps under it, what the
// command says, and Stop at the bottom.
#include "../../install.h"
#include "../../parts.h"
#include "../../run.h"
#include "../blocks.h"

#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QVBoxLayout>

using namespace blood;

void InstallPage::followBlood()
{
    column_->addWidget(new Headline(words_.title));
    if (!words_.subtitle.isEmpty())
        column_->addWidget(sentence(words_.subtitle));
    bar_ = progressBar();
    column_->addWidget(bar_);
    amount_ = note(QString());
    column_->addWidget(amount_);
    where_ = nullptr;
    steps_ = new QVBoxLayout;
    steps_->setSpacing(10);
    column_->addLayout(steps_);

    auto *said = new QPlainTextEdit;
    said->setReadOnly(true);
    said->setMinimumHeight(90);
    said->setAccessibleName(tr("Output"));
    output_ = outputBox(said);
    output_->hide(); // until the command says something
    column_->addWidget(output_, 1);
    connect(run_, &Run::output, said, [this, said](const QString &line) {
        said->appendPlainText(line);
        if (!finished_)
            output_->show();
    });
    column_->addStretch();

    // Only a run that can be stopped has the button.
    stop_ = nullptr;
    stopNote_ = nullptr;
    if (run_->stopByInput()) {
        makeStop();
        auto *row = new QHBoxLayout;
        row->setSpacing(14);
        row->addWidget(stop_);
        row->addWidget(stopNote_, 1);
        column_->addLayout(row);
    }
}

void InstallPage::finishBlood(bool ok, const QString &title, const QString &said, bool restart)
{
    // The headline says how it ended now.
    if (auto *first = column_->itemAt(0)->widget())
        first->hide();
    const int at = column_->indexOf(bar_);
    if (ok) {
        column_->insertWidget(at, new Headline(title));
        column_->insertWidget(at + 1, sentence(said, 18));
        buttons_ = new QHBoxLayout;
        buttons_->setSpacing(12);
        column_->addLayout(buttons_);
    } else {
        output_->hide();
        auto *failure = new Failure(title, said);
        if (!words_.failedNote.isEmpty() && reached_ >= words_.failedNoteFromStep)
            failure->column()->addWidget(sentence(words_.failedNote));
        column_->insertWidget(at, failure);
        buttons_ = failure->buttons();
        QPushButton *copy = copyForAgentButton([this] { return outputText(); });
        setKind(copy, Kind::Bone, 48);
        buttons_->addWidget(copy);
    }
    if (restart) {
        QPushButton *now = button(words_.restartButton, Kind::Main, 48);
        now->setDefault(true);
        connect(now, &QPushButton::clicked, this, &InstallPage::restartNow);
        buttons_->addWidget(now);
    }
    QPushButton *leave = button(ok && restartNeeded_ ? tr("Later") : tr("Back"), Kind::Line, 48);
    connect(leave, &QPushButton::clicked, this, &InstallPage::back);
    buttons_->addWidget(leave);
    // `addAction` puts its button before the last one: the stretch stays outside the row.
    buttons_->setAlignment(Qt::AlignLeft);
}
