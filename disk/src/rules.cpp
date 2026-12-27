#include "rules.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

QString neverFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
           + QStringLiteral("/levitate/disk/never-suggest.json");
}

QStringList readNever()
{
    QFile file(neverFile());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QStringList paths;
    for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).object()["paths"].toArray())
        if (value.toString().startsWith(QLatin1Char('/')))
            paths << value.toString();
    return paths;
}

// A list that is there and cannot be read as one, after a typing error for one.
static bool neverIsDamaged()
{
    QFile file(neverFile());
    if (!file.exists())
        return false;
    return !file.open(QIODevice::ReadOnly) || !QJsonDocument::fromJson(file.readAll()).object()["paths"].isArray();
}

bool writeNever(const QStringList &paths, QString *keptAs)
{
    // What the person wrote is not lost by writing the new list.
    if (neverIsDamaged()) {
        const QString aside = neverFile() + QDateTime::currentDateTime().toString(QStringLiteral(".yyyyMMdd-HHmmss"));
        if (!QFile::rename(neverFile(), aside))
            return false;
        *keptAs = aside;
    }
    QDir().mkpath(QFileInfo(neverFile()).absolutePath());
    QSaveFile file(neverFile());
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(QJsonObject{{"paths", QJsonArray::fromStringList(paths)}}).toJson());
    return file.commit();
}
