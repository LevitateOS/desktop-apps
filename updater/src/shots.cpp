#include "shots.h"

#include "firewall.h"
#include "firewallstory.h"
#include "frame.h"
#include "look.h"
#include "window.h"

#include <QDir>
#include <QTextStream>

int takeShots(Window &window, const QString &folder, const QString &look)
{
    QDir().mkpath(folder);
    QTextStream out(stdout);
    bool ok = true;
    auto expect = [&](const QString &what, bool holds) {
        if (!holds) {
            out << "not as expected: " << what << "\n";
            out.flush();
            ok = false;
        }
    };
    window.show();
    guardRefuses(expect, folder, QStringLiteral("RECFIREWALL_BIN"));
    waitFor([&] { return window.read(); }, 20);
    expect("the rail has Updates and Firewall, and nothing else (" + window.frame()->entryTitles().join(", ") + ")",
           window.frame()->entryTitles() == QStringList({QStringLiteral("Updates"), QStringLiteral("Firewall")}));
    expect(QStringLiteral("it starts on Updates"), window.frame()->selected() == QLatin1String("updates"));
    expect(QStringLiteral("there is a Firewall page"), window.firewallPage());
    if (!window.firewallPage())
        return 1;
    firewallStory(&window, window.frame(), window.firewallPage(), expect, folder, look);
    window.frame()->choose(QStringLiteral("updates"));
    settle(300);
    ok &= window.grab().save(QDir(folder).filePath(look + QStringLiteral("-updates.png")));

    // Not installed: the window without a rail, as before the Firewall page.
    window.hide();
    const QByteArray standIn = qgetenv("RECFIREWALL_BIN");
    qputenv("RECFIREWALL_BIN", QDir(folder).filePath(QStringLiteral("no-recfirewall")).toLocal8Bit());
    Window without;
    without.resize(760, 640);
    without.show();
    waitFor([&] { return without.read(); }, 20);
    settle(300);
    expect(QStringLiteral("not installed: no rail and no Firewall page"), !without.frame() && !without.firewallPage());
    ok &= without.grab().save(QDir(folder).filePath(look + QStringLiteral("-no-firewall.png")));
    qputenv("RECFIREWALL_BIN", standIn);

    out << (ok ? "all as expected" : "something was not as expected") << "\n";
    return ok ? 0 : 1;
}
