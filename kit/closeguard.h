// The question asked when the window is closed while a privileged run is
// active, shared by the three apps that run changes (the Recipe app, the
// Recab app, Recdirstat), so they do not grow three copies.
#pragma once

#include <QMessageBox>

class QPushButton;

// Asks how to close while something runs: the body's first paragraph names
// what runs; the second says what stopping leaves. When the run is inside a
// part that cannot be stopped at once (`stoppable` false), the choice is
// "Close when it is done" instead of "Stop it, then close", with why and how
// long (`part`, up to `seconds` seconds). "Keep the window open" is the
// default either way.
QMessageBox *closeWhileRunningBox(QWidget *parent, const QString &title, const QString &running,
                                  const QString &leaves, bool stoppable, const QString &part, int seconds);
// The button with the accept role ("Stop it, then close" or "Close when it is
// done"), for the caller to connect to.
QAbstractButton *closeBoxAcceptButton(QMessageBox *box);
