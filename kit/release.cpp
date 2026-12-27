#include "release.h"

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
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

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
}

QString ReleaseCheck::program()
{
    return toolPath("RECUPDATE_BIN", {"/usr/bin/recupdate", "/usr/local/bin/recupdate"});
}

QString ReleaseCheck::filePath()
{
    return QDir(qEnvironmentVariable("RECUPDATE_STATE_DIR", "/var/lib/recupdate")).filePath("available.json");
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
    const QJsonValue interrupted = o["interrupted"];
    if (interrupted.isObject()) {
        s.interruptedVersion = interrupted.toObject()["version"].toString();
        s.interruptedSerial = qint64(interrupted.toObject()["serial"].toDouble());
        s.interrupted = true;
    }
    const QJsonObject channel = o["channel"].toObject();
    if (channel["error"].isString()) {
        // The channel downloaded and was refused: no release can be trusted from it.
        s.kind = ReleaseState::Failed;
        s.error = QObject::tr("The update channel could not be verified: %1. Updates are not shown until this is solved; see %2")
                      .arg(channel["error"].toString(), channelHelp(s.os));
        return s;
    }
    s.staleMessage = channel["stale"].toObject()["message"].toString();
    for (const QJsonValue &value : o["app_updates"].toArray()) {
        const QJsonObject app = value.toObject();
        (app["stored"].toBool() ? s.appsReady : s.appsToFetch) << app["name"].toString();
    }
    const QJsonValue available = o["available"];
    if (available.isObject()) {
        const QJsonObject a = available.toObject();
        s.kind = ReleaseState::Available;
        s.version = a["version"].toString();
        s.serial = qint64(a["serial"].toDouble());
        s.date = a["date"].toString();
        s.notes = a["notes"].toString();
        s.downloadBytes = qint64(a["download_bytes"].toDouble());
        for (const QJsonValue &name : a["unfinished"].toArray())
            s.unfinished << name.toString();
    } else {
        s.kind = ReleaseState::UpToDate;
    }
    return s;
}

void ReleaseCheck::check()
{
    if (run_)
        return;
    // A check says nothing about an unfinished update until it answers: what is known stays.
    ReleaseState checking;
    checking.kind = ReleaseState::Checking;
    checking.interrupted = state_.interrupted;
    checking.interruptedVersion = state_.interruptedVersion;
    checking.interruptedSerial = state_.interruptedSerial;
    state_ = checking;
    run_ = new Run(program(), {"check", "--json"}, this);
    run_->setTimeLimit(120);
    connect(run_, &Run::finished, this, [this](bool ok) {
        Run *run = run_;
        run_ = nullptr;
        run->deleteLater();
        QString problem;
        ReleaseState next;
        if (ok) {
            next = parse(run->answer(), &problem);
        } else {
            const QString said = run->problem();
            problem = tr("`%1 check --json` failed: %2")
                          .arg(program(), said.isEmpty() ? tr("it stopped without saying why.") : said);
        }
        if (!problem.isEmpty()) {
            next = ReleaseState();
            next.kind = ReleaseState::Failed;
            next.error = problem;
            // A failed command says nothing about the switch; keep what the daily check's
            // file said so the card still shows "Automatic checks are off" when it is.
            next.automatic = cached_.automatic;
            next.interrupted = state_.interrupted;
            next.interruptedVersion = state_.interruptedVersion;
            next.interruptedSerial = state_.interruptedSerial;
        }
        state_ = next;
        emit changed();
    });
    emit changed();
    run_->start();
}

void ReleaseCheck::readFile()
{
    if (run_)
        return;
    const QString available = filePath(), release = releaseFilePath();
    QPointer<ReleaseCheck> self(this);
    // The files are small, but a state is never read on the window's thread.
    QThread *thread = QThread::create([self, available, release] {
        auto read = [](const QString &path) {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const QByteArray a = read(available), r = read(release);
        // An apply holds this lock while it runs: what it has not finished yet is not cut off. A lock
        // file that is missing or cannot be read counts as free, and the lock taken to see it is let go at once.
        const int lock = ::open("/run/lock/recupdate-apply.lock", O_RDONLY | O_CLOEXEC);
        const bool applying = lock >= 0 && ::flock(lock, LOCK_SH | LOCK_NB) != 0;
        if (lock >= 0)
            ::close(lock);
        QMetaObject::invokeMethod(self.data(), [self, a, r, applying] {
            if (self)
                self->useFiles(a, r, applying);
        }, Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

// What the files said: the installed release (the manifest the system was built
// from), and the daily check's answer, used when nothing is known or it is newer than what is.
void ReleaseCheck::useFiles(const QByteArray &availableJson, const QByteArray &releaseJson, bool applying)
{
    if (run_)
        return;
    bool different = false;
    const QJsonObject manifest = QJsonDocument::fromJson(releaseJson).object();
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
    QString problem;
    ReleaseState file = parse(availableJson, &problem);
    if (applying) {
        file.interrupted = false;
        file.interruptedVersion.clear();
        file.interruptedSerial = 0;
    }
    if (!availableJson.isEmpty() && problem.isEmpty()) { // a damaged or unfinished file says nothing; the person can check
        file.fromFile = true;
        // A release the system runs already is not news: the file may be older than the last update.
        // One that is only partly installed is.
        const bool partly = !file.unfinished.isEmpty() && file.serial == installed_.installedSerial;
        if (file.kind == ReleaseState::Available && installed_.installedSerial > 0 && file.serial <= installed_.installedSerial && !partly) {
            file.kind = ReleaseState::UpToDate;
            file.version.clear();
            file.date.clear();
            file.notes.clear();
            file.unfinished.clear();
            file.serial = file.downloadBytes = 0;
            file.installedVersion = installed_.installedVersion;
            file.installedSerial = installed_.installedSerial;
        }
        cached_ = file;
        const bool known = state_.kind == ReleaseState::UpToDate || state_.kind == ReleaseState::Available;
        const bool older = known && state_.checkedAt.isValid() && file.checkedAt.isValid() && file.checkedAt <= state_.checkedAt;
        if (!older && (known || state_.kind == ReleaseState::NotChecked || state_.kind == ReleaseState::Failed)) {
            state_ = file;
            different = true;
        } else if (file.interrupted && !state_.interrupted) {
            // An apply that stopped leaves the time of the last check: take that it stopped, keep the rest.
            state_.interrupted = true;
            state_.interruptedVersion = file.interruptedVersion;
            state_.interruptedSerial = file.interruptedSerial;
            different = true;
        }
    }
    if (different)
        emit changed();
    emit fileRead();
}

QString ReleaseCheck::forAgent() const
{
    return tr("%1 check --json\n\n%2").arg(program(), state_.error);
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
    const bool installedHere = s.kind == ReleaseState::Available && !doneVersion_.isEmpty() && s.version == doneVersion_;

    switch (s.kind) {
    case ReleaseState::NotChecked:
        inside->addWidget(strong(tr("Not checked yet")));
        inside->addWidget(text(model_->installed().installedVersion.isEmpty()
                                   ? tr("Nothing has asked whether a newer release exists.")
                                   : tr("This system runs %1. Nothing has asked whether a newer release exists.")
                                         .arg(model_->installed().installedWords()),
                               true));
        break;
    case ReleaseState::Checking: {
        inside->addWidget(strong(tr("Checking for updates…")));
        auto *bar = new QProgressBar;
        bar->setRange(0, 0);
        bar->setTextVisible(false);
        bar->setFixedHeight(8);
        bar->setMaximumWidth(360);
        inside->addWidget(bar);
        break;
    }
    case ReleaseState::UpToDate:
        inside->addWidget(strong(tr("Up to date")));
        inside->addWidget(text(tr("This system runs %1, the newest release.").arg(s.installedWords()), true));
        break;
    case ReleaseState::Available: {
        const bool partly = !s.unfinished.isEmpty();
        inside->addWidget(strong(partly ? tr("Release %1 is partly installed").arg(s.version)
                                        : tr("Release %1 is available").arg(s.version)));
        QStringList facts;
        if (partly)
            facts << tr("The system itself is updated.") << s.unfinishedWords();
        else
            facts << tr("This system runs %1.").arg(s.installedWords());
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
        if (!note_.isEmpty())
            inside->addWidget(text(note_, true));
        if (installedHere)
            inside->addWidget(strong(doneNote_));
        break;
    }
    case ReleaseState::Failed:
        inside->addWidget(strong(tr("The check did not work")));
        if (s.error.contains(channelHelp(s.os))) {
            auto *said = new QLabel(linkedText(s.error, s.os));
            said->setWordWrap(true);
            said->setTextFormat(Qt::RichText);
            said->setOpenExternalLinks(true);
            said->setTextInteractionFlags(Qt::TextBrowserInteraction);
            inside->addWidget(said);
        } else {
            inside->addWidget(text(s.error, true));
        }
        // What the automatic check found earlier still holds without the network. When the
        // person turned the automatic check off, the file's release was still found by that
        // check, before the switch: say so rather than hide it.
        const ReleaseState &cached = model_->cached();
        if (cached.kind == ReleaseState::Available && !cached.unfinished.isEmpty()) {
            inside->addWidget(text(tr("Release %1 is partly installed. %2").arg(cached.version, cached.unfinishedWords()), true));
        } else if (cached.kind == ReleaseState::Available) {
            const QString at = cached.checkedAt.isValid() ? tr(" on %1").arg(whenWords(cached.checkedAt)) : QString();
            inside->addWidget(dim(text(cached.automatic
                                           ? tr("The automatic check%1 found release %2.").arg(at, cached.version)
                                           : tr("The automatic check%1 found release %2, before automatic checks were turned off.")
                                                 .arg(at, cached.version),
                                       true)));
        }
        break;
    }
    if (s.kind == ReleaseState::UpToDate || s.kind == ReleaseState::Available) {
        if (!s.appsReady.isEmpty())
            inside->addWidget(text(tr("Single programs have updates of their own: %1. Install them in the Recipe app.")
                                       .arg(s.appsReady.join(QStringLiteral(", "))),
                                   true));
        if (!s.appsToFetch.isEmpty())
            inside->addWidget(text(tr("Single programs have updates of their own: %1. Run \"recupdate app-updates\" as root; "
                                      "then the Recipe app offers them.")
                                       .arg(s.appsToFetch.join(QStringLiteral(", "))),
                                   true));
    }
    if (!s.staleMessage.isEmpty() && (s.kind == ReleaseState::UpToDate || s.kind == ReleaseState::Available)) {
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
    if (s.fromFile && s.checkedAt.isValid() && (s.kind == ReleaseState::UpToDate || s.kind == ReleaseState::Available))
        inside->addWidget(dim(text(s.automatic
                                       ? tr("Found by the automatic check on %1.").arg(whenWords(s.checkedAt))
                                       : tr("Found by the automatic check on %1, before automatic checks were turned off.").arg(whenWords(s.checkedAt)),
                                   true)));
    else if (!s.fromFile && s.checkedAt.isValid() && (s.kind == ReleaseState::UpToDate || s.kind == ReleaseState::Available))
        inside->addWidget(dim(text(tr("Checked %1.").arg(whenWords(s.checkedAt)), true)));

    auto *buttons = new QHBoxLayout;
    check_ = new QPushButton(s.kind == ReleaseState::Failed ? tr("Check again") : tr("Check for updates"));
    check_->setEnabled(s.kind != ReleaseState::Checking && !busy_);
    connect(check_, &QPushButton::clicked, model_, &ReleaseCheck::check);
    buttons->addWidget(check_);
    if (s.kind == ReleaseState::Available && !actionWords_.isEmpty() && !installedHere) {
        action_ = new QPushButton(!s.unfinished.isEmpty()                        ? tr("Finish the update")
                                  : actionWords_.contains(QLatin1String("%1")) ? actionWords_.arg(s.version)
                                                                               : actionWords_);
        action_->setDefault(true);
        action_->setEnabled(!busy_);
        connect(action_, &QPushButton::clicked, this, &ReleaseCard::actionClicked);
        buttons->addWidget(action_);
    }
    if (s.kind == ReleaseState::Failed)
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
