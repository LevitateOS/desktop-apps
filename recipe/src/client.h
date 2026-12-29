// The only place that runs `recipe`. Reads go through as the desktop user;
// changes go through the root helper (pkexec), which shows the desktop's own
// password prompt.
#pragma once

#include "model.h"
#include "run.h"

#include <QObject>
#include <QPointer>
#include <QProcess>

#include <functional>
#include <memory>

// The places software can go on this computer, as the client knows them.
struct Places {
    // One explicit store (RECIPE_GUI_PACKAGE_ROOT): the only place, no choice.
    bool one = false;
    // The kernel command line says `recab.immutable`: an A/B system. "For everyone"
    // changes are written into the other root and become active when it is booted. Without it
    // they are written into the running root and are active at once. Both are `recipe --system`.
    bool ab = false;
    // The explicit store (RECIPE_GUI_PACKAGE_ROOT), else the store whose sources are read.
    QString systemRoot;
    // The computer's changes go through a root helper that asks for the password.
    bool password = false;
};

// The keep option of an install, update or build (section 6.4): as remembered, `--keep`, `--no-keep`.
enum class Keep { Default, Keep, NoKeep };
// What `cleanup` deletes of a program: its downloads and build material, or one of them.
enum class Cleanup { Everything, Downloads, Build };

class RecipeClient : public QObject {
    Q_OBJECT
public:
    explicit RecipeClient(QObject *parent = nullptr);

    // Read again every time: a check swaps the command line file between passes.
    Places places() const;

    // Reads the catalog from `list`, `installed`, `updates`, `storage` and `history` in parallel,
    // without holding the window up. `done` gets the catalog, or the
    // problem when it could not be read.
    using Loaded = std::function<void(bool ok, const Catalog &catalog, const QString &problem)>;
    void load(Loaded done);
    bool loading() const { return loading_ > 0; }

    // The single steps and the changes (section 6.3 of the recipe format). Each names the place it
    // is made in (see model.h, `Place`). A run's events come as they happen and its result
    // (`RunResult`) as `Run::answer()` at the end.
    Run *download(const QString &name, Place place);
    Run *build(const QString &name, Place place, Keep keep = Keep::Default);
    Run *install(const QString &name, Place place, Keep keep = Keep::Default);
    Run *update(const QString &name, Place place, Keep keep = Keep::Default);
    // "Update all": one run for several programs (`recipe update NAME…`).
    // The keep option is not named, so each program keeps its own.
    Run *updateAll(const QStringList &names, Place place);
    // `onlyProgram`: remove the program and keep its downloads and build material (`--keep`).
    Run *remove(const QString &name, Place place, bool onlyProgram = false);
    // Deletes a program's downloads and build material; the installed program stays. An empty name:
    // every program's.
    Run *cleanup(const QString &name, Place place, Cleanup what = Cleanup::Everything);
    Run *cleanupLogs(Place place);
    // Deletes the cached build image; it is fetched again when a recipe needs it.
    Run *removeBuildImage(Place place);

    // "Check for updates": `recipe updates --upstream --json`, for these programs (none named: every
    // one installed for me), looked up in the list of `place`: mine, else the computer's. Only when
    // the person asks.
    using UpstreamLoaded = std::function<void(bool ok, const QList<UpstreamItem> &found, const QString &problem)>;
    void checkUpstream(const QStringList &names, Place place, UpstreamLoaded then);

    // The file `recipe info` names as this recipe's in the list of that place: the one Recipe runs for that entry
    // (for a remote source, the copy it fetches to read). `then` gets the path, or why there is none.
    void recipeFile(const QString &qualifiedName, Place place, std::function<void(const QString &path, const QString &problem)> then);

    // Sources, of the person's list or the computer's. Fetching a source's list again is a person's own
    // business; adding one, and removing one from the computer's list, changes the system's and needs root.
    Run *refresh(const QString &source, Place place);
    // `recipe refresh system`, as root: asks for the signed list of the system's programs.
    Run *lookForSystemUpdates();
    Run *addSource(const QString &addressOrFolder);
    Run *removeSource(const QString &name, Place place);

private:
    using Answered = std::function<void(const QJsonObject &answer, const QString &problem)>;
    Run *startQuery(const QStringList &arguments, std::function<bool(Run *)> current, Answered then);
    void query(const QStringList &arguments, Answered then);
    void stopLoad();
    // `place`: the person's own store runs without the root helper.
    Run *change(const QStringList &arguments, Place place);
    // A changing command (download, build, install, update, remove, cleanup):
    // it takes `--stop-on-stdin-close`, so the closed standard input stops it
    // at its next safe point, through the helper as well.
    Run *changing(const QStringList &arguments, Place place);
    Run *step(const QString &command, const QString &name, Place place, const QStringList &options);
    // What goes before the command (`--system` for everyone) and
    // after it (the explicit store, if one was named), for a place.
    QStringList lead(Place place) const;
    QStringList at(Place place) const;
    QStringList collection() const;
    // The computer's store, or the explicit one.
    QStringList store() const;
    // The store whose list of sources a read or a source command is about: the person's own is named by nothing.
    QStringList listOf(Place place) const;
    // One place's list, as `list --json` (or `snapshot`) answers it.
    void readList(const QJsonObject &list, Catalog &fresh, Place place) const;
    bool ab() const;
    QString program_, rootHelper_, recipesPath_, packageRoot_, systemRoot_;
    bool explicit_ = false;
    int loading_ = 0;
    bool loadInFlight_ = false;
    // The read still going, if any: asking again stops it first.
    QPointer<Run> queryRun_;
    int queryGen_ = 0;
    QList<QPointer<Run>> loadRuns_;
    int loadGen_ = 0;
};
