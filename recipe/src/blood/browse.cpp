// Browse in the BLOODLOSS look: a question, the search field, and every program as a cell
// with its picture. What is listed, and every button, is as in ../pages.cpp.
#include "../pages.h"

#include "blood/blocks.h"
#include "parts.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

using namespace blood;

namespace {

// One program. A click beside its button opens its page, as its name does.
class Cell : public QWidget {
public:
    explicit Cell(std::function<void()> open)
        : open_(std::move(open))
    {
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::PointingHandCursor);
    }
protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()))
            open_();
    }
    void paintEvent(QPaintEvent *) override
    {
        if (underMouse())
            QPainter(this).fillRect(rect(), raised);
    }
private:
    std::function<void()> open_;
};

} // namespace

void BrowsePage::dressTop()
{
    top_->layout()->setContentsMargins(32, 22, 32, 0);
    top_->layout()->setSpacing(16);
    search_->addAction(lineIcon(QStringLiteral("search")), QLineEdit::LeadingPosition);
    search_->setMinimumHeight(46);
    search_->setMinimumWidth(170);
    // Beside the field, which gets the room; in a narrow window they give way first.
    from_->setMinimumSize(110, 46);
    from_->setMaximumWidth(230);
    category_->setMinimumSize(110, 46);
    category_->setMaximumWidth(190);
}

void BrowsePage::showCells(const Catalog &catalog, const QString &category, const QString &search, const QString &origin,
                           const QList<Line> &lines)
{
    if (search.isEmpty() && category.isEmpty())
        title_->setText(tr("What do you need?"));
    // The line under the headline only says what is left out.
    subtitle_->setVisible(!origin.isEmpty() || (!search.isEmpty() && !category.isEmpty()));

    // As the rows of the other look: cells that are still true stay, and the others are hidden.
    auto wanted = [&lines](const Row &row) {
        return std::any_of(lines.cbegin(), lines.cend(), [&row](const Line &line) { return line.at == row.at; });
    };
    if (!list_ || std::count_if(rows_.cbegin(), rows_.cend(), wanted) != lines.size() || origin != origin_ || catalog != catalog_) {
        catalog_ = catalog;
        origin_ = origin;
        drawCells(lines);
    }
    if (message_) {
        // A click inside it may still be on the stack.
        message_->hide();
        message_->deleteLater();
        message_ = nullptr;
    }
    cells_->hide();
    for (const Row &row : std::as_const(rows_))
        row.widgets.first()->setVisible(wanted(row));
    static_cast<Cells *>(cells_)->arrange();
    cells_->setVisible(!lines.isEmpty());
    if (lines.isEmpty()) {
        message_ = search.isEmpty() ? sentence(tr("Nothing here.")) : noMatch(catalog, search, !category.isEmpty() || !origin.isEmpty());
        static_cast<QVBoxLayout *>(list_->widget()->layout())->insertWidget(0, message_);
    }
    notHere_->setVisible(!lines.isEmpty());
    wanted_ = request(catalog, search,
                      search.isEmpty() ? tr("The program I need has no recipe. Ask me which one it is, then write one.")
                                       : tr("None of the recipes found for “%1” is the program I need. Ask me which one it is, then write one.")
                                             .arg(search));
    list_->verticalScrollBar()->setValue(0);
}

void BrowsePage::drawCells(const QList<Line> &lines)
{
    rows_.clear();
    message_ = nullptr; // goes with the list
    QVBoxLayout *column = fresh();
    column->setContentsMargins(32, 16, 32, 20);
    QVBoxLayout *inside = scrolled(column);
    list_ = nullptr;
    for (QWidget *at = inside->parentWidget(); at && !list_; at = at->parentWidget())
        list_ = qobject_cast<QScrollArea *>(at);
    int sourcesWithRecipes = 0;
    for (const Origin &origin : catalog_.origins)
        sourcesWithRecipes += catalog_.countFrom(origin) > 0;

    auto *cells = new Cells(320, 132);
    for (const Line &line : lines) {
        const Recipe &recipe = *line.recipe;
        const QString name = recipe.name;
        const Place place = recipe.place;
        auto *cell = new Cell([this, name, place] { emit openRecipe(name, place); });
        auto *row = new QHBoxLayout(cell);
        row->setContentsMargins(14, 8, 14, 8);
        row->setSpacing(18);
        row->addWidget(new ProgramPicture(name, recipe.category, QString(), 96));
        auto *words = new QVBoxLayout;
        words->setSpacing(3);
        words->addStretch();
        auto *link = new ClickLabel(recipe.shown());
        link->setFont(mono(18));
        link->setAccessibleName(recipe.shown());
        connect(link, &ClickLabel::clicked, this, [this, name, place] { emit openRecipe(name, place); });
        words->addWidget(link, 0, Qt::AlignLeft);
        auto *about = new ElidedLabel(recipe.description);
        about->setFont(read(15));
        words->addWidget(about);
        // What a person should know before the button: proprietary, or not runnable here.
        if (recipe.proprietary())
            words->addWidget(note(tr("Proprietary software"), 15));
        if (!catalog_.unavailable(name, place).isEmpty()) {
            auto *why = new ElidedLabel(catalog_.unavailableLine(name, place));
            why->setFont(read(15));
            words->addWidget(dim(why));
        }
        auto *next = new QHBoxLayout;
        next->setContentsMargins(0, 4, 0, 0);
        next->setSpacing(12);
        QWidget *act = action(recipe, line.turned);
        if (auto *said = qobject_cast<QLabel *>(act)) {
            act = new Name(said->text(), 16, grey);
            delete said;
        }
        next->addWidget(act);
        next->addWidget(new Name(recipe.version, 15, grey), 1);
        words->addLayout(next);
        words->addStretch();
        row->addLayout(words, 1);
        const Origin *its = catalog_.originOf(recipe);
        const QString kind = categoryTitle(recipe.category);
        cell->setToolTip(richPlain(sourcesWithRecipes > 1 && its ? tr("%1\nfrom %2").arg(kind, its->shown()) : kind));
        cells->add(cell);
        rows_ << Row{line.at, 0, nullptr, {cell}};
    }
    cells_ = cells;
    inside->addWidget(cells);
    inside->addStretch();

    // Under the list, always in sight.
    notHere_ = new QWidget;
    auto *row = new QHBoxLayout(notHere_);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(16);
    auto *words = new QVBoxLayout;
    words->setSpacing(4);
    words->addWidget(new Name(tr("Not here?")));
    words->addWidget(sentence(tr("Your agent can write the recipe. Copy the request and paste it to your agent."), 16));
    row->addLayout(words, 1);
    row->addWidget(copyForAgentButton([this] { return wanted_; }));
    column->addWidget(notHere_);
}
