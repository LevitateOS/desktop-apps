// The page of the first time, in the BloodLoss look.
#include "../../firstrun.h"
#include "../../help.h"
#include "../../parts.h"
#include "../blocks.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace blood;

void FirstRunPage::drawBlood(QVBoxLayout *column)
{
    const HelpText t = helpText(app_);
    QVBoxLayout *page = scrolled(column, 16);
    page->addWidget(new Headline(tr("Welcome to %1").arg(t.name), 72));
    page->addWidget(sentence(t.purpose, 18));
    page->addWidget(sentence(t.never));
    auto *knows = section(page, tr("Worth knowing first"), false);
    for (const HelpIdea &idea : t.ideas)
        if (idea.forFirstRun)
            knows->addWidget(new Row(idea.title, idea.first));
    page->addStretch();

    // Outside the scrolled part, so the one button is always in view.
    QPushButton *on = button(tr("Go on to %1").arg(t.name), Kind::Main, 48);
    on->setDefault(true);
    connect(on, &QPushButton::clicked, this, &FirstRunPage::goOn);
    ClickLabel *help = linkLabel(tr("Read Help first"));
    connect(help, &ClickLabel::clicked, this, &FirstRunPage::openHelp);
    QHBoxLayout *row = buttonRow({on, help});
    row->setSpacing(20);
    column->addLayout(row);
    column->addWidget(note(tr("This page is shown once. Help has “Show the first page again”."), 15));
}
