#include "pages.h"

#include "blood/blood.h"
#include "parts.h"

#include <QApplication>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QVBoxLayout>

namespace {

// The box the list sits in: the raised colour with a hairline, scrolling inside.
class Box : public QFrame {
public:
    explicit Box(QWidget *parent = nullptr)
        : QFrame(parent)
    {
        setBackgroundRole(QPalette::Base);
        setAutoFillBackground(true);
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setPen(palette().color(QPalette::Mid));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }
};

class Line : public QWidget {
public:
    Line() { setFixedHeight(1); }
protected:
    void paintEvent(QPaintEvent *) override { QPainter(this).fillRect(rect(), palette().color(QPalette::Mid)); }
};

// A scroll area in a box, and the column inside it.
QVBoxLayout *scrollBox(QVBoxLayout *into, int stretch, QScrollArea **area)
{
    auto *box = new Box;
    auto *around = new QVBoxLayout(box);
    around->setContentsMargins(1, 1, 1, 1);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    scroll->setFocusPolicy(Qt::NoFocus);
    auto *inside = new QWidget;
    inside->setAutoFillBackground(false);
    auto *column = new QVBoxLayout(inside);
    column->setContentsMargins(16, 4, 16, 4);
    column->setSpacing(0);
    scroll->setWidget(inside);
    around->addWidget(scroll);
    into->addWidget(box, stretch);
    if (area)
        *area = scroll;
    return column;
}

QPushButton *push(const Act &act)
{
    auto *button = new QPushButton(act.label);
    button->setEnabled(act.enabled);
    // Enter presses a focused button, as Space does.
    button->setAutoDefault(true);
    button->setDefault(act.def);
    button->setMinimumSize(button->sizeHint().width() + 16, 28);
    button->setToolTip(richPlain(act.tip));
    if (act.go)
        QObject::connect(button, &QPushButton::clicked, button, act.go, Qt::QueuedConnection);
    return button;
}

// Amber words. Inside a list the foreground role is another one, so it is named.
void warnColour(QLabel *label)
{
    label->setForegroundRole(QPalette::WindowText);
    QPalette p = label->palette();
    p.setColor(QPalette::WindowText, moodColour(p, Mood::Warn));
    label->setPalette(p);
}

// Fusion draws the circle of an unchecked radio button from the window colour,
// which hardly shows on a dark page.
QRadioButton *radioButton(const QString &words = QString())
{
    auto *radio = new QRadioButton(words);
    QPalette p = radio->palette();
    const QColor window = p.color(QPalette::Window), ink = p.color(QPalette::WindowText);
    if (window.lightness() < 128)
        p.setColor(QPalette::Window, QColor((window.red() + 2 * ink.red()) / 3, (window.green() + 2 * ink.green()) / 3,
                                            (window.blue() + 2 * ink.blue()) / 3));
    radio->setPalette(p);
    return radio;
}

QLabel *wrapped(const QString &words)
{
    return text(words, true);
}

// A path may break after any of its slashes.
QString breakable(QString words)
{
    return words.replace(QLatin1Char('/'), QStringLiteral("/\u200b"));
}

QHBoxLayout *actionRow(const QList<Act> &actions)
{
    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    row->addStretch();
    for (const Act &act : actions)
        row->addWidget(push(act));
    return row;
}

// A title and the line under it.
void top(QVBoxLayout *column, const QString &title, const QString &body)
{
    auto *both = new QVBoxLayout;
    both->setSpacing(3);
    QLabel *head = heading(title);
    head->setWordWrap(true);
    both->addWidget(head);
    if (!body.isEmpty())
        both->addWidget(dim(wrapped(body)));
    column->addLayout(both);
}

// Moving the keyboard back to where it was when the page is drawn again.
struct Focus {
    explicit Focus(const QWidget *page)
    {
        QWidget *has = QApplication::focusWidget();
        if (has && page->isAncestorOf(has))
            if (auto *button = qobject_cast<QAbstractButton *>(has))
                label = button->text(), name = button->accessibleName(), had = true;
    }
    void restore(QWidget *page, QWidget *fallback) const
    {
        if (had)
            for (QAbstractButton *button : page->findChildren<QAbstractButton *>())
                if (button->isVisibleTo(page) && button->isEnabled() && button->text() == label && button->accessibleName() == name) {
                    button->setFocus();
                    return;
                }
        if (fallback)
            fallback->setFocus();
    }
    QString label, name;
    bool had = false;
};

QPushButton *defaultButton(QWidget *page)
{
    for (QPushButton *button : page->findChildren<QPushButton *>())
        if (button->isDefault() && button->isEnabled() && button->isVisibleTo(page))
            return button;
    return nullptr;
}

void margins(QVBoxLayout *column)
{
    column->setContentsMargins(28, 22, 28, 20);
    column->setSpacing(14);
}

} // namespace

QString wordsIn(const QWidget *widget)
{
    QStringList all;
    for (QWidget *child : widget->findChildren<QWidget *>()) {
        if (!child->isVisibleTo(widget))
            continue;
        if (auto *label = qobject_cast<QLabel *>(child))
            all << label->text();
        else if (auto *button = qobject_cast<QAbstractButton *>(child)) {
            all << button->text();
            // A choice of the BLOODLOSS look draws what it says about itself.
            if (bloodLook())
                all << button->accessibleDescription();
        }
        else if (auto *bands = dynamic_cast<Bands *>(child))
            all << bands->words();
    }
    return all.join(QLatin1Char('\n'));
}

QPushButton *buttonIn(const QWidget *widget, const QString &label, int nth)
{
    for (QPushButton *button : widget->findChildren<QPushButton *>())
        if (button->text() == label && button->isVisibleTo(widget) && nth-- == 0)
            return button;
    return nullptr;
}

// ---------------------------------------------------------------- A and B

HomePage::HomePage(QWidget *parent)
    : Page(parent)
{
}

void HomePage::show(const HomeModel &m)
{
    const Focus focus(this);
    const int scrolled = scroll_ ? scroll_->verticalScrollBar()->value() : 0;
    bar_ = nullptr;
    step_ = amount_ = notes_ = nullptr;
    QVBoxLayout *column = fresh();
    if (bloodLook()) {
        drawBlood(column, m);
        if (scroll_)
            scroll_->verticalScrollBar()->setValue(scrolled);
        focus.restore(this, defaultButton(this));
        return;
    }
    margins(column);
    top(column, m.title, m.body);

    bands_ = new Bands;
    bands_->setModel(m.bands);
    column->addWidget(bands_);

    // No empty box.
    if (m.panel == HomeModel::List && m.notices.isEmpty() && m.rows.isEmpty() && !m.looking) {
        scroll_ = nullptr;
        column->addStretch(1);
    } else {
        QScrollArea *area = nullptr;
        QVBoxLayout *list = scrollBox(column, 1, &area);
        scroll_ = area;
        rows(list, m);
    }
    column->addLayout(actionRow(m.actions));
    // The row keeps its height when it holds nothing, so the list does not jump.
    if (m.actions.isEmpty())
        column->addSpacing(QPushButton(QStringLiteral("x")).sizeHint().height());
    if (scroll_)
        scroll_->verticalScrollBar()->setValue(scrolled);
    focus.restore(this, defaultButton(this));
}

void HomePage::rows(QVBoxLayout *list, const HomeModel &m)
{
    bool first = true;
    auto separate = [&] {
        if (!first)
            list->addWidget(new Line);
        first = false;
    };

    for (const NoticeModel &notice : m.notices) {
        separate();
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 6, 0, 6);
        row->setSpacing(14);
        auto *words = new QVBoxLayout;
        words->setSpacing(0);
        QLabel *title = strong(notice.title);
        title->setWordWrap(true);
        if (notice.warn)
            warnColour(title);
        words->addWidget(title);
        for (const QString &line : notice.words)
            words->addWidget(wrapped(line));
        row->addLayout(words, 1);
        for (const Act &act : notice.actions)
            row->addWidget(push(act), 0, Qt::AlignTop);
        list->addLayout(row);
    }

    if (m.panel == HomeModel::Empty) {
        list->addStretch();
        auto *title = strong(m.emptyTitle);
        title->setAlignment(Qt::AlignCenter);
        title->setWordWrap(true);
        list->addWidget(title);
        list->addSpacing(4);
        QLabel *words = wrapped(m.emptyWords);
        words->setAlignment(Qt::AlignCenter);
        words->setMaximumWidth(540);
        auto *middle = new QHBoxLayout;
        middle->addStretch();
        middle->addWidget(words, 100);
        middle->addStretch();
        list->addLayout(middle);
        list->addStretch();
        return;
    }

    if (m.panel == HomeModel::Copy) {
        list->addStretch();
        auto *middle = new QVBoxLayout;
        middle->setSpacing(8);
        step_ = strong(m.copyWords);
        step_->setWordWrap(true);
        middle->addWidget(step_);
        bar_ = new CopyBar;
        middle->addWidget(bar_);
        auto *under = new QHBoxLayout;
        notes_ = dim(wrapped(QString()));
        under->addWidget(notes_, 1);
        amount_ = text(QString());
        under->addWidget(amount_, 0, Qt::AlignTop);
        middle->addLayout(under);
        auto *row = new QHBoxLayout;
        row->addStretch();
        auto *held = new QWidget;
        held->setLayout(middle);
        held->setMaximumWidth(580);
        row->addWidget(held, 100);
        row->addStretch();
        list->addLayout(row);
        list->addStretch();
        progress(m.percent, m.copyStep, m.copyNotes);
        return;
    }

    for (const RowModel &r : m.rows) {
        separate();
        auto *line = new QWidget;
        line->setMinimumHeight(48);
        auto *row = new QHBoxLayout(line);
        row->setContentsMargins(0, 4, 0, 4);
        row->setSpacing(14);
        row->addWidget(new Mark(r.letter, r.byHand));
        auto *words = new QVBoxLayout;
        words->setSpacing(0);
        auto *name = new MiddleLabel(r.name);
        QFont bold = name->font();
        bold.setBold(true);
        name->setFont(bold);
        words->addWidget(name);
        words->addWidget(wrapped(r.what));
        row->addLayout(words, 1);
        if (!r.openLabel.isEmpty()) {
            auto *open = push({r.openLabel, r.toggle});
            open->setAccessibleName(tr("%1: %2").arg(r.openLabel, r.name));
            row->addWidget(open);
        }
        if (!r.sides.isEmpty()) {
            QLabel *keep = strong(tr("Keep one:"));
            warnColour(keep);
            row->addWidget(keep);
        }
        QList<QRadioButton *> below;
        if (!r.sides.isEmpty()) {
            const bool stacked = !r.sides.first().detail.isEmpty();
            auto *group = new QButtonGroup(line);
            for (const RowModel::Side &side : r.sides) {
                QRadioButton *radio = radioButton(side.text);
                radio->setChecked(side.on);
                radio->setAccessibleName(tr("Keep %1, %2").arg(r.name, side.text + QLatin1Char(' ') + side.detail).trimmed());
                group->addButton(radio);
                QObject::connect(radio, &QRadioButton::clicked, this, side.pick);
                if (stacked)
                    below << radio;
                else
                    row->addWidget(radio);
            }
        } else {
            QLabel *where = text(r.where);
            where->setMinimumWidth(110);
            row->addWidget(where);
        }
        list->addWidget(line);
        for (int i = 0; i < below.size(); ++i) {
            auto *choice = new QHBoxLayout;
            choice->setContentsMargins(46, 0, 0, 6);
            choice->setSpacing(12);
            choice->addWidget(below[i], 0, Qt::AlignTop);
            auto *detail = new ClickLabel(breakable(r.sides[i].detail));
            detail->setFocusPolicy(Qt::NoFocus);
            detail->setWordWrap(true);
            connect(detail, &ClickLabel::clicked, below[i], &QRadioButton::click);
            choice->addWidget(detail, 1);
            list->addLayout(choice);
        }
        if (r.open) {
            auto *box = new QFrame;
            box->setFrameShape(QFrame::Box);
            box->setBackgroundRole(QPalette::AlternateBase);
            box->setAutoFillBackground(true);
            QPalette p = box->palette();
            p.setColor(QPalette::WindowText, p.color(QPalette::Mid));
            box->setPalette(p);
            auto *lines = new QVBoxLayout(box);
            lines->setContentsMargins(12, 4, 12, 4);
            lines->setSpacing(2);
            for (const auto &l : r.lines) {
                auto *one = new QHBoxLayout;
                one->setSpacing(12);
                const QColor ink = list->parentWidget()->palette().color(QPalette::WindowText);
                if (!l.first.isEmpty()) {
                    QLabel *side = strong(l.first);
                    side->setFixedWidth(14);
                    QPalette sp = side->palette();
                    sp.setColor(QPalette::WindowText, sp.color(QPalette::Link));
                    side->setPalette(sp);
                    one->addWidget(side, 0, Qt::AlignTop);
                }
                QLabel *code = text(breakable(l.second), true);
                code->setFont(fixedFont());
                QPalette cp = code->palette();
                cp.setColor(QPalette::WindowText, ink);
                code->setPalette(cp);
                one->addWidget(code, 1);
                lines->addLayout(one);
            }
            auto *indent = new QHBoxLayout;
            indent->setContentsMargins(46, 0, 0, 6);
            indent->addWidget(box);
            list->addLayout(indent);
        }
    }

    if (m.looking) {
        separate();
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 14, 0, 14);
        row->setSpacing(14);
        row->addWidget(new Spinner);
        row->addWidget(wrapped(tr("Looking for changes made by hand...")), 1);
        list->addLayout(row);
    }
    list->addStretch();
}

void HomePage::progress(int percent, const QString &step, const QStringList &notes)
{
    if (!bar_)
        return;
    step_->setText(step);
    if (auto *copy = qobject_cast<CopyBar *>(bar_)) {
        copy->setPercent(percent);
    } else {
        bar_->setRange(0, percent < 0 ? 0 : 100);
        bar_->setValue(qMin(percent, 100));
    }
    amount_->setText(percent < 0 ? QString() : tr("%1%").arg(percent));
    notes_->setText(notes.join(QLatin1Char('\n')));
}

QString HomePage::mainButton() const
{
    for (QPushButton *button : findChildren<QPushButton *>())
        if (button->isDefault() && button->isVisibleTo(this))
            return button->text();
    return QString();
}

int HomePage::percentShown() const
{
    return bar_ && bar_->maximum() > 0 ? bar_->value() : -1;
}

void HomePage::showProblem(const QString &problem, const QString &details, bool asAdministrator, const std::function<void()> &again)
{
    bands_ = nullptr;
    bar_ = nullptr;
    QVBoxLayout *column = fresh();
    if (bloodLook()) {
        bloodProblem(column, problem, details, asAdministrator, again);
        return;
    }
    margins(column);
    auto *buttons = new QHBoxLayout;
    QPushButton *main;
    if (asAdministrator) {
        // No fault: recab reads the boot entries, which this person may not.
        top(column, tr("A and B"), QString());
        column->addWidget(wrapped(tr("Recab shows the two root partitions of this computer, A and B: the one you are "
                                     "using and the other one. It asks for the administrator password to read them.")));
        main = push({tr("Read both roots"), again, true});
        buttons->addWidget(main);
    } else {
        top(column, tr("A and B could not be read"), QString());
        column->addWidget(wrapped(problem));
        main = push({tr("Try again"), again, true});
        buttons->addWidget(main);
        buttons->addWidget(copyForAgentButton([details] { return details; }));
    }
    buttons->addStretch();
    column->addLayout(buttons);
    column->addStretch();
    main->setFocus(); // so that Enter presses it
}

QString HomePage::pageText() const
{
    return wordsIn(this);
}

QPushButton *HomePage::button(const QString &label) const
{
    return buttonIn(this, label);
}

// ---------------------------------------------------------------- Settings of both

SettingsPage::SettingsPage(QWidget *parent)
    : Page(parent)
{
}

namespace {

void settingList(QVBoxLayout *column, const QList<SettingRow> &rows, const QString &empty, bool looking,
                 const QList<Act> &actions)
{
    auto *box = new Box;
    auto *list = new QVBoxLayout(box);
    list->setContentsMargins(17, 1, 17, 1);
    list->setSpacing(0);
    bool first = true;
    auto separate = [&] {
        if (!first)
            list->addWidget(new Line);
        first = false;
    };
    for (const SettingRow &r : rows) {
        separate();
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 7, 0, 7);
        row->setSpacing(14);
        auto *words = new QVBoxLayout;
        words->setSpacing(0);
        auto *name = new MiddleLabel(r.name);
        QFont bold = name->font();
        bold.setBold(true);
        name->setFont(bold);
        words->addWidget(name);
        words->addWidget(new MiddleLabel(r.words));
        row->addLayout(words, 1);
        if (!r.label.isEmpty()) {
            QPushButton *b = push({r.label, r.go});
            b->setEnabled(r.enabled);
            b->setAccessibleName(QObject::tr("%1: %2").arg(r.label, r.name));
            row->addWidget(b);
        }
        list->addLayout(row);
    }
    if (looking) {
        separate();
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 14, 0, 14);
        row->setSpacing(14);
        row->addWidget(new Spinner);
        row->addWidget(text(QObject::tr("Looking for changed settings..."), true), 1);
        list->addLayout(row);
    } else if (rows.isEmpty()) {
        separate();
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 10, 0, 10);
        row->setSpacing(8);
        row->addWidget(text(empty, true), 1);
        for (const Act &act : actions)
            row->addWidget(push(act));
        list->addLayout(row);
    }
    column->addWidget(box);
}

} // namespace

void SettingsPage::show(const SettingsModel &m)
{
    const Focus focus(this);
    const int scrolled = scroll_ ? scroll_->verticalScrollBar()->value() : 0;
    QVBoxLayout *column = fresh();
    if (bloodLook()) {
        drawBlood(column, m);
        scroll_->verticalScrollBar()->setValue(scrolled);
        focus.restore(this, defaultButton(this));
        return;
    }
    margins(column);
    top(column, tr("A and B use the same settings"),
        tr("Starting the other one does not undo a setting, and does not bring back a deleted document."));

    scroll_ = new QScrollArea;
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setFocusPolicy(Qt::NoFocus);
    auto *inside = new QWidget;
    auto *sections = new QVBoxLayout(inside);
    sections->setContentsMargins(0, 0, 0, 0);
    sections->setSpacing(8);
    for (const QString &note : m.notes)
        sections->addWidget(wrapped(note));
    if (!m.notes.isEmpty())
        sections->addSpacing(8);
    sections->addWidget(strong(tr("Saved settings")));
    settingList(sections, m.saved, m.savedEmpty, false, {});
    sections->addSpacing(10);
    sections->addWidget(strong(tr("Changed on this computer")));
    settingList(sections, m.changed, m.changedEmpty, m.looking, m.changedActions);
    sections->addStretch();
    scroll_->setWidget(inside);
    column->addWidget(scroll_, 1);
    column->addLayout(actionRow({m.save}));
    scroll_->verticalScrollBar()->setValue(scrolled);
    focus.restore(this, defaultButton(this));
}

QString SettingsPage::pageText() const
{
    return wordsIn(this);
}

QPushButton *SettingsPage::button(const QString &label, int nth) const
{
    return buttonIn(this, label, nth);
}

// ---------------------------------------------------------------- Updates

UpdatesPage::UpdatesPage(ReleaseCheck *check, QWidget *parent)
    : Page(parent)
    , check_(check)
{
    auto *escape = new QShortcut(Qt::Key_Escape, this);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &UpdatesPage::back);
}

void UpdatesPage::show(const QString &other, const QString &doneVersion, const QString &doneNote, bool busy)
{
    const Focus focus(this);
    QVBoxLayout *column = fresh();
    if (bloodLook()) {
        drawBlood(column, other, doneVersion, doneNote, busy);
        focus.restore(this, card_->actionButton() ? card_->actionButton() : card_->checkButton());
        return;
    }
    margins(column);
    top(column, tr("Updates"),
        tr("A new release of the whole system goes into %1. The root you are using is not changed.").arg(other));
    card_ = new ReleaseCard(check_);
    card_->setMaximumWidth(640);
    card_->setAction(tr("Put release %1 into %2").arg(QStringLiteral("%1"), other));
    card_->setInstalledNotRunning(doneVersion, doneNote);
    card_->setBusy(busy);
    connect(card_, &ReleaseCard::actionClicked, this, &UpdatesPage::install, Qt::QueuedConnection);
    column->addWidget(card_);
    const ReleaseState &release = check_->state();
    column->addStretch();
    QList<Act> actions{{tr("Back"), [this] { emit back(); }}};
    if (release.kind == ReleaseState::UpToDate && release.whole() && !release.installedVersion.isEmpty())
        actions << Act{tr("Reinstall %1").arg(release.installedVersion), [this] { emit reinstall(); }, false, !busy};
    column->addLayout(actionRow(actions));
    QPushButton *main = card_->actionButton() ? card_->actionButton() : card_->checkButton();
    focus.restore(this, main);
}

QString UpdatesPage::pageText() const
{
    return wordsIn(this);
}

QPushButton *UpdatesPage::button(const QString &label) const
{
    return buttonIn(this, label);
}

// ---------------------------------------------------------------- Output

OutputPage::OutputPage(QWidget *parent)
    : Page(parent)
{
    auto *escape = new QShortcut(Qt::Key_Escape, this);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &OutputPage::back);
}

void OutputPage::show(const QString &title, const QString &words, const QStringList &output, bool failed, bool stopped)
{
    words_ = words;
    output_ = output.join(QLatin1Char('\n'));
    QVBoxLayout *column = fresh();
    offers_ = nullptr;
    if (bloodLook()) {
        drawBlood(column, title, words, failed && !stopped);
        return;
    }
    margins(column);
    Panel *verdict;
    if (failed) {
        verdict = new Verdict;
        verdict->setFrameShape(QFrame::NoFrame);
    } else {
        verdict = new Panel;
    }
    QLabel *head = strong(title);
    head->setWordWrap(true);
    verdict->column()->addWidget(head);
    verdict->column()->addWidget(wrapped(words));
    // A long reason scrolls, so that the buttons stay in the window.
    auto *reason = new QScrollArea;
    reason->setFrameShape(QFrame::NoFrame);
    reason->setWidgetResizable(true);
    auto *holder = new QWidget;
    auto *top = new QVBoxLayout(holder);
    top->setContentsMargins(0, 0, 0, 0);
    top->addWidget(verdict);
    top->addStretch();
    reason->setWidget(holder);
    reason->setFocusPolicy(Qt::NoFocus);
    column->addWidget(reason, 2);

    auto *around = new QHBoxLayout;
    around->addWidget(strong(tr("Output")));
    around->addStretch();
    QPushButton *copy = copyForAgentButton([this] { return outputText(); });
    copy->setAutoDefault(true);
    around->addWidget(copy);
    column->addLayout(around);
    auto *view = new QPlainTextEdit;
    view->setReadOnly(true);
    view->setPlainText(output_);
    view->setLineWrapMode(QPlainTextEdit::NoWrap);
    view->setFont(fixedFont());
    view->setTabChangesFocus(true);
    view->setAccessibleName(tr("Output"));
    column->addWidget(view, 3);

    buttons_ = actionRow({{tr("Back"), [this] { emit back(); }, true}});
    column->addLayout(buttons_);
    buttonIn(this, tr("Back"))->setFocus();
}

QPushButton *OutputPage::offer(const QString &words)
{
    auto *button = push({words, nullptr});
    if (offers_) {
        button->setParent(offers_);
        button->show();
        return button;
    }
    buttons_->insertWidget(buttons_->count() - 1, button);
    return button;
}

QString OutputPage::outputText() const
{
    return words_.isEmpty() ? output_ : tr("%1\n\n%2").arg(words_, output_);
}

QString OutputPage::pageText() const
{
    return wordsIn(this);
}

QPushButton *OutputPage::button(const QString &label) const
{
    return buttonIn(this, label);
}
