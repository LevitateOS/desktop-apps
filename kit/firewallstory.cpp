#include "firewallstory.h"

#include "firewall.h"
#include "frame.h"
#include "look.h"

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>

namespace {

// Text that does not fit the room it was given.
QStringList cutOff(QWidget *inside)
{
    QStringList cut;
    for (QLabel *label : inside->findChildren<QLabel *>()) {
        if (!label->isVisibleTo(inside) || label->text().isEmpty() || !label->wordWrap())
            continue;
        if (label->height() < label->heightForWidth(label->width()))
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

void firewallStory(QWidget *window, Frame *frame, FirewallPage *page,
                   const std::function<void(const QString &, bool)> &expect, const QString &folder, const QString &look)
{
    const QSize before = window->size();
    auto idle = [&] {
        settle(150);
        waitFor([&] { return !page->busy(); }, 20);
        settle(200);
    };
    // Each picture at two sizes; the long pages also scrolled to their end.
    auto save = [&](const QString &name) {
        for (const QSize &size : {QSize(800, 600), QSize(1100, 700)}) {
            window->resize(size);
            settle(200);
            const QString suffix = size.width() == 800 ? QStringLiteral("-small") : QString();
            const QStringList cut = cutOff(page);
            expect(QStringLiteral("firewall %1 at %2 wide: text is cut off: %3").arg(name).arg(size.width())
                       .arg(cut.join(QStringLiteral(" | "))),
                   cut.isEmpty());
            expect(QStringLiteral("firewall %1: saved").arg(name),
                   window->grab().save(QDir(folder).filePath(QStringLiteral("%1-fw-%2%3.png").arg(look, name, suffix))));
        }
        // All of the page in one picture.
        window->resize(1100, 1900);
        settle(200);
        window->grab().save(QDir(folder).filePath(QStringLiteral("%1-fw-%2-whole.png").arg(look, name)));
        window->resize(1100, 700);
        settle(100);
        for (QAbstractButton *button : page->findChildren<QAbstractButton *>())
            if (button->isVisibleTo(page) && button->isEnabled())
                expect(QStringLiteral("firewall %1: \"%2\" can be reached with Tab").arg(name, button->text()),
                       (button->focusPolicy() & Qt::TabFocus) != 0);
        for (QLabel *label : page->findChildren<QLabel *>())
            if (label->isVisibleTo(page))
                expect(QStringLiteral("firewall %1: plain text (%2)").arg(name, label->text().left(40)),
                       label->textFormat() == Qt::PlainText);
    };
    auto says = [&](const QString &what, const QString &phrase) {
        const QString said = page->pageText();
        expect(QStringLiteral("firewall %1 says \"%2\" (it says: %3)").arg(what, phrase, said.simplified().left(600)),
               said.contains(phrase));
    };
    // The heading is the page's first words.
    auto headed = [&](const QString &what, const QString &heading) {
        const QString first = page->pageText().section(QLatin1Char('\n'), 0, 0);
        expect(QStringLiteral("firewall %1 is headed \"%2\" (it is headed \"%3\")").arg(what, heading, first), first == heading);
    };
    auto silent = [&](const QString &what, const QString &phrase) {
        expect(QStringLiteral("firewall %1 does not say \"%2\"").arg(what, phrase), !page->pageText().contains(phrase));
    };
    auto press = [&](const QString &name) {
        QPushButton *button = page->button(name);
        expect(QStringLiteral("firewall: there is a button \"%1\" that can be pressed").arg(name), button && button->isEnabled());
        if (button && button->isEnabled())
            button->click();
        idle();
    };
    auto type = [&](const QString &name, const QString &words) {
        auto *edit = page->findChild<QLineEdit *>(name);
        expect(QStringLiteral("firewall: there is a field %1").arg(name), edit);
        if (edit) {
            edit->setText(words);
            emit edit->textEdited(words);
        }
    };
    auto scene = [&](const QByteArray &scenario) {
        idle();
        qputenv("RECFIREWALL_STANDIN_SCENARIO", scenario);
        qunsetenv("RECFIREWALL_STANDIN_CANCEL");
        QFile::remove(qEnvironmentVariable("RECFIREWALL_STANDIN_STATE"));
        frame->choose(QStringLiteral("firewall"));
        page->reset();
        page->refresh();
        idle();
    };

    // ---- As the person: what needs the administrator is not looked at.
    scene("usual");
    says("usual", "Jellyfin for the television");
    says("usual", "Discovery on the network");
    says("usual", "Nothing uses this now");
    says("not looked at", "Not looked at yet");
    headed("not looked at", "Firewall");
    says("usual", "Wants to be reached");
    save("unlooked");
    qputenv("RECFIREWALL_STANDIN_CANCEL", "1");
    press("fw-look-refused");
    says("password closed", "The administrator password was not given. Nothing was looked at.");
    save("look-cancelled");
    qunsetenv("RECFIREWALL_STANDIN_CANCEL");
    press("fw-look-status");
    says("looked", "Looked at ");
    says("looked", "The active rules match the file.");
    says("looked", "192.168.1.20");
    says("looked", "Podman");
    silent("looked", "Not looked at yet");
    headed("looked", "4 openings");
    save("usual");
    page->refresh();
    idle();
    says("read again", "Podman");
    says("read again", "The active rules match the file.");
    headed("read again", "4 openings");

    // ---- Nothing at all.
    scene("empty");
    says("empty", "Nothing is open.");
    headed("empty, not looked at", "Firewall");
    press("fw-look-status");
    headed("empty", "Nothing is open");
    for (const char *part : {"Wants to be reached", "Refused in the last hour", "Opened by other programs"})
        silent("empty", QLatin1String(part));
    save("empty");

    // ---- Refused: Why? fills in the check, and the answer offers to open.
    scene("refused");
    press("fw-look-status");
    press("Why 192.168.1.20 9090/tcp");
    expect("firewall: Why? fills the port and the address",
           page->findChild<QLineEdit *>("fw-check-port")->text() == "9090/tcp"
               && page->findChild<QLineEdit *>("fw-check-from")->text() == "192.168.1.20");
    save("refused");
    qputenv("RECFIREWALL_STANDIN_CANCEL", "1");
    press("fw-check");
    says("check, password closed", "Nothing was checked.");
    qunsetenv("RECFIREWALL_STANDIN_CANCEL");
    press("fw-check");
    says("check", "has no opening for it");
    save("check-closed");
    press("fw-check-open");
    expect("firewall: Open... fills in the port", page->findChild<QLineEdit *>("fw-port")->text() == "9090/tcp");
    for (QRadioButton *radio : page->findChildren<QRadioButton *>())
        expect("firewall: nothing is picked beforehand (" + radio->text() + ")", !radio->isChecked());
    silent("form", "Discovery on the network");
    save("form");
    press("fw-preview");
    says("form without from", "`from` is missing");
    says("form without from", "Copy for agent");
    save("form-missing");
    page->findChild<QRadioButton *>("fw-from-private")->setChecked(true);
    type("fw-why", "<b>recweb</b> & friends");
    press("fw-preview");
    says("preview", "would be open");
    says("preview", "<b>recweb</b> & friends");
    save("preview-open");
    qputenv("RECFIREWALL_STANDIN_CANCEL", "1");
    press("Open it");
    says("change, password closed", "Nothing was changed.");
    save("change-cancelled");
    qunsetenv("RECFIREWALL_STANDIN_CANCEL");
    press("Open it");
    idle();
    says("opened", "is now open");
    says("opened", "<b>recweb</b> & friends");
    says("opened", "not looked at yet");
    headed("opened, not looked at", "Firewall");
    save("opened");

    // ---- Close: the way in over SSH.
    press("Close 22/tcp");
    says("close preview", "nobody new can sign in");
    save("preview-close");
    press("Close it");
    idle();
    says("closed", "22/tcp is closed");

    // ---- Much of everything.
    scene("much");
    press("fw-look-status");
    save("much");

    // ---- A file with a mistake, and rules that do not match it.
    scene("error");
    press("fw-look-status");
    says("error", "mistake on line 7");
    says("error", "sudo recfirewall load");
    headed("error", "Firewall");
    save("error");
    press("Close 22/tcp");
    says("a close that cannot be", "has a mistake on line 7");
    expect("firewall: and there is nothing to confirm", !page->button("Close it"));
    save("close-error");
    press("fw-cancel");
    press("fw-open");
    type("fw-port", "8096/tcp");
    page->findChild<QRadioButton *>("fw-from-anywhere")->setChecked(true);
    type("fw-why", "Jellyfin");
    press("fw-preview");
    says("change on a mistaken file", "has a mistake on line 7");
    save("form-error");
    press("fw-copy");
    expect("firewall: Copy for agent copies the error", QApplication::clipboard()->text().contains("mistake"));
    press("fw-cancel");

    scene("missing");
    press("fw-look-status");
    says("no rules", "everything that listens can be reached");
    headed("no rules", "Firewall");
    save("missing");

    scene("broken");
    says("no answer", "Copy for agent");
    headed("no answer", "Firewall");
    save("broken");

    scene("usual");
    window->resize(before);
}
