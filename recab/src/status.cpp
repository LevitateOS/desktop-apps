#include "status.h"

#include <QHash>
#include <QJsonArray>
#include <QObject>

namespace {

QStringList strings(const QJsonValue &array)
{
    QStringList all;
    for (const QJsonValue &value : array.toArray())
        all << value.toString();
    return all;
}

// A side of a clash: a plain version or description, or an object with one of
// those and the differing lines.
ClashSide clashSide(const QJsonValue &value)
{
    ClashSide side;
    if (value.isString()) {
        side.words = value.toString();
        return side;
    }
    const QJsonObject object = value.toObject();
    for (const char *key : {"version", "description", "what", "text"})
        if (side.words.isEmpty())
            side.words = object[QLatin1String(key)].toString();
    side.lines = strings(object["lines"]);
    return side;
}

} // namespace

Change Change::fromJson(const QJsonObject &object)
{
    Change c;
    c.root = object["root"].toString();
    c.kind = object["kind"].toString();
    c.name = object["name"].toString();
    c.action = object["action"].toString();
    c.from = object["from"].toString();
    c.to = object["to"].toString();
    c.byHand = object["by_hand"].toBool();
    c.count = object["count"].toInt();
    c.paths = strings(object["paths"]);
    c.more = object["more"].toInt();
    return c;
}

QList<Change> Change::list(const QJsonValue &array)
{
    QList<Change> all;
    for (const QJsonValue &value : array.toArray())
        all << fromJson(value.toObject());
    return all;
}

QList<Change> Status::changesOf(const QString &letter) const
{
    QList<Change> own;
    for (const Change &change : changes)
        if (change.root == letter)
            own << change;
    return own;
}

Status Status::fromJson(const QJsonObject &object, QString *error)
{
    Status s;
    const int schema = object["schema_version"].toInt();
    if (schema != 13) {
        *error = QObject::tr("recab answered in a form this window does not know (schema %1; it reads schema 13). "
                             "Update the system, then open Recab again.")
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
    if (object["other_bootable"].isBool())
        s.otherBootable = object["other_bootable"].toBool();
    s.bootDefault = object["boot_default"].toString();
    s.nextOnce = object["next_boot_once"].toString();

    if (!object["relation"].toString().isEmpty())
        s.relation = object["relation"].toString();
    s.relationNote = object["relation_note"].toString();
    s.unfinished = object["unfinished"].toString();
    s.changes = Change::list(object["changes"]);
    s.byHandChecked = object["by_hand_checked"].toBool();
    s.settings = object["settings"].toString();
    s.settingsReason = object["settings_reason"].toString();
    const QJsonObject aside = object["settings_set_aside"].toObject();
    if (!aside.isEmpty()) {
        s.setAside.thisBoot = aside["this_boot"].toBool();
        s.setAside.folder = aside["folder"].toString();
        s.setAside.paths = strings(aside["paths"]);
        s.setAside.fstab = aside["fstab"].toString();
    }
    for (const QJsonValue &value : object["settings_saved"].toArray()) {
        const QJsonObject saved = value.toObject();
        const Saved one{saved["name"].toString(), saved["path"].toString(), qint64(saved["serial"].toDouble())};
        if (!one.name.isEmpty())
            s.saved << one;
    }
    for (const QJsonValue &value : object["settings_save_points"].toArray()) {
        const QJsonObject point = value.toObject();
        const SavePoint one{point["name"].toString(), point["path"].toString(), point["saved_at"].toString()};
        if (!one.name.isEmpty())
            s.savePoints << one;
    }
    s.requests = strings(object["settings_requests"]);
    s.otherWriting = !object["other_writing"].toObject().isEmpty();

    if (object["booted_is_default"].isBool())
        s.bootedIsDefault = object["booted_is_default"].toBool();
    if (!object["startup"].toString().isEmpty())
        s.startup = object["startup"].toString();
    s.newFailures = strings(object["new_failures"]);
    if (object["other_healthy"].isBool())
        s.otherHealthy = object["other_healthy"].toBool();
    s.otherProblems = strings(object["other_problems"]);
    s.otherNotes = strings(object["other_notes"]);
    return s;
}

QStringList CopyPlan::clashes() const
{
    QStringList ids;
    for (const CopyItem &item : items)
        if (item.fate == QLatin1String("clash"))
            ids << item.id;
    return ids;
}

CopyPlan CopyPlan::fromJson(const QJsonObject &object, QString *error)
{
    CopyPlan plan;
    plan.into = object["into"].toString();
    plan.from = object["from"].toString();
    if (plan.into.isEmpty() || plan.from.isEmpty() || !object["items"].isArray()) {
        *error = QObject::tr("recab did not say what copying would do. Update the system, then open Recab again.");
        return plan;
    }
    QHash<QString, QJsonObject> clashes;
    for (const QJsonValue &value : object["clashes"].toArray())
        clashes.insert(value.toObject()["id"].toString(), value.toObject());
    QStringList listed;
    for (const QJsonValue &value : object["items"].toArray()) {
        const QJsonObject item = value.toObject();
        CopyItem one;
        one.change = Change::fromJson(item);
        one.fate = item["fate"].toString();
        one.id = item["id"].toString();
        if (one.fate == QLatin1String("clash")) {
            // A clash is in the list once, though each root has its own change.
            if (listed.contains(one.id))
                continue;
            listed << one.id;
            const QJsonObject clash = clashes.value(one.id);
            one.a = clashSide(clash["A"]);
            one.b = clashSide(clash["B"]);
        }
        plan.items << one;
    }
    // The clash "root" is about no one change: it is only in the list of clashes.
    if (clashes.contains(QStringLiteral("root")) && !listed.contains(QStringLiteral("root")))
        plan.items << CopyItem{Change(), QStringLiteral("clash"), QStringLiteral("root"), {}, {}};
    return plan;
}

QList<HiddenSetting> hiddenSettings(const QJsonValue &array)
{
    QList<HiddenSetting> all;
    for (const QJsonValue &value : array.toArray()) {
        const QJsonObject entry = value.toObject();
        all << HiddenSetting{entry["path"].toString(), entry["kind"].toString()};
    }
    return all;
}
