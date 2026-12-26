// The one window: the installed release, "Check for updates", the install, and
// the firewall page where recfirewall is installed.
#pragma once

#include "before.h"
#include "client.h"
#include "install.h"
#include "release.h"

#include <QMainWindow>

#include <QPointer>

#include <functional>

class FirewallPage;
class Frame;
class MainPage;
class QMessageBox;
class QCloseEvent;
class QStackedWidget;
class Refresher;

class Window : public QMainWindow {
    Q_OBJECT
public:
    explicit Window(QWidget *parent = nullptr);

    // Installs the release found, or finishes an interrupted one; each asks first
    // (the Before page) unless `askFirst` is false.
    void install(bool askFirst = true);
    void finishInterrupted(bool askFirst = true);
    void restart(bool askFirst = true);
    // Reads the files again, as F5 does.
    void refresh();

    // For the checks.
    // Null, as the page: without the Firewall entry there is no rail.
    Frame *frame() const { return frame_; }
    // Null when recfirewall is not on this computer.
    FirewallPage *firewallPage() const { return firewall_; }
    bool read() const { return read_; }

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void applyNow(const QString &version, bool resuming);
    void ask(const BeforePage::Content &content, std::function<void()> go);
    void showMain();
    void say(const QString &words); // in the status line
    BeforePage::Content installContent(const QString &title, const QString &go, const QString &first) const;

    UpdaterClient client_;
    ReleaseCheck *updates_;
    Refresher *refresher_;
    Frame *frame_ = nullptr;
    FirewallPage *firewall_ = nullptr;
    QStackedWidget *pages_ = nullptr; // the two entries of the rail
    QStackedWidget *stack_; // the pages of "Updates"
    MainPage *main_;
    InstallPage *install_;
    BeforePage *before_;
    std::function<void()> go_;
    bool read_ = false, installing_ = false;
    QString restartFor_;      // installed in this session, waits for a restart
    bool installedBefore_ = false;
    QPointer<QMessageBox> closeBox_;
    bool closing_ = false, closeAfterStop_ = false;
};
