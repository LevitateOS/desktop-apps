// What `recab status --json` says (schema 12): which root is booted and
// locked, which is the other and unlocked, where the other is mounted,
// whether the other can be started, which root starts at the next boot, how
// the settings in /etc are kept, and what the other root holds.
#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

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

    // The root that starts at the next boot: the one-time pick, else the boot default.
    QString startsNext() const { return nextOnce.isEmpty() ? bootDefault : nextOnce; }
    // A request waiting for the next boot, as recab writes it ("reset fstab").
    bool requested(const QString &line) const { return requests.contains(line); }
    // Reads recab's answer. An empty `error` means it was understood.
    static Status fromJson(const QJsonObject &object, QString *error);
};
