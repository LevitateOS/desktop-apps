// Absolute paths for the helper programs the windows run (DSK-04). A bare
// name is looked up in the caller's PATH, whose first entry is the person's
// own package bin, so a shadowed copy there would run as root through pkexec.
// A set variable wins as it stands, so the stories (which name absolute
// stand-in paths, or empty for no helper) keep working; otherwise the first
// executable candidate wins, so the installed path is used. When nothing is
// executable, the first candidate is returned, so a missing program still
// names the path it was looked for at.
#pragma once

#include <QFileInfo>
#include <QStandardPaths>
#include <QString>
#include <QStringList>

inline QString toolPath(const char *variable, const QStringList &candidates)
{
    if (qEnvironmentVariableIsSet(variable))
        return qEnvironmentVariable(variable);
    for (const QString &candidate : candidates) {
        if (QFileInfo(candidate).isExecutable())
            return candidate;
    }
    return candidates.isEmpty() ? QString() : candidates.first();
}

// Whether pkexec returned its standard exit code for a dismissed or refused
// password prompt (126 = cancelled / not authorized, 127 = dismissed / error).
inline bool pkexecRefused(int exitCode)
{
    return exitCode == 126 || exitCode == 127;
}

// `systemctl` where systemd runs, else elogind's `loginctl`. If `variable` is
// unset and any test stand-in variable in `otherVariables` is set, returns
// empty so a story never calls the host's real reboot tool.
inline QString loginRebootProgram(const char *variable, const QStringList &otherVariables)
{
    if (!qEnvironmentVariableIsSet(variable)) {
        for (const QString &other : otherVariables) {
            if (qEnvironmentVariableIsSet(other.toUtf8().constData()))
                return QString();
        }
    }
    if (QFileInfo::exists(QStringLiteral("/run/systemd/system")))
        return toolPath(variable, {QStringLiteral("/usr/bin/systemctl"), QStringLiteral("/bin/systemctl")});
    return toolPath(variable, {QStringLiteral("/usr/bin/loginctl"), QStringLiteral("/bin/loginctl")});
}
