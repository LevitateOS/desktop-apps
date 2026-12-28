// The "Firewall" page: what `recfirewall` says may reach this computer, and the
// two changes it takes. Shown by the Recab app (two roots) and the Updater
// (one root); written here once (section 5 of
// https://github.com/LevitateOS/LevitateOS/blob/master/docs/recfirewall.md).
//
// It asks `recfirewall state|check|change ... --json` and shows the answers in
// their own words. It has no rules, defaults or warnings of its own. `state` is
// read as the person, never asking for a password by itself; after a press
// (Look, Check, Open it, Close it) the same program runs through the root
// helper. What an answer holds as `null` was not looked at.
//
// The reasons, addresses and program names in an answer are somebody else's
// text: every label of the page is plain text.
#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QWidget>

#include <functional>

class QPushButton;
class QScrollArea;
class QVBoxLayout;
class Run;

class FirewallPage : public QWidget {
    Q_OBJECT
public:
    // `rootHelper` (pkexec) runs the program as root; empty: as the person.
    explicit FirewallPage(const QString &rootHelper, QWidget *parent = nullptr);

    // `/usr/bin/recfirewall`, or what RECFIREWALL_BIN names.
    static QString program();
    // The program is there: without it the apps show no "Firewall" entry.
    static bool available();

    // Reads again as the person, as F5 and coming back to the window do.
    // Nothing is read while a command runs or a change is being asked about.
    void refresh();
    // Back to the list, forgetting what was typed for a change.
    void leave();

    // For the checks.
    bool busy() const { return run_ != nullptr; }
    QString pageText() const;
    QPushButton *button(const QString &words, int nth = 0) const;
    // As after a start: nothing read, nothing looked at, nothing typed.
    void reset();

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    enum class View { List, Form, Preview };

    // `stale`: the page shows something the reading takes away, so draw again.
    void read(bool stale = false);
    // A command runs. A press during a reading is carried out after it.
    bool waits(const std::function<void()> &press);
    void look();
    void check();
    void openForm(const QString &port);
    void preview(const QString &action);
    void change();
    void start(const QStringList &arguments, bool asRoot, const QString &waiting,
               const std::function<void(Run *, bool, const QJsonObject &)> &then);
    QStringList changeArguments() const;

    void draw();
    void drawList(QVBoxLayout *column);
    void drawRefused(QVBoxLayout *column);
    // The same page in the BloodLoss look (blood/pages/).
    void drawDoors(QVBoxLayout *column);
    void drawForm(QVBoxLayout *column);
    void drawPreview(QVBoxLayout *column);
    void drawStatus(QVBoxLayout *column);
    void drawCheck(QVBoxLayout *column);
    // Why an answer is an error, with `next` and "Copy for agent".
    void drawError(QVBoxLayout *column, const QString &copy, const QJsonObject &error);
    QPushButton *lookButton(const QString &name);

    QString rootHelper_;
    QScrollArea *scroll_;
    QWidget *body_ = nullptr;
    Run *run_ = nullptr;
    QString waiting_; // said while a command runs after a press
    View view_ = View::List;
    View drawn_ = View::List;
    bool drawnBusy_ = false; // drawn while a command ran: its buttons are off
    bool reading_ = false;   // that command is a reading of the state
    bool same_ = false;      // and it changed nothing
    std::function<void()> later_;

    QJsonObject state_;  // the last answer of `state`
    QDateTime lookedAt_; // when `state` last answered as root; invalid: never
    bool rulesLooked_ = false; // and its word on the rules still belongs to the openings shown
    QString notice_;     // what a change answered, or why nothing happened
    QString failure_;    // `state` gave no answer: what it said

    // The change that is being asked about.
    QString action_, port_, from_, addresses_, why_;
    bool fromForm_ = false; // the preview was reached from the form
    QJsonObject preview_;
    QString errorCopy_;
    QJsonObject error_;

    // "A device cannot connect".
    QString checkPort_, checkFrom_, checkNotice_, checkCopy_;
    QJsonObject checkAnswer_, checkError_;
    bool focusCheck_ = false;
};
