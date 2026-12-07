#include "status.h"

#include <QJsonArray>
#include <QObject>

Status Status::fromJson(const QJsonObject &object, QString *error)
{
    Status s;
    const int schema = object["schema_version"].toInt();
    if (schema != 12) {
        *error = QObject::tr("recab answered in a form this window does not know (schema %1; it reads schema 12).")
                     .arg(schema);
        return s;
    }
    s.booted = object["booted"].toString();
    s.other = object["other"].toString();
    if (s.booted.isEmpty() || s.other.isEmpty()) {
        *error = QObject::tr("recab did not say which root is booted and which is the other.");
        return s;
    }
    s.otherMount = object["other_mount"].toString();
    s.otherBootable = object["other_bootable"].toBool();
    s.bootDefault = object["boot_default"].toString();
    s.nextOnce = object["next_boot_once"].toString();

    s.settings = object["settings"].toString();
    s.settingsReason = object["settings_reason"].toString();
    const QJsonObject aside = object["settings_set_aside"].toObject();
    if (!aside.isEmpty()) {
        s.setAside.present = true;
        s.setAside.bootId = aside["boot_id"].toString();
        s.setAside.thisBoot = aside["this_boot"].toBool();
        s.setAside.folder = aside["folder"].toString();
        for (const QJsonValue &path : aside["paths"].toArray())
            s.setAside.paths << path.toString();
        s.setAside.fstab = aside["fstab"].toString();
    }
    for (const QJsonValue &value : object["settings_saved"].toArray()) {
        const QJsonObject saved = value.toObject();
        Saved one;
        one.name = saved["name"].toString();
        one.path = saved["path"].toString();
        one.serial = qint64(saved["serial"].toDouble());
        if (!one.name.isEmpty())
            s.saved << one;
    }
    for (const QJsonValue &request : object["settings_requests"].toArray())
        s.requests << request.toString();
    s.otherHolds = object["other_holds"].toString();
    s.otherSerial = qint64(object["other_serial"].toDouble());
    s.otherRecorded = object["other_recorded"].toString();
    s.otherChanged = object["other_changed"].toBool();
    const QJsonObject writing = object["other_writing"].toObject();
    if (!writing.isEmpty()) {
        s.otherWriting.present = true;
        s.otherWriting.pid = qint64(writing["pid"].toDouble());
        s.otherWriting.since = writing["since"].toString();
        s.otherWriting.by = writing["by"].toString();
    }

    // Read when present; a field that is missing is not known.
    if (object["booted_is_default"].isBool())
        s.bootedIsDefault = object["booted_is_default"].toBool();
    if (object["startup"].isString() && !object["startup"].toString().isEmpty())
        s.startup = object["startup"].toString();
    for (const QJsonValue &failure : object["new_failures"].toArray())
        s.newFailures << failure.toString();
    if (object["other_healthy"].isBool())
        s.otherHealthy = object["other_healthy"].toBool();
    for (const QJsonValue &problem : object["other_problems"].toArray())
        s.otherProblems << problem.toString();
    for (const QJsonValue &note : object["other_notes"].toArray())
        s.otherNotes << note.toString();
    return s;
}
