// What `recab status --json` says (schema 12): which root is booted and
// locked, which is the other and unlocked, where the other is mounted,
// whether the other can be started, which root starts at the next boot, how
// the settings in /etc are kept, and what the other root holds.
#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

struct Status {
    QString booted, other; // "A" or "B"
    QString otherMount;    // empty: the other root is not mounted
    bool otherBootable = false;
    QString bootDefault;   // empty: the boot default names neither root
    QString nextOnce;      // empty: no one-time pick

    // The settings in /etc: "shared", "temporary", "locked", or empty when the
    // boot did not say (an older initramfs). The reason (locked) or notes (temporary).
    QString settings, settingsReason;
    // What the initramfs moved out of the stored settings at a boot (the newest such boot).
    struct SetAside {
        bool present = false;
        QString bootId;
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
    QList<Saved> saved;
    // Waiting for the next boot: "reset fstab", "restore before-3".
    QStringList requests;
    // What the other root holds: "copy", "update", "previous", or empty (no record).
    QString otherHolds;
    qint64 otherSerial = 0; // with "update": the release serial; 0 when not said
    QString otherRecorded;  // when recab last recorded it (RFC 3339), may be empty
    bool otherChanged = false; // changed by hand after recab or Recipe last wrote it
    // A Recipe write into the other root that began and is not recorded as finished.
    struct Writing {
        bool present = false;
        qint64 pid = 0;
        QString since; // RFC 3339
        QString by;    // the writing command; may be empty
    } otherWriting;

    // The booted root is the boot default. Empty when recab did not say.
    std::optional<bool> bootedIsDefault;
    // This boot's start: "starting", "default", "made_default", "held_back",
    // "restarting", "inconclusive", or "unknown" (also when recab did not say).
    QString startup = QStringLiteral("unknown");
    // What failed at this start that did not fail on the default root.
    QStringList newFailures;
    // The other root's checks of this boot: empty when none ran since this
    // boot or the last write into it.
    std::optional<bool> otherHealthy;
    // Why the other root should not be started, each with the way forward.
    QStringList otherProblems;
    // Facts about the other root that do not stop it.
    QStringList otherNotes;

    // The root that starts at the next boot: the one-time pick, else the boot default.
    QString startsNext() const { return nextOnce.isEmpty() ? bootDefault : nextOnce; }
    // The booted root is known not to be the boot default.
    bool notDefault() const { return bootedIsDefault.has_value() && !*bootedIsDefault; }
    // Copy, update and Recipe's system changes wait for `recab keep`: the
    // booted root is not the boot default and the other root can be started.
    bool waitsForKeep() const { return notDefault() && otherBootable; }
    // The other root's checks found a problem at this boot.
    bool otherUnhealthy() const { return otherHealthy.has_value() && !*otherHealthy; }
    // A request waiting for the next boot, as recab writes it ("reset fstab").
    bool requested(const QString &line) const { return requests.contains(line); }
    // Reads recab's answer. An empty `error` means it was understood.
    static Status fromJson(const QJsonObject &object, QString *error);
};
