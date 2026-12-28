// A run that did not finish, in the BloodLoss look. What is said, and every button, is as in
// ../pages.cpp.
#include "../pages.h"

#include "blood/blocks.h"
#include "views.h"

#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

using namespace blood;

// The person stopped it: nothing went wrong, so no drop.
void RunPage::drawStopped(const QString &what, const QString &kept, const QString &name)
{
    head_->hide();
    planBox_->hide();
    auto *said = new QWidget;
    auto *column = new QVBoxLayout(said);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(16);
    column->addWidget(new Headline(what));
    column->addWidget(sentence(kept, 18));
    column_->insertWidget(1, said);
    QPushButton *again = blood::button(tr("Try again"), Kind::Line, 48);
    QPushButton *leave = blood::button(tr("Back"), Kind::Quiet, 48);
    connect(again, &QPushButton::clicked, this, [this, name] { emit retry(name); });
    connect(leave, &QPushButton::clicked, this, &RunPage::back);
    foot(whole_, {again, leave});
}

void RunPage::drawBroken(const QString &what, const QString &unchanged, const QList<QPair<QString, QString>> &facts,
                         const QStringList &last, const QList<QPushButton *> &buttons)
{
    // The failure is the page: the headline of the run and its steps make room for it.
    head_->hide();
    planBox_->hide();
    auto *broken = new Broken(what, unchanged);
    for (const auto &[word, value] : facts)
        broken->addFact(word, value);
    for (const QString &each : last)
        broken->addLast(each);
    column_->insertWidget(1, broken);
    column_->addStretch();
    foot(whole_, buttons);
}
