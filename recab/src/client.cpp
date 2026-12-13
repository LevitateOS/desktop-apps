#include "client.h"
#include "progpath.h"

#include <QJsonDocument>

RecabClient::RecabClient(QObject *parent)
    : QObject(parent)
    , program_(toolPath("RECAB_GUI_RECAB", {"/usr/bin/recab", "/usr/local/bin/recab"}))
    , rootHelper_(toolPath("RECAB_GUI_ROOT_HELPER", {"/usr/bin/pkexec"}))
    , reboot_(toolPath("RECAB_GUI_REBOOT", {"/sbin/reboot", "/usr/sbin/reboot"}))
{
}

Run *RecabClient::asRoot(const QString &program, const QStringList &arguments)
{
    if (rootHelper_.isEmpty())
        return new Run(program, arguments, this);
    return new Run(rootHelper_, QStringList{program} + arguments, this);
}

// A changing run: it takes `--stop-on-stdin-close`, so the closed standard
// input stops it at its next safe point, through the helper as well.
Run *RecabClient::asChanging(const QString &program, const QStringList &arguments)
{
    Run *run = asRoot(program, arguments + QStringList{"--stop-on-stdin-close"});
    run->setStopByInput(true);
    return run;
}

Run *RecabClient::read(bool root)
{
    const QStringList arguments{"status", "--json"};
    Run *run = root ? asRoot(program_, arguments) : new Run(program_, arguments, this);
    // Bounded, so a hung status cannot wedge the window forever: after the
    // limit the Run ends as failed even when a root process cannot be
    // signalled. Through pkexec the limit also covers the password prompt, so
    // it is generous. A read, so the default text (it gave no answer) is true.
    run->setTimeLimit(root ? 300 : 60);
    return run;
}

bool RecabClient::understand(Run *finished, bool ok, Status *into, QString *error, bool *permission)
{
    if (permission)
        *permission = false;
    if (!ok) {
        *error = tr("`%1 status --json` failed: %2").arg(program_, finished->problem());
        if (permission)
            *permission = finished->failure()["class"] == QLatin1String("permission")
                          || finished->problem().contains(QLatin1String("Permission denied"));
        return false;
    }
    error->clear();
    *into = Status::fromJson(QJsonDocument::fromJson(finished->answer()).object(), error);
    return error->isEmpty();
}

QStringList RecabClient::copyArguments(bool discardChanges)
{
    // The page reads the events, the no-stop zones and the `stopped` class.
    QStringList arguments{"copy"};
    if (discardChanges)
        arguments << "--discard-changes";
    arguments << "--machine-events" << "--stop-on-stdin-close";
    return arguments;
}

QStringList RecabClient::updateArguments(bool reinstall, bool discardChanges)
{
    QStringList arguments{"update"};
    if (reinstall)
        arguments << "--reinstall";
    if (discardChanges)
        arguments << "--discard-changes";
    arguments << "--stop-on-stdin-close";
    return arguments;
}

Run *RecabClient::copy(bool discardChanges)
{
    return asChanging(program_, copyArguments(discardChanges));
}

QStringList RecabClient::bootOtherArguments(bool cancel, bool unchecked)
{
    QStringList arguments{"boot-other"};
    if (cancel)
        arguments << "--cancel";
    else if (unchecked)
        arguments << "--unchecked";
    return arguments;
}

Run *RecabClient::bootOther(bool cancel, bool unchecked)
{
    Run *run = asRoot(program_, bootOtherArguments(cancel, unchecked) + QStringList{"--json"});
    // Through pkexec the process is root's once the password is accepted: it
    // cannot be signalled from here, so after the limit the Run gives up on it
    // while it may still run. The text must not claim that nothing changed.
    run->setTimeLimit(300, tr("`recab %1` gave no answer in 300 seconds. It may still be running and may "
                              "finish. Refresh to see the current state before you try again.")
                               .arg(QStringLiteral("boot-other")));
    return run;
}

Run *RecabClient::keep()
{
    Run *run = asRoot(program_, {"keep"});
    // Through pkexec the process is root's once the password is accepted: it
    // cannot be signalled from here, so after the limit the Run gives up on it
    // while it may still run. The text must not claim that nothing changed.
    run->setTimeLimit(300, tr("`recab %1` gave no answer in 300 seconds. It may still be running and may "
                              "finish. Refresh to see the current state before you try again.")
                               .arg(QStringLiteral("keep")));
    return run;
}

Run *RecabClient::update(bool reinstall, bool discardChanges)
{
    return asChanging(program_, updateArguments(reinstall, discardChanges) + QStringList{"--json"});
}

Run *RecabClient::settingsReset(const QString &path)
{
    Run *run = asRoot(program_, {"settings", "reset", path});
    // Through pkexec the process is root's once the password is accepted: it
    // cannot be signalled from here, so after the limit the Run gives up on it
    // while it may still run. The text must not claim that nothing changed.
    run->setTimeLimit(300, tr("`recab %1` gave no answer in 300 seconds. It may still be running and may "
                              "finish. Refresh to see the current state before you try again.")
                               .arg(QStringLiteral("settings reset")));
    return run;
}

Run *RecabClient::settingsRestore(const QString &name)
{
    Run *run = asRoot(program_, {"settings", "restore", name, "--yes"});
    // Through pkexec the process is root's once the password is accepted: it
    // cannot be signalled from here, so after the limit the Run gives up on it
    // while it may still run. The text must not claim that nothing changed.
    run->setTimeLimit(300, tr("`recab %1` gave no answer in 300 seconds. It may still be running and may "
                              "finish. Refresh to see the current state before you try again.")
                               .arg(QStringLiteral("settings restore")));
    return run;
}

bool RecabClient::changedByHand(int exitCode, const QString &said)
{
    return exitCode == 21 && said.contains(QLatin1String("changed after recab or Recipe last wrote it"));
}

bool RecabClient::waitsForKeep(int exitCode, const QString &said)
{
    return exitCode == 21 && said.contains(QLatin1String("recab keep"));
}

bool RecabClient::otherRefused(int exitCode, const QString &said)
{
    return exitCode == 21 && said.contains(QLatin1String("--unchecked"));
}

Run *RecabClient::reboot()
{
    return asRoot(reboot_, {});
}

QString RecabClient::commandWords(const QStringList &arguments) const
{
    return program_ + QStringLiteral(" ") + arguments.join(QLatin1Char(' '));
}
