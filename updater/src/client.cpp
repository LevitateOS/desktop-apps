#include "client.h"
#include "progpath.h"

#include "release.h"

#include <QFileInfo>

UpdaterClient::UpdaterClient(QObject *parent)
    : QObject(parent)
    , program_(ReleaseCheck::program()) // RECUPDATE_BIN
    , rootHelper_(toolPath("UPDATER_GUI_ROOT_HELPER", {"/usr/bin/pkexec"}))
    , reboot_(toolPath("UPDATER_GUI_REBOOT", {"/sbin/reboot", "/usr/sbin/reboot"}))
    , loginReboot_(loginRebootProgram("UPDATER_GUI_LOGIN_REBOOT",
                                      {"UPDATER_GUI_ROOT_HELPER", "UPDATER_GUI_REBOOT"}))
{
}

Run *UpdaterClient::asRoot(const QString &program, const QStringList &arguments)
{
    if (rootHelper_.isEmpty())
        return new Run(program, arguments, this);
    return new Run(rootHelper_, QStringList{program} + arguments, this);
}

Run *UpdaterClient::apply()
{
    Run *run = asRoot(program_, {"apply", "--json", "--stop-on-stdin-close"});
    run->setStopByInput(true);
    return run;
}

Run *UpdaterClient::reboot()
{
    if (!loginReboot_.isEmpty())
        return new Run(loginReboot_, {"--no-ask-password", "reboot"}, this);
    return asRoot(reboot_, {});
}

QString UpdaterClient::commandWords(const QStringList &arguments) const
{
    return program_ + QStringLiteral(" ") + arguments.join(QLatin1Char(' '));
}
