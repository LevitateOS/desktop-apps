// "Check for updates" in the BLOODLOSS look: the parcel and the headline, what the check
// found, and the app that installs it.
#include "../../releasepage.h"
#include "../../parts.h"
#include "../blocks.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace blood;

void ReleasePage::drawBlood(QVBoxLayout *column, bool ab)
{
    const ReleaseState &s = check_.state();
    const bool available = s.installable();
    ClickLabel *leave = linkLabel(tr("Back"));
    leave->setAccessibleName(tr("Back"));
    connect(leave, &ClickLabel::clicked, this, &ReleasePage::back);
    column->addWidget(leave, 0, Qt::AlignLeft);

    QVBoxLayout *page = scrolled(column, 16);
    auto *top = new QHBoxLayout;
    top->setSpacing(24);
    if (available)
        top->addWidget(new Dots(QStringLiteral("parcel"), 96), 0, Qt::AlignTop);
    top->addWidget(new Headline(tr("Updates to this system")), 1, Qt::AlignVCenter);
    page->addLayout(top);
    page->addWidget(sentence(tr("This asks whether a newer release of the whole system exists. It installs nothing. "
                                "The updates of single programs are on the Installed page of Recipe.")));
    card_ = new ReleaseCard(&check_);
    page->addWidget(card_);
    if (available) {
        QVBoxLayout *from = section(page, tr("Where it is installed from"));
        from->addWidget(sentence(ab ? tr("Release %1 is installed from the Recab app. It puts the release into the other root, "
                                         "and the next start uses that root. The root you are using is not changed.")
                                          .arg(s.version.isEmpty() ? s.installedVersion : s.version)
                                    : tr("Release %1 is installed from the Updater. This system has one root, so the Updater "
                                         "changes it in place and asks for a restart at the end.")
                                          .arg(s.version.isEmpty() ? s.installedVersion : s.version)));
        QPushButton *go = button(ab ? tr("Open Recab") : tr("Open Updater"), Kind::Main, 48);
        go->setDefault(true);
        connect(go, &QPushButton::clicked, this, [this, ab] { emit startApp(ab ? Frame::Recab : Frame::Updater); });
        page->addLayout(buttonRow({go}));
    }
    page->addStretch();
}
