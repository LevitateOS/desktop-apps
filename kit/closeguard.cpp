#include "closeguard.h"

#include "parts.h"

#include <QPushButton>

QMessageBox *closeWhileRunningBox(QWidget *parent, const QString &title, const QString &running,
                                  const QString &leaves, bool stoppable, const QString &part, int seconds)
{
    auto *box = new QMessageBox(parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setIcon(QMessageBox::Question);
    box->setWindowTitle(QObject::tr("Close while it runs?"));
    box->setText(richPlain(title));
    QString body = running;
    if (!stoppable && !part.isEmpty())
        body += QObject::tr("\n\n%1 cannot be stopped once begun. It takes up to %2 s.").arg(part).arg(seconds);
    if (!leaves.isEmpty())
        body += QStringLiteral("\n\n") + leaves;
    else if (stoppable)
        body += QObject::tr("\n\nIf this window closes anyway, for example when you log out, it stops the same way.");
    box->setInformativeText(richPlain(body));
    if (stoppable)
        box->addButton(QObject::tr("Stop it, then close"), QMessageBox::AcceptRole);
    else
        box->addButton(QObject::tr("Close when it is done"), QMessageBox::AcceptRole);
    QPushButton *keep = box->addButton(QObject::tr("Keep the window open"), QMessageBox::RejectRole);
    box->setDefaultButton(keep);
    box->setEscapeButton(keep);
    return box;
}

QAbstractButton *closeBoxAcceptButton(QMessageBox *box)
{
    for (QAbstractButton *button : box->buttons())
        if (box->buttonRole(button) == QMessageBox::AcceptRole)
            return button;
    return nullptr;
}
