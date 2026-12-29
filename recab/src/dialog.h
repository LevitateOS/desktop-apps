// The warning before an older root is started. Also asks before a setting is
// taken back.
// The buttons that go on stay off until the list is complete; Cancel always works.
#pragma once

#include "pages.h"

#include <QDialog>
#include <QPointer>

struct WarnModel {
    QString bar, head, body;
    QList<QPair<QString, QString>> missing; // name, what
    bool waiting = false;                   // files are still being compared
    QString problem;                        // they could not be: said, with `again`
    std::function<void()> again;
    bool partial = false;                   // recab looked and could not list everything
    QList<Act> actions;                     // after Cancel; the last one is the suggested one
    // The warning before a start: which is which, and what stands under each letter.
    QString booted, other;
    Under underBooted, underOther;
    bool mounted = false;
};

class WarnDialog : public QDialog {
    Q_OBJECT
public:
    explicit WarnDialog(QWidget *parent);
    void show(const WarnModel &model);
    QString pageText() const;
    QPushButton *button(const QString &label) const;

private:
    void drawBlood(const WarnModel &model); // fills body_ (blood/pages.cpp)
    QPointer<QWidget> body_;
};
