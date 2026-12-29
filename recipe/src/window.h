// The one window: the shared frame, the pages in it, and the flows between them.
#pragma once

#include "client.h"
#include "model.h"
#include "pages.h"
#include "sourceview.h"

#include <QMainWindow>
#include <QMap>
#include <QMessageBox>
#include <QPointer>

#include <functional>



class BrowsePage;
class Frame;
class InstalledPage;
class QStackedWidget;
class RecipePage;
class Refresher;
class RunPage;
class SourcesPage;
class StoragePage;

class Window : public QMainWindow {
    Q_OBJECT
public:
    explicit Window(QWidget *parent = nullptr);

    void showBrowse(const QString &category = QString());
    // `place`: the page is about that place's recipe, where the two lists hold different ones; -1: the page chooses.
    void showRecipe(const QString &name, int place = -1);
    void showInstalled(const QString &selected = QString(), int place = -1);
    // Install and Update start at once and show the run page: the program's page says what
    // will happen before its button. Also "Try again".
    void startInstall(const QString &name, Place place = Place::Computer);
    // A list row's Update: at once, or the program's page when the update raises or adds what the recipe may use.
    void updateFromRow(const QString &name, Place place);
    // "Update all" on Installed: one run for everyone, then one for the person, on one page.
    void updateAll(const QStringList &forEveryone, const QStringList &forMe);
    void askRemove(const QString &name, Place place = Place::Computer);
    // "One step at a time": one single step (download, build or install) of one program, with its own run page.
    void runStep(const QString &name, Place place, const QString &step);
    // Deletes a program's downloads and build material, or one of them; an empty name: every program's.
    void cleanupNow(const QString &name, Place place, Cleanup what);
    void cleanupLogsNow(Place place);
    void removeBuildImageNow(Place place);
    // Removes only the installed program; its downloads and build material stay.
    void removeOnlyProgram(const QString &name, Place place);
    // "Check for updates": asks upstream for the newest version of these programs' recipes of that place (none
    // named: every one installed for me). Only when the person presses it; it never runs by itself.
    void checkUpstream(const QStringList &names, Place place);
    void stopRun();
    void showSources();
    void showStorage();
    // Reads the catalog again, as F5 does.
    void refresh();
    // Fetches the sources' lists again (one, by its `key`, or all), then reads the catalog.
    void fetchSources(const QString &key = QString());
    void lookForSystemUpdates();
    void addSource(const QString &addressOrFolder);
    // From every list that holds it: the computer's first, which can ask for the password.
    void removeSource(const QString &key, bool askFirst = true);
    // Only the recipes of one source; empty for all.
    void chooseSource(const QString &key);

    const Catalog &catalog() const { return catalog_; }
    Frame *frame() const { return frame_; }
    BrowsePage *browsePage() const { return browse_; }
    Places places() const { return client_.places(); }
    bool busy() const { return run_ != nullptr || changeRun_ != nullptr || client_.loading() || checking_; }
    // From a checkout: remove without the question.
    void removeNow(const QString &name, Place place = Place::Computer);
    StoragePage *storagePage() const { return storage_; }
    InstalledPage *installedPage() const { return installed_; }
    RecipePage *recipePage() const { return recipe_; }
    RunPage *runPage() const { return runPage_; }
    ChangePage *changePage() const { return change_; }
    // Starts the program of an installed piece of software, from the profile of the place it is in.
    void open(const QString &name, Place place);
    // The question asked when the window is closed while something runs, and the one that asks
    // whether to remove: open until answered, else null. For a check.
    QMessageBox *closeQuestion() const { return closeBox_; }
    RemoveDialog *removeQuestion() const { return removeBox_; }
    // The read-only viewer of a recipe's file: open until closed, else null. For a check.
    SourceViewer *sourceViewer() const { return viewer_; }
    // Shows the file Recipe will really run for this recipe (`recipe info` names it), read-only.
    void viewSource(const QString &name, Place place);
    // Shows a recipe file at a path Recipe named (a recipe it could not read).
    void viewFile(const QString &path, const QString &from);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    // Reads the catalog without holding the window up, then does `then`.
    // When it cannot be read, the page says why and `then` is not done.
    void reload(std::function<void()> then);
    // The boxes of the Browse page, and the number on Updates.
    void fillSources();
    void fillCategories();
    void fillRail();
    // The status line: where the recipes are from, and what is being built.
    void updateStatus();
    // Takes a said-for-a-moment line away at once.
    void clearFlash();
    // A short change has a page of its own: what is being done, Stop, the command's output, and
    // when it did not finish, why. `make` starts the same command again for "Try again".
    // `next`: a second command of the same change, started when the first ended well.
    void change(const ChangePage::Words &words, std::function<Run *()> make, std::function<Run *()> next = nullptr);
    void leaveChange();
    // `run`: the change that ended.
    void changeEnded(bool ok, const Run *run);
    // `stay`: the software is in, but the system's caches could not be rebuilt; the run page stays.
    void runEnded(const QString &name, bool ok, bool stay = false);
    // "Update all": the run for everyone ended; the person's own follows.
    void updateAllNext();
    void updateAllEnded(bool failed);
    // Closing while something runs: the question, what it says, and ending the run first.
    void askClose();
    void stopAndClose();
    Run *runningRun() const;
    QString closeWords() const;
    ChangePage::Words removeWords(const QString &name, Place place) const;
    QString lastDesktopWords(const QString &name, const InstalledItem &item) const;
    QString shownName(const QString &name, Place place) const { return catalog_.shownName(name, place); }
    // The keep option as set on the program's page: left as remembered until the person changes it.
    Keep keepFor(const QString &name) const;

    RecipeClient client_;
    Catalog catalog_;
    Run *run_ = nullptr;
    // The short change that is running (remove, a source), if any.
    Run *changeRun_ = nullptr;
    std::function<Run *()> remake_, changeNext_;
    ChangePage::Words changeWords_;
    // What the install or update that runs is, for the question when the window closes.
    QString runName_;
    bool runUpdate_ = false;
    // Which single step runs (download, build, install); empty for an install or update.
    QString runStepName_;
    // A single step runs (not an install or update): said when it ended, and how to run it again.
    QString runDone_;
    std::function<void()> stepAgain_;
    QMap<QString, bool> keepChoice_;
    // "Update all": the names of each place, while its two runs go.
    QStringList allEveryone_, allMine_;
    bool allUpdate_ = false;
    bool checking_ = false;
    QPointer<QMessageBox> closeBox_;
    QPointer<RemoveDialog> removeBox_;
    QPointer<SourceViewer> viewer_;
    // The folder or address being added as a source; once added, the Sources page shows it.
    QString addedWhere_;
    bool closing_ = false, closeAfterStop_ = false;
    // A read asked for while another is going: done as soon as that one ends.
    bool reloadQueued_ = false;
    std::function<void()> queuedThen_;
    Place runPlace_ = Place::Computer; // where the running (or last) run acts
    std::function<void()> again_;
    QString installedChoice_;
    int installedPlace_ = -1;
    QString origin_;    // the key of the source chosen on the Browse page; empty: all
    QString category_;  // the category last browsed
    bool read_ = false; // the catalog was read at least once
    Refresher *refresher_;
    QString readWords_, buildingWords_;

    Frame *frame_;
    QStackedWidget *stack_;
    BrowsePage *browse_;
    RecipePage *recipe_;
    RunPage *runPage_;
    ChangePage *change_;
    InstalledPage *installed_;
    SourcesPage *sources_;
    StoragePage *storage_;
};
