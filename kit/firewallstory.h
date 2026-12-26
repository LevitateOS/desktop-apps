// The checks and pictures of the Firewall page, the same in the two apps that
// show it. Only the picture modes use it. The stand-in is
// fixtures/recfirewall (RECFIREWALL_BIN); its scenario is chosen here through
// the environment.
#pragma once

#include <QString>

#include <functional>

class FirewallPage;
class Frame;
class QWidget;

void firewallStory(QWidget *window, Frame *frame, FirewallPage *page,
                   const std::function<void(const QString &, bool)> &expect, const QString &folder, const QString &look);
