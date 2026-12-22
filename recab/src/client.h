// The only place that runs `recab` and the restart. Reading the status goes
// through as the desktop user; everything else goes through the root helper
// (pkexec), which shows the desktop's own password prompt. Every command is
// one of the fixed forms below, never built from free text except the names
// recab itself gave (a clash, a setting, a saved setting).
#pragma once

#include "run.h"
#include "status.h"

#include <QObject>

class RecabClient : public QObject {
    Q_OBJECT
public:
    explicit RecabClient(QObject *parent = nullptr);

    // `recab status --json`. `asRoot`: through the root helper, when the person
    // cannot read the boot entries themselves.
    Run *read(bool asRoot = false);
    // Reads the answer. `permission` is set when the read failed for lack of rights.
    bool understand(Run *finished, bool ok, Status *into, QString *error, bool *permission = nullptr);

    // `recab changes`: what differs, files changed by hand included.
    Run *changes();
    // `recab combine --dry-run --json`: what combining would do.
    Run *combinePlan();
    // `recab combine [--take A|B ID]...`.
    static QStringList combineArguments(const QList<QPair<QString, QString>> &takes);
    Run *combine(const QList<QPair<QString, QString>> &takes);
    // `recab copy`: make the other root a copy of the booted root.
    Run *copy(bool discardChanges);
    // `recab copy-when before-change` (days 0) or `recab copy-when days N`.
    Run *copyWhen(int days);
    // `recab boot-other --json`: picks the other root for the next start, once.
    // `older`: although it lacks what the booted root has; `unchecked`: although
    // its checks found a problem. `cancel` takes the pick back.
    Run *bootOther(bool older, bool unchecked);
    Run *cancelBootOther();
    // `recab keep`: the booted root becomes the boot default now.
    Run *keep();
    // `recab update --json`: a release into the other root, its JSON lines on standard output.
    Run *update(bool reinstall, bool discardChanges);
    // `recab compare --json`: here for the settings that hide what the root ships.
    Run *compare();
    Run *settingsSave();
    Run *settingsReset(const QString &path);
    Run *settingsRestore(const QString &name);
    Run *reboot();

    // The refusals of copy, update and boot-other that name the way on (exit 21).
    static bool changedByHand(int exitCode, const QString &said);
    static bool waitsForKeep(int exitCode, const QString &said);
    static bool otherRefused(int exitCode, const QString &said);
    static bool combineUnfinished(int exitCode, const QString &said);

    // Whether changes go through a root helper (pkexec), which asks for the
    // administrator password. Without one (the stand-in) they run as the person.
    bool asksPassword() const { return !rootHelper_.isEmpty(); }

private:
    Run *asRoot(const QStringList &arguments, const QString &program = QString());
    // A run that takes `--stop-on-stdin-close`: the closed standard input stops
    // it at its next safe point, through the helper as well.
    Run *stoppable(const QStringList &arguments);
    // A short command: gives up after five minutes, saying it may still finish.
    Run *bounded(const QStringList &arguments, const QString &what);
    QString program_, rootHelper_, reboot_;
};
