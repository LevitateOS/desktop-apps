// A and B in the BloodLoss look: one tall line, the two hearts with what is true of each and
// the pulse with a bone beat for every change, then the list. What is said, and every
// button, is what ../window.cpp puts into the model.
#include "../pages.h"

#include "shared.h"

#include "parts.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

using namespace blood;
using namespace recabblood;

namespace {

// A button of a model. `height`: 48 at the foot of a page, 44 inside rows.
QPushButton *actButton(const Act &act, Kind kind, int height)
{
    QPushButton *made = blood::button(act.label, kind, height);
    made->setEnabled(act.enabled);
    // Enter presses a focused button, as Space does.
    made->setAutoDefault(true);
    made->setToolTip(richPlain(act.tip));
    if (act.go)
        QObject::connect(made, &QPushButton::clicked, made, act.go, Qt::QueuedConnection);
    return made;
}

Kind kindOf(const Act &act)
{
    switch (act.tone) {
    case Act::Main: return Kind::Main;
    case Act::Bone: return Kind::Bone;
    case Act::Line: return Kind::Line;
    case Act::Quiet: return Kind::Quiet;
    case Act::Auto: break;
    }
    return act.def ? Kind::Bone : Kind::Line;
}

// The row of a page's buttons: the prominent one first, the quiet ones last. Enter presses the
// filled one.
Flow *actionFlow(const QList<Act> &acts)
{
    auto *flow = new Flow;
    bool filled = false;
    for (const Act &act : acts)
        filled |= act.tone == Act::Main || act.tone == Act::Bone;
    for (const Kind kind : {Kind::Main, Kind::Bone, Kind::Line, Kind::Quiet})
        for (const Act &act : acts) {
            if (kindOf(act) != kind)
                continue;
            QPushButton *made = actButton(act, kind, 48);
            made->setDefault(filled ? kind == Kind::Main || kind == Kind::Bone : act.def);
            flow->add(made);
        }
    return flow;
}

// A row under a thin line: an icon, a column of words, and what stands at the right.
Row *row(const QString &icon, int height = 56)
{
    auto *made = new Row(QString(), QString(), icon, height);
    made->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    return made;
}

QLabel *wrappedName(const QString &words, qreal px = 17, const QColor &colour = bone)
{
    auto *name = new Name(words, px, colour);
    name->setWordWrap(true);
    return name;
}

// A warning or a note, with what can be done about it.
QWidget *notice(const NoticeModel &n)
{
    QVBoxLayout *column;
    QWidget *widget;
    if (n.warn) {
        auto *box = new Box(true);
        column = box->column();
        column->setContentsMargins(16, 12, 16, 12);
        column->setSpacing(6);
        widget = box;
    } else {
        Row *plain = row(QString());
        column = plain->words();
        column->setSpacing(6);
        widget = plain;
    }
    column->addWidget(wrappedName(n.title));
    for (const QString &line : n.words)
        column->addWidget(sentence(breakable(line), 15));
    if (!n.actions.isEmpty()) {
        auto *flow = new Flow;
        for (const Act &act : n.actions)
            flow->add(actButton(act, Kind::Line, 44));
        column->addWidget(flow);
    }
    return widget;
}

// The names of files that are shown, or the lines in which two differ.
QWidget *linesBox(const QList<QPair<QString, QString>> &lines)
{
    auto *box = new Box;
    box->column()->setContentsMargins(14, 10, 14, 10);
    box->column()->setSpacing(4);
    for (const auto &line : lines) {
        auto *one = new QHBoxLayout;
        one->setSpacing(12);
        if (!line.first.isEmpty()) {
            auto *side = new Name(line.first, 15, grey);
            side->setFixedWidth(14);
            one->addWidget(side, 0, Qt::AlignTop);
        }
        one->addWidget(value(breakable(line.second), 15), 1);
        box->column()->addLayout(one);
    }
    return box;
}

QPushButton *openButton(const RowModel &r)
{
    QPushButton *open = actButton({r.openLabel, r.toggle}, Kind::Quiet, 44);
    open->setAccessibleName(HomePage::tr("%1: %2").arg(r.openLabel, r.name));
    return open;
}

void changeRow(QVBoxLayout *list, const RowModel &r)
{
    Row *line = row(r.byHand ? QStringLiteral("brush") : QStringLiteral("jar"));
    auto *name = new MiddleLabel(r.name);
    name->setFont(mono(17));
    QPalette p = name->palette();
    p.setColor(QPalette::WindowText, bone);
    name->setPalette(p);
    line->words()->addWidget(name);
    line->words()->addWidget(note(r.what, 15));
    if (!r.openLabel.isEmpty())
        line->right()->addWidget(openButton(r));
    line->right()->addWidget(new Name(r.where, 15, grey));
    list->addWidget(line);
    if (r.open)
        list->addWidget(linesBox(r.lines));
}

// One of which A and B each have their own: which of the two stays.
void clash(HomePage *page, QVBoxLayout *list, const RowModel &r)
{
    list->addWidget(thinLine());
    auto *head = new QHBoxLayout;
    head->setSpacing(12);
    auto *words = new QVBoxLayout;
    words->setSpacing(2);
    words->addWidget(wrappedName(breakable(r.name)));
    words->addWidget(note(r.what, 15));
    head->addLayout(words, 1);
    if (!r.openLabel.isEmpty())
        head->addWidget(openButton(r));
    list->addLayout(head);
    list->addWidget(wrappedName(HomePage::tr("Keep one:"), 15, soft));
    // Side by side where both have the room, else one below the other.
    auto *sides = new Flow(230);
    auto *group = new QButtonGroup(sides);
    for (const RowModel::Side &side : r.sides) {
        auto *box = new ChoiceBox(side.text, breakable(side.detail));
        box->setAccessibleDescription(side.detail);
        box->setChecked(side.on);
        box->setAccessibleName(HomePage::tr("Keep %1, %2").arg(r.name, side.text + QLatin1Char(' ') + side.detail).trimmed());
        group->addButton(box);
        sides->add(box);
        QObject::connect(box, &QAbstractButton::clicked, page, side.pick);
    }
    list->addWidget(sides);
    if (r.open)
        list->addWidget(linesBox(r.lines));
    list->addSpacing(6);
}

} // namespace

void HomePage::drawBlood(QVBoxLayout *column, const HomeModel &m)
{
    scroll_ = nullptr;
    auto *stage = new Stage;
    scroll_ = stage;
    QVBoxLayout *list = stage->column();

    if (m.held) {
        // Something did not start: the drop beside the headline, and what did not.
        auto *top = new QHBoxLayout;
        top->setSpacing(28);
        auto *drop = new Art(QStringLiteral("drop-plaster"), 180);
        drop->setFixedSize(drop->maximumSize());
        top->addWidget(drop, 0, Qt::AlignVCenter);
        auto *words = new QVBoxLayout;
        words->setSpacing(10);
        words->addStretch();
        words->addWidget(new Headline(m.title));
        words->addWidget(sentence(m.body, 18));
        words->addStretch();
        top->addLayout(words, 1);
        list->addLayout(top);
        QList<Act> all;
        for (const NoticeModel &n : m.notices) {
            Row *line = row(QStringLiteral("x"), 66);
            line->words()->addWidget(wrappedName(n.title, 17, wrong));
            for (const QString &said : n.words)
                line->words()->addWidget(note(said, 15));
            list->addWidget(line);
            for (Act act : n.actions) {
                act.tone = Act::Bone;
                all << act;
            }
        }
        list->addStretch();
        column->addWidget(stage, 1);
        // As drawn: the request, the restart, then what stays or overwrites.
        for (auto it = m.actions.crbegin(); it != m.actions.crend(); ++it)
            all << *it;
        column->addWidget(actionFlow(all));
        return;
    }

    column->addWidget(new Headline(m.title));

    // What should not be missed stands above the hearts.
    for (const NoticeModel &n : m.notices)
        if (n.warn)
            list->addWidget(notice(n));

    const bool job = m.panel == HomeModel::Copy;
    Side sides[2];
    Art::Dim dim = Art::None;
    for (int i = 0; i < 2; ++i) {
        const LaneModel &lane = m.bands.lanes[i];
        sides[i].lines = {lane.note};
        if (!lane.side.isEmpty())
            sides[i].lines << lane.side;
        sides[i].lines << lane.word;
        sides[i].icon = lane.booted ? QStringLiteral("lock") : QString();
        sides[i].changes = lane.full + lane.ring;
        // Dark: the other one while it is written, not finished, or from before.
        if (!lane.booted && (job || lane.warn))
            dim = i == 0 ? Art::Left : Art::Right;
    }
    // While a copy runs, the one pulse on the page is how far it is.
    if (m.choosing) {
        // The choices need the room: what each is stands in two lines.
        auto *facts = new Facts(28);
        for (int i = 0; i < 2; ++i)
            facts->add(m.bands.lanes[i].letter, sentence(sides[i].lines.join(QStringLiteral(" \u00b7 ")), 15));
        list->addWidget(facts);
    } else {
        auto *hearts = new Hearts(sides[0], sides[1], dim, !job);
        stage->setHearts(hearts);
        list->addWidget(hearts);
    }

    if (job) {
        auto *bar = new Pulse;
        bar->setRange(0, 0);
        bar->setFixedHeight(56);
        bar->setAccessibleName(CopyBar::tr("Copying"));
        bar_ = bar;
        list->addWidget(bar);
        auto *head = new QHBoxLayout;
        step_ = wrappedName(m.copyWords, 18);
        head->addWidget(step_, 1);
        amount_ = value(QString(), 18, bone);
        amount_->setWordWrap(false);
        head->addWidget(amount_, 0, Qt::AlignTop);
        list->addLayout(head);
        auto *box = new Box;
        box->column()->setSpacing(6);
        box->column()->addWidget(new Name(tr("Output"), 15, grey));
        notes_ = value(QString(), 15);
        box->column()->addWidget(notes_);
        list->addWidget(box);
        list->addStretch();
        progress(m.percent, m.copyStep, m.copyNotes);
    } else {
        if (m.panel == HomeModel::Empty) {
            list->addWidget(wrappedName(m.emptyTitle));
            list->addWidget(note(m.emptyWords, 16));
        }
        for (const NoticeModel &n : m.notices)
            if (!n.warn)
                list->addWidget(notice(n));
        // The clashes, then what comes along without a question.
        for (const RowModel &r : m.rows)
            if (!r.sides.isEmpty())
                clash(this, list, r);
        for (const RowModel &r : m.rows)
            if (r.sides.isEmpty())
                changeRow(list, r);
        if (m.looking) {
            Row *line = row(QStringLiteral("search"));
            line->words()->addWidget(wrappedName(tr("Looking for changes made by hand...")));
            auto *moving = new Pulse;
            moving->setRange(0, 0);
            moving->setFixedSize(120, 40);
            line->right()->addWidget(moving);
            list->addWidget(line);
        }
        list->addStretch();
    }
    column->addWidget(stage, 1);
    if (!m.body.isEmpty())
        column->addWidget(sentence(m.body, 17));

    if (job && !m.actions.isEmpty()) {
        // Stop, and when it stops, beside it.
        auto *foot = new QHBoxLayout;
        foot->setSpacing(12);
        for (const Act &act : m.actions)
            foot->addWidget(actButton(act, Kind::Line, 48));
        foot->addWidget(note(m.actions.first().tip, 16), 1);
        column->addLayout(foot);
    } else if (!m.actions.isEmpty()) {
        column->addWidget(actionFlow(m.actions));
    } else {
        // The row keeps its height when it holds nothing, so the list does not jump.
        column->addSpacing(48);
    }
}

void HomePage::bloodProblem(QVBoxLayout *column, const QString &problem, const QString &details, bool asAdministrator,
                            const std::function<void()> &again)
{
    QPushButton *main;
    if (asAdministrator) {
        // No fault: recab reads the boot entries, which this person may not.
        column->addWidget(new Headline(tr("A and B")));
        column->addWidget(sentence(tr("Recab shows the two root partitions of this computer, A and B: the one you are "
                                      "using and the other one. It asks for the administrator password to read them."),
                                   18));
        auto *middle = new QHBoxLayout;
        middle->addStretch();
        middle->addWidget(new Art(QStringLiteral("hearts"), 260), 1);
        middle->addStretch();
        column->addLayout(middle, 1);
        column->addStretch();
        main = actButton({tr("Read both roots"), again, true}, Kind::Bone, 48);
        column->addLayout(buttonRow({main}));
    } else {
        auto *failure = new Failure(tr("A and B could not be read"), problem);
        main = actButton({tr("Try again"), again, true}, Kind::Bone, 48);
        failure->buttons()->addWidget(main);
        QPushButton *copy = copyForAgentButton([details] { return details; });
        setKind(copy, Kind::Line, 48);
        failure->buttons()->addWidget(copy);
        failure->buttons()->addStretch();
        column->addWidget(failure, 1);
    }
    main->setDefault(true);
    main->setFocus(); // so that Enter presses it
}
