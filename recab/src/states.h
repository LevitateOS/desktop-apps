// The two states recab names, and the one table of what the page says for them:
// recab's docs/states.md. Nothing else in this app decides what a state means; both
// looks draw what `pageFor` answers.
#pragma once

#include <QList>
#include <QString>

#include <optional>

// The root in use, in recab's words (`booted_state`).
enum class BootedState { Restarting, Starting, HeldBack, NotKept, Unknown, Kept };

// The other root (`other_state`).
enum class OtherState {
    BeingWritten,
    CopyCutOff,
    ChangeCutOff,
    CannotStart,
    ShouldNotStart,
    DidNotStart,
    NotComparable,
    BothChanged,
    Ahead,
    Behind,
    SameNotChecked,
    Same,
};

// What writes, or wrote, into the other root (`other_write.what`).
enum class WriteKind { Copy, Update, Recipe };

// Empty for a word this window does not know.
std::optional<BootedState> bootedState(const QString &word);
std::optional<OtherState> otherState(const QString &word);
std::optional<WriteKind> writeKind(const QString &word);

// What the words need besides the two states. Every text is ready to be read.
struct RootFacts {
    QString booted, other;       // "A", "B"
    bool goesToOther = false;    // the other one is the boot default
    int mine = 0, its = 0;       // changes only the one in use has, only the other has
    bool mounted = false;        // the other one
    bool release = false;        // a release waits in the other one
    bool looking = false;        // files are being compared now
    QString failed;              // what did not start in the one in use
    WriteKind what = WriteKind::Copy;
    std::optional<bool> running; // empty: cannot be told
    QString version;             // the release an update puts in; may be empty
    bool again = false;          // that release is put in again
    QString found;               // what the checks of the other one found
    QString tried;               // what failed when the other one was started, and when
    QString why;                 // why the two cannot be compared, and what makes it possible again
};

// What a button does.
enum class Do { CopyForAgent, Copy, Restart, StartAgain, StartOlder, Files, Look, NewestRelease, Keep };

// How the heart, or the band, of a root is drawn.
enum class Heart { Lit, Half, Dark };

struct Under {
    QString words; // under the letter
    Heart heart = Heart::Lit;
    int beats = 0; // one for each change
};

struct StatePage {
    QString headline, line;
    std::optional<Do> main;
    QList<Do> also;
    bool red = false;       // the main button is the restart into a root that lacks nothing
    bool failure = false;   // something went wrong here (the drop of the BloodLoss look)
    bool writing = false;   // the other one is written now: the pulse is the progress
    bool listed = false;    // the list of changes stands under it
    bool together = false;  // the two have the same system
    bool offered = true;    // false: nothing can be done here now
    Under booted, other;
    // A second thing to say, below what leads.
    struct Beside {
        QString title, words;
        bool warn = false;
        QList<Do> acts;
    };
    std::optional<Beside> beside;
};

StatePage pageFor(BootedState booted, OtherState other, const RootFacts &facts);

QString labelOf(Do what, const RootFacts &facts);
QString changesWords(qsizetype count);
// The other root is whole and can be read, so `recab changes` can compare it.
bool canLook(OtherState other);
