// Sources in the BloodLoss look: a row for each, the ways to add one, and in a box how one's
// own agent writes a recipe. What is listed, and every button, is as in ../sources.cpp.
#include "../sources.h"

#include "blood/blocks.h"
#include "parts.h"
#include "views.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

using namespace blood;

void SourcesPage::drawBlood(QVBoxLayout *column, const Catalog &catalog)
{
    column->addWidget(new Headline(tr("Where recipes come from")));
    QVBoxLayout *page = scrolled(column, 0);
    page->addWidget(sentence(tr("Where recipes come from: repositories whose list is fetched, and folders on this "
                                "computer. Nothing is installed from a source until you ask.")));
    page->addSpacing(14);
    for (const Origin &origin : catalog.origins) {
        const QString name = origin.name, key = origin.key;
        QString title = origin.shown();
        title[0] = title[0].toUpper();
        auto *row = new blood::Row(title == origin.name ? title : tr("%1 (%2)").arg(title, origin.name), QString(),
                                   origin.remote() ? QStringLiteral("web") : QStringLiteral("folder"), 76);
        // The icon at the name, and air between the lines and the words.
        row->layout()->setContentsMargins(0, 16, 0, 18);
        row->layout()->itemAt(0)->setAlignment(Qt::AlignTop);
        // The column of words ends with a stretch: these go before it.
        QVBoxLayout *words = row->words();
        auto under = [words](QLabel *label) { words->insertWidget(words->count() - 1, label); };
        // A folder's path is a path: shown as one.
        under(origin.remote() ? note(origin.where(), 15) : value(origin.where(), 14, grey));
        if (catalog.twoPlaces && origin.forMe != origin.forEveryone)
            under(note(origin.forMe ? tr("Only for software “For me”.") : tr("Only for software for everyone."), 15));
        const int recipes = catalog.countFrom(origin);
        const QString state = tr("%1. %2.").arg(counted(recipes, tr("%1 recipe"), tr("%1 recipes")), origin.state());
        under(origin.problem.isEmpty() ? note(state, 15) : sentence(state, 15));
        // Under the words, on as many lines as they need: beside them they would leave none.
        auto *buttons = new Flow;
        if (recipes) {
            QPushButton *look = blood::button(tr("Show its recipes"));
            connect(look, &QPushButton::clicked, this, [this, key] { emit browse(key); });
            buttons->addWidget(look);
        }
        if (!origin.remote() && !origin.path.isEmpty()) {
            QPushButton *folder = blood::button(tr("Open the folder"));
            const QString path = origin.path;
            connect(folder, &QPushButton::clicked, this, [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
            buttons->addWidget(folder);
        }
        if (origin.remote()) {
            QPushButton *again = blood::button(tr("Fetch again"));
            connect(again, &QPushButton::clicked, this, [this, key] { emit refresh(key); });
            buttons->addWidget(again);
        }
        // The two folders Recipe always reads, and the system release's own recipes, are not
        // sources that can be removed.
        if (name != QLatin1String("local") && name != QLatin1String("image") && origin.kind != QLatin1String("release")) {
            QPushButton *drop = blood::button(tr("Remove…"), Kind::Quiet);
            connect(drop, &QPushButton::clicked, this, [this, key] { emit remove(key); });
            buttons->addWidget(drop);
        }
        words->insertSpacing(words->count() - 1, 8);
        words->insertLayout(words->count() - 1, buttons);
        page->addWidget(row);
    }
    if (catalog.origins.isEmpty())
        page->addWidget(note(tr("recipe named no source.")));
    page->addSpacing(14);
    QPushButton *more = blood::button(tr("Add a source…"));
    connect(more, &QPushButton::clicked, this, &SourcesPage::askAddress);
    QPushButton *folder = blood::button(tr("Add my recipe folder…"));
    connect(folder, &QPushButton::clicked, this, &SourcesPage::askFolder);
    QPushButton *all = blood::button(tr("Fetch all again"), Kind::Quiet);
    connect(all, &QPushButton::clicked, this, [this] { emit refresh(QString()); });
    auto *adds = new Flow;
    adds->addWidget(more);
    adds->addWidget(folder);
    adds->addWidget(all);
    page->addLayout(adds);

    // Recipes `recipe list` could not read: named with its own reason, and not offered.
    if (!catalog.unreadableRecipes.isEmpty()) {
        page->addSpacing(14);
        QVBoxLayout *problems = section(page, counted(catalog.unreadableRecipes.size(), tr("%1 recipe could not be read"),
                                                      tr("%1 recipes could not be read")),
                                        false);
        problems->addWidget(note(tr("They are not offered until they can be."), 15));
        for (const RecipeProblem &problem : catalog.unreadableRecipes) {
            auto *row = new blood::Row(QString());
            row->words()->insertWidget(1, value(QFileInfo(problem.path).fileName(), 16, bone));
            row->words()->insertWidget(2, sentence(problem.problem, 15));
            QPushButton *read = blood::button(tr("Read the file"));
            const QString path = problem.path;
            connect(read, &QPushButton::clicked, this, [this, path] { emit viewFile(path); });
            row->right()->addWidget(read);
            row->layout()->setContentsMargins(0, 13, 0, 13);
            problems->addWidget(row);
        }
    }

    // Teaching: how to use recipes of one's own, with one's own agent.
    page->addStretch();
    page->addSpacing(18);
    auto *box = new Box;
    box->column()->addWidget(new Name(tr("Use your own recipes, and your own agent"), 20));
    box->column()->addWidget(sentence(ownRecipesWords(catalog)));
    page->addWidget(box);
}
