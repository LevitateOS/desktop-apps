#include "window.h"

#include "browse.h"
#include "closeguard.h"
#include "disk.h"
#include "frame.h"
#include "pages.h"
#include "progpath.h"
#include "refresh.h"
#include "rules.h"
#include "run.h"
#include "words.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QStackedWidget>
#include <QStorageInfo>
#include <algorithm>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

Window::Window(QWidget *parent)
    : QMainWindow(parent)
    , home_(qEnvironmentVariable("DISK_GUI_HOME", QDir::homePath()))
    , recab_(toolPath("DISK_GUI_RECAB", {"/usr/bin/recab", "/usr/local/bin/recab"}))
    , rootHelper_(toolPath("DISK_GUI_ROOT_HELPER", {"/usr/bin/pkexec"}))
    , kept_(qEnvironmentVariable("DISK_GUI_KEPT",
                                 QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/comparison.json"))
    , lsblk_(toolPath("DISK_GUI_LSBLK", {"/usr/bin/lsblk", "/bin/lsblk"}))
    , files_(qEnvironmentVariable("DISK_GUI_FILES"))
    , apparent_(qEnvironmentVariable("DISK_GUI_APPARENT") == QLatin1String("1"))
{
    setWindowTitle(tr("Recdirstat"));
    // What is the person's to clear: their home, and what Recipe keeps for the system.
    roots_ = qEnvironmentVariable("DISK_GUI_ROOTS").split(QLatin1Char(':'), Qt::SkipEmptyParts);
    if (roots_.isEmpty()) {
        roots_ << home_;
        if (QFileInfo(QStringLiteral("/var/lib/recipe")).isReadable())
            roots_ << QStringLiteral("/var/lib/recipe");
    }
    never_ = readNever();

    stack_ = new QStackedWidget;
    disk_ = new DiskPage;
    browse_ = new BrowsePage;
    mess_ = new MessPage;
    // The page of the two roots exists only on a computer that has two roots.
    systems_ = hasTwoRoots(recab_, qEnvironmentVariable("DISK_GUI_CMDLINE", "/proc/cmdline")) ? new SystemsPage : nullptr;
    if (systems_)
        systems_->setPasswordAsked(!rootHelper_.isEmpty());
    before_ = new BeforePage;
    for (QWidget *page : std::initializer_list<QWidget *>{disk_, browse_, mess_, systems_, before_})
        if (page)
            stack_->addWidget(page);

    // The frame is the window: the rail, the pages, the status line.
    // Only the things to look at have entries.
    frame_ = new Frame(Frame::Recdirstat);
    frame_->setContent(stack_);
    frame_->addEntry(QStringLiteral("disk"), tr("The disk"));
    frame_->addEntry(QStringLiteral("browse"), tr("Browse"));
    frame_->addEntry(QStringLiteral("mess"), tr("Mess"));
    if (systems_)
        frame_->addEntry(QStringLiteral("systems"), tr("The two roots"));
    frame_->select(QStringLiteral("disk"));
    frame_->setStatus(tr("Looking at the disk…"));
    setCentralWidget(frame_);

    tick_ = new QTimer(this);
    tick_->setInterval(200);
    connect(tick_, &QTimer::timeout, this, [this] {
        if (!scanner_)
            return;
        scanFiles_ = scanner_->files();
        scanBytes_ = scanner_->bytes();
        mess_->showCount(scanFiles_, scanBytes_);
    });

    connect(frame_, &Frame::chosen, this, [this](const QString &key) {
        if (key == QLatin1String("disk"))
            go(disk_);
        else if (key == QLatin1String("browse"))
            go(browse_);
        else if (key == QLatin1String("mess"))
            go(mess_);
        else
            showSystems();
    });
    connect(mess_, &MessPage::openFolder, this, &Window::openFolder);
    connect(browse_, &BrowsePage::openFolder, this, &Window::openFolder);
    connect(browse_, &BrowsePage::said, this, [this](const QString &words) { frame_->flash(words); });
    if (systems_) {
        connect(systems_, &SystemsPage::stop, this, &Window::stopComparing);
        connect(systems_, &SystemsPage::readAgain, this, &Window::readState);
        connect(systems_, &SystemsPage::openSystem, this, &Window::openSystem);
        connect(systems_, &SystemsPage::compare, this, &Window::askCompare);
    }

    // The list of mess is one list, changed here and shown on three pages.
    connect(browse_, &BrowsePage::addRequested, this, &Window::addToList);
    connect(browse_, &BrowsePage::takeOffRequested, this, &Window::takeOffList);
    connect(browse_, &BrowsePage::neverRequested, this, [this](Node *node) { neverSuggest(node->path()); });
    connect(browse_, &BrowsePage::showMess, this, [this] { frame_->choose(QStringLiteral("mess")); });
    connect(mess_, &MessPage::takeOffRequested, this, &Window::takeOffList);
    connect(mess_, &MessPage::neverRequested, this, [this](Node *node) { neverSuggest(node->path()); });
    connect(mess_, &MessPage::suggestAgain, this, &Window::suggestAgain);
    connect(mess_, &MessPage::showInBrowse, this, [this](Node *node) {
        browse_->goTo(node->parent);
        browse_->pick(node);
        frame_->choose(QStringLiteral("browse"));
    });

    connect(disk_, &DiskPage::lookAgain, this, &Window::lookAgain);
    connect(disk_, &DiskPage::showMess, this, [this] { frame_->choose(QStringLiteral("mess")); });
    connect(disk_, &DiskPage::showBrowse, this, [this] { frame_->choose(QStringLiteral("browse")); });
    connect(disk_, &DiskPage::showSystems, this, [this] { frame_->choose(QStringLiteral("systems")); });

    // F5 reads again what the tab shows. Coming back to the window reads the
    // state of the two roots again, which is quick; the disk is only looked
    // at again when asked, since that takes a while and drops what was ticked.
    refresher_ = new Refresher(this, 20);
    connect(refresher_, &Refresher::asked, this, [this](bool byHand) {
        frame_->refreshRelease(); // the page of "Check for updates", when it shows
        if (byHand)
            refresh();
        else if (!busy() && stack_->currentWidget() != before_)
            readState();
    });
    auto *again = new QToolButton;
    again->setText(tr("Read again"));
    again->setToolTip(tr("On the disk, Browse and Mess: look at the disk again. On the two roots: ask recab again. (F5)"));
    again->setAutoRaise(true);
    connect(again, &QToolButton::clicked, this, &Window::refresh);
    frame_->addStatusWidget(again);
    connect(mess_, &MessPage::rescan, this, &Window::lookAgain);
    // Cancel on a Before page leaves everything as it was and shows the page the person came from.
    connect(before_, &BeforePage::cancelled, this, [this] {
        beforeGo_ = nullptr;
        if (beforeBack_)
            go(beforeBack_);
    });
    connect(before_, &BeforePage::confirmed, this, [this] {
        const auto doIt = std::move(beforeGo_);
        beforeGo_ = nullptr;
        if (doIt)
            doIt();
    });

    if (systems_) {
        recall();
        systems_->reading(tr("Reading the two roots"), tr("Asking recab which root is booted and which is the other."));
    }
    browse_->reading(tr("Looking at the disk"), tr("Reading the folders. Nothing is changed."));
    go(disk_);
    scan();
    readState();
    readLayout();
}

Window::~Window()
{
    // Threads that read the disk must end before the window does.
    if (scanner_) {
        scanner_->requestInterruption();
        scanner_->wait();
    }
}

bool Window::busy() const
{
    return scanner_ != nullptr || run_ != nullptr || reading_ != nullptr || layoutRun_ != nullptr;
}

void Window::refresh()
{
    // The sentences of a Before page are true of what was read when it was
    // shown; reading again under it would make them say what is no longer so.
    if (busy() || stack_->currentWidget() == before_)
        return;
    if (systems_ && stack_->currentWidget() == systems_)
        readState();
    else
        lookAgain();
}

void Window::lookAgain()
{
    if (scanner_ || run_)
        return;
    scan();
    readLayout();
}

// "Open in Files": the desktop's file manager. DISK_GUI_FILES names a stand-in
// for a check, so that no real program is started from a story.
void Window::openFolder(const QString &path)
{
    const QFileInfo info(path);
    const QString folder = info.isDir() ? path : info.absolutePath();
    if (!files_.isEmpty()) {
        if (!QProcess::startDetached(files_, {folder}))
            frame_->flash(tr("%1 could not be opened").arg(folder));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
        frame_->flash(tr("%1 could not be opened").arg(folder));
}

// "Open Recab…": start the Recab app.
void Window::openSystem()
{
    frame_->startApp(Frame::Recab);
}

// Whether this computer has two roots: recab can be run, and the kernel command
// line has the `recab.immutable` option that its A/B boot entries carry. A single
// root (a mutable install) has neither, and has no page for two roots.
bool Window::hasTwoRoots(const QString &recab, const QString &cmdline)
{
    const bool runnable = recab.contains(QLatin1Char('/')) ? QFileInfo(recab).isExecutable()
                                                          : !QStandardPaths::findExecutable(recab).isEmpty();
    if (!runnable)
        return false;
    QFile file(cmdline);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    for (const QByteArray &word : file.readAll().simplified().split(' '))
        if (word == "recab.immutable" || word.startsWith("recab.immutable="))
            return true;
    return false;
}

bool Window::showingDisk() const { return stack_->currentWidget() == disk_; }
bool Window::showingBrowse() const { return stack_->currentWidget() == browse_; }
bool Window::showingMess() const { return stack_->currentWidget() == mess_; }
bool Window::showingSystems() const { return systems_ && stack_->currentWidget() == systems_; }
bool Window::showingBefore() const { return stack_->currentWidget() == before_; }

QString Window::entryOf(QWidget *page) const
{
    if (page == disk_)
        return QStringLiteral("disk");
    if (page == browse_)
        return QStringLiteral("browse");
    if (page == mess_)
        return QStringLiteral("mess");
    if (page == systems_)
        return QStringLiteral("systems");
    if (page == before_)
        return beforeEntry_;
    return QStringLiteral("disk");
}

// Shows a page and marks the entry it belongs to.
void Window::go(QWidget *page)
{
    stack_->setCurrentWidget(page);
    frame_->follow(entryOf(page));
}

QStringList Window::zones() const
{
    QStringList all{home_};
    for (const QString &root : roots_)
        if (!all.contains(root))
            all << root;
    return all;
}

// ---------------------------------------------------------------- The scan, the mess, Browse

void Window::scan()
{
    if (scanner_)
        return;
    scanFiles_ = scanBytes_ = 0;
    const QString home = home_;
    const QStringList never = never_;
    auto workerFound = std::make_shared<QList<Finding>>();
    auto workerNow = std::make_shared<qint64>(0);
    scanner_ = new Scanner(roots_, apparent_, this, [home, never, workerFound, workerNow](Node *tree) {
        *workerNow = QDateTime::currentSecsSinceEpoch();
        *workerFound = findMess(tree, home, *workerNow, never);
    });
    connect(scanner_, &QThread::finished, this, [this, workerFound, workerNow] {
        tick_->stop();
        tree_ = scanner_->tree();
        unreadable_ = int(scanner_->unreadable().size());
        scanner_->deleteLater();
        scanner_ = nullptr;
        const qint64 now = *workerNow ? *workerNow : QDateTime::currentSecsSinceEpoch();
        found_ = std::move(*workerFound);
        mess_->show(tree_, found_, roots_, spaceAt(home_), home_, never_, now);
        browse_->show(tree_, found_, home_, now);
        frame_->setBadge(QStringLiteral("mess"), int(found_.size()));
        frame_->setStatus(tr("Looked at the disk at %1")
                              .arg(QLocale().toString(QTime::currentTime(), QLocale::ShortFormat)));
        drawDisk();
    });
    mess_->showScanning(roots_);
    browse_->reading(tr("Looking at the disk"), tr("Reading %1. Nothing is changed.").arg(roots_.join(tr(", "))));
    frame_->setStatus(tr("Looking at the disk…"));
    tick_->start();
    // The scan calls itself once for each folder inside another; musl's own
    // thread stack is too small for a deep tree.
    scanner_->setStackSize(8 * 1024 * 1024);
    scanner_->start();
    drawDisk();
}

void Window::scanned()
{
    // Handled inline in Window::scan() with off-UI worker results.
}

QString Window::pickBiggestUnnamed()
{
    // Among the folders directly inside each root: the biggest that holds no finding.
    Node *best = nullptr;
    if (!tree_)
        return {};
    for (const auto &root : tree_->children)
        for (const auto &child : root->children) {
            if (!child->dir || child->kind >= 0)
                continue;
            bool holds = false;
            for (const Finding &finding : found_)
                for (Node *up = finding.node; up && !holds; up = up->parent)
                    holds = up == child.get();
            if (!holds && (!best || child->bytes > best->bytes))
                best = child.get();
        }
    if (!best)
        return {};
    addToList(best);
    return best->path();
}

void Window::listChanged()
{
    std::sort(found_.begin(), found_.end(), [](const Finding &a, const Finding &b) { return a.bytes > b.bytes; });
    frame_->setBadge(QStringLiteral("mess"), int(found_.size()));
    mess_->setFound(found_, never_);
    browse_->setFound(found_);
    drawDisk();
}

void Window::addToList(Node *node)
{
    if (!node || findingAround(found_, node))
        return;
    found_ << pickedByHand(node, home_, found_);
    listChanged();
}

void Window::takeOffList(Node *node)
{
    for (int index = 0; index < found_.size(); ++index)
        if (found_[index].node == node) {
            const bool picked = found_[index].kind == kindPicked;
            const QList<Finding> inside = found_.takeAt(index).inside;
            node->kind = -1;
            // What the rules had found inside a picked place is on the list again.
            for (const Finding &finding : inside) {
                bool never = false;
                for (const QString &place : never_)
                    never = never || finding.path == place || finding.path.startsWith(place + QLatin1Char('/'));
                if (never)
                    finding.node->kind = -1;
                else
                    found_ << finding;
            }
            listChanged();
            frame_->flash(picked ? tr("Taken off the list.")
                                 : tr("Taken off the list. It is found again when you look again, unless you say never to suggest it."));
            return;
        }
}

void Window::saveNever()
{
    QString keptAs;
    if (!writeNever(never_, &keptAs))
        frame_->flash(tr("The list of places never to suggest could not be saved in %1").arg(neverFile()));
    else if (!keptAs.isEmpty())
        frame_->flash(tr("The old list of places never to suggest could not be read. It is kept as %1").arg(keptAs));
}

void Window::neverSuggest(const QString &path)
{
    if (path.isEmpty())
        return;
    if (!never_.contains(path))
        never_ << path;
    saveNever();
    // What is at or inside that place leaves the list now; the rules keep it away at every later look.
    for (int index = found_.size() - 1; index >= 0; --index)
        if (found_[index].path == path || found_[index].path.startsWith(path + QLatin1Char('/'))) {
            found_[index].node->kind = -1;
            found_.removeAt(index);
        }
    listChanged();
}

void Window::suggestAgain(const QString &path)
{
    never_.removeAll(path);
    saveNever();
    // Whether it is mess is for the rules to say again.
    lookAgain();
}

// ---------------------------------------------------------------- The disk

DiskInfo Window::diskInfo() const
{
    DiskInfo info;
    info.home = spaceAt(home_);
    const QStorageInfo storage(home_);
    info.homeDevice = QString::fromLocal8Bit(storage.device());
    info.homeMount = storage.rootPath();
    info.scanning = scanner_ != nullptr;
    info.scanFiles = scanFiles_;
    info.scanBytes = scanBytes_;
    info.scannedBytes = tree_ ? tree_->bytes : 0;
    info.unreadable = unreadable_;
    info.apparent = apparent_;
    info.found = found_;
    if (tree_ && !scanner_)
        info.slices = composition(tree_.get(), found_, home_);
    info.layoutRead = layoutRead_;
    info.layout = layout_;
    if (systems_ && state_.known) {
        info.bootedRoot = state_.booted;
        info.otherRoot = state_.other;
        // The partitions: what the last comparison read, else where the roots are mounted.
        info.runningDevice = QString::fromLocal8Bit(QStorageInfo(QStringLiteral("/")).device());
        if (!state_.otherMount.isEmpty())
            info.otherDevice = QString::fromLocal8Bit(QStorageInfo(state_.otherMount).device());
    }
    // The partitions are those of then as long as the same root is booted.
    if (compared_ && state_.known && comparedKey_.section(QLatin1Char('/'), 0, 1) == state_.key.section(QLatin1Char('/'), 0, 1)) {
        info.runningDevice = comparison_.running.device;
        info.otherDevice = comparison_.other.device;
    }
    if (compared_) {
        info.compared = true;
        info.otherFilesBytes = comparison_.other.bytes;
        info.otherDeviceCompared = comparison_.other.device;
        info.comparedWhen = comparedWhen_;
    }
    return info;
}

void Window::drawDisk()
{
    disk_->show(diskInfo());
}

void Window::readLayout()
{
    if (layoutRun_)
        return;
    layoutRun_ = new Run(lsblk_,
                         {"--json", "--bytes", "-o", "NAME,PATH,TYPE,SIZE,FSTYPE,LABEL,PARTLABEL,PARTTYPE,MOUNTPOINTS"}, this);
    layoutRun_->setTimeLimit(60, tr("`%1` gave no answer in 60 seconds. Try again, or run the same command in a terminal to see "
                                    "where it waits.")
                                     .arg(lsblk_));
    connect(layoutRun_, &Run::finished, this, [this](bool ok) {
        Run *run = layoutRun_;
        layoutRun_ = nullptr;
        run->deleteLater();
        const QStorageInfo storage(home_);
        if (ok) {
            layout_ = layoutFromLsblk(QJsonDocument::fromJson(run->answer()).object(), QString::fromLocal8Bit(storage.device()),
                                      storage.rootPath());
        } else {
            layout_ = DiskLayout();
            layout_.problem = tr("`%1` could not be run: %2").arg(lsblk_, run->problem());
        }
        layoutRead_ = true;
        drawDisk();
    });
    layoutRun_->start();
}

// ---------------------------------------------------------------- The two roots

void Window::showSystems()
{
    if (systems_)
        go(systems_);
}

void Window::readState()
{
    if (!systems_ || reading_ || run_)
        return;
    reading_ = new Run(recab_, {"status", "--json"}, this);
    reading_->setTimeLimit(60, tr("`%1 status --json` gave no answer in 60 seconds. It may be waiting for a slow disk. "
                                  "Try again, or run the same command in a terminal to see where it waits.")
                                   .arg(recab_));
    connect(reading_, &Run::finished, this, [this](bool ok) {
        Run *run = reading_;
        reading_ = nullptr;
        run->deleteLater();
        if (ok) {
            state_ = SystemsState::fromJson(QJsonDocument::fromJson(run->answer()).object());
        } else {
            state_ = SystemsState();
            state_.problem = tr("`%1 status --json` failed: %2").arg(recab_, run->problem());
        }
        stateRead_ = true;
        refresher_->fresh();
        drawDisk(); // which partitions are the two roots comes from here
        // A page that is being worked on is left alone.
        if (job_ == Job::None)
            drawSystems();
        else
            startComparing();
    });
    reading_->start();
}

// The comparison is out of date when another root is booted than then, the
// other root was written to since, or recab could not be read.
bool Window::stale() const
{
    return compared_ && (!state_.known || (!comparedKey_.isEmpty() && state_.key != comparedKey_));
}

// The systems page as things stand: the kept comparison when there is one,
// else what recab says is there; with why the last one failed, if it did.
void Window::drawSystems()
{
    if (compared_)
        systems_->show(comparison_, comparedWhen_, stale(), why_);
    else
        systems_->showState(state_, why_);
}

void Window::openBefore(const QString &entry, QWidget *back, const BeforePage::Content &content, std::function<void()> go)
{
    beforeEntry_ = entry;
    beforeBack_ = back;
    beforeGo_ = std::move(go);
    before_->show(content);
    this->go(before_);
}

// What comparing does, said before it starts. The sentences follow how this
// window will really run it: whether it asks for the password depends on the
// helper it was started with.
void Window::askCompare()
{
    if (run_ || reading_)
        return;
    const QStringList arguments{"compare", "--json", "--machine-events", "--stop-on-stdin-close"};
    const QStringList command = rootHelper_.isEmpty() ? QStringList{recab_} + arguments : QStringList{rootHelper_, recab_} + arguments;
    BeforePage::Content content;
    content.title = state_.known ? tr("Compare root %1 with root %2?").arg(state_.booted, state_.other) : tr("Compare the two roots?");
    content.happensTitle = tr("What happens");
    content.happens << tr("Both roots are read: the booted root and the other one.");
    content.happens << tr("Neither root is changed. Only what was found is kept, so this window can show it again next time.");
    content.happens << tr("It can take a few minutes. You can stop it while it reads.");
    content.happens << (rootHelper_.isEmpty()
                            ? tr("It runs as you, so no password is asked.")
                            : tr("The other root can only be read by the administrator, so you are asked for the administrator password."));
    content.tableTitle = tr("The command that runs");
    content.table = {{tr("Command"), command.join(QLatin1Char(' '))}};
    content.go = tr("Compare");
    openBefore(QStringLiteral("systems"), systems_, content, [this] { compare(); });
}

void Window::compare()
{
    if (run_ || reading_)
        return;
    job_ = Job::Comparing;
    why_.clear();
    // It stays on the tab: the two sides fill as they are read.
    systems_->showComparing(state_);
    go(systems_);
    // First what recab records of the roots now, so the comparison is kept under that and not under
    // an older read. When it is read, the comparison starts.
    readState();
}

void Window::startComparing()
{
    // recab reads both systems; the other one can only be read as root. The
    // flag keeps the run stoppable through the helper: closing standard input
    // stops recab at its next safe point.
    const QStringList arguments{"compare", "--json", "--machine-events", "--stop-on-stdin-close"};
    run_ = rootHelper_.isEmpty() ? new Run(recab_, arguments, this)
                                 : new Run(rootHelper_, QStringList{recab_} + arguments, this);
    run_->setStopByInput(true);
    connect(run_, &Run::event, systems_, &SystemsPage::progress);
    connect(run_, &Run::finished, this, &Window::compared);
    run_->start();
}

void Window::stopComparing()
{
    if (job_ != Job::Comparing)
        return;
    if (run_) {
        run_->stop();
        return;
    }
    // Still reading recab's status: the comparison does not start, and the page is drawn when that is read.
    job_ = Job::None;
    frame_->flash(tr("Comparison stopped. Nothing was changed."));
}

void Window::compared(bool ok)
{
    Run *run = run_;
    run_ = nullptr;
    job_ = Job::None;
    run->deleteLater();
    if (closeAfterStop_) {
        closing_ = true;
        close();
        return;
    }
    if (run->stopped()) {
        // Asked to stop, and it did before anything was written: the kept
        // comparison, if any, still stands.
        drawSystems();
        drawDisk();
        frame_->flash(tr("Comparison stopped. Nothing was changed."));
        return;
    }
    QString why;
    if (!ok) {
        why = run->problem().isEmpty() ? tr("recab stopped without saying why.") : run->problem();
    } else {
        const QJsonObject answer = QJsonDocument::fromJson(run->answer()).object();
        if (answer.isEmpty())
            why = tr("recab finished without an answer this window can read.");
        const Comparison comparison = why.isEmpty() ? Comparison::fromJson(answer, &why) : Comparison();
        if (why.isEmpty()) {
            comparison_ = comparison;
            compared_ = true;
            comparedWhen_ = QDateTime::currentDateTime();
            comparedKey_ = state_.known ? state_.key : QString();
            comparedAnswer_ = answer;
            keep();
        }
    }
    why_ = why;
    drawSystems();
    drawDisk();
}

// The last comparison is kept, so the window opens with it next time.
void Window::keep()
{
    QDir().mkpath(QFileInfo(kept_).absolutePath());
    QFile file(kept_);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    file.write(QJsonDocument(QJsonObject{{"when", comparedWhen_.toSecsSinceEpoch()},
                                         {"state", comparedKey_},
                                         {"answer", comparedAnswer_}})
                   .toJson(QJsonDocument::Compact));
}

void Window::recall()
{
    QFile file(kept_);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject kept = QJsonDocument::fromJson(file.readAll()).object();
    QString error;
    const Comparison comparison = Comparison::fromJson(kept["answer"].toObject(), &error);
    if (!error.isEmpty())
        return;
    comparison_ = comparison;
    compared_ = true;
    comparedAnswer_ = kept["answer"].toObject();
    comparedWhen_ = QDateTime::fromSecsSinceEpoch(kept["when"].toInteger());
    comparedKey_ = kept["state"].toString();
}

// ---------------------------------------------------------------- Closing the window

void Window::closeEvent(QCloseEvent *event)
{
    // Only the comparison changes anything's state here (a read in progress
    // ends with the window). The scan is read-only and ends on its own.
    if (closing_ || job_ != Job::Comparing || !run_) {
        QMainWindow::closeEvent(event);
        return;
    }
    // Closing would end the comparison without a word: ask first, with what is true.
    event->ignore();
    askClose();
}

void Window::askClose()
{
    if (closeBox_) {
        closeBox_->raise();
        return;
    }
    if (!run_)
        return;
    Run *run = run_;
    auto *box = closeWhileRunningBox(this, tr("Comparing the two roots is still running."),
                                     tr("If you stop it, it ends after the current step. Neither root is changed."),
                                     QString(), run->stoppable(), run->stopPart(), run->stopSeconds());
    closeBox_ = box;
    connect(closeBoxAcceptButton(box), &QAbstractButton::clicked, this, [this] { stopAndClose(); });
    box->open();
}

// The person said to stop it (or to close when it is done): the window closes
// when the comparison has ended. No forced close: a privileged compare ends
// at its next safe point.
void Window::stopAndClose()
{
    if (!run_) {
        closing_ = true;
        close();
        return;
    }
    closeAfterStop_ = true;
    run_->stop();
}
