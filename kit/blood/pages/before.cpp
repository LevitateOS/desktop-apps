// The page before something starts, in the BLOODLOSS look: the question, the places as
// boxes to choose, what will happen, and the one button.
#include "../../before.h"
#include "../../parts.h"
#include "../blocks.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace blood;

void BeforePage::showBlood(QVBoxLayout *column)
{
    const Content &content = content_;
    column->addWidget(new Headline(content.title));
    column->addWidget(sentence(tr("Nothing has started. This is what will happen if you go on.")));
    QVBoxLayout *page = scrolled(column, 16);
    scroll_ = nullptr;
    for (QWidget *at = page->parentWidget(); at && !scroll_; at = at->parentWidget())
        scroll_ = qobject_cast<QScrollArea *>(at);

    if (!content.choices.isEmpty()) {
        page->addWidget(new Name(content.whereTitle, 16, grey));
        const bool several = content.choices.size() > 1;
        auto *places = new QWidget; // the boxes exclude each other by having one parent
        auto *row = new QHBoxLayout(places);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(14);
        for (const Choice &choice : content.choices) {
            const QString under = QStringList{choice.first, choice.second}.join(QLatin1Char('\n')).trimmed();
            if (several) {
                auto *box = new ChoiceBox(choice.name, under);
                box->setChecked(choice.key == content.chosen);
                connect(box, &QRadioButton::clicked, this, [this, key = choice.key] { choose(key); });
                row->addWidget(box, 1);
            } else {
                auto *box = new Box(true);
                box->column()->setSpacing(4);
                box->column()->addWidget(new Name(choice.name));
                if (!under.isEmpty())
                    box->column()->addWidget(sentence(under, 16));
                row->addWidget(box, 1);
            }
        }
        page->addWidget(places);
    }
    if (!content.happens.isEmpty()) {
        QVBoxLayout *happens = section(page, content.happensTitle);
        for (const QString &one : content.happens)
            happens->addWidget(sentence(one));
    }
    if (!content.table.isEmpty() || !content.tableNote.isEmpty()) {
        QVBoxLayout *table = section(page, content.tableTitle, false);
        auto *facts = new Facts(200);
        for (const auto &row : content.table)
            facts->add(row.first, row.second);
        table->addWidget(facts);
        if (!content.tableNote.isEmpty())
            page->addWidget(note(content.tableNote));
    }
    page->addStretch();

    if (!content.foot.isEmpty() || !content.linkWords.isEmpty()) {
        auto *foot = new QHBoxLayout;
        foot->setSpacing(14);
        foot->addWidget(note(content.foot), 1);
        if (!content.linkWords.isEmpty()) {
            ClickLabel *link = linkLabel(content.linkWords);
            connect(link, &ClickLabel::clicked, this, &BeforePage::linkClicked);
            foot->addWidget(link);
        }
        column->addLayout(foot);
    }
    QPushButton *go = button(content.go, Kind::Main, 48);
    go->setDefault(true);
    connect(go, &QPushButton::clicked, this, [this] { emit confirmed(content_.chosen); });
    QPushButton *cancel = button(tr("Cancel"), Kind::Quiet, 48);
    connect(cancel, &QPushButton::clicked, this, &BeforePage::cancelled);
    column->addLayout(buttonRow({go, cancel}));
    go->setFocus();
}
