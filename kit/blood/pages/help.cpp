// Help in the BLOODLOSS look: what the app is for, then rows that lead to its pages.
#include "../../help.h"
#include "../../parts.h"
#include "../blocks.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace blood;

void HelpPage::drawBlood(QVBoxLayout *column, const HelpText &t)
{
    QVBoxLayout *page = scrolled(column, 14);
    page->addWidget(new Name(tr("Help"), 16, grey));
    page->addWidget(new Headline(tr("What %1 is for").arg(t.name)));
    page->addWidget(sentence(t.purpose, 18));
    page->addWidget(sentence(t.never));

    auto rows = [&](QVBoxLayout *into, const QList<HelpRow> &list) {
        for (const HelpRow &row : list) {
            // A thing to do on a page the app does not have is not offered at all.
            if (!row.target.isEmpty() && !targets_.contains(row.target))
                continue;
            auto *line = new Row(row.title, row.words);
            if (!row.target.isEmpty()) {
                ClickLabel *label = linkLabel(tr("Go to %1").arg(row.page));
                label->setAccessibleName(tr("Go to %1").arg(row.page));
                connect(label, &ClickLabel::clicked, this, [this, target = row.target] { emit go(target); });
                line->right()->addWidget(label);
            }
            into->addWidget(line);
        }
    };
    rows(section(page, tr("How do I…"), false), t.how);

    QVBoxLayout *ideas = section(page, tr("The ideas you need"), false);
    for (const HelpIdea &idea : t.ideas)
        ideas->addWidget(new Row(idea.title, idea.first + QLatin1Char(' ') + idea.more));

    if (!t.wrong.isEmpty()) {
        page->addSpacing(8);
        auto *box = new Box;
        box->column()->addWidget(new Name(tr("When something is wrong"), 18));
        for (const HelpRow &row : t.wrong) {
            box->column()->addWidget(new Name(row.title, 16, soft));
            box->column()->addWidget(sentence(row.words, 16));
            if (!row.target.isEmpty() && targets_.contains(row.target)) {
                ClickLabel *label = linkLabel(tr("Go to %1").arg(row.page));
                connect(label, &ClickLabel::clicked, this, [this, target = row.target] { emit go(target); });
                box->column()->addWidget(label, 0, Qt::AlignLeft);
            }
        }
        page->addWidget(box);
    }

    QVBoxLayout *others = section(page, tr("The other two apps"), false);
    for (const auto &other : t.others) {
        auto *line = new Row(appTitle(other.first), other.second);
        QPushButton *open = button(tr("Open %1").arg(appTitle(other.first)));
        connect(open, &QPushButton::clicked, this, [this, app = other.first] { emit startApp(app); });
        line->right()->addWidget(open);
        others->addWidget(line);
    }

    page->addSpacing(8);
    QPushButton *again = button(tr("Show the first page again"));
    connect(again, &QPushButton::clicked, this, &HelpPage::firstPageAgain);
    page->addLayout(buttonRow({again}, tr("The page you saw when you first opened %1.").arg(t.name)));
    page->addWidget(note(tr("These apps are MIT OR Apache-2.0 and use Qt under the LGPL-3.0; "
                            "see /usr/share/licenses/desktop-apps."), 15));
    page->addStretch();
}
