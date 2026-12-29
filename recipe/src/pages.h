// The pages of the window. Each one is told what to show and rebuilds itself;
// it asks for actions with signals and never runs `recipe` itself.
#pragma once

#include "client.h"
#include "model.h"
#include "page.h"

#include <QDialog>
#include <QJsonObject>
#include <QMap>
#include <QPlainTextEdit>
#include <QSet>
#include <QTimer>

#include <functional>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QTreeWidget;
class QVBoxLayout;
class Run;
class StepMark;

// What a run prints, its last lines. They are placed together, ten times a second: a fast
// build prints thousands, and placing each one by itself takes the window longer than the
// build takes to print them.
class OutputView : public QPlainTextEdit {
public:
    OutputView();
    void add(const QString &line);
    // Everything that was added and is still kept.
    QString text();
    void setVisible(bool on) override;
private:
    static constexpr int mostLines = 5000;
    void flush();
    QStringList held_;
    QTimer timer_;
    bool following_ = true;
};

// The list of recipes under its own header, search and two boxes. Those stay
// while the list is drawn again, so typing is not interrupted.
class BrowsePage : public Page {
    Q_OBJECT
public:
    explicit BrowsePage(QWidget *parent = nullptr);
    // `origin`: only the recipes of this source (its `key`); empty for all.
    void show(const Catalog &catalog, const QString &category, const QString &search, const QString &origin);
    void showProblem(const QString &problem);
    // Reading or failing: the header and the boxes are not shown, the words are.
    void showLoading(const QString &title, const QString &words);
    QLineEdit *searchBox() const { return search_; }
    QComboBox *fromBox() const { return from_; }
    QComboBox *categoryBox() const { return category_; }
    // The recipes the list shows now, in order, for a check.
    QStringList listed() const { return listed_; }
signals:
    void openRecipe(const QString &name, Place place);
    // Both start at once. Install goes where `catalog.installPlaces` puts it first ("for me" by default);
    // update acts where the software is.
    void install(const QString &name, Place place);
    void update(const QString &name, Place place);
    // Software installed for me that this window can open.
    void open(const QString &name, Place place);
    // From a search that matches only outside the chosen source or kind.
    void clearFilters();
    void retry();
private:
    // In the list's place when a search matches nothing in it.
    QWidget *noMatch(const Catalog &catalog, const QString &search, bool filtered);
    // One recipe the list is to show. `turned`: about the other place than its row without the source's filter.
    // `at`: its place in the catalog.
    struct Line {
        const Recipe *recipe;
        bool turned;
        qsizetype at;
    };
    // The widgets of one, in the grid's row `line`, with a rule above them unless it is the first in sight.
    struct Row {
        qsizetype at;
        int line;
        QWidget *rule;
        QList<QWidget *> widgets;
        bool shown = true, ruled = true;
    };
    void drawRows(const QList<Line> &lines);
    // What is next to do with one: Install, Update or Open, or the words for why there is no button.
    QWidget *action(const Recipe &recipe, bool turned);
    // The request for the person's own agent to write a recipe: `issue`, and what this window knows of `search`.
    QString request(const Catalog &catalog, const QString &search, const QString &issue) const;
    // The BLOODLOSS look (blood/browse.cpp): the header, and the list as cells with a picture each.
    void dressTop();
    void showCells(const Catalog &catalog, const QString &category, const QString &search, const QString &origin,
                   const QList<Line> &lines);
    void drawCells(const QList<Line> &lines);
    QWidget *top_;
    QLabel *title_, *subtitle_;
    QLineEdit *search_;
    QComboBox *from_, *category_;
    QStringList listed_;
    // The list, and what it was made from; null while something else is shown.
    QScrollArea *list_ = nullptr;
    QList<Row> rows_;
    QWidget *message_ = nullptr;
    QWidget *cells_ = nullptr, *notHere_ = nullptr; // of the BLOODLOSS look
    QString wanted_;                                // the request its "Copy for agent" copies
    Catalog catalog_;
    QString origin_;
    QPalette palette_;
    QFont font_;
};

class RecipePage : public Page {
    Q_OBJECT
public:
    using Page::Page;
    // `keep`: the state of the keep option on this page (the window remembers it for the page).
    // `places`: what the window knows of where software can go, for the sentence under Install.
    // `asked`: the place whose recipe the page is about, when it was opened for one; -1: the place picked beside
    // Install, else where the software is, else where it would go first.
    void show(const Catalog &catalog, const Places &places, const QString &name, bool keep, int asked = -1);
signals:
    void back();
    // From the page of software whose recipe is gone: back to what is installed.
    void backToInstalled();
    // Starts the install at once, in the place the person picked beside the button.
    void install(const QString &name, Place place);
    void update(const QString &name, Place place);
    void remove(const QString &name, Place place);
    void open(const QString &name, Place place);
    // Open the file of that place's recipe.
    void readRecipe(const QString &name, Place place);
    // Another place was picked beside Install, and its recipe is another one: the page is to be drawn for it.
    void placePicked(const QString &name, Place place);
    // "One step at a time": one step alone (download, build or install), where it is made.
    void runStep(const QString &name, Place place, const QString &step);
    // Deletes a program's downloads and build material, or one of them; the installed program stays.
    void cleanup(const QString &name, Place place, Cleanup what);
    // Removes only the installed program and keeps its downloads and build material.
    void removeProgramOnly(const QString &name, Place place);
    // The keep option ("Keep downloads and build after installing") was changed on this page.
    void keepChanged(const QString &name, bool keep);
    // "Check for updates": asks upstream for the newest version of that place's recipe (only when pressed).
    void checkUpstream(const QString &name, Place place);
private:
    // The place picked beside Install, per program.
    QMap<QString, int> scopeChoice_;
    // The box had the keyboard when the page was asked to be drawn again for its pick.
    bool scopeFocus_ = false;
    // Where the software is, in each place that holds it.
    void whereItIs(QVBoxLayout *body, const Catalog &catalog, const QString &name);
    // What can be done to what is installed: remove (the receipt page). Nothing here needs a recipe.
    void actionRows(QVBoxLayout *body, const Catalog &catalog, const QString &name,
                    const QList<const InstalledItem *> &held);
    // Installed software whose recipe is gone: what its receipt says, and what still works.
    void showReceipt(const Catalog &catalog, const QString &name);
};

class RunPage : public Page {
    Q_OBJECT
public:
    using Page::Page;
    // `system`: a system change (`recipe --system`, for everyone). The software is written into the
    // other root of an A/B computer, or into the running root of one with a single root, after the
    // recipe has run, and the root's caches are rebuilt after that: the recipe's own `done` is not the
    // end of it, the command's exit is.
    // `doing` and `done`: the title while one single step runs ("Downloading X") and when it ended
    // ("Downloaded X"); empty for an install or update. `step`: which single step it is (download,
    // build, install), so a failure says only what is true of that step.
    void begin(const Catalog &catalog, const QString &name, Run *run, Place place = Place::Computer, bool system = false,
               const QString &doing = QString(), const QString &done = QString(), const QString &step = QString());
    // "Update all": one run for everyone, then one for the person, on one page. `beginAll` draws the
    // page; `followPhase` follows the run of one place; when that run ends and another place's run is
    // to come, `nextPhase` is asked for, and the window starts it and follows it here. The page names
    // each program's outcome when the last run ends.
    void beginAll(const Catalog &catalog, const QStringList &forEveryone, const QStringList &forMe);
    void followPhase(Run *run, Place place, bool system);
    // What the page says each program did, for a check: one line per program.
    QStringList allResults() const { return results_; }
    // "Update all" follows the phases as they come: one for everyone, then one for the person.
    bool followingAll() const { return all_; }
    // What the command printed on its standard output when it ended (`recipe --system install`
    // says which root it wrote into); empty before.
    QJsonObject answer() const { return answer_; }
    // The run as the page shows it now, for a check.
    bool showsRunning() const;
    QString stateWords() const;
    // What the single run said when it changed nothing (kept as it is, or already current); empty otherwise.
    QString unchangedWords() const;
    // Everything the page shows now, whether or not the window has moved on to another page since:
    // its labels and buttons. For a check.
    QString pageText() const;
signals:
    void back();
    void retry(const QString &name);
    void succeeded(const QString &name);
    // The software is in the system, but rebuilding the system's caches failed: not a failed install.
    // The page stays, with what to do.
    void succeededWithoutCaches(const QString &name);
    void failed(const QString &name);
    void status(const QString &words);
    // "Update all": the run for everyone ended and the person's own is to follow. The window starts
    // it and gives it to `followPhase`.
    void nextPhase();
    // The last phase of "Update all" ended. `failed`: one of the programs did not update.
    void allEnded(bool failed);
private:
    void onEvent(const QJsonObject &event);
    // The end of the run, once: from its last event, or from the command's exit.
    void conclude(bool ok);
    void onFinished(bool ok);
    // The command failed only in its last step: the change is written and `effects.status` is "failed".
    void cachesFailed(const QJsonObject &answer);
    StepMark *mark(const QString &recipe, const QString &step);
    void addPlanRow(const QString &recipe, const QStringList &steps);
    // One place's run of "Update all": its plan, progress, Stop and state, under its own heading. The
    // output stays one box for the page, so both runs' lines are read in order.
    void startAllPhase(const QString &title, Run *run);
    // That run ended: what each of its programs did, then the next phase or the result.
    void endAllPhase(Run *run, bool ok);
    void finishAll();
    // Each program of the run that just ended, with what the command's `outcomes` say (or, for one
    // name, its answer and its failure), and where its step marks are no more than a fallback.
    void recordPhase(const QStringList &names, bool stopped, const QString &problem);
    // Programs whose run never began: named with why.
    void recordNotStarted(const QStringList &names, const QString &why);
    // The BLOODLOSS look (blood/run.cpp) of a run that did not finish: stopped by the person, or
    // broken (the drop, the facts, `buttons`).
    void drawStopped(const QString &what, const QString &kept, const QString &name);
    // `facts` are rows of a word and what it is; `last` are the long ones, with paths, under them.
    void drawBroken(const QString &what, const QString &unchanged, const QList<QPair<QString, QString>> &facts,
                    const QStringList &last, const QList<QPushButton *> &buttons);

    Catalog catalog_;
    QString name_, updatingFrom_, doneWords_, doingWords_, singleStep_;
    Place place_ = Place::Computer;
    Run *run_ = nullptr;
    QVBoxLayout *column_ = nullptr;
    // The BLOODLOSS look: the page around what scrolls, for buttons that stay in sight, and what the
    // program is, under the headline while it runs.
    QVBoxLayout *whole_ = nullptr;
    QWidget *head_ = nullptr;
    QGridLayout *plan_ = nullptr;
    QWidget *planBox_ = nullptr;
    QMap<QString, StepMark *> marks_;
    QLabel *title_ = nullptr, *state_ = nullptr, *outputTitle_ = nullptr;
    QProgressBar *bar_ = nullptr;
    OutputView *output_ = nullptr;
    QPushButton *stop_ = nullptr;
    QLabel *stopNote_ = nullptr;
    int stepsTotal_ = 0, stepsStarted_ = 0;
    bool concluded_ = false, system_ = false;
    QJsonObject answer_;
    // The run's output, and where `recipe` said it keeps its log.
    QStringList lines_;
    QString log_;
    // "Update all": the names of each phase, the phase that runs, its results so far, and what each
    // failed program's own message was.
    bool all_ = false;
    bool phaseStarted_ = false;
    bool anyFailed_ = false, anyUpdated_ = false;
    bool broke_ = false; // something went wrong, not only stopped
    int phase_ = 0;
    QStringList everyone_, mine_, results_;
    QStringList phaseNames_;
    QMap<QString, QString> recipeFailure_;
    // The `msg` of a step that failed, by recipe; and the recipes a `plan` named (with or without steps).
    QMap<QString, QString> stepMessage_;
    QSet<QString> planned_;
    QVBoxLayout *phaseColumn_ = nullptr;
};

// A short change that has no steps of its own: removing, adding or removing a
// source, fetching the lists.
// It shows what is being done, lets it be stopped, shows the command's own output,
// and when it did not finish says why and offers "Try again". The window drives it.
class ChangePage : public Page {
    Q_OBJECT
public:
    struct Words {
        // "Removing GIMP", what it does, and the line under the bar.
        QString title, subtitle, doing;
        // What stopping it means (also asked when the window is closed meanwhile).
        QString stopNote;
        // When it did not finish: the headline, and what is true then.
        QString failed, left;
        // Said in the status line when it worked.
        QString done;
    };
    using Page::Page;
    void begin(const Words &words, Run *run);
signals:
    void retry();
    void back();
private:
    void onFinished(bool ok);
    Words words_;
    Run *run_ = nullptr;
    QVBoxLayout *column_ = nullptr;
    QVBoxLayout *whole_ = nullptr; // the page around what scrolls, in the BLOODLOSS look
    QWidget *progress_ = nullptr;
    OutputView *output_ = nullptr;
    QLabel *outputTitle_ = nullptr;
    QPushButton *stop_ = nullptr;
    QLabel *stopNote_ = nullptr;
};

// Installed: one page that scrolls once. What can be updated now is a card at the
// top; under it one list, grouped by place (below), with the size of each program
// and of what it holds beside its files. Choosing a row shows Open, Update,
// Remove and the rest below the list. Two marks stand in the row and are never
// mixed: "Update" (the recipe as last fetched names another version, or is another
// file, so `recipe update` would change something; known without the network, and
// what the rail's badge counts) and "Newer upstream" (upstream has a version newer
// than the recipe names). The second is known only after the person presses
// "Check for updates", which asks upstream (`recipe updates --upstream`); it is a
// read, not a run: no run page, nothing is installed, and there is nothing to
// press for a newer upstream, because the recipe has to be updated first. Update
// starts at once, from the row or from the program's page (see "Install and Update start at once"). The system's base is one row of its own,
// and the libraries of system groups are shared parts (see "Where software goes").
class InstalledPage : public Page {
    Q_OBJECT
public:
    using Page::Page;
    // `selectedPlace`: which place's row when a name is in two; -1 for the first.
    void show(const Catalog &catalog, const QString &selected, int selectedPlace = -1);
signals:
    void open(const QString &name, Place place);
    void remove(const QString &name, Place place);
    void update(const QString &name, Place place);
    void selected(const QString &name, Place place);
    // The program's page for the row's place; for software whose recipe is gone, what its receipt says.
    void openPage(const QString &name, Place place);
    // The row of the base system: the frame's page that says whether a newer release exists.
    void openRelease();
    // "Check for updates": asks upstream for every installed program's newest version.
    void checkUpstream();
    // "Look for system updates": the system's programs, as root.
    void lookForSystemUpdates();
    // "Update all": the programs of each place that can be updated, some left out.
    void updateAll(const QStringList &forEveryone, const QStringList &forMe);
private:
    // The BLOODLOSS look (blood/installed.cpp): cards and rows with their buttons on them; pressing one
    // opens what the panel under the list says in the other look.
    void drawBlood(QVBoxLayout *column, const Catalog &catalog, const QString &selectedName, int selectedPlace);
};

class RemoveDialog : public QDialog {
public:
    // `takenOut`: what removing does where no store stands behind the software (system software).
    // `lastDesktop`: said before the button when this removes the last desktop of its root; else empty.
    RemoveDialog(const Recipe &recipe, const InstalledItem &item, const QString &takenOut, const QString &lastDesktop,
                 QWidget *parent = nullptr);
};
