// The two roots in the BLOODLOSS look: what differs from the usual page before
// the maps: the hearts before anything was compared, the pulse while both are
// read, and the page of a status that could not be read.
#include "../systems.h"

#include "../sideframe.h"
#include "parts.h"

#include "blood/blocks.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

using namespace blood;

namespace {

// A root's letter, what is said of it, and the pulse as far as it is read.
class SideLine : public SideFrame {
public:
    SideLine(const QString &root, const QString &state)
    {
        setMinimumSize(200, 0);
        auto *column = new QVBoxLayout(this);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(4);
        auto *title = new QHBoxLayout;
        title->setSpacing(16);
        title->addWidget(new Name(root, 24));
        title->addWidget(new Name(state, 15, grey));
        said_ = new Name(QString(), 16, soft);
        said_->setWordWrap(true); // an amount read is never cut
        title->addWidget(said_, 1);
        column->addLayout(title);
        pulse_ = new Pulse;
        pulse_->setRange(0, 1000);
        column->addWidget(pulse_);
    }

    void set(double done, const QString &words) override
    {
        said_->setText(words);
        pulse_->setValue(int(1000 * qBound(0.0, done, 1.0)));
    }

protected:
    void paintEvent(QPaintEvent *) override {}

private:
    Name *said_;
    Pulse *pulse_;
};

} // namespace

QLayout *SystemsPage::bloodSides(const SystemsState &state, SideFrame *frames[2])
{
    auto *column = new QVBoxLayout;
    column->setSpacing(12);
    frames[0] = new SideLine(tr("Root %1").arg(state.booted), tr("Booted — locked"));
    frames[1] = new SideLine(tr("Root %1").arg(state.other), tr("Other — unlocked"));
    column->addWidget(frames[0]);
    column->addWidget(frames[1]);
    auto *hearts = new QHBoxLayout;
    hearts->addStretch();
    hearts->addWidget(new Art(QStringLiteral("hearts"), 170));
    hearts->addStretch();
    column->addStretch();
    column->addLayout(hearts);
    column->addStretch();
    return column;
}

// The status could not be read, or the roots could not be compared and there is nothing kept to show.
void SystemsPage::drawBloodFailure(QVBoxLayout *column, const SystemsState &state, const QString &why)
{
    const bool unread = !state.known;
    const QString words = unread ? state.problem : why;
    auto *failure = new Failure(unread ? tr("The two roots could not be read") : tr("They could not be compared"), words);
    if (!unread) {
        failure->facts()->add(tr("Root %1").arg(state.booted), tr("Booted — locked"));
        failure->facts()->add(tr("Root %1").arg(state.other), tr("Other — unlocked"));
    }
    auto *again = blood::button(tr("Try again"), Kind::Main, 48);
    if (unread)
        connect(again, &QPushButton::clicked, this, &SystemsPage::readAgain);
    else
        connect(again, &QPushButton::clicked, this, &SystemsPage::compare);
    failure->buttons()->addWidget(again);
    failure->buttons()->addWidget(copyForAgentButton([words] { return words; }));
    failure->buttons()->addStretch();
    if (!unread) {
        auto *system = blood::button(tr("Open Recab…"), Kind::Quiet, 36);
        system->setToolTip(tr("Copying and starting the other root are done there"));
        connect(system, &QPushButton::clicked, this, &SystemsPage::openSystem);
        failure->column()->addWidget(system, 0, Qt::AlignLeft);
        failure->setNote(passwordAsked_ ? tr("Both roots are read, which can take a few minutes and needs the "
                                             "administrator's password. Nothing is changed on either.")
                                        : tr("Both roots are read, which can take a few minutes. It runs as you, so no "
                                             "password is asked. Nothing is changed on either."));
    }
    column->addWidget(failure, 1);
}
