#include "help.h"

#include "blood/blood.h"
#include "parts.h"
#include "release.h"

#include <QAbstractButton>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

namespace {

// Where each sentence below comes from is in the README of the app it is about
// ("What a person sees", and the "Known limits" list); a sentence that no README or
// piece of code makes true is not here.

const int readingWidth = 720;

// The app that installs a release here: Recab where there are two roots, else the Updater.
QPair<Frame::App, QString> installerApp()
{
    if (releaseInstaller() == ReleaseInstaller::Recab)
        return {Frame::Recab, QObject::tr("See how A and B differ, copy one over to the other, and restart into "
                                          "the other one.")};
    return {Frame::Updater, QObject::tr("Install a newer release of this system.")};
}

// ---- Recab

HelpText systemText()
{
    HelpText t;
    t.name = QObject::tr("Recab");
    t.purpose = QObject::tr(
        "This computer has two root partitions, A and B. Recab shows what differs between them, copies one over to the "
        "other, and starts them. The one you are using is locked; the other one is open, and changes go in there.");
    t.never = QObject::tr(
        "It warns before an older system is started.");
    t.ideas = {
        {QObject::tr("Locked and open"),
         QObject::tr("The system you are using is locked: it cannot be changed while it runs."),
         QObject::tr("The other one is open for changes. Restart into it and the two swap. If it does not start, the "
                     "computer goes back by itself."),
         false},
        {QObject::tr("Changes made by hand"),
         QObject::tr("Recab also lists the files that were changed by hand."),
         QObject::tr("It compares them with how they were when A and B were last the same. That needs the administrator "
                     "password."),
         false}};
    t.how = {
        {QObject::tr("Try a change"),
         QObject::tr("Ask your AI for it, or change files in the open system, then press \u201cRestart into\u201d."),
         QStringLiteral("home"), QObject::tr("A and B")},
        {QObject::tr("Copy"),
         QObject::tr("\u201cCopy\u201d brings what you are using into the other one. What the other one has of its own "
                     "stays; when both changed the same thing, you choose."),
         QStringLiteral("home"), QObject::tr("A and B")},
        {QObject::tr("Get a new release"),
         QObject::tr("\u201cCheck for updates\u201d at the bottom right puts it into the open system."),
         QString(), QString()},
        {QObject::tr("Take a setting back"),
         QObject::tr("A and B use the same settings. Save them, bring saved ones back, or use a file as the system ships it."),
         QStringLiteral("settings"), QObject::tr("Settings of both")}};
    t.wrong = {
        {QObject::tr("Something stopped"),
         QObject::tr("The page says why. \u201cCopy for agent\u201d puts the whole text on the clipboard, to paste into your "
                     "own agent."),
         QString(), QString()},
        {QObject::tr("Not everything started"),
         QObject::tr("Recab says which service did not start. Restart into the other system, or keep this one."),
         QStringLiteral("home"), QObject::tr("A and B")}};
    t.others = {{Frame::Recipe, QObject::tr("Find, install, update and remove software.")},
                {Frame::Recdirstat, QObject::tr("See how full the disk is and find mess, and compare the two roots where "
                                          "there are two.")}};
    return t;
}

// ---- Recipe

HelpText recipeText()
{
    HelpText t;
    t.name = QObject::tr("Recipe");
    t.purpose = QObject::tr(
        "Recipe is where you find software, see what its recipe will do and what it may use, install it, update it and "
        "remove it. Recipe fetches each program, builds it where the recipe says so, and holds the recipe to limits.");
    t.never = QObject::tr(
        "It installs or updates nothing until you press “Install” or “Update”. The program's page says what will happen "
        "before the button; Remove asks first.");
    t.ideas = {
        {QObject::tr("Recipes"),
         QObject::tr("A recipe says how a program is fetched and built, what it needs and what it may use."),
         QObject::tr("A program's page shows what its recipe says: where it is from, what comes with it and what it may "
                     "use. Read it before you press “Install”: the install starts at once."),
         true},
        {QObject::tr("What a recipe may use"),
         QObject::tr("A recipe that starts programs runs in a sandbox; any other runs on this computer, confined."),
         QObject::tr("It declares the network addresses it may reach, the most it may download, memory, disk and time; "
                     "the program's page lists them before the button. Programs started in the sandbox are held less "
                     "tightly on the network: they reach any server on a declared port, and their downloads are not counted."),
         true},
        {QObject::tr("The two places software goes"),
         QObject::tr("Software goes either for you alone or for the whole computer."),
         QObject::tr("“For me” goes into your own folder, takes effect at once, is only for you and asks for no "
                     "password. “For this computer” is for everyone and asks for the administrator's password; on a "
                     "locked computer it goes into the other root and takes effect once that root is started. The program's "
                     "page says which place beside “Install”, and lets you choose when both are open."),
         true}};
    t.how = {
        {QObject::tr("Find and install a program"),
         QObject::tr("Search, or pick a kind, then open a program. Its page says what will happen, what it may use and where "
                     "it goes; “Install” starts the install at once."),
         QStringLiteral("browse"), QObject::tr("Browse")},
        {QObject::tr("See what is installed, and remove it"),
         QObject::tr("Installed lists what is installed and in which place. “Open” starts a program from the place it is "
                     "installed in. A program can be removed; Remove asks first in its own small window. A program whose "
                     "recipe is gone shows its receipt instead, with what still works without a recipe."),
         QStringLiteral("installed"), QObject::tr("Installed")},
        {QObject::tr("Update"),
         QObject::tr("Installed marks a program “Update” when its recipe names a newer version than the one installed; "
                     "“Update” installs it. “Check for updates” asks upstream whether a program has a newer version than its "
                     "recipe names (“Newer upstream”); there is nothing to press for that: the recipe has to be updated first."),
         QStringLiteral("installed"), QObject::tr("Installed")},
        {QObject::tr("See what takes room"),
         QObject::tr("Storage shows what Recipe holds: installed programs, downloads, builds, what is kept, unfinished "
                     "runs, the build image and logs, each with its size and a way to remove it, and what was done to the "
                     "stores."),
         QStringLiteral("storage"), QObject::tr("Storage")},
        {QObject::tr("See where recipes come from"),
         QObject::tr("Sources lists them. “Fetch again” reads one again; “Add a source…” takes an address or a folder."),
         QStringLiteral("sources"), QObject::tr("Sources")}};
    t.wrong = {
        {QObject::tr("An install or update stopped"),
         QObject::tr("The page says what stopped and shows what Recipe recorded. “Try again” repeats it, and “Copy for "
                     "agent” puts the whole output on the clipboard, to paste into your own agent. Removing, sources "
                     "and fetching have a page of their own, with Stop where it can be stopped; if one does "
                     "not finish it shows Recipe's message, “Try again” and “Copy for agent”."),
         QString(), QString()}};
    t.others = {installerApp(),
                {Frame::Recdirstat, QObject::tr("See how full the disk is, find mess and hand the list to your agent, and compare the two "
                                          "roots where there are two.")}};
    return t;
}

// ---- Recdirstat

HelpText diskText()
{
    HelpText t;
    t.name = QObject::tr("Recdirstat");
    t.purpose = QObject::tr(
        "Recdirstat shows how full the place for your files is, where the mess is hiding, and, where the computer has two roots, how alike they are. "
        "What belongs to Recipe is listed, but Recdirstat leaves it alone.");
    t.never = QObject::tr(
        "It changes nothing on your disk: it only reads and shows.");
    t.ideas = {
        {QObject::tr("Mess"),
         QObject::tr("Mess is what the rules name as leftovers."),
         QObject::tr("Caches, build leftovers, the trash, old downloads, big files nobody has touched for a year, and "
                     "places you pick yourself. The rules look only at your home folder and Recipe's own folders, which are "
                     "listed but never handed over. “Never suggest this” keeps a "
                     "place off the list; “Suggest it again” on Mess puts it back."),
         true}};
    t.how = {
        {QObject::tr("See how full the disk is"),
         QObject::tr("The disk says how much room is left, what could be freed, every partition of the disk and whose "
                     "room it is."),
         QStringLiteral("disk"), QObject::tr("The disk")},
        {QObject::tr("Find what takes the room"),
         QObject::tr("Browse shows a folder as a list and as a map. “Biggest files” and “Not used for a year” list single "
                     "files of 1 MiB or more."),
         QStringLiteral("browse"), QObject::tr("Browse")},
        {QObject::tr("Hand mess to your agent"),
         QObject::tr("Tick the places, then choose “Copy for agent”, which puts the ticked places and the facts about "
                     "them on the clipboard, to paste into your own agent."),
         QStringLiteral("mess"), QObject::tr("Mess")},
        {QObject::tr("Compare the two roots"),
         QObject::tr("On a computer with two roots, choose “Compare”. A page says first that both roots are read and that "
                     "it can take a few minutes."),
         QStringLiteral("systems"), QObject::tr("The two roots")}};
    t.others = {{Frame::Recipe, QObject::tr("Find, install, update and remove software.")},
                installerApp()};
    return t;
}

// Whether a widget is on the page now: Page hides the old body while it waits to be deleted.
bool onPage(const QWidget *widget, const QWidget *page)
{
    for (const QWidget *w = widget; w && w != page; w = w->parentWidget())
        if (w->isHidden() && w->testAttribute(Qt::WA_WState_ExplicitShowHide))
            return false;
    return true;
}

// ---- Drawing

QLabel *sectionHead(const QString &words)
{
    QLabel *head = strong(words);
    QFont font = head->font();
    font.setPointSizeF(font.pointSizeF() * 1.2);
    head->setFont(font);
    return head;
}

} // namespace

QString appTitle(Frame::App app)
{
    return app == Frame::Recipe  ? QObject::tr("Recipe")
           : app == Frame::Recab ? QObject::tr("Recab")
           : app == Frame::Updater ? QObject::tr("Updater")
                                   : QObject::tr("Recdirstat");
}

HelpText helpText(Frame::App app)
{
    return app == Frame::Recipe ? recipeText() : app == Frame::Recab ? systemText() : diskText();
}

HelpPage::HelpPage(Frame::App app, QWidget *parent)
    : Page(parent)
    , app_(app)
{
    draw({});
}

void HelpPage::draw(const QStringList &targets)
{
    targets_ = targets;
    const HelpText t = helpText(app_);
    QVBoxLayout *column = fresh();
    if (bloodLook()) {
        drawBlood(column, t);
        return;
    }

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *body = new QWidget;
    auto *page = new QVBoxLayout(body);
    page->setContentsMargins(0, 0, 12, 0);
    page->setSpacing(10);
    scroll->setWidget(body);
    column->addWidget(scroll, 1);

    // One column no wider than a line can be read in, at the left.
    auto *wide = new QWidget;
    wide->setMaximumWidth(readingWidth);
    auto *lines = new QVBoxLayout(wide);
    lines->setContentsMargins(0, 0, 0, 0);
    lines->setSpacing(10);
    auto *rowOfWide = new QHBoxLayout;
    rowOfWide->addWidget(wide, 1);
    rowOfWide->addStretch(1);
    page->addLayout(rowOfWide);
    page->addStretch();

    lines->addWidget(heading(tr("Help")));
    lines->addWidget(dim(text(tr("What %1 is for, the ideas behind it, and where to look when something is wrong.").arg(t.name),
                              true)));

    // A link is only drawn when its page exists.
    auto exists = [&](const QString &target) {
        return targets.contains(target);
    };
    auto link = [&](QVBoxLayout *into, const HelpRow &row) {
        if (row.target.isEmpty())
            return;
        ClickLabel *label = linkLabel(tr("Go to %1").arg(row.page));
        label->setAccessibleName(tr("Go to %1").arg(row.page));
        connect(label, &ClickLabel::clicked, this, [this, target = row.target] { emit go(target); });
        into->addWidget(label, 0, Qt::AlignLeft);
    };
    auto rows = [&](const QList<HelpRow> &list) {
        auto *panel = new Panel;
        QVBoxLayout *inside = panel->column();
        inside->setSpacing(4);
        bool first = true;
        for (const HelpRow &row : list) {
            // A thing to do on a page the app does not have is not offered at all.
            if (!row.target.isEmpty() && !exists(row.target))
                continue;
            if (!first)
                inside->addWidget(rule());
            first = false;
            inside->addWidget(strong(row.title));
            inside->addWidget(text(row.words, true));
            link(inside, row);
        }
        return panel;
    };

    // ---- What it is for
    lines->addSpacing(6);
    lines->addWidget(sectionHead(tr("What %1 is for").arg(t.name)));
    lines->addWidget(text(t.purpose, true));
    lines->addWidget(text(t.never, true));

    // ---- The ideas
    lines->addSpacing(8);
    lines->addWidget(sectionHead(tr("The ideas you need")));
    {
        auto *panel = new Panel;
        QVBoxLayout *inside = panel->column();
        inside->setSpacing(4);
        bool first = true;
        for (const HelpIdea &idea : t.ideas) {
            if (!first)
                inside->addWidget(rule());
            first = false;
            inside->addWidget(strong(idea.title));
            inside->addWidget(text(idea.first + QLatin1Char(' ') + idea.more, true));
        }
        lines->addWidget(panel);
    }

    // ---- How do I
    lines->addSpacing(8);
    lines->addWidget(sectionHead(tr("How do I…")));
    lines->addWidget(rows(t.how));

    // ---- When something is wrong
    if (!t.wrong.isEmpty()) {
        lines->addSpacing(8);
        lines->addWidget(sectionHead(tr("When something is wrong")));
        lines->addWidget(rows(t.wrong));
    }

    // ---- The other apps
    lines->addSpacing(8);
    lines->addWidget(sectionHead(tr("The other two apps")));
    {
        auto *panel = new Panel;
        QVBoxLayout *inside = panel->column();
        inside->setSpacing(8);
        for (const auto &other : t.others) {
            auto *row = new QHBoxLayout;
            row->setSpacing(12);
            auto *words = new QVBoxLayout;
            words->setSpacing(1);
            words->addWidget(strong(appTitle(other.first)));
            words->addWidget(text(other.second, true));
            row->addLayout(words, 1);
            auto *open = new QPushButton(tr("Open %1").arg(appTitle(other.first)));
            connect(open, &QPushButton::clicked, this, [this, app = other.first] { emit startApp(app); });
            row->addWidget(open, 0, Qt::AlignVCenter);
            inside->addLayout(row);
        }
        lines->addWidget(panel);
    }

    // ---- The first page
    lines->addSpacing(8);
    {
        auto *row = new QHBoxLayout;
        auto *again = new QPushButton(tr("Show the first page again"));
        connect(again, &QPushButton::clicked, this, &HelpPage::firstPageAgain);
        row->addWidget(again);
        row->addWidget(dim(text(tr("The page you saw when you first opened %1.").arg(t.name))), 1);
        lines->addLayout(row);
    }

    // ---- Licence and the Qt notice (LGPL-3.0 section 4(a))
    lines->addSpacing(8);
    lines->addWidget(dim(text(tr("These apps are MIT OR Apache-2.0 and use Qt under the LGPL-3.0; "
                                 "see /usr/share/licenses/desktop-apps."), true)));
}

QString HelpPage::pageText() const
{
    QStringList all;
    for (QLabel *label : findChildren<QLabel *>())
        if (onPage(label, this))
            all << label->text();
    for (QAbstractButton *button : findChildren<QAbstractButton *>())
        if (onPage(button, this))
            all << button->text();
    return all.join(QLatin1Char('\n'));
}

QStringList HelpPage::links() const
{
    QStringList words;
    for (ClickLabel *label : findChildren<ClickLabel *>())
        if (onPage(label, this))
            words << label->text();
    return words;
}

bool HelpPage::scrollDown()
{
    for (QScrollArea *area : findChildren<QScrollArea *>()) {
        if (!onPage(area, this))
            continue;
        QScrollBar *bar = area->verticalScrollBar();
        if (bar->value() >= bar->maximum())
            return false;
        bar->setValue(qMin(bar->maximum(), bar->value() + area->viewport()->height() - 40));
        return true;
    }
    return false;
}

bool HelpPage::press(const QString &words)
{
    for (ClickLabel *label : findChildren<ClickLabel *>()) {
        if (label->text() == words && onPage(label, this)) {
            emit label->clicked();
            return true;
        }
    }
    for (QAbstractButton *button : findChildren<QAbstractButton *>()) {
        if (button->text() == words && button->isEnabled() && onPage(button, this)) {
            button->click();
            return true;
        }
    }
    return false;
}
