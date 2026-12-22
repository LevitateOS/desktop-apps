#include "client.h"
#include "progpath.h"

#include <QJsonDocument>
#include <QJsonObject>

RecabClient::RecabClient(QObject *parent)
    : QObject(parent)
    , program_(toolPath("RECAB_GUI_RECAB", {"/usr/bin/recab", "/usr/local/bin/recab"}))
    , rootHelper_(toolPath("RECAB_GUI_ROOT_HELPER", {"/usr/bin/pkexec"}))
    , reboot_(toolPath("RECAB_GUI_REBOOT", {"/sbin/reboot", "/usr/sbin/reboot"}))
{
}

Run *RecabClient::asRoot(const QStringList &arguments, const QString &program)
{
    const QString run = program.isEmpty() ? program_ : program;
    if (rootHelper_.isEmpty())
        return new Run(run, arguments, this);
    return new Run(rootHelper_, QStringList{run} + arguments, this);
}

Run *RecabClient::stoppable(const QStringList &arguments)
{
    Run *run = asRoot(arguments + QStringList{"--stop-on-stdin-close"});
    run->setStopByInput(true);
    return run;
}

Run *RecabClient::bounded(const QStringList &arguments)
{
    Run *run = asRoot(arguments);
    // Through pkexec the process is root's once the password is accepted: it
    // cannot be signalled from here, so after the limit the Run gives up on it
    // while it may still run. The text must not claim that nothing changed.
    run->setTimeLimit(300, tr("No answer came in 5 minutes. It may still be running and may finish. Press F5 to "
                              "see how things are before you try again."));
    return run;
}

Run *RecabClient::read()
{
    Run *run = new Run(program_, {"status", "--json"}, this);
    run->setTimeLimit(60); // so that a hung status cannot wedge the window
    return run;
}

bool RecabClient::understand(Run *finished, bool ok, Status *into, QString *error, bool *permission)
{
    if (permission)
        *permission = false;
    if (!ok) {
        *error = finished->problem();
        if (permission)
            *permission = finished->failure()["class"] == QLatin1String("permission")
                          || finished->problem().contains(QLatin1String("Permission denied"));
        return false;
    }
    error->clear();
    // `changes` holds the whole status, and the files with their paths beside it.
    const QJsonObject answer = QJsonDocument::fromJson(finished->answer()).object();
    const bool compared = answer["status"].isObject();
    *into = Status::fromJson(compared ? answer["status"].toObject() : answer, error);
    if (compared && answer["changes"].isArray()) {
        into->byHandChecked = answer["by_hand_checked"].toBool();
        into->changes = Change::list(answer["changes"]);
        if (!answer["relation"].toString().isEmpty())
            into->relation = answer["relation"].toString();
    }
    return error->isEmpty();
}

Run *RecabClient::changes()
{
    return stoppable({"changes", "--json", "--machine-events"});
}

Run *RecabClient::combinePlan()
{
    return asRoot({"combine", "--dry-run", "--json"});
}

QStringList RecabClient::combineArguments(const QList<QPair<QString, QString>> &takes)
{
    QStringList arguments{"combine"};
    for (const auto &take : takes)
        arguments << "--take" << take.first << take.second;
    arguments << "--json" << "--machine-events";
    return arguments;
}

Run *RecabClient::combine(const QList<QPair<QString, QString>> &takes)
{
    return stoppable(combineArguments(takes));
}

Run *RecabClient::copy(bool discardChanges)
{
    QStringList arguments{"copy"};
    if (discardChanges)
        arguments << "--discard-changes";
    return stoppable(arguments << "--machine-events");
}

Run *RecabClient::copyWhen(int days)
{
    return bounded(days > 0 ? QStringList{"copy-when", "days", QString::number(days)}
                            : QStringList{"copy-when", "before-change"});
}

Run *RecabClient::bootOther(bool older, bool unchecked)
{
    QStringList arguments{"boot-other"};
    if (older)
        arguments << "--older";
    if (unchecked)
        arguments << "--unchecked";
    return bounded(arguments << "--json");
}

Run *RecabClient::cancelBootOther()
{
    return bounded({"boot-other", "--cancel", "--json"});
}

Run *RecabClient::keep()
{
    return bounded({"keep"});
}

Run *RecabClient::update(bool reinstall, bool discardChanges)
{
    QStringList arguments{"update"};
    if (reinstall)
        arguments << "--reinstall";
    if (discardChanges)
        arguments << "--discard-changes";
    Run *run = stoppable(arguments << "--json");
    run->setEventsOnStdout(true);
    return run;
}

Run *RecabClient::compare()
{
    return stoppable({"compare", "--json", "--machine-events"});
}

Run *RecabClient::settingsSave()
{
    return bounded({"settings", "save", "--json"});
}

Run *RecabClient::settingsReset(const QString &path)
{
    return bounded({"settings", "reset", path});
}

Run *RecabClient::settingsRestore(const QString &name)
{
    return bounded({"settings", "restore", name, "--yes"});
}

Run *RecabClient::reboot()
{
    return asRoot({}, reboot_);
}

bool RecabClient::changedByHand(int exitCode, const QString &said)
{
    return exitCode == 21 && (said.contains(QLatin1String("--discard-changes")));
}

bool RecabClient::waitsForKeep(int exitCode, const QString &said)
{
    return exitCode == 21 && said.contains(QLatin1String("recab keep"));
}

bool RecabClient::otherRefused(int exitCode, const QString &said)
{
    return exitCode == 21 && said.contains(QLatin1String("--unchecked"));
}
