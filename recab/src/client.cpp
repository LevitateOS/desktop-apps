#include "client.h"

#include <QJsonDocument>

RecabClient::RecabClient(QObject *parent)
    : QObject(parent)
    , program_(qEnvironmentVariable("RECAB_GUI_RECAB", "recab"))
    , rootHelper_(qEnvironmentVariable("RECAB_GUI_ROOT_HELPER", "pkexec"))
    , reboot_(qEnvironmentVariable("RECAB_GUI_REBOOT", "reboot"))
{
}

Run *RecabClient::asRoot(const QString &program, const QStringList &arguments)
{
    if (rootHelper_.isEmpty())
        return new Run(program, arguments, this);
    return new Run(rootHelper_, QStringList{program} + arguments, this);
}

Run *RecabClient::read(bool root)
{
    const QStringList arguments{"status", "--json"};
    return root ? asRoot(program_, arguments) : new Run(program_, arguments, this);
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
    QStringList arguments{"copy"};
    if (discardChanges)
        arguments << "--discard-changes";
    return arguments;
}

QStringList RecabClient::updateArguments(bool reinstall, bool discardChanges)
{
    QStringList arguments{"update"};
    if (reinstall)
        arguments << "--reinstall";
    if (discardChanges)
        arguments << "--discard-changes";
    return arguments;
}

Run *RecabClient::copy(bool discardChanges)
{
    return asRoot(program_, copyArguments(discardChanges));
}

Run *RecabClient::bootOther(bool cancel)
{
    QStringList arguments{"boot-other"};
    if (cancel)
        arguments << "--cancel";
    return asRoot(program_, arguments + QStringList{"--json"});
}

Run *RecabClient::update(bool reinstall, bool discardChanges)
{
    return asRoot(program_, updateArguments(reinstall, discardChanges) + QStringList{"--json"});
}

Run *RecabClient::settingsReset(const QString &path)
{
    return asRoot(program_, {"settings", "reset", path});
}

Run *RecabClient::settingsRestore(const QString &name)
{
    return asRoot(program_, {"settings", "restore", name, "--yes"});
}

bool RecabClient::changedByHand(int exitCode, const QString &said)
{
    return exitCode == 21 && said.contains(QLatin1String("changed after recab or Recipe last wrote it"));
}

Run *RecabClient::reboot()
{
    return asRoot(reboot_, {});
}

QString RecabClient::commandWords(const QStringList &arguments) const
{
    return QStringLiteral("recab ") + arguments.join(QLatin1Char(' '));
}
