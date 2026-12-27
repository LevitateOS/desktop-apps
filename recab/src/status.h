// What recab says as JSON, as structs: `status --json` (schema 13) with how the
// two roots relate and what differs, the answer of `changes --json`, the plan of
// the plan of a copy and the settings of `compare --json`.
#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

// One thing one root has that the other does not.
struct Change {
    QString root;          // "A" or "B"
    QString kind;          // "package", "release", "file", "files"
    QString name;          // for "files": the folder
    QString action;        // "installed", "updated", "removed", "changed", "added"
    QString from, to;      // versions; empty when not said
    bool byHand = false;
    int count = 0;         // "files": how many
    QStringList paths;     // "files": the paths recab listed (`recab changes`)
    int more = 0;          // "files": paths left out of the list

    static Change fromJson(const QJsonObject &object);
    static QList<Change> list(const QJsonValue &array);
};

struct Status {
    QString booted, other; // "A" or "B"
    QString otherMount;    // empty: the other root is not mounted
    std::optional<bool> otherBootable; // empty: recab does not tell this account
    QString bootDefault;   // empty: the boot default names neither root
    QString nextOnce;      // empty: no one-time pick

    // "same", "ahead" (only the other root has changes), "behind" (only the
    // booted root), "both" or "unknown".
    QString relation = QStringLiteral("unknown");
    // Why the relation cannot be told or the other root is not whole, in recab's
    // words; they can name commands. May be empty.
    QString relationNote;
    QList<Change> changes;
    QString unfinished; // into the other root: "copy", "recipe" or empty
    bool byHandChecked = false; // false: files were not compared since the last write

    // The settings in /etc: "shared", "temporary", "locked", or empty when the
    // boot did not say. The reason (locked) or notes (temporary).
    QString settings, settingsReason;
    // What the initramfs moved out of the stored settings at a boot (the newest such boot).
    struct SetAside {
        bool thisBoot = false;
        QString folder;
        QStringList paths; // relative to /etc
        QString fstab;     // the set-aside /etc/fstab; empty: fstab was not set aside
    } setAside;
    // Settings saved by `recab update` before it changed anything: "before-3".
    struct Saved {
        QString name, path;
        qint64 serial = 0;
    };
    QList<Saved> saved; // newest first
    // Settings saved by `recab settings save`: "saved-<UTC time>".
    struct SavePoint {
        QString name, path, savedAt; // savedAt: RFC 3339
    };
    QList<SavePoint> savePoints; // newest first
    // Waiting for the next boot: "reset fstab", "restore before-3".
    QStringList requests;
    // A Recipe write into the other root that began and is not recorded as finished.
    bool otherWriting = false;

    // The booted root is the boot default. Empty when recab did not say.
    std::optional<bool> bootedIsDefault;
    // This boot's start: "starting", "default", "made_default", "held_back",
    // "restarting", "inconclusive", or "unknown".
    QString startup = QStringLiteral("unknown");
    // What failed at this start that did not fail on the default root.
    QStringList newFailures;
    // Why the other root should not be started (its checks of this boot), and
    // facts about it that do not stop it.
    std::optional<bool> otherHealthy;
    QStringList otherProblems, otherNotes;

    bool notDefault() const { return bootedIsDefault.has_value() && !*bootedIsDefault; }
    // A copy that was cut off: running it again finishes it.
    bool copyUnfinished() const { return !unfinished.isEmpty() && unfinished != QLatin1String("recipe"); }
    bool otherCannotStart() const { return otherBootable.has_value() && !*otherBootable; }
    bool otherUnhealthy() const { return otherHealthy.has_value() && !*otherHealthy; }
    bool requested(const QString &line) const { return requests.contains(line); }
    // The changes root `letter` has and the other root does not.
    QList<Change> changesOf(const QString &letter) const;
    // Reads recab's answer. An empty `error` means it was understood.
    static Status fromJson(const QJsonObject &object, QString *error);
};

// One side of a clash in the plan of a copy.
struct ClashSide {
    QString words;     // a version or a short description
    QStringList lines; // the differing lines of a small text file
};

// One line of the copy plan.
struct CopyItem {
    Change change;
    QString fate; // "copied", "put_back", "same", "clash"
    QString id;   // "package:NAME", "file:PATH" or "root"
    ClashSide a, b;
};

struct CopyPlan {
    QString into, from;
    QList<CopyItem> items; // the clash "root" (recab cannot tell) has no change
    QStringList clashes() const;
    // recab cannot tell what the other root has of its own.
    bool cannotTell() const { return clashes().contains(QStringLiteral("root")); }
    static CopyPlan fromJson(const QJsonObject &object, QString *error);
};

// A setting of this computer that hides a file a release ships (`compare
// --json`, `update --json`). `kind`: "file", "whiteout", "opaque".
struct HiddenSetting {
    QString path, kind;
};
QList<HiddenSetting> hiddenSettings(const QJsonValue &array);
