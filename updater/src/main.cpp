#include "look.h"
#include "windowsize.h"
#ifndef LEVITATE_NO_STORIES
#include "shots.h"
#endif
#include "window.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("updater-gui");
    QApplication::setApplicationDisplayName(QObject::tr("Updater"));
    QApplication::setApplicationVersion("0.2.1");
    QApplication::setDesktopFileName("org.levitateos.updater");
    QApplication::setWindowIcon(QIcon::fromTheme("org.levitateos.updater", QIcon::fromTheme("system-software-update")));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QObject::tr("Check for a newer release of this system and install it.\n\n"
                    "These apps are MIT OR Apache-2.0 and use Qt under the LGPL-3.0; "
                    "see /usr/share/licenses/desktop-apps."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption look("look", "From a checkout: a stand-in look, levitate or acorn.", "name");
#ifndef LEVITATE_NO_STORIES
    const QCommandLineOption shots("shots", "From a checkout: walk the Firewall page against the stand-in "
                                            "(../kit/fixtures/recfirewall), save a picture at each point into this folder, then quit.",
                                   "folder");
    parser.addOptions({look, shots});
#else
    parser.addOption(look);
#endif
    parser.process(app);
#ifndef LEVITATE_NO_STORIES
    const bool pictures = parser.isSet(shots);
#else
    const bool pictures = false;
#endif
    if (parser.isSet(look))
        applyLook(parser.value(look));
#ifndef LEVITATE_NO_STORIES
    // A picture run must not reach the person's real system: it needs every stand-in named.
    if (pictures) {
        const int refused = guardPictureMode("updater-gui", {"RECFIREWALL_BIN", "RECFIREWALL_STANDIN_STATE", "UPDATER_GUI_REBOOT",
                                                             "RECUPDATE_BIN", "RECUPDATE_RELEASE_FILE", "RECUPDATE_STATE_DIR"},
                                             {"UPDATER_GUI_ROOT_HELPER"});
        if (refused)
            return refused;
    }
#endif

    Window window;
    rememberWindowSize(&window, "updater", window.frame() ? QSize(960, 700) : QSize(760, 640), !pictures);
#ifndef LEVITATE_NO_STORIES
    if (pictures)
        return takeShots(window, parser.value(shots), parser.isSet(look) ? parser.value(look) : QStringLiteral("levitate"));
#endif
    window.show();
    return QApplication::exec();
}
