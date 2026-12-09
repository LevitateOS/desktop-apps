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
