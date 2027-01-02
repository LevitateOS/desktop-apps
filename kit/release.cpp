#include "release.h"

#include "blood/blocks.h"
#include "progpath.h"
#include "run.h"
#include "words.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMetaObject>
#include <QProgressBar>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>


namespace {

QString osName(const QString &os)
{
    if (os == QLatin1String("levitateos"))
        return QStringLiteral("LevitateOS");
    if (os == QLatin1String("acornos"))
        return QStringLiteral("AcornOS");
    return os;
}

// The day as the person's own locale writes it; what is not a date is said as it came.
QString dayWords(const QString &iso)
{
    const QDate day = QDate::fromString(iso.left(10), Qt::ISODate);
    return day.isValid() ? QLocale().toString(day, QLocale::LongFormat) : iso;
}

QString whenWords(const QDateTime &at)
{
    return QLocale().toString(at.toLocalTime(), QLocale::ShortFormat);
}

// Where the person reads what a stale or refused channel means, on this OS's part of the
// site (recupdate's channel_help_url).
QString channelHelp(const QString &os)
{
    const QString site = os == QLatin1String("emberos") ? QStringLiteral("/ember")
                         : os == QLatin1String("acornos") ? QStringLiteral("/acorn")
                                                          : QString();
    return QStringLiteral("https://levitateos.org%1/security/channel").arg(site);
}

// Plain text as rich text, with the channel help address made a link.
QString linkedText(const QString &plain, const QString &os)
{
    QString html = plain.toHtmlEscaped();
    const QString url = channelHelp(os);
    html.replace(url, QStringLiteral("<a href=\"%1\">%1</a>").arg(url));
    return html;
}

} // namespace

QString ReleaseState::installedWords() const
{
    const QString name = osName(os);
    if (installedVersion.isEmpty())
        return QObject::tr("an unknown release");
    return name.isEmpty() ? QObject::tr("release %1").arg(installedVersion)
                          : QObject::tr("%1 %2").arg(name, installedVersion);
}

QString ReleaseState::unfinishedWords() const
{
    const int shown = unfinished.size() > 6 ? 5 : int(unfinished.size());
    const QString names = unfinished.mid(0, shown).join(QStringLiteral(", "));
    const int more = int(unfinished.size()) - shown;
    return more > 0 ? QObject::tr("These programs still have to be updated: %1 and %2 more.").arg(names).arg(more)
                    : QObject::tr("These programs still have to be updated: %1.").arg(names);
}

// ---------------------------------------------------------------- Check

ReleaseCheck::ReleaseCheck(QObject *parent)
    : QObject(parent)
{
    // recupdate replaces its files here when an update begins and when it ends.
    if (QFileInfo(stateDir()).isDir())
        watcher_.addPath(stateDir());
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, &ReleaseCheck::readFile);
}

QString ReleaseCheck::program()
{
    return toolPath("RECUPDATE_BIN", {"/usr/bin/recupdate", "/usr/local/bin/recupdate"});
}

QString ReleaseCheck::stateDir()
{
    return qEnvironmentVariable("RECUPDATE_STATE_DIR", "/var/lib/recupdate");
}

QString ReleaseCheck::releaseFilePath()
{
    return qEnvironmentVariable("RECUPDATE_RELEASE_FILE", "/usr/lib/levitate/release.json");
}

ReleaseState ReleaseCheck::parse(const QByteArray &json, QString *error)
{
    ReleaseState s;
    error->clear();
    QJsonParseError bad;
    const QJsonDocument document = QJsonDocument::fromJson(json, &bad);
    if (!document.isObject()) {
        *error = QObject::tr("recupdate did not answer in a form this app understands.");
        return s;
    }
    const QJsonObject o = document.object();
    if (o["schema"].toInt(1) > 1) {
        *error = QObject::tr("recupdate answers in a newer form than this app understands (schema %1).").arg(o["schema"].toInt());
        return s;
    }
    s.os = o["os"].toString();
    const QJsonObject installed = o["installed"].toObject();
    s.installedVersion = installed["version"].toString();
    s.installedSerial = qint64(installed["serial"].toDouble());
    s.checkedAt = QDateTime::fromString(o["checked_at"].toString(), Qt::ISODate);
    s.automatic = o["automatic"].toBool(true);
    s.supportEnd = o["support_end"].toString();
    s.supportState = o["support_state"].toString();
    s.interruptedVersion = o["interrupted"].toObject()["version"].toString();
    s.fallbackKernel = o["fallback_kernel"].toString();
    const QJsonObject staged = o["staged_in_other"].toObject();
    s.stagedSlot = staged["slot"].toString();
    s.stagedSerial = qint64(staged["serial"].toDouble());
    s.attemptedAt = QDateTime::fromString(o["attempted_at"].toString(), Qt::ISODate);

    static const QStringList computers{"settled", "installing", "cut_off_files", "cut_off_boot", "partly_installed", "fallback_kernel", "restart_due"};
    s.computerWord = o["computer_state"].toString();
    const int computer = int(computers.indexOf(s.computerWord));
    s.computer = computer < 0 ? ReleaseState::UnknownComputer : ReleaseState::Computer(computer);

    s.channelWord = o["channel_state"].toString();
    s.kind = s.channelWord == QLatin1String("refused")         ? ReleaseState::Refused
           : s.channelWord == QLatin1String("not_reached")     ? ReleaseState::NotReached
           : s.channelWord == QLatin1String("not_checked")     ? ReleaseState::NotChecked
           : s.channelWord == QLatin1String("newer")           ? ReleaseState::Available
           : s.channelWord == QLatin1String("nothing_newer")   ? ReleaseState::UpToDate
                                                               : ReleaseState::UnknownChannel;
    const QJsonObject channel = o["channel"].toObject();
    s.error = channel["error"].toString();
    s.staleMessage = channel["stale"].toObject()["message"].toString();
    const QJsonObject a = o["available"].toObject();
    s.version = a["version"].toString();
    s.serial = qint64(a["serial"].toDouble());
    s.date = a["date"].toString();
    s.notes = a["notes"].toString();
    s.downloadBytes = qint64(a["download_bytes"].toDouble());
    for (const QJsonValue &name : a["unfinished"].toArray())
        s.unfinished << name.toString();
    return s;
}

void ReleaseCheck::check()
{
    if (run_)
        return;
    // A check says nothing about this computer until it answers: what is known stays.
    ReleaseState checking;
    checking.kind = ReleaseState::Checking;
    checking.computer = state_.computer;
    checking.computerWord = state_.computerWord;
    checking.interruptedVersion = state_.interruptedVersion;
    checking.installedVersion = state_.installedVersion;
    checking.unfinished = state_.unfinished;
    state_ = checking;
    run_ = new Run(program(), {"check", "--json"}, this);
    run_->setTimeLimit(120);
    connect(run_, &Run::finished, this, [this](bool ok) {
        Run *run = run_;
        run_ = nullptr;
        run->deleteLater();
        // It prints its report also when the channel was refused or not reached, and then
        // ends with the error.
        QString problem;
        ReleaseState next = parse(run->answer(), &problem);
        if (!problem.isEmpty()) {
            if (!ok) {
                const QString said = run->problem();
                problem = tr("`%1 check --json` failed: %2")
                              .arg(program(), said.isEmpty() ? tr("it stopped without saying why.") : said);
            }
            next = ReleaseState();
            next.kind = ReleaseState::Failed;
            next.error = problem;
            // A failed command says nothing about the switch or this computer; keep what was known.
            next.automatic = cached_.automatic;
            next.computer = state_.computer;
            next.computerWord = state_.computerWord;
            next.interruptedVersion = state_.interruptedVersion;
            next.installedVersion = state_.installedVersion;
            next.unfinished = state_.unfinished;
        }
        state_ = next;
        askedAt_ = QDateTime::currentDateTimeUtc();
        emit changed();
        if (readAgain_)
            readFile();
    });
    emit changed();
    run_->start();
}

void ReleaseCheck::readFile()
{
    // While a command runs, what it answers may be from before: ask once more after it.
    if (run_ || reading_) {
        readAgain_ = true;
        return;
    }
    readAgain_ = false;
    reading_ = new Run(program(), {"check", "--offline", "--json"}, this);
    reading_->setTimeLimit(60);
    connect(reading_, &Run::finished, this, [this](bool ok) {
        Run *run = reading_;
        reading_ = nullptr;
        run->deleteLater();
        if (run_ || readAgain_) {
            readFile();
            return;
        }
        useOffline(ok, run->answer(), run->problem());
    });
    reading_->start();
}

// The installed release (the manifest the system was built from), and what recupdate
// says without the network. What the person has just asked of the channel stays.
void ReleaseCheck::useOffline(bool ok, const QByteArray &answer, const QString &problem)
{
    QFile file(releaseFilePath());
    const QJsonObject manifest = QJsonDocument::fromJson(file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray()).object();
    bool different = false;
    if (!manifest["version"].toString().isEmpty()) {
        ReleaseState now;
        now.os = manifest["os"].toString();
        now.installedVersion = manifest["version"].toString();
        now.installedSerial = qint64(manifest["serial"].toDouble());
        now.date = manifest["date"].toString();
        different = now.os != installed_.os || now.installedVersion != installed_.installedVersion
                  || now.installedSerial != installed_.installedSerial;
        installed_ = now;
    }
    QString unread;
    ReleaseState read = parse(answer, &unread);
    if (!ok || !unread.isEmpty()) {
        ReleaseState failed;
        failed.kind = ReleaseState::Failed;
        failed.computer = ReleaseState::UnknownComputer;
        failed.error = tr("`%1 check --offline --json` failed: %2")
                           .arg(program(), ok ? unread : problem.isEmpty() ? tr("it stopped without saying why.") : problem);
        state_ = failed;
        different = true;
    } else {
        read.fromFile = true;
        cached_ = read;
        const bool asked = askedAt_.isValid() && state_.kind != ReleaseState::Failed
                        && state_.installedSerial == read.installedSerial && !(read.checkedAt > askedAt_)
                        && !(read.attemptedAt > askedAt_);
        if (asked) {
            // The computer is as recupdate says now; the channel as the person was last told.
            ReleaseState now = state_;
            now.computer = read.computer;
            now.computerWord = read.computerWord;
            now.interruptedVersion = read.interruptedVersion;
            now.unfinished = read.unfinished;
            if (!read.unfinished.isEmpty()) {
                now.version = read.version;
                now.serial = read.serial;
            }
            state_ = now;
        } else {
            state_ = read;
        }
        different = true;
    }
    if (different)
        emit changed();
    emit fileRead();
}

QString ReleaseCheck::forAgent() const
{
    return tr("%1 check --json\n\ncomputer_state: %2\nchannel_state: %3\n%4")
        .arg(program(), state_.computerWord, state_.channelWord, state_.error);
}

// ---------------------------------------------------------------- Card

ReleaseInstaller releaseInstaller()
{
    const QString forced = qEnvironmentVariable("LEVITATE_AB");
    if (forced == QLatin1String("1"))
        return ReleaseInstaller::Recab;
    if (forced == QLatin1String("0"))
        return ReleaseInstaller::Updater;
    const bool ab = QFileInfo::exists(QStringLiteral("/usr/lib/recab/immutable"))
        || QFileInfo::exists(QStringLiteral("/var/lib/recab/installation.json"));
    return ab ? ReleaseInstaller::Recab : ReleaseInstaller::Updater;
}

ReleaseCard::ReleaseCard(ReleaseCheck *check, QWidget *parent)
    : Card(Card::Plain, parent)
    , model_(check)
{
    connect(model_, &ReleaseCheck::changed, this, &ReleaseCard::draw);
    draw();
}

void ReleaseCard::setAction(const QString &words)
{
    actionWords_ = words;
    draw();
}

void ReleaseCard::setNote(const QString &words)
{
    note_ = words;
    draw();
}

void ReleaseCard::setInstalledNotRunning(const QString &version, const QString &note)
{
    doneVersion_ = version;
    doneNote_ = note;
    draw();
}

void ReleaseCard::setBusy(bool busy)
{
    busy_ = busy;
    draw();
}

void ReleaseCard::draw()
{
    if (body_) {
        body_->hide();
        column()->removeWidget(body_);
        body_->deleteLater();
    }
    check_ = action_ = nullptr;
    body_ = new QWidget(this);
    column()->addWidget(body_);
    auto *inside = new QVBoxLayout(body_);
    inside->setContentsMargins(0, 0, 0, 0);
    inside->setSpacing(8);

    const ReleaseState &s = model_->state();
    const bool installedHere = s.newerFound() && !s.toFinish()
        && ((!doneVersion_.isEmpty() && s.version == doneVersion_)
            || (s.stagedSerial > 0 && s.stagedSerial >= s.serial));
    const QString installed = s.installedVersion.isEmpty() ? model_->installed().installedWords() : s.installedWords();
    const auto say = [this, inside](const QString &title, const QString &words) {
        inside->addWidget(strong(title));
        if (!words.isEmpty())
            inside->addWidget(text(words, true));
    };

    // This computer first.
    switch (s.computer) {
    case ReleaseState::Settled:
        break;
    case ReleaseState::Installing:
        say(tr("Installing an update"), tr("The update is being installed. Leave the computer on."));
        break;
    case ReleaseState::CutOffFiles:
        say(tr("An update did not finish"), tr("Some files of this system are new and some are old. Finish the update."));
        break;
    case ReleaseState::CutOffBoot:
        say(tr("An update did not finish"),
            tr("The new files are installed, but the computer still starts with the kernel from before. Finish the update."));
        break;
    case ReleaseState::PartlyInstalled: {
        const QString version = s.version.isEmpty() ? s.installedVersion : s.version;
        say(tr("Release %1 is partly installed").arg(version),
            tr("The system itself is updated; some programs still have to be. Finish the update.")
                + (s.unfinished.isEmpty() ? QString() : QLatin1Char(' ') + s.unfinishedWords()));
        break;
    }
    case ReleaseState::FallbackKernel:
        say(tr("Running the previous kernel"),
            tr("This computer started with an older kernel entry (%1) instead of the installed release's kernel. Restart to try the updated kernel, or run recupdate apply --reinstall to repair it.")
                .arg(s.fallbackKernel.isEmpty() ? tr("an older entry") : s.fallbackKernel));
        break;
    case ReleaseState::RestartDue:
        say(tr("Restart to finish"), tr("The update is installed. Restart the computer, so that the updated kernel and services run."));
        break;
    case ReleaseState::UnknownComputer:
        if (s.kind != ReleaseState::Failed && s.kind != ReleaseState::Checking && s.kind != ReleaseState::NotChecked)
            say(tr("The state of this computer is unknown"),
                tr("recupdate answered \"%1\", which this app does not know. Whether this system is up to date is not known.")
                    .arg(s.computerWord));
        break;
    }

    switch (s.kind) {
    case ReleaseState::NotChecked:
        say(tr("Not looked yet"), tr("Nobody has looked for updates yet."));
        break;
    case ReleaseState::Checking: {
        inside->addWidget(strong(tr("Checking for updates…")));
        inside->addWidget(progressBar(360));
        break;
    }
    case ReleaseState::UpToDate:
        if (s.whole())
            say(tr("Up to date"), tr("This system runs %1, the newest release.").arg(installed));
        break;
    case ReleaseState::Available: {
        inside->addWidget(strong(tr("Release %1 is available").arg(s.version)));
        QStringList facts{tr("This system runs %1.").arg(installed)};
        if (!s.date.isEmpty())
            facts << tr("Released %1.").arg(dayWords(s.date));
        if (s.downloadBytes > 0)
            facts << tr("Download size: %1.").arg(bytesText(s.downloadBytes));
        inside->addWidget(text(facts.join(QLatin1Char(' ')), true));
        if (safeLink(s.notes)) {
            auto *link = new QLabel(tr("<a href=\"%1\">Read what is new in release %2</a>").arg(s.notes.toHtmlEscaped(), s.version.toHtmlEscaped()));
            link->setTextFormat(Qt::RichText);
            link->setOpenExternalLinks(true);
            link->setTextInteractionFlags(Qt::TextBrowserInteraction);
            inside->addWidget(link);
        }
        break;
    }
    case ReleaseState::NotReached:
        say(tr("Could not look for updates"),
            tr("The last look for updates did not work. Check the network and try again.")
                + (s.newerFound() ? QLatin1Char(' ') + tr("Release %1 was found before that.").arg(s.version) : QString()));
        break;
    case ReleaseState::Refused: {
        say(tr("Updates cannot be trusted"), tr("The list of updates was refused, so no update is shown."));
        auto *said = new QLabel(linkedText(tr("%1. See %2").arg(s.error, channelHelp(s.os)), s.os));
        said->setWordWrap(true);
        said->setTextFormat(Qt::RichText);
        said->setOpenExternalLinks(true);
        said->setTextInteractionFlags(Qt::TextBrowserInteraction);
        inside->addWidget(said);
        break;
    }
    case ReleaseState::UnknownChannel:
        say(tr("Unknown answer about updates"),
            tr("recupdate answered \"%1\", which this app does not know. Whether a newer release exists is not known.")
                .arg(s.channelWord));
        break;
    case ReleaseState::Failed: {
        say(tr("The check did not work"), s.error);
        // What the automatic check found earlier still holds without the network. When the
        // person turned the automatic check off, the file's release was still found by that
        // check, before the switch: say so rather than hide it.
        const ReleaseState &cached = model_->cached();
        if (cached.newerFound()) {
            const QString at = cached.checkedAt.isValid() ? tr(" on %1").arg(whenWords(cached.checkedAt)) : QString();
            inside->addWidget(dim(text(cached.automatic
                                           ? tr("The automatic check%1 found release %2.").arg(at, cached.version)
                                           : tr("The automatic check%1 found release %2, before automatic checks were turned off.")
                                                 .arg(at, cached.version),
                                       true)));
        }
        break;
    }
    }
    if (s.newerFound()) {
        if (!note_.isEmpty())
            inside->addWidget(text(note_, true));
        if (installedHere)
            inside->addWidget(strong(doneNote_));
    }
    const bool answered = s.kind == ReleaseState::UpToDate || s.kind == ReleaseState::Available || s.kind == ReleaseState::NotReached;
    if (!s.staleMessage.isEmpty() && answered) {
        auto *warning = new QLabel(QStringLiteral("<b>%1</b> %2").arg(tr("The update channel may be out of date."), linkedText(s.staleMessage, s.os)));
        warning->setWordWrap(true);
        warning->setTextFormat(Qt::RichText);
        warning->setOpenExternalLinks(true);
        warning->setTextInteractionFlags(Qt::TextBrowserInteraction);
        inside->addWidget(warning);
    }
    if (s.supportState == QLatin1String("ending") || s.supportState == QLatin1String("ended")) {
        const bool ended = s.supportState == QLatin1String("ended");
        inside->addWidget(strong(ended ? tr("Support for this release line has ended")
                                         : tr("Support for this release line is ending")));
        inside->addWidget(dim(text(ended
                                       ? tr("Support ended on %1. Update to the latest release to stay supported.").arg(s.supportEnd)
                                       : tr("Support ends on %1. Update to the latest release to stay supported.").arg(s.supportEnd),
                                   true)));
    }
    // The person turned the daily check off (`check = off` in /etc/recupdate.conf). The
    // button still asks now; what is gone is the system asking by itself.
    if (!s.automatic) {
        inside->addWidget(strong(tr("Automatic checks are off")));
        inside->addWidget(dim(text(tr("This system no longer asks whether a newer release exists by itself. "
                                      "Remove the \"check = off\" line from /etc/recupdate.conf to turn the daily check back on."),
                                  true)));
    }
    // A file the daily check wrote. With the automatic check off the last file may still name
    // a release: it was found by that check, before the switch, so say so.
    if (s.fromFile && s.checkedAt.isValid() && answered)
        inside->addWidget(dim(text(s.automatic
                                       ? tr("Found by the automatic check on %1.").arg(whenWords(s.checkedAt))
                                       : tr("Found by the automatic check on %1, before automatic checks were turned off.").arg(whenWords(s.checkedAt)),
                                   true)));
    else if (!s.fromFile && s.checkedAt.isValid() && answered)
        inside->addWidget(dim(text((s.kind == ReleaseState::NotReached ? tr("The channel last answered %1.") : tr("Checked %1."))
                                       .arg(whenWords(s.checkedAt)),
                                   true)));

    const bool failed = s.kind == ReleaseState::Failed || s.kind == ReleaseState::Refused || s.kind == ReleaseState::NotReached
        || s.kind == ReleaseState::UnknownChannel || s.computer == ReleaseState::UnknownComputer;
    auto *buttons = new QHBoxLayout;
    check_ = new QPushButton(failed && s.kind != ReleaseState::Checking ? tr("Check again") : tr("Check for updates"));
    check_->setEnabled(s.kind != ReleaseState::Checking && !busy_);
    connect(check_, &QPushButton::clicked, model_, &ReleaseCheck::check);
    buttons->addWidget(check_);
    const auto main = [this, buttons](const QString &words) {
        auto *button = new QPushButton(words);
        button->setDefault(true);
        if (bloodLook())
            blood::setKind(button, blood::Kind::Main);
        button->setEnabled(!busy_);
        buttons->addWidget(button);
        return button;
    };
    if (s.installable() && !actionWords_.isEmpty() && !installedHere) {
        action_ = main(s.toFinish()                             ? tr("Finish the update")
                       : actionWords_.contains(QLatin1String("%1")) ? actionWords_.arg(s.version)
                                                                    : actionWords_);
        connect(action_, &QPushButton::clicked, this, &ReleaseCard::actionClicked);
    } else if (s.computer == ReleaseState::RestartDue && restartOffered_) {
        connect(main(tr("Restart now")), &QPushButton::clicked, this, &ReleaseCard::restartAsked);
    }
    if (failed)
        buttons->addWidget(copyForAgentButton([this] { return model_->forAgent(); }));
    buttons->addStretch();
    inside->addLayout(buttons);
}

QString ReleaseCard::pageText() const
{
    QStringList all;
    for (QLabel *label : findChildren<QLabel *>())
        if (label->isVisibleTo(const_cast<ReleaseCard *>(this)))
            all << label->text();
    for (QPushButton *button : findChildren<QPushButton *>())
        if (button->isVisibleTo(const_cast<ReleaseCard *>(this)))
            all << button->text();
    return all.join(QLatin1Char('\n'));
}
