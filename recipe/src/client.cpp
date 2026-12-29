#include "client.h"
#include "progpath.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QDir>
#include <QPair>
#include <QRegularExpression>

#include <algorithm>

RecipeClient::RecipeClient(QObject *parent)
    : QObject(parent)
    , program_(toolPath("RECIPE_GUI_RECIPE", {"/usr/bin/recipe", "/usr/local/bin/recipe"}))
    , rootHelper_(toolPath("RECIPE_GUI_ROOT_HELPER", {"/usr/bin/pkexec"}))
    , recipesPath_(qEnvironmentVariable("RECIPE_GUI_RECIPES_PATH"))
    , packageRoot_(qEnvironmentVariable("RECIPE_GUI_PACKAGE_ROOT"))
    , systemRoot_(qEnvironmentVariable("RECIPE_GUI_SYSTEM_ROOT", "/var/lib/recipe"))
    // Set, even to nothing, means one explicit store and no choice of place.
    , explicit_(qEnvironmentVariableIsSet("RECIPE_GUI_PACKAGE_ROOT"))
{
}

// The kernel command line says whether this is an A/B computer (`recab.immutable`): `recipe`
// asks the same question to choose between the other root and the running one. The window asks it
// only to say where things go. The file is read again each time so that a check can swap it.
bool RecipeClient::ab() const
{
    QFile file(qEnvironmentVariable("RECIPE_GUI_CMDLINE", "/proc/cmdline"));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    return QString::fromUtf8(file.readAll()).split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)
        .contains(QStringLiteral("recab.immutable"));
}

Places RecipeClient::places() const
{
    Places found;
    found.one = explicit_;
    found.ab = !explicit_ && ab();
    found.systemRoot = explicit_ ? packageRoot_ : systemRoot_;
    found.password = !rootHelper_.isEmpty();
    return found;
}

// The collection to list and install from: `recipe`'s own choice unless told.
QStringList RecipeClient::collection() const
{
    return recipesPath_.isEmpty() ? QStringList() : QStringList{"--recipes-path", recipesPath_};
}

// The computer's store, or the one the window was told to use.
QStringList RecipeClient::store() const
{
    const QString root = explicit_ ? packageRoot_ : systemRoot_;
    return root.isEmpty() ? QStringList() : QStringList{"--package-root", root};
}

// Software "for me" is in the person's own store: no --package-root, which is how `recipe` tells
// it from the computer's. Everything for everyone is a system change on both kinds of computer:
// `--system` writes it into the other root of an A/B computer, and into the running root of one
// with a single root. Only the one explicit store a check names (RECIPE_GUI_PACKAGE_ROOT) is
// changed without it.
QStringList RecipeClient::lead(Place place) const
{
    return !explicit_ && place != Place::Me ? QStringList{"--system"} : QStringList();
}

QStringList RecipeClient::listOf(Place place) const
{
    return place == Place::Me && !explicit_ ? QStringList() : store();
}

QStringList RecipeClient::at(Place place) const
{
    Q_UNUSED(place);
    return explicit_ ? store() : QStringList();
}

// One question to `recipe`, answered later: the JSON it printed, or why not.
// A read that takes too long ends with the problem page's "Try again": local
// reads after 60 s, `updates --upstream` (which goes to the network) after
// 300 s, each overridable for the stories with RECIPE_GUI_QUERY_SECONDS.
// Reads never go through the root helper, so they are the window's own to
// end; a question asked again stops the one still running first.
Run *RecipeClient::startQuery(const QStringList &arguments, std::function<bool(Run *)> current, Answered then)
{
    auto *run = new Run(program_, arguments, this);
    int limit = qEnvironmentVariableIntValue("RECIPE_GUI_QUERY_SECONDS");
    if (limit <= 0)
        limit = arguments.contains(QLatin1String("--upstream")) ? 300 : 60;
    const QString asked = tr("`%1 %2`").arg(program_, arguments.join(' '));
    run->setTimeLimit(limit, tr("%1 gave no answer in %2 seconds. It may be waiting for another Recipe run to finish, "
                                "or for a slow disk or network. Try again, or run the same command in a terminal to see "
                                "where it waits.")
                                 .arg(asked)
                                 .arg(limit));
    connect(run, &Run::finished, this, [run, current, asked, then](bool ok) {
        run->deleteLater();
        if (!current(run))
            return; // asked again since: the newer question answers
        if (!ok) {
            then({}, tr("%1 failed: %2").arg(asked, run->problem()));
            return;
        }
        const QJsonObject object = QJsonDocument::fromJson(run->answer()).object();
        // Every answer names its schema version; it must be ours.
        if (object.contains("schema_version") && object["schema_version"].toInt() != 1) {
            then({}, tr("%1 answered in a form this program does not know (schema %2)")
                         .arg(asked)
                         .arg(object["schema_version"].toInt()));
            return;
        }
        if (object.isEmpty()) {
            then({}, tr("%1 gave no answer this program can read").arg(asked));
            return;
        }
        then(object, QString());
    });
    run->start();
    return run;
}

void RecipeClient::query(const QStringList &arguments, Answered then)
{
    if (queryRun_ && queryRun_->running())
        queryRun_->stop();
    ++queryGen_;
    const int gen = queryGen_;
    queryRun_ = startQuery(
        arguments,
        [this, gen](Run *run) { return gen == queryGen_ && run == queryRun_; },
        std::move(then));
}

void RecipeClient::stopLoad()
{
    ++loadGen_;
    if (loadInFlight_) {
        loadInFlight_ = false;
        --loading_;
    }
    for (const QPointer<Run> &run : std::as_const(loadRuns_)) {
        if (run && run->running())
            run->stop();
    }
    loadRuns_.clear();
}

void RecipeClient::readList(const QJsonObject &list, Catalog &fresh, Place place) const
{
    // Recipe answers for whoever asks, so the computer's list has this person's own folder in it (`local`). A
    // change for everyone never looks there: it is the person's only. A collection the window was told to use
    // is named with every command, so there `local` is everyone's.
    const bool othersFolder = !explicit_ && place == Place::Computer && recipesPath_.isEmpty();
    auto skipped = [othersFolder](const QString &source) { return othersFolder && source == QLatin1String("local"); };
    QList<Origin> sources;
    fresh.hostLibc = list["host_libc"].toString();
    for (const QJsonValue &value : list["sources"].toArray()) {
        const QJsonObject o = value.toObject();
        Origin origin;
        origin.name = o["name"].toString();
        origin.title = o["title"].toString();
        origin.kind = o["kind"].toString();
        origin.address = o["address"].toString();
        origin.path = o["path"].toString();
        origin.commit = o["commit"].toString();
        origin.problem = o["problem"].toString();
        origin.checked = o["checked"].toInteger();
        origin.files = o["files"].toString();
        if (!skipped(origin.name))
            sources << origin;
    }
    // Both lists read most of the same files: one that cannot be read is said once.
    for (const QJsonValue &value : list["problems"].toArray()) {
        const RecipeProblem problem{value.toObject()["path"].toString(), value.toObject()["problem"].toString()};
        const bool said = std::any_of(fresh.unreadableRecipes.cbegin(), fresh.unreadableRecipes.cend(),
                                      [&problem](const RecipeProblem &each) { return each.path == problem.path; });
        if (!said)
            fresh.unreadableRecipes << problem;
    }
    fresh.unreadable = int(fresh.unreadableRecipes.size());
    QList<Recipe> recipes;
    for (const QJsonValue &value : list["recipes"].toArray()) {
        const Recipe recipe = Recipe::fromJson(value.toObject());
        if (!skipped(recipe.origin))
            recipes << recipe;
    }
    fresh.addList(sources, recipes, place);
}

// `recipe installed --json` (section 8.2). Its `update` is the "Update" mark: the recipe as last
// fetched names another version, or is another file. The reasons `updates --json` gives for what
// the newer recipe may use are added by `readUpdates`.
static void readInstalled(const QJsonObject &installed, Catalog &fresh, Place place)
{
    const QString profile = installed["profile"].toString();
    for (const QJsonValue &value : installed["packages"].toArray()) {
        const QJsonObject o = value.toObject();
        InstalledItem item;
        item.place = place;
        item.name = o["name"].toString();
        item.version = o["version"].toString();
        if (o.contains("installed_on"))
            item.installedOn = QDateTime::fromSecsSinceEpoch(o["installed_on"].toInteger()).date();
        item.sizeBytes = o["size_bytes"].toInteger();
        item.profile = profile;
        item.source = o["source"].toString();
        item.commit = o["commit"].toString();
        item.receiptRecipe = o["recipe"].toString();
        for (const QJsonValue &found : o["hidden"].toArray())
            item.hidden << found.toObject()["hidden"].toString();
        item.keep = o["keep"].toBool();
        item.onDisk = OnDisk::fromJson(o["on_disk"].toObject());
        fresh.installed << item;
        const QJsonObject update = o["update"].toObject();
        if (!update.isEmpty()) {
            UpdateItem mark{item.name, item.version, update["to"].toString(), place, {}};
            mark.changesKnown = false; // until `updates --json` says
            mark.sameVersion = update["reason"].toString() == QLatin1String("recipe");
            fresh.updates << mark;
        }
    }
}

// The system's name for the row of its base: os-release NAME (RECIPE_GUI_OS_RELEASE names another file).
static QString osName()
{
    QFile file(qEnvironmentVariable("RECIPE_GUI_OS_RELEASE", "/etc/os-release"));
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    for (const QByteArray &raw : file.readAll().split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(QLatin1String("NAME=")))
            return line.mid(5).remove(QLatin1Char('"')).remove(QLatin1Char('\'')).trimmed();
    }
    return QString();
}

// A package of `recipe --system installed --json`: `{name, version, recipe, recipe_digest,
// dependencies, sessions}`, and for the base `{name: "base", version, serial, release: true, ...}`
// (tools/recipe system_route.rs `summary`). Recipe's own reserved entries are not software.
static bool readRootPackage(const QJsonObject &o, InstalledItem &item)
{
    const QString name = o["name"].toString();
    if (name == QLatin1String("system-effects") || name == QLatin1String("previous-kernel"))
        return false;
    item.name = name;
    item.version = o["version"].toString();
    item.inStore = false;
    item.base = o["release"].toBool();
    item.serial = o["serial"].toInteger();
    item.sessions = o["sessions"].toInt();
    item.receiptRecipe = o["recipe"].toString();
    for (const QJsonValue &dependency : o["dependencies"].toArray())
        item.dependencies << dependency.toString();
    return true;
}

// What `recipe --system installed --json` answers. On an A/B computer:
// `{booted: {root, packages}, other: {root, mount, packages}}`.
// On one with a single root: `{root, packages}` (the running root). Either way each package is a name
// and a version, what it needs and how many desktop sessions it provides: no sizes, no programs.
static void readSystem(const QJsonObject &answer, Catalog &fresh)
{
    fresh.systemName = osName();
    QMap<QString, InstalledItem> booted, other;
    auto readAll = [](const QJsonArray &packages, QMap<QString, InstalledItem> &into) {
        for (const QJsonValue &value : packages) {
            InstalledItem item;
            if (readRootPackage(value.toObject(), item))
                into.insert(item.name, item);
        }
    };
    if (!answer["booted"].isObject()) {
        readAll(answer["packages"].toArray(), booted);
        for (InstalledItem item : booted) {
            item.place = Place::Computer;
            fresh.installed << item;
        }
        return;
    }
    fresh.ab = true;
    fresh.bootedRoot = answer["booted"]["root"].toString();
    fresh.otherRoot = answer["other"]["root"].toString();
    fresh.otherMount = answer["other"]["mount"].toString();
    readAll(answer["booted"]["packages"].toArray(), booted);
    readAll(answer["other"]["packages"].toArray(), other);
    for (InstalledItem item : booted) {
        item.place = Place::Computer;
        item.leavesOther = !other.contains(item.name);
        fresh.installed << item;
    }
    // What only the other root holds: new, or at another version.
    for (InstalledItem item : other) {
        if (booted.contains(item.name) && booted[item.name].version == item.version)
            continue;
        item.place = Place::Other;
        fresh.installed << item;
    }
}

// `recipe updates --json` (section 8.3, without `--upstream`): what the newer recipe may use that the
// installed one may not. The "Update" mark itself is from `installed --json`; an update only this
// answer names is added.
static void readUpdates(const QJsonObject &updates, Catalog &fresh, Place place)
{
    for (const QJsonValue &value : updates["updates"].toArray()) {
        const QJsonObject o = value.toObject();
        UpdateItem *item = nullptr;
        for (UpdateItem &each : fresh.updates)
            if (each.name == o["name"].toString() && each.place == place)
                item = &each;
        if (!item) {
            fresh.updates << UpdateItem{o["name"].toString(), o["from"].toString(), o["to"].toString(), place, {}};
            item = &fresh.updates.last();
            item->sameVersion = o["reason"].toString() == QLatin1String("recipe");
        }
        // `changes_known` is false when nothing was recorded when the installed version was installed.
        item->changesKnown = o["changes_known"].toBool();
        for (const QJsonValue &change : o["changes"].toArray()) {
            const QJsonObject c = change.toObject();
            item->changes << Change{c["field"].toString(), c["before"].toString(), c["after"].toString(),
                                    c["kind"].toString()};
        }
    }
    for (const QJsonValue &value : updates["problems"].toArray())
        fresh.updateProblems << QStringLiteral("%1: %2").arg(value.toObject()["name"].toString(),
                                                             value.toObject()["problem"].toString());
}

// `recipe storage --json` (section 8.4): all seven kinds, each byte counted once.
static void readStorage(const QJsonObject &storage, Catalog &fresh, Place place)
{
    Store &store = fresh.stores[int(place)];
    store.has = true;
    store.storage.totalBytes = storage["total_bytes"].toInteger();
    for (const QJsonValue &value : storage["kinds"].toArray()) {
        const QJsonObject o = value.toObject();
        StorageKind kind;
        kind.kind = o["kind"].toString();
        kind.bytes = o["bytes"].toInteger();
        kind.removable = o["removable"].toBool();
        kind.remove = o["remove"].toString();
        kind.path = o["path"].toString();
        for (const QJsonValue &program : o["programs"].toArray())
            kind.programs << qMakePair(program.toObject()["name"].toString(), program.toObject()["bytes"].toInteger());
        store.storage.kinds << kind;
    }
}

// What `recipe history --json` answers: `{"schema_version": 1, "history": [...]}`,
// each entry `at`, `what`, `package`, `from`, `to`, `source` (and `root` for what was done for everyone:
// the slot's name on an A/B computer, else the root's path), newest first
// (tools/recipe src/packages/history.rs `HistoryEntry`).
static void readHistory(const QJsonObject &answer, Catalog &fresh, Place place)
{
    Store &store = fresh.stores[int(place)];
    store.historyKnown = true;
    for (const QJsonValue &value : answer["history"].toArray()) {
        const QJsonObject o = value.toObject();
        store.history << HistoryEntry{o["at"].toInteger(), o["what"].toString(), o["package"].toString(),
                                      o["from"].toString(), o["to"].toString(), o["source"].toString(), o["root"].toString()};
    }
}

// `recipe --system updates --json`: what the newer recipes may use that the installed ones may not,
// for the root system changes go to. Its answer has the shape of `updates --json`. Each mark is put
// on a row that offers Update: the booted root's (`Place::Computer`), else that of the program only
// the other root holds. A name neither list holds is a tool that is still files of the base: it gets
// a row of its own.
static void readSystemUpdates(const QJsonObject &answer, Catalog &fresh)
{
    readUpdates(answer, fresh, Place::Computer);
    for (qsizetype index = fresh.updates.size(); index-- > 0;) {
        UpdateItem &update = fresh.updates[index];
        if (update.place != Place::Computer || fresh.installedItem(update.name, Place::Computer))
            continue;
        if (fresh.installedItem(update.name, Place::Other)) {
            update.place = Place::Other;
        } else if (!fresh.computerProblem.isEmpty()) {
            fresh.updates.removeAt(index); // what the system holds is not known
        } else {
            InstalledItem item;
            item.name = update.name;
            item.version = update.from;
            item.place = Place::Computer;
            item.inStore = false;
            item.partOfSystem = true;
            fresh.installed << item;
        }
    }
}

namespace {

// One read: the arguments, and what to do with the answer. A read that is
// `soft` may fail without the catalog failing: its problem is kept instead.
struct Step {
    QStringList arguments;
    std::function<void(const QJsonObject &)> read;
    std::function<void(const QString &)> failed; // set: the catalog goes on
};

} // namespace

void RecipeClient::load(Loaded done)
{
    stopLoad();
    ++loading_;
    loadInFlight_ = true;
    const int gen = loadGen_;
    auto fresh = std::make_shared<Catalog>();
    auto finish = [this, done, fresh, gen](bool ok, const QString &problem) {
        if (gen != loadGen_ || !loadInFlight_)
            return;
        loadInFlight_ = false;
        --loading_;
        loadRuns_.clear();
        if (ok) {
            fresh->makeRows();
            // What an installed program adds is what its place's recipe says it adds (ABOUT.adds).
            for (InstalledItem &item : fresh->installed) {
                if (const Recipe *recipe = fresh->recipe(item.name, item.place)) {
                    item.programs = recipe->programs;
                    item.menu = recipe->menu;
                }
            }
        }
        done(ok, *fresh, problem);
    };

    // What is read, in order. Collapse list + installed + updates + storage +
    // history into a single `recipe snapshot --include-storage --json` call
    // instead of spawning 5 separate processes.
    auto steps = std::make_shared<QList<Step>>();
    const bool one = explicit_;
    fresh->twoPlaces = !one;
    auto readSnapshot = [this, fresh](const QJsonObject &snap, Place place) {
        if (snap["list"].isObject())
            readList(snap["list"].toObject(), *fresh, place);
        if (snap["installed"].isObject())
            readInstalled(snap["installed"].toObject(), *fresh, place);
        if (snap["updates"].isObject())
            readUpdates(snap["updates"].toObject(), *fresh, place);
        if (snap["storage"].isObject())
            readStorage(snap["storage"].toObject(), *fresh, place);
        if (snap["history"].isObject())
            readHistory(snap["history"].toObject(), *fresh, place);
    };
    if (one) {
        steps->append({QStringList{"snapshot", "--include-storage", "--json"} + collection() + store(),
                       [readSnapshot](const QJsonObject &snap) { readSnapshot(snap, Place::Computer); },
                       nullptr});
    } else {
        // Each place has its own list of sources, and a run for it looks in no other: the person's comes with
        // the `snapshot` of their store, the computer's is asked of `/var/lib/recipe`.
        steps->append({QStringList{"snapshot", "--include-storage", "--json"} + collection(),
                       [readSnapshot](const QJsonObject &snap) { readSnapshot(snap, Place::Me); }, nullptr});
        steps->append({QStringList{"list", "--json"} + collection() + store(),
                       [this, fresh](const QJsonObject &list) { readList(list, *fresh, Place::Computer); }, nullptr});
        steps->append({QStringList{"--system", "installed", "--json"}, [fresh](const QJsonObject &a) { readSystem(a, *fresh); },
                       [fresh](const QString &why) { fresh->computerProblem = why; }});
        // What can be updated and what was done for everyone. Recipe answers these from the root a
        // system change goes to. A Recipe without them fails only this part: the
        // rest of the page is shown and Installed or Storage says what is missing.
        steps->append({QStringList{"--system", "updates", "--json"}, [fresh](const QJsonObject &a) { readSystemUpdates(a, *fresh); },
                       [fresh](const QString &why) { fresh->systemUpdatesProblem = why; }});
        steps->append({QStringList{"--system", "history", "--json"},
                       [fresh](const QJsonObject &a) { readHistory(a, *fresh, Place::Computer); },
                       [fresh](const QString &why) { fresh->systemHistoryProblem = why; }});
    }

    auto results = std::make_shared<QList<QPair<QJsonObject, QString>>>(steps->size());
    auto remaining = std::make_shared<int>(steps->size());
    for (int index = 0; index < steps->size(); ++index) {
        const Step &step = steps->at(index);
        Run *run = startQuery(
            step.arguments,
            [this, gen](Run *) { return gen == loadGen_; },
            [steps, results, remaining, finish, index](const QJsonObject &answer, const QString &problem) {
                (*results)[index] = qMakePair(answer, problem);
                if (--(*remaining) > 0)
                    return;
                for (int i = 0; i < steps->size(); ++i) {
                    const Step &s = steps->at(i);
                    const auto &res = results->at(i);
                    if (!res.second.isEmpty()) {
                        if (!s.failed)
                            return finish(false, res.second);
                        s.failed(res.second);
                    } else {
                        s.read(res.first);
                    }
                }
                finish(true, QString());
            });
        loadRuns_.append(run);
    }
}

void RecipeClient::recipeFile(const QString &qualifiedName, Place place,
                              std::function<void(const QString &path, const QString &problem)> then)
{
    auto *run = new Run(program_, QStringList{"info", qualifiedName, "--json"} + collection() + listOf(place), this);
    run->setTimeLimit(qEnvironmentVariableIntValue("RECIPE_GUI_QUERY_SECONDS") > 0
                          ? qEnvironmentVariableIntValue("RECIPE_GUI_QUERY_SECONDS")
                          : 60,
                      tr("`recipe info` gave no answer in 60 seconds. Try again, or run the same command in a terminal "
                         "to see where it waits."));
    connect(run, &Run::finished, this, [run, then](bool ok) {
        const QString path = QJsonDocument::fromJson(run->answer()).object()["path"].toString();
        const QString problem = run->problem();
        run->deleteLater();
        if (ok && !path.isEmpty())
            then(path, QString());
        else
            then(QString(), ok ? QObject::tr("`recipe info` did not say which file it is.")
                               : QObject::tr("`recipe info` failed: %1").arg(problem));
    });
    run->start();
}

Run *RecipeClient::change(const QStringList &arguments, Place place)
{
    // The person's own store needs no helper: it is theirs.
    if (rootHelper_.isEmpty() || (place == Place::Me && !explicit_))
        return new Run(program_, arguments, this);
    Run *run = new Run(rootHelper_, QStringList{program_} + arguments, this);
    // Once the password is given the command is root's and takes no signal from here.
    run->setStoppable(false);
    return run;
}

// A changing command: it takes `--stop-on-stdin-close`, so closing standard
// input stops it at its next safe point, through the helper as well.
Run *RecipeClient::changing(const QStringList &arguments, Place place)
{
    Run *run = change(arguments + QStringList{"--stop-on-stdin-close"}, place);
    run->setStopByInput(true);
    run->setStoppable(true);
    return run;
}

// The keep option of a run (section 6.4): left as it is remembered, on, or off.
static QStringList keepArguments(Keep keep)
{
    return keep == Keep::Keep ? QStringList{"--keep"} : keep == Keep::NoKeep ? QStringList{"--no-keep"} : QStringList();
}

// A step or a change of one program, with the events of the run on standard error and the finished
// run (section 8.6) as the JSON on standard output.
Run *RecipeClient::step(const QString &command, const QString &name, Place place, const QStringList &options)
{
    return changing(lead(place) + QStringList{command, name, "--machine-events"} + options + collection() + at(place), place);
}

Run *RecipeClient::download(const QString &name, Place place)
{
    return step("download", name, place, {});
}

Run *RecipeClient::build(const QString &name, Place place, Keep keep)
{
    return step("build", name, place, keepArguments(keep));
}

// A system change keeps no downloads or build material, and Recipe takes no `--keep` with it.
Run *RecipeClient::install(const QString &name, Place place, Keep keep)
{
    return step("install", name, place, keepArguments(lead(place).isEmpty() ? keep : Keep::Default));
}

Run *RecipeClient::update(const QString &name, Place place, Keep keep)
{
    return step("update", name, place, keepArguments(lead(place).isEmpty() ? keep : Keep::Default));
}

// A run of several programs at once. No `--keep`/`--no-keep`: each program keeps the choice Recipe
// remembers for it, which one flag for all of them would overwrite.
Run *RecipeClient::updateAll(const QStringList &names, Place place)
{
    return changing(lead(place) + QStringList{"update"} + names + QStringList{"--machine-events"} + collection() + at(place),
                    place);
}

Run *RecipeClient::remove(const QString &name, Place place, bool onlyProgram)
{
    return changing(lead(place) + QStringList{"remove", name, "--machine-events"} + (onlyProgram ? QStringList{"--keep"} : QStringList()) + collection() + at(place),
                    place);
}

Run *RecipeClient::cleanup(const QString &name, Place place, Cleanup what)
{
    QStringList options;
    if (what == Cleanup::Downloads)
        options << "--downloads";
    else if (what == Cleanup::Build)
        options << "--build";
    if (name.isEmpty())
        return changing(lead(place) + QStringList{"cleanup", "--machine-events"} + options + collection() + at(place), place);
    return step("cleanup", name, place, options);
}

Run *RecipeClient::cleanupLogs(Place place)
{
    return change(lead(place) + QStringList{"cleanup", "--logs"} + at(place), place);
}

Run *RecipeClient::removeBuildImage(Place place)
{
    return change(lead(place) + QStringList{"runtime", "remove"} + at(place), place);
}

// Asked only when the person asks: Recipe goes to each program's upstream.
void RecipeClient::checkUpstream(const QStringList &names, Place place, UpstreamLoaded then)
{
    query(QStringList{"updates", "--upstream", "--json"} + names + collection() + listOf(place),
          [then, place](const QJsonObject &answer, const QString &problem) {
              QList<UpstreamItem> found;
              for (const QJsonValue &value : answer["upstream"].toArray()) {
                  const QJsonObject o = value.toObject();
                  // Recipe answers with the name as it was asked, `SOURCE:NAME`; the pages know `NAME`.
                  found << UpstreamItem{o["name"].toString().section(QLatin1Char(':'), -1), o["installed"].toString(), o["recipe_version"].toString(),
                                        o["latest"].toString(), o["how"].toString(),       o["error"].toString(),
                                        o["newer"].toBool(), place};
              }
              then(problem.isEmpty(), found, problem);
          });
}

Run *RecipeClient::refresh(const QString &source, Place place)
{
    QStringList arguments{"refresh"};
    if (!source.isEmpty())
        arguments << source;
    Run *run = new Run(program_, arguments + listOf(place), this);
    run->setTimeLimit(300);
    return run;
}

Run *RecipeClient::lookForSystemUpdates()
{
    return change({"refresh", "system"}, Place::Computer);
}

Run *RecipeClient::addSource(const QString &addressOrFolder)
{
    QString where = addressOrFolder.trimmed();
    if (where.startsWith(QLatin1Char('~')))
        where = QDir::homePath() + where.mid(1);
    const bool folder = where.startsWith(QLatin1Char('/'));
    return change((folder ? QStringList{"source", "add", "--path", where} : QStringList{"source", "add", where}) + store(),
                  Place::Computer);
}

Run *RecipeClient::removeSource(const QString &name, Place place)
{
    return change(QStringList{"source", "remove", name} + listOf(place), place);
}
