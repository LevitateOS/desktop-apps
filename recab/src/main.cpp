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
    QApplication::setApplicationName("recab-gui");
    QApplication::setApplicationDisplayName(QObject::tr("Recab"));
    QApplication::setApplicationVersion("0.4.0");
    QApplication::setDesktopFileName("org.levitateos.recab");
    QApplication::setWindowIcon(QIcon::fromTheme("org.levitateos.recab", QIcon::fromTheme("system-software-update")));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QObject::tr("A and B: the one you are using is locked, the other is open.\n\n"
                    "These apps are MIT OR Apache-2.0 and use Qt under the LGPL-3.0; "
                    "see /usr/share/licenses/desktop-apps."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption look("look", "From a checkout: a stand-in look, levitate or acorn.", "name");
#ifndef LEVITATE_NO_STORIES
    const QCommandLineOption shots("shots", "From a checkout: walk every state and action against the stand-in "
                                            "(fixtures/recab), save a picture at each point into this folder, then quit.",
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
    if (parser.isSet(shots)) {
        const int refused = guardPictureMode("recab-gui", {"RECAB_GUI_RECAB", "RECAB_GUI_REBOOT", "RECAB_GUI_LOGIN_REBOOT", "RECAB_STANDIN_STATE", "RECAB_STANDIN_REBOOT_MARK",
                                                            "RECUPDATE_BIN", "RECUPDATE_RELEASE_FILE", "RECUPDATE_STATE_DIR",
                                                            "RECFIREWALL_BIN", "RECFIREWALL_STANDIN_STATE"}, {"RECAB_GUI_ROOT_HELPER"});
        if (refused)
            return refused;
    }

#endif

    Window window;
    // Opens at the size it had; the picture modes always use the first size.
    rememberWindowSize(&window, "recab", {1100, 700}, !pictures);
#ifndef LEVITATE_NO_STORIES
    if (parser.isSet(shots))
        return takeShots(window, parser.value(shots), parser.isSet(look) ? parser.value(look) : QStringLiteral("levitate"));
#endif
    window.show();
    return QApplication::exec();
}
