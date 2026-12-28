// Settings of both, updates, what a command wrote, the warning and the screen of a restart
// in the BloodLoss look. What is said and done is as in the files beside them.
#include "../dialog.h"
#include "../pages.h"
#include "../widgets.h"

#include "shared.h"

#include "parts.h"
#include "releasepage.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

using namespace blood;
using namespace recabblood;

namespace {

QPushButton *actButton(const Act &act, Kind kind, int height = 44)
{
    QPushButton *made = blood::button(act.label, kind, height);
    made->setEnabled(act.enabled);
    made->setAutoDefault(true);
    made->setDefault(act.def);
    made->setToolTip(richPlain(act.tip));
    if (act.go)
        QObject::connect(made, &QPushButton::clicked, made, act.go, Qt::QueuedConnection);
    return made;
}

QLabel *wrappedName(const QString &words, qreal px = 17, const QColor &colour = bone)
{
    auto *name = new Name(words, px, colour);
    name->setWordWrap(true);
    return name;
}

} // namespace

// ---------------------------------------------------------------- Settings of both

void SettingsPage::drawBlood(QVBoxLayout *column, const SettingsModel &m)
{
    auto *head = new QHBoxLayout;
    head->setSpacing(24);
    head->addWidget(new Dots(QStringLiteral("keys-large"), 120), 0, Qt::AlignTop);
    auto *words = new QVBoxLayout;
    words->setSpacing(6);
    words->addStretch();
    words->addWidget(new Headline(tr("A and B use the same settings")));
    words->addStretch();
    head->addLayout(words, 1);
    column->addLayout(head);

    auto *stage = new Stage;
    scroll_ = stage;
    QVBoxLayout *list = stage->column();
    list->addWidget(sentence(tr("Starting the other one does not undo a setting, and does not bring back a deleted document."), 18));
    for (const QString &said : m.notes) {
        auto *box = new Box(true);
        box->column()->setContentsMargins(16, 10, 16, 10);
        box->column()->addWidget(sentence(breakable(said), 16));
        list->addWidget(box);
    }

    QVBoxLayout *saved = section(list, tr("Saved settings"), false);
    auto *cards = new Flow(300);
    for (const SettingRow &r : m.saved) {
        auto *card = new Box;
        card->column()->setContentsMargins(18, 14, 18, 14);
        card->column()->setSpacing(4);
        card->column()->addWidget(wrappedName(r.name, 19));
        card->column()->addWidget(note(r.words, 16));
        if (!r.label.isEmpty()) {
            QPushButton *back = actButton({r.label, r.go}, Kind::Line);
            back->setEnabled(r.enabled);
            back->setAccessibleName(tr("%1: %2").arg(r.label, r.name));
            card->column()->addLayout(buttonRow({back}));
        }
        card->column()->addStretch();
        cards->add(card);
    }
    saved->addWidget(cards);
    if (m.saved.isEmpty()) {
        saved->addWidget(thinLine());
        saved->addWidget(note(m.savedEmpty, 16));
    }

    QVBoxLayout *changed = section(list, tr("Changed on this computer"), false);
    for (const SettingRow &r : m.changed) {
        auto *line = new Row(QString(), QString(), QStringLiteral("doc"), 58);
        line->words()->addWidget(wrappedName(breakable(r.name)));
        line->words()->addWidget(value(breakable(r.words), 15, grey));
        if (!r.label.isEmpty()) {
            QPushButton *original = actButton({r.label, r.go}, Kind::Line);
            original->setEnabled(r.enabled);
            original->setAccessibleName(tr("%1: %2").arg(r.label, r.name));
            line->right()->addWidget(original);
        }
        changed->addWidget(line);
    }
    if (m.looking) {
        auto *line = new Row(QString(), QString(), QStringLiteral("search"), 58);
        line->words()->addWidget(wrappedName(tr("Looking for changed settings...")));
        auto *moving = new Pulse;
        moving->setRange(0, 0);
        moving->setFixedSize(120, 40);
        line->right()->addWidget(moving);
        changed->addWidget(line);
    } else if (m.changed.isEmpty()) {
        auto *line = new Row(QString(), QString(), QString(), 58);
        line->words()->addWidget(note(m.changedEmpty, 16));
        for (const Act &act : m.changedActions)
            line->right()->addWidget(actButton(act, Kind::Line));
        changed->addWidget(line);
    }
    list->addStretch();
    column->addWidget(stage, 1);
    Act save = m.save;
    save.def = true;
    column->addLayout(buttonRow({actButton(save, Kind::Bone, 48)}));
}

// ---------------------------------------------------------------- Updates

void UpdatesPage::drawBlood(QVBoxLayout *column, const QString &other, const QString &doneVersion, const QString &doneNote,
                            bool busy)
{
    const ReleaseState &release = check_->state();
    const bool available = release.kind == ReleaseState::Available;
    QPushButton *leave = actButton({tr("Back"), [this] { emit back(); }}, Kind::Quiet);
    column->addLayout(buttonRow({leave}));

    auto *stage = new Stage;
    QVBoxLayout *list = stage->column();
    auto *head = new QHBoxLayout;
    head->setSpacing(24);
    if (available)
        head->addWidget(new Dots(QStringLiteral("parcel"), 96), 0, Qt::AlignVCenter);
    head->addWidget(new Headline(tr("Updates")), 1, Qt::AlignVCenter);
    list->addLayout(head);
    list->addWidget(sentence(tr("A new release of the whole system goes into %1. The root you are using is not changed.").arg(other), 18));
    card_ = new ReleaseCard(check_);
    card_->setAction(tr("Put release %1 into %2").arg(QStringLiteral("%1"), other));
    card_->setInstalledNotRunning(doneVersion, doneNote);
    card_->setBusy(busy);
    // Its two buttons just fit side by side in the narrow window.
    card_->layout()->setContentsMargins(10, 12, 10, 12);
    connect(card_, &ReleaseCard::actionClicked, this, &UpdatesPage::install, Qt::QueuedConnection);
    if (card_->actionButton())
        setKind(card_->actionButton(), Kind::Main, 48);
    list->addWidget(card_);

    // Which takes it, once that is known.
    if (other == QLatin1String("A") || other == QLatin1String("B")) {
        Side used{{tr("You are using this one"), tr("Locked")}, QStringLiteral("lock"), 0};
        Side takes{{tr("Changes go in here"), tr("Open")}, QString(), 0};
        auto *hearts = other == QLatin1String("B") ? new Hearts(used, takes, Art::None, false)
                                                   : new Hearts(takes, used, Art::None, false);
        stage->setHearts(hearts);
        list->addWidget(hearts);
    }
    list->addStretch();
    column->addWidget(stage, 1);
    if (release.kind == ReleaseState::UpToDate && !release.installedVersion.isEmpty())
        column->addLayout(buttonRow({actButton({tr("Reinstall %1").arg(release.installedVersion), [this] { emit reinstall(); },
                                                false, !busy},
                                               Kind::Line, 48)}));
}

// ---------------------------------------------------------------- Output

void OutputPage::drawBlood(QVBoxLayout *column, const QString &title, const QString &words, bool failed)
{
    // Made first, so that it is the first button of the page.
    QPushButton *copy = copyForAgentButton([this] { return outputText(); });
    setKind(copy, Kind::Line, 48);
    copy->setAutoDefault(true);

    // A long reason scrolls, so that the buttons stay in the window.
    auto *stage = new Stage;
    if (failed) {
        auto *failure = new Failure(title, breakable(words));
        stage->column()->addWidget(failure);
    } else {
        stage->column()->addWidget(new Headline(title));
        stage->column()->addWidget(sentence(breakable(words), 18));
    }
    stage->column()->addStretch();
    column->addWidget(stage, 3);

    auto *view = new QPlainTextEdit;
    view->setReadOnly(true);
    view->setPlainText(output_);
    view->setLineWrapMode(QPlainTextEdit::NoWrap);
    view->setTabChangesFocus(true);
    view->setAccessibleName(tr("Output"));
    Box *box = outputBox(view);
    box->setMinimumHeight(130);
    column->addWidget(box, 2);

    auto *offers = new Flow;
    offers_ = offers;
    column->addWidget(offers);
    QPushButton *leave = actButton({tr("Back"), [this] { emit back(); }, true}, Kind::Bone, 48);
    buttons_ = buttonRow({copy, leave});
    column->addLayout(buttons_);
    leave->setFocus();
}

// ---------------------------------------------------------------- The warning

void WarnDialog::drawBlood(const WarnModel &m)
{
    constexpr int Width = 700;
    setFixedWidth(Width);
    auto *column = new QVBoxLayout(body_);
    column->setContentsMargins(32, 24, 32, 24);
    column->setSpacing(14);
    column->addWidget(new Headline(m.head, 48));
    column->addWidget(sentence(m.body, 17));

    const bool off = m.waiting || (!m.problem.isEmpty() && !m.partial);
    auto *stage = new Stage;
    QVBoxLayout *list = stage->column();
    list->setSpacing(0);
    for (const auto &one : m.missing) {
        auto *line = new Row(QString(), QString(), QString(), 44);
        auto *name = new MiddleLabel(one.first);
        name->setFont(mono(17));
        QPalette p = name->palette();
        p.setColor(QPalette::WindowText, bone);
        name->setPalette(p);
        line->words()->addWidget(name);
        line->words()->addWidget(note(one.second, 15));
        list->addWidget(line);
    }
    if (m.waiting) {
        auto *line = new Row(QString(), QString(), QStringLiteral("search"), 56);
        line->words()->addWidget(wrappedName(tr("Looking for changes made by hand...")));
        auto *moving = new Pulse;
        moving->setRange(0, 0);
        moving->setFixedSize(120, 40);
        line->right()->addWidget(moving);
        list->addWidget(line);
    }
    if (!m.problem.isEmpty()) {
        list->addWidget(thinLine());
        list->addSpacing(10);
        list->addWidget(sentence(m.problem, 16));
        list->addSpacing(8);
        auto *flow = new Flow;
        QPushButton *again = actButton({tr("Look again"), {}}, Kind::Line);
        connect(again, &QPushButton::clicked, this, m.again, Qt::QueuedConnection);
        flow->add(again);
        QPushButton *copy = copyForAgentButton([problem = m.problem] { return problem; });
        setKind(copy, Kind::Line, 44);
        flow->add(copy);
        list->addWidget(flow);
    }
    list->addStretch();
    const bool listed = !m.missing.isEmpty() || m.waiting || !m.problem.isEmpty();
    stage->setVisible(listed);
    // As high as what it holds, up to what leaves the rest in the window; then it scrolls.
    if (listed) {
        list->activate();
        stage->ensurePolished();
        const int inner = Width - 64 - 12;
        stage->setFixedHeight(qMin(list->totalHeightForWidth(inner) + 2, 190));
        column->addWidget(stage);
    } else {
        delete stage;
    }
    if (off || m.partial)
        column->addWidget(note(off ? tr("You can choose when the list is complete.") : tr("The list is not complete."), 16));

    auto *cancel = blood::button(tr("Cancel"), Kind::Quiet, 48);
    cancel->setAutoDefault(true);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);

    // Which is which, where there is room for it.
    if (!m.booted.isEmpty() && m.missing.size() <= 2 && m.problem.isEmpty()) {
        Side used{{tr("You are using this one"), tr("Locked")}, QStringLiteral("lock"), int(m.missing.size())};
        Side older{{tr("The system from before"), tr("Open")}, QStringLiteral("open"), 0};
        const bool bOther = m.other == QLatin1String("B");
        older.icon.clear();
        auto *hearts = bOther ? new Hearts(used, older, Art::Right) : new Hearts(older, used, Art::Left);
        hearts->fit(Width - 64);
        hearts->setArtHeight(140);
        column->addWidget(hearts);
    }

    // The one that was last in the model is filled: the safe one. Then the others, Cancel last.
    auto *buttons = new Flow;
    QPushButton *suggested = cancel;
    QList<QPushButton *> made;
    for (const Act &act : m.actions) {
        QPushButton *one = blood::button(act.label, Kind::Line, 48);
        one->setAutoDefault(true);
        one->setEnabled(!off && act.enabled);
        connect(one, &QPushButton::clicked, this, act.go, Qt::QueuedConnection);
        made.prepend(one);
        if (one->isEnabled() && !m.partial)
            suggested = one;
    }
    for (QPushButton *one : std::as_const(made)) {
        setKind(one, one == suggested ? Kind::Bone : Kind::Line, 48);
        buttons->add(one);
    }
    if (suggested == cancel)
        setKind(cancel, Kind::Bone, 48);
    buttons->add(cancel);
    column->addWidget(buttons);
    suggested->setDefault(true);
    body_->show();
    ensurePolished();
    column->activate();
    setFixedHeight(column->totalHeightForWidth(Width));
    QDialog::show();
    setFixedHeight(column->totalHeightForWidth(Width));
    suggested->setFocus();
}

// ---------------------------------------------------------------- Restart

void BootScreen::paintBlood()
{
    QPainter painter(this);
    painter.fillRect(rect(), black);
    const int middle = height() / 2;
    painter.setPen(bone);
    painter.setFont(mono(90));
    painter.drawText(QRect(0, middle - 150, width(), 110), Qt::AlignCenter, letter_);
    painter.setFont(mono(22));
    painter.drawText(QRect(0, middle - 20, width(), 34), Qt::AlignCenter, small(tr("Starting %1").arg(letter_)));
    painter.fillRect(32, middle + 32, width() - 64, 2, red);
    painter.setPen(soft);
    painter.setFont(read(18));
    painter.drawText(QRect(32, middle + 56, width() - 64, 80), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, promise_);
}
