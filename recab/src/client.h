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

    // `recab status --json`, as the person.
    Run *read();
    // Reads the answer. `permission` is set when the read failed for lack of rights.
    bool understand(Run *finished, bool ok, Status *into, QString *error, bool *permission = nullptr);

    // `recab changes`: what differs, files changed by hand included, and the
    // whole status beside it.
    Run *changes();
    // Which root's version of each clash in the plan is kept: (letter, id).
    using Takes = QList<QPair<QString, QString>>;
    // `recab copy [--yes]`: the other root becomes an exact copy of the booted one. Without `yes`
    // recab refuses when that erases something, and says what.
    Run *copy(bool yes);
    // `recab boot-other --json`: picks the other root for the next start, once.
    // `older`: although it lacks what the booted root has; `unchecked`: although
    // its checks found a problem. `cancel` takes the pick back.
    Run *bootOther(bool older, bool unchecked);
    Run *cancelBootOther();
    // `recab keep`: the booted root becomes the boot default now.
    Run *keep();
    // `recab update --json`: a release into the other root, its JSON lines on standard output.
    Run *update(bool reinstall, const Takes &takes);
    // `recab compare --json`: here for the settings that hide what the root ships.
    Run *compare();
    // `recab settings hidden --json`: fast check of settings hiding shipped files.
    Run *settingsHidden();
    Run *settingsSave();
    Run *settingsReset(const QString &path);
    Run *settingsRestore(const QString &name);
    // The restart asked of the login service as the person, which lets an active
    // local session restart without a password. Null when there is none to ask.
    Run *loginReboot();
    // The restart as root, for when that one did not work.
    Run *reboot();

    // The refusal of boot-other that names the way on (exit 21).
    static bool otherRefused(int exitCode, const QString &said);

    // Whether changes go through a root helper (pkexec), which asks for the
    // administrator password. Without one (the stand-in) they run as the person.
    bool asksPassword() const { return !rootHelper_.isEmpty(); }
    // The program that runs things as root (pkexec); empty: none.
    QString rootHelper() const { return rootHelper_; }

private:
    Run *asRoot(const QStringList &arguments, const QString &program = QString());
    // A run that takes `--stop-on-stdin-close`: the closed standard input stops
    // it at its next safe point, through the helper as well.
    Run *stoppable(const QStringList &arguments);
    // A short command: gives up after five minutes, saying it may still finish.
    Run *bounded(const QStringList &arguments);
    QString program_, rootHelper_, reboot_, loginReboot_;
};
