#include "shots.h"

#include "firewall.h"
#include "firewallstory.h"
#include "look.h"
#include "widgets.h"
#include "window.h"

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QJsonArray>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextStream>
#include <QToolButton>

namespace {

QString stateFile()
{
    return qEnvironmentVariable("RECAB_STANDIN_STATE");
}

// What the stand-in recab holds now: the truth the window is checked against.
QJsonObject standIn()
{
    QFile file(stateFile());
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

void key(QWidget *to, int code)
{
    QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier), release(QEvent::KeyRelease, code, Qt::NoModifier);
    QApplication::sendEvent(to, &press);
    QApplication::sendEvent(to, &release);
}

// Text that does not fit the room it was given.
QStringList cutOff(QWidget *inside)
{
    QStringList cut;
    for (QLabel *label : inside->findChildren<QLabel *>()) {
        if (!label->isVisibleTo(inside) || label->text().isEmpty() || dynamic_cast<MiddleLabel *>(label))
            continue;
        const QMargins margins = label->contentsMargins();
        const bool narrow = !label->wordWrap() && label->width() < label->sizeHint().width();
        const bool low = label->wordWrap() ? label->height() < label->heightForWidth(label->width())
                                           : label->height() + 1 < label->sizeHint().height() - margins.top() - margins.bottom();
        if (narrow || low)
            cut << label->text().left(60);
    }
    for (QAbstractButton *button : inside->findChildren<QAbstractButton *>())
        if (button->isVisibleTo(inside) && !button->text().isEmpty() && button->width() + 1 < button->minimumSizeHint().width())
            cut << button->text();
    for (QScrollArea *area : inside->findChildren<QScrollArea *>())
        if (area->isVisibleTo(inside) && area->widget() && area->widget()->width() > area->viewport()->width() + 1)
            cut << QStringLiteral("a page is wider than its room");
    return cut;
}

} // namespace

int takeShots(Window &window, const QString &folder, const QString &look)
{
    QDir().mkpath(folder);
    QTextStream out(stdout);
    bool ok = true;
    int saved = 0;
    auto expect = [&](const QString &what, bool holds) {
        if (!holds) {
            out << "not as expected: " << what << "\n";
            out.flush();
            ok = false;
        }
    };
    const QString go = qEnvironmentVariable("RECAB_STANDIN_GO");
    // The picture: the window, with the warning dialog on it when it is open.
    auto picture = [&]() {
        QPixmap shot = window.grab();
        WarnDialog *dialog = window.dialog();
        if (dialog->isVisible()) {
            const QPixmap over = dialog->grab();
            const int bar = 28;
            QPainter paint(&shot);
            paint.fillRect(shot.rect(), QColor(0, 0, 0, 90));
            const QRect box((shot.width() - over.width()) / 2, (shot.height() - over.height() - bar) / 2, over.width(),
                            over.height() + bar);
            const QPalette palette = dialog->palette();
            paint.fillRect(box.adjusted(-1, -1, 1, 1), palette.color(QPalette::Mid));
            paint.fillRect(box, palette.color(QPalette::Window));
            paint.setPen(palette.color(QPalette::WindowText));
            paint.drawText(QRect(box.left(), box.top(), box.width(), bar), Qt::AlignCenter, dialog->windowTitle());
            paint.drawPixmap(box.left(), box.top() + bar, over);
        }
        return shot;
    };
    auto save = [&](const QString &name) {
        settle(200);
        // What the person reads names no command; recab's own words are under Output.
        QString read = window.shownPage() == window.homePage() ? window.homePage()->pageText() : QString();
        if (window.dialog()->isVisible())
            read += window.dialog()->pageText();
        for (const char *command : {"'recab", "`recab", "recab copy", "recab status", "--"})
            expect(QStringLiteral("%1 names no command (%2)").arg(name, QLatin1String(command)), !read.contains(QLatin1String(command)));
        for (QAbstractButton *button : window.findChildren<QAbstractButton *>())
            if (button->isVisible() && button->isEnabled())
                expect(QStringLiteral("%1: \"%2\" can be reached with Tab").arg(name, button->text()),
                       (button->focusPolicy() & Qt::TabFocus) != 0);
        for (const QSize &size : {QSize(800, 600), QSize(1100, 700)}) {
            window.resize(size);
            settle(150);
            expect(QStringLiteral("%1: the window is %2 x %3 (%4 x %5)").arg(name).arg(size.width()).arg(size.height())
                       .arg(window.width()).arg(window.height()),
                   window.size() == size);
            QStringList cut = cutOff(&window);
            if (window.dialog()->isVisible())
                cut += cutOff(window.dialog());
            expect(QStringLiteral("%1 at %2 wide: text is cut off: %3").arg(name).arg(size.width()).arg(cut.join(QStringLiteral(" | "))),
                   cut.isEmpty());
            const QString suffix = size.width() == 800 ? QStringLiteral("-small") : QString();
            ok &= picture().save(QDir(folder).filePath(QStringLiteral("%1-%2%3.png").arg(look, name, suffix)));
        }
        ++saved;
    };
    auto idle = [&] {
        settle(150);
        waitFor([&] { return !window.busy() && !window.looking(); }, 20);
        settle(200);
    };
    auto says = [&](const QString &what, const QString &phrase) {
        QString said = window.shownPage() == window.homePage()       ? window.homePage()->pageText()
                       : window.shownPage() == window.settingsPage() ? window.settingsPage()->pageText()
                       : window.shownPage() == window.updatesPage()  ? window.updatesPage()->pageText()
                                                                     : window.outputPage()->pageText();
        if (window.dialog()->isVisible())
            said = window.dialog()->pageText();
        said.remove(QChar(0x200b)); // where a path may break
        expect(QStringLiteral("%1 says \"%2\" (it says: %3)").arg(what, phrase, said.simplified().left(300)),
               said.contains(phrase));
    };
    auto click = [&](QPushButton *button, const QString &name) {
        expect(QStringLiteral("there is a button \"%1\" that can be pressed").arg(name), button && button->isEnabled());
        if (button && button->isEnabled())
            button->click();
        settle(200);
    };
    auto home = [&](const QString &label) { click(window.homePage()->button(label), label); };
    auto dialog = [&](const QString &label) { click(window.dialog()->button(label), label); };
    auto off = [&](const QString &label) {
        QPushButton *button = window.dialog()->button(label);
        expect(QStringLiteral("\"%1\" stays off until the list is complete").arg(label), button && !button->isEnabled());
    };
    // Starts the stand-in over in `scenario`, and reads it as F5 does.
    auto scene = [&](const QString &scenario, const QByteArray &hold = QByteArray()) {
        QFile::remove(go);
        qputenv("RECAB_STANDIN_HOLD", "");
        idle();
        window.forgetPassword(); // each scene is a person who has given none
        qputenv("RECAB_STANDIN_SCENARIO", scenario.toLocal8Bit());
        qputenv("RECAB_STANDIN_HOLD", hold);
        QFile::remove(stateFile());
        window.dialog()->reject();
        window.bootScreen()->hide();
        window.frame()->choose(QStringLiteral("home"));
        key(window.homePage(), Qt::Key_Escape);
        window.refresh();
        settle(600);
        if (hold.isEmpty())
            idle();
    };
    auto release = [&] {
        QFile file(go);
        expect(QStringLiteral("the stand-in can be let on"), file.open(QIODevice::WriteOnly));
        file.close();
        idle();
    };

    window.show();
    // A picture run that is not told of its stand-ins refuses to start.
    guardRefuses(expect, folder, "RECAB_GUI_RECAB");

    save("loading");
    idle();

    // ---- A and B the same.
    scene("same");
    says("same", "A and B are the same");
    says("same", "Nothing is different");
    expect("the status line says which is used: " + window.statusLine(),
           window.statusLine() == "You are using A. It is locked, and B is open.");
    save("same");

    // ---- B has changes.
    scene("changed");
    says("changed", "B has 3 changes to try");
    says("changed", "Only in B");
    save("changed");
    // Changes of its own in B, none that clash: one press, and they are kept.
    home("Copy A to B");
    idle();
    expect("the copy keeps B's changes: " + standIn()["relation"].toString(), standIn()["changes"].toArray().size() == 3);
    says("copied, kept", "B has 3 changes to try");
    save("copied-kept");

    // As after a change: `status` does not have the files compared.
    auto uncompared = [&] {
        QJsonObject state = standIn();
        state["by_hand_checked"] = false;
        QFile file(stateFile());
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            file.write(QJsonDocument(state).toJson());
        file.close();
        window.refresh();
        settle(400);
        idle();
    };
    scene("byhand");
    says("byhand", "changed by hand");
    says("byhand", "340 files in /usr/local");
    save("byhand");
    home("Show files");
    idle();
    says("files opened", "/usr/local/bin/mytool");
    says("files opened", "and 337 more");
    save("byhand-files");

    // recab still lists what it found before, but has not looked since.
    window.forgetPassword();
    uncompared();
    says("hand changes listed, not looked again", "There may be more changes made by hand");
    says("hand changes listed, not looked again", "Look");
    says("hand changes listed, not looked again", "340 files in /usr/local");
    save("byhand-more");

    // ---- Files not compared yet: offered, never a password unasked. A
    // password question would be closed at once, and the page would say so.
    qputenv("RECAB_STANDIN_CANCEL", "1");
    scene("looking");
    says("not looked yet", "Changes made by hand were not looked for yet");
    save("look-offered");
    home("Look");
    idle();
    says("declined look", "The administrator password was not given.");
    save("look-declined");
    qunsetenv("RECAB_STANDIN_CANCEL");

    scene("looking", "changes");
    home("Look");
    settle(600);
    says("looking", "Looking for changes made by hand");
    save("looking");
    release();
    expect("after the look the changes are complete", window.status().byHandChecked);
    uncompared();
    expect("while the password is kept it looks by itself", window.status().byHandChecked);
    window.forgetPassword();
    uncompared();
    says("password no longer kept", "Changes made by hand were not looked for yet");

    // ---- The older one is the other: nothing of its own, so one press copies.
    scene("waiting");
    says("waiting", "A is older than B");
    save("waiting");
    home("Copy B to A");
    idle();
    expect("the copy ran without a question: " + standIn()["relation"].toString(), standIn()["relation"].toString() == "same");
    says("copied", "A and B are the same");
    save("copied");

    // ---- The warning before the older one is started, while it is being looked at.
    scene("warn", "changes");
    home("Start A...");
    says("warnwait", "You can choose when the list is complete.");
    off("Start the older A");
    off("Copy B to A first");
    save("warnwait");
    release();
    says("warn", "A is older than B");
    save("warn");
    dialog("Cancel");
    home("Start A...");
    idle();
    dialog("Start the older A");
    idle();
    expect("starting the older one picks it once", standIn()["next_boot_once"].toString() == "A");

    // ---- Each has changes of its own, two of them clash.
    scene("fork");
    says("fork", "A and B each have changes the other does not");
    save("fork");
    home("Copy B to A");
    idle();
    says("clashes", "B and A changed the same thing");
    says("clashes", "Keep one:");
    save("copy-clash");
    home("Compare");
    says("compare", "mq-deadline");
    save("copy-clash-compare");
    home("Cancel");
    idle();
    expect("Cancel writes nothing", standIn()["changes"].toArray().size() == 6);
    home("Copy B to A");
    idle();
    qputenv("RECAB_STANDIN_HOLD", "copy");
    home("Copy B to A");
    settle(800);
    says("copying around them", "Copying B to A");
    save("copying-merge");
    release();
    says("merged", "A has");

    // ---- A program clashes with files changed by hand: long words for each side.
    scene("copy-hand");
    home("Copy B to A");
    idle();
    says("files by hand in a program", "0.1, with /");
    save("copy-hand");
    home("Compare");
    home("Compare"); // the second program's, with the long path
    says("files by hand in a program, compared", "my_very_own_dark_theme");
    save("copy-hand-compare");

    // ---- A release waits in A: copying removes it, and says so.
    scene("fork-release");
    says("another release", "removes that release");
    save("fork-release");
    home("Start A...");
    idle();
    save("warn-release");
    dialog("Cancel");
    home("Copy B to A");
    idle();
    says("release removed", "The release that was waiting in A was removed");
    save("release-removed");

    // ---- A program that cannot be put back, and a copy that was cut off.
    scene("copy-program");
    home("Copy B to A");
    idle();
    home("Copy B to A");
    idle();
    says("a program that cannot be put back", "Podman could not be put back into A");
    save("copy-program");
    click(window.outputPage()->button("Leave out Podman"), "Leave out Podman");
    idle();
    expect("leaving the program out finishes the copy: " + standIn()["relation"].toString(),
           standIn()["other_bootable"].toBool() && standIn()["relation"].toString() != "unknown");
    scene("copy-unfinished");
    says("unfinished", "B is not finished");
    save("copy-unfinished");
    home("Copy A to B");
    idle();
    expect("finishing it makes B startable", standIn()["other_bootable"].toBool());

    // ---- A copy that is stopped, and one that fails.
    scene("waiting");
    qputenv("RECAB_STANDIN_HOLD", "copy");
    home("Copy B to A");
    settle(800);
    says("copying", "Copying B to A");
    says("copying", "Step 2 of 3: Copy the booted root");
    save("copying");
    home("Stop");
    idle();
    says("stopped", "It was stopped");
    save("stopped");

    scene("copy-failing");
    home("Copy A to B");
    idle();
    says("a failing copy", "No space left on device");
    QApplication::clipboard()->clear();
    click(window.outputPage()->findChild<QPushButton *>(), "the first button of the failure page");
    save("copy-failed");

    // ---- Started, but not everything.
    scene("held");
    says("held", "B is running, but not everything started");
    says("held", "Bluetooth did not start");
    save("held");
    home("Keep B");
    idle();
    says("kept", "A is older than B");
    expect("Keep makes B the default", standIn()["boot_default"].toString() == "B");

    // ---- Restart into B: the pick, then the restart as the person.
    const QString mark = qEnvironmentVariable("RECAB_STANDIN_REBOOT_MARK");
    auto restartedBy = [&] {
        QFile file(mark);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
    };
    auto pageUsable = [&](const QString &what) {
        QPushButton *button = window.homePage()->button("Restart into B");
        expect(what + ": no Starting screen, and the page can be used",
               !window.bootScreen()->isVisible() && button && button->isEnabled());
        expect(what + ": the status line is the usual one: " + window.statusLine(), window.statusLine().startsWith("You are using A."));
    };
    // The page while a password question is open.
    auto waitsFor = [&](const QString &what, const QString &status) {
        QPushButton *button = window.homePage()->button("Restart into B");
        expect(what + ": the page stays, with no Starting screen",
               window.shownPage() == window.homePage() && window.homePage()->isVisible() && !window.bootScreen()->isVisible());
        expect(what + ": nothing on it can be pressed", button && !button->isEnabled());
        expect(what + ": the status line says what it waits for: " + window.statusLine(), window.statusLine().contains(status));
    };
    QFile::remove(mark);
    scene("changed");
    qputenv("RECAB_STANDIN_HOLD", "boot-other");
    home("Restart into B");
    settle(600);
    waitsFor("picking", "password to start B");
    save("waiting-password");
    release();
    expect("B was picked", standIn()["next_boot_once"].toString() == "B");
    expect("the person's own restart is used, not the root helper's: " + restartedBy(), restartedBy() == "person");
    expect("the screen says what happens: " + window.bootScreen()->words(),
           window.bootScreen()->isVisible() && window.bootScreen()->words().contains("starts A again"));
    save("booting");

    // The restart as the person is refused: the root helper's is used.
    qputenv("RECAB_STANDIN_LOGIN_REBOOT_FAIL", "1");
    QFile::remove(mark);
    scene("changed");
    home("Restart into B");
    idle();
    expect("the restart falls back to root: " + restartedBy(), restartedBy() == "root");
    expect("and then says it is starting B", window.bootScreen()->isVisible());

    // Both refused.
    qputenv("RECAB_STANDIN_REBOOT_FAIL", "1");
    QFile::remove(mark);
    scene("changed");
    home("Restart into B");
    idle();
    expect("no Starting screen after a refused restart", !window.bootScreen()->isVisible());
    says("a refused restart", "Operation not permitted");
    save("restart-failed");
    qunsetenv("RECAB_STANDIN_REBOOT_FAIL");

    // The prompt for the pick is closed.
    qputenv("RECAB_STANDIN_CANCEL", "1");
    QFile::remove(mark);
    scene("changed");
    home("Restart into B");
    idle();
    pageUsable("a closed password prompt");
    expect("nothing was picked or restarted", standIn()["next_boot_once"].isNull() && restartedBy().isEmpty());
    save("prompt-closed");
    qunsetenv("RECAB_STANDIN_CANCEL");

    // The second prompt, of the fallback, is closed.
    const QString closed = go + QStringLiteral(".closed");
    qputenv("RECAB_STANDIN_CANCEL_FILE", closed.toLocal8Bit());
    QFile::remove(closed);
    scene("changed");
    qputenv("RECAB_STANDIN_HOLD", "boot-other");
    home("Restart into B");
    settle(600);
    // The helper has started the pick already: the next question is closed.
    expect("the prompt can be set to close", QFile(closed).open(QIODevice::WriteOnly));
    release();
    pageUsable("a closed restart prompt");
    expect("no restart was asked for: " + restartedBy(), restartedBy().isEmpty());
    says("the pick stays", "B is used at the next start, once");
    QFile::remove(closed);
    qunsetenv("RECAB_STANDIN_CANCEL_FILE");
    qunsetenv("RECAB_STANDIN_LOGIN_REBOOT_FAIL");

    // ---- Updates.
    scene("same");
    home("Put the newest release in B");
    idle();
    says("updated", "B has 1 change to try");
    save("updated");
    scene("up-to-date");
    home("Put the newest release in B");
    idle();
    says("up to date", "Release 1.1 is up to date");
    save("up-to-date");
    scene("same");
    {
        QToolButton *check = nullptr;
        for (QToolButton *button : window.frame()->findChildren<QToolButton *>())
            if (button->text() == "Check for updates")
                check = button;
        expect("there is \"Check for updates\" in the status line", check);
        if (check)
            check->click();
        expect("it opens the release page of this window", window.shownPage() == window.updatesPage());
    }
    waitFor([&] { return window.releaseCheck()->state().kind != ReleaseState::Checking; }, 20);
    settle(300);
    save("updates");

    // ---- Settings of both.
    scene("settings");
    window.frame()->choose("settings");
    idle();
    says("settings before looking", "Not looked for yet.");
    click(window.settingsPage()->button("Look"), "Look");
    idle();
    says("settings", "Saved by you");
    says("settings", "Remote login");
    says("settings", "Wi-Fi");
    save("settings");
    click(window.settingsPage()->button("Use the original"), "Use the original");
    says("reset", "is set aside");
    save("settings-confirm");
    dialog("Use the original");
    idle();
    says("after reset", "Happens at the next start");
    click(window.settingsPage()->button("Save the settings now"), "Save the settings now");
    idle();
    save("settings-saved");

    window.frame()->choose(Frame::helpKey());
    settle(300);
    expect("Help is shown", window.frame()->helpShown());
    save("help");

    // ---- The rest of what can be in the way.
    scene("unknown");
    says("unknown", "cannot tell how A and B compare");
    says("unknown, its reason", "no record of the last copy");
    save("unknown");
    home("Copy A to B");
    idle();
    says("unknown, the question", "Overwrite B?");
    says("unknown, the question", "cannot tell what B has of its own");
    save("unknown-copy");
    home("Overwrite B");
    idle();
    expect("B is copied over once the person says so", standIn()["relation"].toString() == "same");

    // ---- B cannot be mounted: nothing of it can be listed, and it can still be copied over.
    scene("unreadable");
    says("unreadable", "What root B holds could not be read.");
    save("unreadable");
    home("Start B...");
    idle();
    says("unreadable, before the start", "B may be older than A");
    says("unreadable, before the start", "The list is not complete.");
    save("unreadable-start");
    dialog("Cancel");
    home("Copy A to B");
    idle();
    says("unreadable, the copy", "What root B has of its own could not be read");
    save("unreadable-copy");
    expect("nothing was written", standIn()["relation"].toString() == "unknown");

    // ---- B can be mounted but not read through.
    scene("damaged");
    home("Copy A to B");
    idle();
    says("damaged", "Overwrite B?");
    save("damaged-copy");
    home("Overwrite B");
    idle();
    expect("a damaged B can be copied over", standIn()["relation"].toString() == "same");
    scene("fstab");
    says("fstab", "/etc/fstab was set aside");
    save("fstab");
    scene("not-bootable");
    says("not finished", "A copy or update into B did not finish");
    save("not-bootable");
    scene("not-default");
    says("not default", "Keep A");
    save("not-default");
    scene("unhealthy");
    says("unhealthy", "B should not be started");
    save("unhealthy");
    scene("once");
    says("once", "B is used at the next start, once");
    home("Do not start B");
    idle();
    expect("the one start is taken back", standIn()["next_boot_once"].isNull());

    qputenv("RECAB_STANDIN_SCENARIO", "broken");
    QFile file(stateFile());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        file.write("{}");
    file.close();
    window.refresh();
    idle();
    says("an answer that is not one", "Copy for agent");
    save("problem");

    // Read for the first time, as a window just opened: nothing is shown to keep.
    scene("root-only");
    says("root only", "administrator password");
    QPushButton *read = window.homePage()->button("Read both roots");
    expect("the page asks first, with the focus on its button", read && window.focusWidget() == read);
    save("read-admin");
    key(read, Qt::Key_Return);
    idle();
    says("read as administrator", "A and B are the same");
    window.forgetPassword();
    window.refresh();
    settle(400);
    idle();
    says("read again without the password", "A and B have the same programs");
    says("read again without the password", "Changes made by hand were not looked for yet");

    // ---- Firewall: the third entry, and the page the Updater has too.
    const QStringList rail = window.frame()->entryTitles();
    expect("the rail has Firewall after the two others (" + rail.join(", ") + ")",
           rail == QStringList({"A and B", "Settings of both", "Firewall", "Help"}));
    expect("there is a Firewall page", window.firewallPage());
    if (window.firewallPage())
        firewallStory(&window, window.frame(), window.firewallPage(), expect, folder, look);

    // Not installed: the rail without the Firewall entry.
    {
        const QByteArray standIn = qgetenv("RECFIREWALL_BIN");
        qputenv("RECFIREWALL_BIN", QDir(folder).filePath("no-recfirewall").toLocal8Bit());
        Window without;
        without.resize(1100, 700);
        without.show();
        settle(1500);
        const QStringList plain = without.frame()->entryTitles();
        expect("not installed: no Firewall entry (" + plain.join(", ") + ")",
               plain == QStringList({"A and B", "Settings of both", "Help"}) && !without.firewallPage());
        if (without.grab().save(QDir(folder).filePath(look + "-no-firewall.png")))
            ++saved;
        else
            ok = false;
        qputenv("RECFIREWALL_BIN", standIn);
    }

    out << saved << " states, " << (ok ? "all as expected" : "not all as expected") << "\n";
    return ok ? 0 : 1;
}
