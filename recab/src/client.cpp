#include "client.h"
#include "progpath.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

// `systemctl` where systemd runs, else elogind's `loginctl`.
static QString loginRebootProgram()
{
    // A stand-in named for something else and none for this: never the real one.
    if (!qEnvironmentVariableIsSet("RECAB_GUI_LOGIN_REBOOT")
        && (qEnvironmentVariableIsSet("RECAB_GUI_RECAB") || qEnvironmentVariableIsSet("RECAB_GUI_ROOT_HELPER")
            || qEnvironmentVariableIsSet("RECAB_GUI_REBOOT")))
        return QString();
    if (QFileInfo::exists("/run/systemd/system"))
        return toolPath("RECAB_GUI_LOGIN_REBOOT", {"/usr/bin/systemctl", "/bin/systemctl"});
    return toolPath("RECAB_GUI_LOGIN_REBOOT", {"/usr/bin/loginctl", "/bin/loginctl"});
}

RecabClient::RecabClient(QObject *parent)
    : QObject(parent)
    , program_(toolPath("RECAB_GUI_RECAB", {"/usr/bin/recab", "/usr/local/bin/recab"}))
    , rootHelper_(toolPath("RECAB_GUI_ROOT_HELPER", {"/usr/bin/pkexec"}))
    , reboot_(toolPath("RECAB_GUI_REBOOT", {"/sbin/reboot", "/usr/sbin/reboot"}))
    , loginReboot_(loginRebootProgram())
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

static QStringList takeArguments(const RecabClient::Takes &takes)
{
    QStringList arguments;
    for (const auto &take : takes)
        arguments << "--take" << take.first << take.second;
    return arguments;
}

Run *RecabClient::copy(bool yes)
{
    return stoppable(QStringList{"copy"} + (yes ? QStringList{"--yes"} : QStringList()) + QStringList{"--json", "--machine-events"});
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

Run *RecabClient::update(bool reinstall, const Takes &takes)
{
    QStringList arguments = QStringList{"update"} + takeArguments(takes);
    if (reinstall)
        arguments << "--reinstall";
    Run *run = stoppable(arguments << "--json");
    run->setEventsOnStdout(true);
    return run;
}

Run *RecabClient::compare()
{
    return stoppable({"compare", "--json", "--machine-events"});
}

Run *RecabClient::settingsHidden()
{
    return bounded({"settings", "hidden", "--json"});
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

Run *RecabClient::loginReboot()
{
    if (loginReboot_.isEmpty())
        return nullptr;
    // No second password question from here: where one is needed, this fails
    // and the root helper asks.
    Run *run = new Run(loginReboot_, {"--no-ask-password", "reboot"}, this);
    run->setTimeLimit(60);
    return run;
}

Run *RecabClient::reboot()
{
    return asRoot({}, reboot_);
}

bool RecabClient::otherRefused(int exitCode, const QString &said)
{
    return exitCode == 21 && said.contains(QLatin1String("--unchecked"));
}
