// The table of recab's docs/states.md. No `switch` here has a `default`: a state
// without a row does not compile (CMakeLists.txt makes that an error for this file).
#include "states.h"

#include <QObject>

namespace {

QString word(BootedState state)
{
    switch (state) {
    case BootedState::Restarting: return QStringLiteral("restarting");
    case BootedState::Starting: return QStringLiteral("starting");
    case BootedState::HeldBack: return QStringLiteral("held_back");
    case BootedState::NotKept: return QStringLiteral("not_kept");
    case BootedState::Unknown: return QStringLiteral("unknown");
    case BootedState::Kept: return QStringLiteral("kept");
    }
    Q_UNREACHABLE();
}

QString word(OtherState state)
{
    switch (state) {
    case OtherState::BeingWritten: return QStringLiteral("being_written");
    case OtherState::CopyCutOff: return QStringLiteral("copy_cut_off");
    case OtherState::ChangeCutOff: return QStringLiteral("change_cut_off");
    case OtherState::CannotStart: return QStringLiteral("cannot_start");
    case OtherState::ShouldNotStart: return QStringLiteral("should_not_start");
    case OtherState::DidNotStart: return QStringLiteral("did_not_start");
    case OtherState::NotComparable: return QStringLiteral("not_comparable");
    case OtherState::BothChanged: return QStringLiteral("both_changed");
    case OtherState::Ahead: return QStringLiteral("ahead");
    case OtherState::Behind: return QStringLiteral("behind");
    case OtherState::SameNotChecked: return QStringLiteral("same_not_checked");
    case OtherState::Same: return QStringLiteral("same");
    }
    Q_UNREACHABLE();
}

QString word(WriteKind kind)
{
    switch (kind) {
    case WriteKind::Copy: return QStringLiteral("copy");
    case WriteKind::Update: return QStringLiteral("update");
    case WriteKind::Recipe: return QStringLiteral("recipe");
    }
    Q_UNREACHABLE();
}

template<typename State>
std::optional<State> read(const QString &said, State last)
{
    for (int i = 0; i <= int(last); ++i)
        if (word(State(i)) == said)
            return State(i);
    return std::nullopt;
}

// Whether the other root is a way back while the one in use is not settled.
enum class WayBack { Written, NotUsable, DidNotStart, Works };

WayBack wayBack(OtherState other)
{
    switch (other) {
    case OtherState::BeingWritten:
        return WayBack::Written;
    case OtherState::CopyCutOff:
    case OtherState::ChangeCutOff:
    case OtherState::CannotStart:
    case OtherState::ShouldNotStart:
        return WayBack::NotUsable;
    case OtherState::DidNotStart:
        return WayBack::DidNotStart;
    case OtherState::NotComparable:
    case OtherState::BothChanged:
    case OtherState::Ahead:
    case OtherState::Behind:
    case OtherState::SameNotChecked:
    case OtherState::Same:
        return WayBack::Works;
    }
    Q_UNREACHABLE();
}

QString byDefault()
{
    return QObject::tr("what this computer starts by default");
}

Under underBooted(BootedState state, const RootFacts &f)
{
    const auto words = [&] {
        switch (state) {
        case BootedState::Restarting:
            return QObject::tr("Going back to %1").arg(f.goesToOther ? f.other : byDefault());
        case BootedState::Starting:
            return QObject::tr("Still starting");
        case BootedState::HeldBack:
            return QObject::tr("Not everything started");
        case BootedState::NotKept:
            return f.goesToOther ? QObject::tr("The next start uses %1").arg(f.other)
                                 : QObject::tr("Neither root is started by default");
        case BootedState::Unknown:
        case BootedState::Kept:
            return QObject::tr("You are using this one");
        }
        Q_UNREACHABLE();
    };
    return {words(), Heart::Lit, 0};
}

// What stands under the letter of the other one, and the beats of both.
void underOther(OtherState state, const RootFacts &f, StatePage &p)
{
    switch (state) {
    case OtherState::BeingWritten:
        p.other = {QObject::tr("Being written"), Heart::Dark, 0};
        return;
    case OtherState::CopyCutOff:
    case OtherState::ChangeCutOff:
        p.other = {f.running ? QObject::tr("Not finished") : QObject::tr("Not finished, or still being written"), Heart::Dark, 0};
        return;
    case OtherState::CannotStart:
        p.other = {QObject::tr("Cannot be started"), Heart::Dark, 0};
        return;
    case OtherState::ShouldNotStart:
        p.other = {QObject::tr("Should not be started"), Heart::Dark, 0};
        return;
    case OtherState::DidNotStart:
        p.other = {QObject::tr("Did not start well"), Heart::Dark, 0};
        return;
    case OtherState::NotComparable:
        p.other = {QObject::tr("Not compared"), Heart::Lit, 0};
        return;
    case OtherState::BothChanged:
        p.other = {QObject::tr("%1 of its own").arg(changesWords(f.its)), Heart::Lit, f.its};
        p.booted.beats = f.mine;
        return;
    case OtherState::Ahead:
        p.other = {changesWords(f.its), Heart::Lit, f.its};
        return;
    case OtherState::Behind:
        p.other = {QObject::tr("Missing %1").arg(changesWords(f.mine)), Heart::Half, 0};
        p.booted.beats = f.mine;
        return;
    case OtherState::SameNotChecked:
        p.other = {QObject::tr("Not looked for changes by hand"), Heart::Lit, 0};
        p.together = true;
        return;
    case OtherState::Same:
        p.other = {QObject::tr("No changes"), Heart::Lit, 0};
        p.together = true;
        return;
    }
    Q_UNREACHABLE();
}

// Why the other one is no way back, as the end of a sentence.
QString reason(OtherState state, const RootFacts &f)
{
    switch (state) {
    case OtherState::BeingWritten:
        return QObject::tr("It is being written.");
    case OtherState::CopyCutOff:
        return f.running ? QObject::tr("A copy or update into it did not finish.")
                         : QObject::tr("It is not finished, or still being written.");
    case OtherState::ChangeCutOff:
        return f.running ? QObject::tr("A change into it did not finish.")
                         : QObject::tr("It is not finished, or still being written.");
    case OtherState::CannotStart:
        return QObject::tr("Its boot files are missing.");
    case OtherState::ShouldNotStart:
        return f.found;
    case OtherState::DidNotStart:
        return f.tried;
    case OtherState::NotComparable:
    case OtherState::BothChanged:
    case OtherState::Ahead:
    case OtherState::Behind:
    case OtherState::SameNotChecked:
    case OtherState::Same:
        return QString();
    }
    Q_UNREACHABLE();
}

// The usual case: the one in use is settled, and the other one leads the page.
StatePage otherLeads(OtherState state, const RootFacts &f)
{
    const QString &a = f.booted, &b = f.other;
    StatePage p;
    switch (state) {
    case OtherState::BeingWritten:
        switch (f.what) {
        case WriteKind::Copy:
            p.headline = QObject::tr("Copying %1 to %2").arg(a, b);
            break;
        case WriteKind::Update:
            p.headline = f.again                ? QObject::tr("Reinstalling the release in %1").arg(b)
                         : f.version.isEmpty() ? QObject::tr("The newest release goes into %1").arg(b)
                                               : QObject::tr("Release %1 goes into %2").arg(f.version, b);
            break;
        case WriteKind::Recipe:
            p.headline = QObject::tr("%1 is being changed").arg(b);
            break;
        }
        p.line = QObject::tr("You can keep using %1.").arg(a);
        p.writing = true;
        break;
    case OtherState::CopyCutOff:
        p.headline = QObject::tr("%1 is not finished").arg(b);
        p.line = QObject::tr("Copy %1 to %2 to finish it. %1 is untouched.").arg(a, b);
        p.main = Do::Copy;
        p.failure = true;
        break;
    case OtherState::ChangeCutOff:
        p.headline = QObject::tr("A change into %1 did not finish").arg(b);
        p.line = QObject::tr("Ask for the same change again, or copy %1 to %2.").arg(a, b);
        p.main = Do::CopyForAgent;
        p.also = {Do::Copy, Do::Files};
        p.failure = p.listed = true;
        break;
    case OtherState::CannotStart:
        p.headline = QObject::tr("%1 cannot be started").arg(b);
        p.line = QObject::tr("Its boot files are missing. Copying %1 to %2 writes them.").arg(a, b);
        p.main = Do::Copy;
        p.also = {Do::Files};
        p.failure = p.listed = true;
        break;
    case OtherState::ShouldNotStart:
        p.headline = QObject::tr("%1 should not be started").arg(b);
        p.line = f.found;
        p.main = Do::Copy;
        p.also = {Do::CopyForAgent, Do::StartOlder};
        p.failure = p.listed = true;
        break;
    case OtherState::DidNotStart:
        p.headline = QObject::tr("%1 did not start well").arg(b);
        p.line = QObject::tr("%1 You are back on %2.").arg(f.tried, a);
        p.main = Do::CopyForAgent;
        p.also = {Do::StartAgain, Do::Copy, Do::Files};
        p.failure = p.listed = true;
        break;
    case OtherState::NotComparable:
        p.headline = QObject::tr("recab cannot tell how A and B compare");
        p.line = f.why;
        p.main = Do::Copy;
        p.also = {Do::StartOlder, Do::Files};
        p.listed = true;
        break;
    case OtherState::BothChanged:
        p.headline = QObject::tr("A and B each have changes the other does not");
        p.line = f.release ? QObject::tr("%1 holds another release, waiting to be started. Copying %2 to %1 removes that release.")
                                 .arg(b, a)
                           : QObject::tr("Copying %1 to %2 erases what only %2 has.").arg(a, b);
        p.main = Do::Copy;
        p.also = {Do::StartOlder, Do::Files};
        p.listed = true;
        break;
    case OtherState::Ahead:
        p.headline = QObject::tr("%1 has %2 to try").arg(b, changesWords(f.its));
        p.line = QObject::tr("If %1 does not start, this computer starts %2 again by itself.").arg(b, a);
        p.main = Do::Restart;
        p.also = {Do::Copy, Do::Files};
        p.red = p.listed = true;
        break;
    case OtherState::Behind:
        p.headline = QObject::tr("%1 is older than %2").arg(b, a);
        p.line = QObject::tr("It is your way back, until you copy %1 to it.").arg(a);
        p.main = Do::Copy;
        p.also = {Do::StartOlder, Do::Files};
        p.listed = true;
        break;
    case OtherState::SameNotChecked:
        p.headline = QObject::tr("A and B have the same programs");
        p.line = f.looking ? QObject::tr("Changes made by hand are being looked for.")
                           : QObject::tr("Changes made by hand were not looked for.");
        p.main = Do::Look;
        p.also = {Do::Copy, Do::Files};
        p.listed = true;
        break;
    case OtherState::Same:
        p.headline = QObject::tr("A and B are the same");
        p.line = QObject::tr("Changes go into %1, so there is always one that works.").arg(b);
        p.main = Do::Files;
        p.also = {Do::Copy, Do::NewestRelease};
        break;
    }
    // The program that wrote may still be at it: nothing is known to have gone wrong.
    if ((state == OtherState::CopyCutOff || state == OtherState::ChangeCutOff) && !f.running) {
        p.headline = QObject::tr("recab cannot tell whether %1 is still being written").arg(b);
        p.line = QObject::tr("When nothing writes into it any more, copy %1 to %2, or ask for the same change again.").arg(a, b);
        p.failure = false;
    }
    return p;
}

// The one in use is not settled, so it leads, and the other one is the way back.
// `said`: what comes before what is said of the way back; `next`: where the next start goes.
StatePage bootedLeads(OtherState other, const RootFacts &f, const QString &headline, const QString &said, const QString &next)
{
    StatePage p;
    p.headline = headline;
    p.listed = true;
    QStringList line{said};
    switch (wayBack(other)) {
    case WayBack::Written:
    case WayBack::NotUsable:
        line << QObject::tr("%1 cannot take over.").arg(f.other) << reason(other, f);
        break;
    case WayBack::DidNotStart:
        line << next << QObject::tr("%1 did not start well either.").arg(f.other) << reason(other, f);
        break;
    case WayBack::Works:
        line << next;
        // Known only when it is the one the computer goes back to.
        if (f.goesToOther)
            p.beside = StatePage::Beside{QObject::tr("%1 is the last one that started well").arg(f.other),
                                         QObject::tr("Copying %1 to %2 replaces it.").arg(f.booted, f.other), false, {}};
        break;
    }
    line.removeAll(QString());
    p.line = line.join(QLatin1Char(' '));
    return p;
}

// The way to start the other one from a page the one in use leads.
QList<Do> startOther(OtherState other)
{
    switch (wayBack(other)) {
    case WayBack::Written:
    case WayBack::NotUsable: return {};
    case WayBack::DidNotStart: return {Do::StartAgain};
    case WayBack::Works: return {Do::Restart};
    }
    Q_UNREACHABLE();
}

// What leads while the other one is written stays first; the one in use stands below it.
StatePage below(StatePage lead, const StatePage &under, const QList<Do> &acts)
{
    lead.beside = StatePage::Beside{under.headline, under.line, true, acts};
    return lead;
}

StatePage leading(BootedState booted, OtherState other, const RootFacts &f)
{
    const QString &a = f.booted, &b = f.other;
    const bool written = wayBack(other) == WayBack::Written;
    switch (booted) {
    case BootedState::Restarting: {
        StatePage p;
        p.headline = QObject::tr("%1 did not start; going back to %2").arg(a, f.goesToOther ? b : byDefault());
        p.line = QObject::tr("The computer restarts by itself.");
        p.offered = false;
        return p;
    }
    case BootedState::Starting: {
        if (written)
            return otherLeads(other, f);
        StatePage p = bootedLeads(other, f, QObject::tr("%1 is still starting").arg(a),
                                  QObject::tr("It stays when it has started well."), QString());
        p.also = {Do::Keep, Do::Copy};
        return p;
    }
    case BootedState::HeldBack: {
        const QString next = f.goesToOther
            ? QObject::tr("The next start goes back to %1, unless you keep %2.").arg(b, a)
            : QObject::tr("The next start goes back to %1, unless you keep %2.").arg(byDefault(), a);
        StatePage p = bootedLeads(other, f, QObject::tr("%1 is running, but not everything started").arg(a), f.failed, next);
        if (written)
            return below(otherLeads(other, f), p, {Do::CopyForAgent, Do::Keep});
        p.main = Do::CopyForAgent;
        p.also = startOther(other) + QList<Do>{Do::Keep, Do::Copy};
        p.failure = true;
        return p;
    }
    case BootedState::NotKept: {
        const QString next = f.goesToOther ? QObject::tr("It goes back to %1, unless you keep %2.").arg(b, a)
                                           : QObject::tr("Neither root is started by default, unless you keep %1.").arg(a);
        StatePage p = bootedLeads(other, f, QObject::tr("The next start does not use %1").arg(a), QString(), next);
        if (written)
            return below(otherLeads(other, f), p, {Do::Keep});
        p.main = Do::Keep;
        p.also = startOther(other) + QList<Do>{Do::Copy};
        return p;
    }
    case BootedState::Unknown:
    case BootedState::Kept:
        return otherLeads(other, f);
    }
    Q_UNREACHABLE();
}

} // namespace

std::optional<BootedState> bootedState(const QString &said) { return read(said, BootedState::Kept); }
std::optional<OtherState> otherState(const QString &said) { return read(said, OtherState::Same); }
std::optional<WriteKind> writeKind(const QString &said) { return read(said, WriteKind::Recipe); }

StatePage pageFor(BootedState booted, OtherState other, const RootFacts &f)
{
    StatePage p = leading(booted, other, f);
    p.booted = underBooted(booted, f);
    underOther(other, f, p);
    // Its files are offered only where it is mounted; what stood next takes their place.
    if (!f.mounted) {
        p.also.removeAll(Do::Files);
        if (p.main == Do::Files)
            p.main = p.also.isEmpty() ? std::nullopt : std::optional<Do>(p.also.takeFirst());
    }
    return p;
}

QString labelOf(Do what, const RootFacts &f)
{
    switch (what) {
    case Do::CopyForAgent: return QObject::tr("Copy for agent");
    case Do::Copy: return QObject::tr("Copy %1 to %2").arg(f.booted, f.other);
    case Do::Restart: return QObject::tr("Restart into %1").arg(f.other);
    case Do::StartAgain: return QObject::tr("Start %1 again").arg(f.other);
    case Do::StartOlder: return QObject::tr("Start %1...").arg(f.other);
    case Do::Files: return QObject::tr("Open the files of %1").arg(f.other);
    case Do::Look: return QObject::tr("Look");
    case Do::NewestRelease: return QObject::tr("Put the newest release in %1").arg(f.other);
    case Do::Keep: return QObject::tr("Keep %1").arg(f.booted);
    }
    Q_UNREACHABLE();
}

QString changesWords(qsizetype count)
{
    return count == 1 ? QObject::tr("1 change") : QObject::tr("%1 changes").arg(count);
}

bool canLook(OtherState other)
{
    switch (other) {
    case OtherState::BeingWritten:
    case OtherState::CopyCutOff:
    case OtherState::ChangeCutOff:
    case OtherState::CannotStart:
        return false;
    case OtherState::ShouldNotStart:
    case OtherState::DidNotStart:
    case OtherState::NotComparable:
    case OtherState::BothChanged:
    case OtherState::Ahead:
    case OtherState::Behind:
    case OtherState::SameNotChecked:
    case OtherState::Same:
        return true;
    }
    Q_UNREACHABLE();
}
