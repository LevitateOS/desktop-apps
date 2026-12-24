// The warning before something is lost: starting an older root, or writing over
// a root that has changes of its own. Also asks before a setting is taken back.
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
    bool cancelSuggested = false;           // every other button loses something
    QList<Act> actions;                     // after Cancel; the last one is the suggested one
};

class WarnDialog : public QDialog {
    Q_OBJECT
public:
    explicit WarnDialog(QWidget *parent);
    void show(const WarnModel &model);
    QString pageText() const;
    QPushButton *button(const QString &label) const;

private:
    QPointer<QWidget> body_;
};
