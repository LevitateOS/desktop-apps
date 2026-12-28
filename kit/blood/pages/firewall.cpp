// The openings of the firewall as doors, in the BloodLoss look: an open one for each
// opening, a closed one for each program that waits behind the wall.
#include "../../firewall.h"
#include "../../parts.h"
#include "../blocks.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace blood;

namespace {

QString fromWords(const QJsonValue &from)
{
    if (from.isArray()) {
        QStringList addresses;
        for (const QJsonValue &one : from.toArray())
            addresses << one.toString();
        return QObject::tr("Only %1").arg(addresses.join(QStringLiteral(", ")));
    }
    const QString word = from.toString();
    return word == QLatin1String("anywhere")    ? QObject::tr("Everyone")
           : word == QLatin1String("private")   ? QObject::tr("Private addresses")
           : word == QLatin1String("multicast") ? QObject::tr("Discovery on the network")
                                                : word;
}

} // namespace

void FirewallPage::drawDoors(QVBoxLayout *column)
{
    // A name of its own lets the keyboard come back to a button after the page is drawn again.
    auto push = [](const QString &words, const QString &name, QWidget *under, const std::function<void()> &go) {
        QPushButton *made = blood::button(words);
        made->setObjectName(name);
        made->setAccessibleName(name);
        made->setAutoDefault(true);
        QObject::connect(made, &QPushButton::clicked, under, go, Qt::QueuedConnection);
        return made;
    };
    auto *doors = new Cells(236, 306);
    auto door = [&](bool open, const QString &name, const QString &port, const QStringList &about, QPushButton *act) {
        auto *cell = new QWidget;
        auto *inside = new QVBoxLayout(cell);
        inside->setContentsMargins(16, 18, 16, 18);
        inside->setSpacing(6);
        inside->addWidget(new Dots(open ? QStringLiteral("door-open") : QStringLiteral("door-closed"), 120, !open), 0, Qt::AlignHCenter);
        inside->addSpacing(4);
        auto *title = new Name(name, 18);
        title->setAlignment(Qt::AlignCenter);
        inside->addWidget(title);
        auto *number = new Name(port, 16, soft);
        number->setAlignment(Qt::AlignCenter);
        inside->addWidget(number);
        for (const QString &line : about) {
            auto *said = new ElidedLabel(line);
            said->setAlignment(Qt::AlignCenter);
            said->setFont(blood::read(15));
            inside->addWidget(dim(said));
        }
        inside->addStretch();
        inside->addWidget(act, 0, Qt::AlignHCenter);
        doors->add(cell);
    };
    const bool idle = !run_;
    const QJsonArray openings = state_.value(QLatin1String("open")).toArray();
    for (const QJsonValue &value : openings) {
        const QJsonObject o = value.toObject();
        const QString port = o["port"].toString(), listening = o["listening"].toString();
        QPushButton *close = push(tr("Close..."), QStringLiteral("Close %1").arg(port), this, [this, port] {
            port_ = port;
            preview(QStringLiteral("close"));
        });
        close->setEnabled(idle);
        door(true, o["why"].toString(), port,
             {fromWords(o["from"]), listening.isEmpty() ? tr("Nothing uses this now")
                                    : listening == QLatin1String("unknown")
                                        ? tr("A program listens there; this account cannot see which")
                                        : tr("Program: %1").arg(listening)},
             close);
    }
    for (const QJsonValue &value : state_.value(QLatin1String("listening_but_closed")).toArray()) {
        const QJsonObject c = value.toObject();
        const QString port = c["port"].toString(), program = c["program"].toString();
        QPushButton *go = push(tr("Open..."), QStringLiteral("Open %1").arg(port), this, [this, port] { openForm(port); });
        go->setEnabled(idle);
        door(false, program == QLatin1String("unknown") ? tr("A program this account cannot see") : program, port,
             {tr("Closed to the network"), tr("Wants to be reached")}, go);
    }
    doors->arrange();
    if (openings.isEmpty())
        column->addWidget(sentence(tr("Nothing is open.")));
    column->addWidget(doors);

    QPushButton *another = push(tr("Open..."), QStringLiteral("fw-open"), this, [this] { openForm(QString()); });
    another->setAccessibleName(tr("Open a port"));
    another->setEnabled(idle);
    column->addLayout(buttonRow({another}, tr("Open a port")));
}
