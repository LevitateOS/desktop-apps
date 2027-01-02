// What recab says as JSON, as structs: `status --json` (schema 13) with the state
// of each root and what differs, the answer of `changes --json`, the plan of a copy and the settings of `compare --json`.
#pragma once

#include "states.h"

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
    // The state of each, as recab names it: states.h says what the page says for them.
    BootedState bootedState = BootedState::Unknown;
    OtherState otherState = OtherState::NotComparable;
    QString otherMount;    // empty: the other root is not mounted
    QString bootDefault;   // empty: the boot default names neither root
    QString nextOnce;      // empty: no one-time pick

    // "same", "ahead" (only the other root has changes), "behind" (only the
    // booted root), "both" or "unknown".
    QString relation = QStringLiteral("unknown");
    // Why the relation cannot be told, in recab's
    // words; they can name commands. May be empty.
    QString relationNote;
    QList<Change> changes;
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
    // Number of settings in /var/lib/recab/etc/upper hiding what the booted
    // root ships, when `recab started` recorded it on made_default/held_back.
    // -1 when absent.
    int hiddenSettingsCount = -1;
    // The write into the other root that is not recorded as finished.
    struct Write {
        WriteKind what = WriteKind::Copy;
        std::optional<bool> running; // empty: that cannot be told
        QString since;               // RFC 3339; may be empty
        QString by;                  // the command of a Recipe change; may be empty
        QString release;             // the version an update puts in; may be empty
    };
    std::optional<Write> write;
    // The other root was tried, did not start well, and has not started well since.
    struct Tried {
        QString foundAt; // RFC 3339
        QStringList failures;
        bool restarted = false; // its start did not finish; else something in it failed
        QString backTo;         // empty: no root was the default
        bool changedSince = false;
    };
    std::optional<Tried> tried;

    // This boot's start: "starting", "default", "made_default", "held_back",
    // "restarting", "inconclusive", or "unknown".
    QString startup = QStringLiteral("unknown");
    // What failed at this start that did not fail on the default root.
    QStringList newFailures;
    // Why the other root should not be started (its checks of this boot), and
    // facts about it that do not stop it.
    QStringList otherProblems, otherNotes;

    // Files may have changed since these were read, and nobody looked: as recab says it then.
    void notLooked();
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

// What a copy erases: only the other root has it.
struct CopyLoss {
    QList<Change> changes;
    QString unknown; // why it cannot be told; else empty
    static CopyLoss fromJson(const QJsonObject &object);
};

// A setting of this computer that hides a file a release ships (`compare
// --json`, `update --json`). `kind`: "file", "whiteout", "opaque".
struct HiddenSetting {
    QString path, kind;
};
QList<HiddenSetting> hiddenSettings(const QJsonValue &array);
