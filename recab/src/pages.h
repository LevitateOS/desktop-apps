// The pages of the window. HomePage and SettingsPage only draw what the window
// puts into their models; what A and B say is decided in states.cpp, the rest in window.cpp. OutputPage is what a
// command that failed (or said something worth reading) is shown on.
#pragma once

#include "page.h"
#include "release.h"
#include "widgets.h"

#include <QList>
#include <QPair>

#include <functional>

class QHBoxLayout;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

// A button a model asks for. `key` names it across redraws, so that the
// keyboard stays where it was.
struct Act {
    QString label;
    std::function<void()> go;
    bool def = false;
    bool enabled = true;
    QString tip = {};
    // In the BLOODLOSS look: how the button is drawn. Auto: bone for `def`, else a line.
    enum Tone { Auto, Main, Bone, Line, Quiet };
    Tone tone = Auto;
};

// One row of the list of changes.
struct RowModel {
    QString key, letter, name, what, where;
    bool byHand = false;
    // "Show files", "Hide", "Compare"; empty: nothing to open.
    QString openLabel;
    std::function<void()> toggle;
    bool open = false;
    QList<QPair<QString, QString>> lines; // side letter (may be empty), text
    // A clash: which of the two to keep.
    struct Side {
        QString text;
        bool on = false;
        std::function<void()> pick;
        QString detail; // too long for the row: both choices go below it
    };
    QList<Side> sides;
};

// Something to say above the list, with what can be done about it.
struct NoticeModel {
    QString title;
    QStringList words;
    bool warn = false;
    QList<Act> actions;
};

struct HomeModel {
    // What the panel holds under the bands.
    enum Panel { List, Empty, Copy };
    QString title, body;
    BandsModel bands;
    Panel panel = List;
    QList<NoticeModel> notices;
    QList<RowModel> rows;
    // The row under the list while files are compared.
    bool looking = false;
    QString emptyTitle, emptyWords;
    QString copyWords, copyStep;
    int percent = -1;
    QStringList copyNotes;
    QList<Act> actions;
    // Something went wrong: the drop of the BLOODLOSS look.
    bool failure = false;
    // This window writes: what it says while it runs has its box.
    bool output = false;
    // The question before a copy: which of two stays, or whether to overwrite.
    bool choosing = false;
};

class HomePage : public Page {
    Q_OBJECT
public:
    explicit HomePage(QWidget *parent = nullptr);
    void show(const HomeModel &model);
    // While a copy runs: the figures move, the page is not drawn again.
    void progress(int percent, const QString &step, const QStringList &notes);
    // Before there is anything to show: the password to read the roots, or why
    // they could not be read.
    void showProblem(const QString &problem, const QString &details, bool asAdministrator, const std::function<void()> &again);

    // For a check: the words on the page, and a button by its words.
    QString pageText() const;
    QPushButton *button(const QString &label) const;
    int percentShown() const;
    QString mainButton() const; // the words of the button Enter presses; empty: none

private:
    void rows(QVBoxLayout *list, const HomeModel &model);
    // The BLOODLOSS look (blood/home.cpp).
    void drawBlood(QVBoxLayout *column, const HomeModel &model);
    void bloodProblem(QVBoxLayout *column, const QString &problem, const QString &details, bool asAdministrator,
                      const std::function<void()> &again);
    Bands *bands_ = nullptr;
    QProgressBar *bar_ = nullptr;
    QLabel *step_ = nullptr, *amount_ = nullptr, *notes_ = nullptr;
    QPointer<QScrollArea> scroll_;
};

// One row of the settings: a name, a line under it, what can be done.
struct SettingRow {
    QString name, words;
    QString label; // empty: no button
    std::function<void()> go;
    bool enabled = true;
};

struct SettingsModel {
    QStringList notes; // how the settings are kept, what was set aside, what waits
    QList<SettingRow> saved, changed;
    QString savedEmpty, changedEmpty;
    bool looking = false; // the list of changed settings is being made
    QList<Act> changedActions; // under the list: look, try again
    Act save;
};

class SettingsPage : public Page {
    Q_OBJECT
public:
    explicit SettingsPage(QWidget *parent = nullptr);
    void show(const SettingsModel &model);
    QString pageText() const;
    QPushButton *button(const QString &label, int nth = 0) const;

private:
    void drawBlood(QVBoxLayout *column, const SettingsModel &model); // blood/pages.cpp
    QPointer<QScrollArea> scroll_;
};

// "Check for updates": the release card, and reinstalling the release that is up to date.
class UpdatesPage : public Page {
    Q_OBJECT
public:
    explicit UpdatesPage(ReleaseCheck *check, QWidget *parent = nullptr);
    // Draws it for the roots as they are: `other` takes the release; what was put
    // there and does not run yet is said instead of the button.
    void show(const QString &other, const QString &doneVersion, const QString &doneNote, bool busy);
    QString pageText() const;
    ReleaseCard *card() const { return card_; }
    QPushButton *button(const QString &label) const;

signals:
    void install();
    void reinstall();
    void back();

private:
    void drawBlood(QVBoxLayout *column, const QString &other, const QString &doneVersion, const QString &doneNote, bool busy);
    ReleaseCheck *check_;
    ReleaseCard *card_ = nullptr;
};

// What a command wrote, and how it ended.
class OutputPage : public Page {
    Q_OBJECT
public:
    explicit OutputPage(QWidget *parent = nullptr);
    // `failed`: the title and reason are said as what went wrong. `stopped`: the person
    // stopped it, which the BLOODLOSS look does not draw as a failure.
    void show(const QString &title, const QString &words, const QStringList &output, bool failed, bool stopped = false);
    // One more button before "Back" (a choice recab's answer opens).
    QPushButton *offer(const QString &words);
    // What "Copy for agent" copies: the reason, then the whole output.
    QString outputText() const;
    QString pageText() const;
    QPushButton *button(const QString &label) const;

signals:
    void back();

private:
    void drawBlood(QVBoxLayout *column, const QString &title, const QString &words, bool failed);
    QHBoxLayout *buttons_ = nullptr;
    QWidget *offers_ = nullptr; // where the BLOODLOSS look puts the offered choices
    QString words_, output_;
};

// The words of every label and button shown inside `widget`.
QString wordsIn(const QWidget *widget);
QPushButton *buttonIn(const QWidget *widget, const QString &label, int nth = 0);
