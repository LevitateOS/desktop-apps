#include "pages.h"

#include "parts.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

void MainPage::show(ReleaseCheck *check, bool installedBefore)
{
    const ReleaseState &s = check->state();
    QVBoxLayout *column = fresh();
    column->addWidget(heading(tr("Updater")));

    column->addWidget(strong(tr("Installed release")));
    const ReleaseState &now = check->installed();
    const QString installed = !now.installedVersion.isEmpty() ? now.installedWords() : s.installedVersion.isEmpty() ? QString() : s.installedWords();
    auto *shown = text(installed.isEmpty() ? tr("The release this system runs could not be read.") : installed, true);
    column->addWidget(shown);

    column->addWidget(strong(tr("Updates")));
    card_ = new ReleaseCard(check);
    card_->setMaximumWidth(560);
    card_->setAction(tr("Install %1"));
    card_->offerRestart();
    connect(card_, &ReleaseCard::restartAsked, this, &MainPage::restartNow);
    column->addWidget(card_);
    connect(card_, &ReleaseCard::actionClicked, this, &MainPage::install);

    if (!installedBefore) {
        auto *panel = new Panel;
        panel->setMaximumWidth(560);
        panel->column()->addWidget(strong(tr("This system has one root")));
        panel->column()->addWidget(text(tr("There is no second root to fall back to. The previous kernel stays as a second boot entry."), true));
        column->addWidget(panel);
    }
    column->addStretch();
}

void MainPage::showProblem(const QString &title, const QString &reason)
{
    card_ = nullptr;
    QVBoxLayout *column = fresh();
    column->addWidget(heading(title));
    column->addWidget(text(reason, true));
    auto *buttons = new QHBoxLayout;
    auto *leave = new QPushButton(tr("Back"));
    leave->setDefault(true);
    connect(leave, &QPushButton::clicked, this, &MainPage::back);
    buttons->addWidget(leave);
    buttons->addWidget(copyForAgentButton([reason] { return reason; }));
    buttons->addStretch();
    column->addLayout(buttons);
    column->addStretch();
}

QString MainPage::pageText() const
{
    QStringList all;
    for (QLabel *label : findChildren<QLabel *>())
        if (label->isVisibleTo(const_cast<MainPage *>(this)))
            all << label->text();
    for (QPushButton *button : findChildren<QPushButton *>())
        if (button->isVisibleTo(const_cast<MainPage *>(this)))
            all << button->text();
    return all.join(QLatin1Char('\n'));
}
