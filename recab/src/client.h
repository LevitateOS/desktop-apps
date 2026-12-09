// The only place that runs `recab` and the restart. Reading goes through as
// the desktop user; copying and choosing the root to start go through the root
// helper (pkexec), which shows the desktop's own password prompt.
#pragma once

#include "run.h"
#include "status.h"

#include <QObject>

class RecabClient : public QObject {
    Q_OBJECT
public:
    explicit RecabClient(QObject *parent = nullptr);

    // `recab status --json`, as a run that does not hold the window up.
    // `asRoot`: through the root helper, when the person cannot read the boot
    // entries themselves.
    Run *read(bool asRoot = false);
    // Reads the answer. `permission` is set when the read failed for lack of rights.
    bool understand(Run *finished, bool ok, Status *into, QString *error, bool *permission = nullptr);

    // `recab copy`: make the other root a copy of the booted root. Its own
    // words on standard error are the progress. `discardChanges`: `--discard-changes`,
    // which overwrites an other root that was changed by hand.
    Run *copy(bool discardChanges = false);
    // `recab boot-other --json`, or with `cancel` `recab boot-other --cancel --json`.
    // `unchecked`: `--unchecked`, which picks the other root without its checks.
    Run *bootOther(bool cancel, bool unchecked = false);
    static QStringList bootOtherArguments(bool cancel, bool unchecked);
    // `recab keep`: makes the booted root the boot default now (ends a trial
    // or a held-back start). Its one sentence on standard output is the result.
    Run *keep();
    // `recab update --json`: fetch the release, copy the booted root into the
    // other, install the release there, start the other root once. Through the
    // root helper; its JSON lines are on standard output (the page follows them).
    // `reinstall`: `--reinstall`, the same release again; `discardChanges`: `--discard-changes`.
    Run *update(bool reinstall = false, bool discardChanges = false);
    // The arguments of those two, for the Before page's command line.
    static QStringList copyArguments(bool discardChanges);
    static QStringList updateArguments(bool reinstall, bool discardChanges);
    // `recab settings reset PATH`: at the next boot the stored change to PATH is
    // taken away. `recab settings restore before-<serial> --yes`: at the next boot
    // the settings saved before that update are put back. Both through the root helper.
    Run *settingsReset(const QString &path);
    Run *settingsRestore(const QString &name);

    // The refusal of copy and update when the other root was changed by hand
    // (exit 21 and recab's words for it).
    static bool changedByHand(int exitCode, const QString &said);
    // The refusal of copy, update and boot-other's checks that names the way on:
    // the booted root is not the boot default ('recab keep'), or the other root
    // should not be started ('recab boot-other --unchecked').
    static bool waitsForKeep(int exitCode, const QString &said);
    static bool otherRefused(int exitCode, const QString &said);
    Run *reboot();

    // Whether changes go through a root helper (pkexec), which asks for the
    // administrator password. Without one (the stand-in) they run as the person.
    bool asksPassword() const { return !rootHelper_.isEmpty(); }
    // What a command is, as it is typed: "recab copy".
    QString commandWords(const QStringList &arguments) const;

private:
    Run *asRoot(const QString &program, const QStringList &arguments);
    // A changing run (copy, update): through the root helper with
    // `--stop-on-stdin-close`, so the closed standard input stops it at its
    // next safe point.
    Run *asChanging(const QString &program, const QStringList &arguments);
    QString program_, rootHelper_, reboot_;
};
