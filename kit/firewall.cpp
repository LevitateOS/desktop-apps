#include "firewall.h"

#include "blood/blocks.h"
#include "parts.h"
#include "progpath.h"
#include "run.h"

#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

namespace {

constexpr int ColumnWidth = 760;

// A long run without a space may break, so that it never widens the page.
QString breakable(const QString &words)
{
    static const QRegularExpression run(QStringLiteral("(\\S{24})(?=\\S)"));
    QString out = words;
    return out.replace(run, QStringLiteral("\\1\u200b"));
}

// Every label of this page: somebody else's words are never read as markup.
QLabel *plain(const QString &words)
{
    QLabel *label = text(QString(), true);
    label->setTextFormat(Qt::PlainText);
    label->setText(breakable(words));
    return label;
}

QLabel *bold(const QString &words)
{
    if (bloodLook()) {
        QLabel *label = strong(breakable(words));
        label->setWordWrap(true);
        return label;
    }
    QLabel *label = plain(words);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

QLabel *title(const QString &words)
{
    QLabel *label = heading(QString());
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setText(breakable(words));
    return label;
}

// `from` of an opening, in the words of the three choices.
QString fromWords(const QJsonValue &from)
{
    if (from.isArray()) {
        QStringList addresses;
        for (const QJsonValue &one : from.toArray())
            addresses << one.toString();
        return QObject::tr("Only %1").arg(addresses.join(QStringLiteral(", ")));
    }
    const QString word = from.toString();
    if (word == QLatin1String("anywhere"))
        return QObject::tr("Everyone");
    if (word == QLatin1String("private"))
        return QObject::tr("Private addresses");
    if (word == QLatin1String("multicast"))
        return QObject::tr("Discovery on the network");
    return word;
}

QString openingWords(const QJsonObject &o)
{
    return QStringLiteral("%1 \u00b7 %2 \u00b7 %3").arg(o["port"].toString(), fromWords(o["from"]), o["why"].toString());
}

// The `next` of an answer: what it says, and the command under it.
void nextSteps(QVBoxLayout *column, const QJsonArray &next)
{
    for (const QJsonValue &value : next) {
        const QJsonObject step = value.toObject();
        column->addWidget(plain(step["say"].toString()));
        if (const QString command = step["command"].toString(); !command.isEmpty())
            column->addWidget(dim(plain(command)));
    }
}

// The answer as one object, or an empty one.
QJsonObject answerOf(const Run *run)
{
    return QJsonDocument::fromJson(run->answer()).object();
}

// pkexec's own exits: the dialog was closed, or the password was not accepted.
bool refused(const Run *run)
{
    return run->exitCode() == 126 || run->exitCode() == 127;
}

QString copyText(const QStringList &arguments, const QString &said)
{
    return QStringLiteral("recfirewall %1\n%2").arg(arguments.join(QLatin1Char(' ')), said.trimmed());
}

// A title over a box of rows.
QVBoxLayout *section(QVBoxLayout *column, const QString &name)
{
    if (bloodLook())
        return blood::section(column, name);
    column->addSpacing(6);
    column->addWidget(bold(name));
    auto *panel = new Panel;
    panel->column()->setContentsMargins(16, 12, 16, 12);
    column->addWidget(panel);
    return panel->column();
}

// When rows were last looked at, where the status above no longer says it.
void lookedLine(QVBoxLayout *list, const QDateTime &at)
{
    list->addWidget(dim(plain(QObject::tr("Looked at %1.").arg(QLocale().toString(at.time(), QLocale::ShortFormat)))));
}

// One row: what it is, a line under it, and what can be done.
void row(QVBoxLayout *list, const QString &head, const QString &under, QPushButton *button)
{
    if (list->count() > 0)
        list->addWidget(rule());
    auto *line = new QHBoxLayout;
    line->setSpacing(14);
    auto *words = new QVBoxLayout;
    words->setSpacing(2);
    words->addWidget(bold(head));
    if (!under.isEmpty())
        words->addWidget(dim(plain(under)));
    line->addLayout(words, 1);
    if (button)
        line->addWidget(button, 0, Qt::AlignVCenter);
    list->addLayout(line);
}

QPushButton *push(const QString &words, const QString &name, const std::function<void()> &go)
{
    auto *button = new QPushButton(words);
    button->setObjectName(name);
    // "Close 8096/tcp" says which row; the "fw-" names are for the checks only.
    if (!name.startsWith(QLatin1String("fw-")))
        button->setAccessibleName(name);
    button->setAutoDefault(true);
    // Queued: what is done may draw the page again, and the button with it.
    QObject::connect(button, &QPushButton::clicked, button, go, Qt::QueuedConnection);
    return button;
}

QLineEdit *field(const QString &name, const QString &hint, QString *keep, const QString &accessible)
{
    auto *edit = new QLineEdit(*keep);
    edit->setObjectName(name);
    edit->setPlaceholderText(hint);
    edit->setAccessibleName(accessible);
    QObject::connect(edit, &QLineEdit::textChanged, edit, [keep](const QString &now) { *keep = now; });
    return edit;
}

} // namespace

QString FirewallPage::program()
{
    return toolPath("RECFIREWALL_BIN", {"/usr/bin/recfirewall"});
}

bool FirewallPage::available()
{
    const QFileInfo file(program());
    return file.isFile() && file.isExecutable();
}

FirewallPage::FirewallPage(const QString &rootHelper, QWidget *parent)
    : QWidget(parent)
    , rootHelper_(rootHelper)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    scroll_ = new QScrollArea;
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setFocusPolicy(Qt::NoFocus);
    outer->addWidget(scroll_);
    draw();
}

// ---------------------------------------------------------------- Running

void FirewallPage::start(const QStringList &arguments, bool asRoot, const QString &waiting,
                         const std::function<void(Run *, bool, const QJsonObject &)> &then)
{
    const bool helper = asRoot && !rootHelper_.isEmpty();
    // Argument lists only: no shell sees any of these words.
    run_ = helper ? new Run(rootHelper_, QStringList{program()} + arguments, this) : new Run(program(), arguments, this);
    // A password dialog may stand open for a while; a change waits for the service.
    run_->setTimeLimit(asRoot ? 420 : 60, tr("recfirewall gave no answer. It may still be running."));
    waiting_ = waiting;
    connect(run_, &Run::finished, this, [this, then](bool ok) {
        Run *run = run_;
        run_ = nullptr;
        waiting_.clear();
        run->deleteLater();
        same_ = false;
        then(run, ok, answerOf(run));
        // A reading that changed nothing leaves the page, and a button being
        // pressed, as they are.
        if (!same_ || drawnBusy_)
            draw();
        // What was pressed while the state was being read.
        if (const auto later = std::exchange(later_, nullptr))
            later();
    });
    run_->start();
    if (asRoot)
        draw();
}

bool FirewallPage::waits(const std::function<void()> &press)
{
    if (run_ && reading_)
        later_ = press;
    return run_ != nullptr;
}

void FirewallPage::read(bool stale)
{
    if (run_)
        return;
    reading_ = true;
    const QJsonObject before = state_;
    const QString failed = failure_;
    const bool looked = rulesLooked_;
    const auto compare = [=, this] {
        same_ = !stale && state_ == before && failure_ == failed && rulesLooked_ == looked;
    };
    start({"state", "--json"}, false, QString(), [this, compare](Run *run, bool ok, const QJsonObject &answer) {
        reading_ = false;
        if (!ok || !answer["open"].isArray()) {
            failure_ = run->problem().isEmpty() ? tr("recfirewall state gave no answer.") : run->problem();
            state_ = QJsonObject();
            compare();
            return;
        }
        failure_.clear();
        QJsonObject now = answer;
        rulesLooked_ = false;
        // What only the administrator sees stays as it was last looked at.
        if (lookedAt_.isValid()) {
            for (const char *key : {"other_rules", "refused_lately"})
                if (now[QLatin1String(key)].isNull())
                    now[QLatin1String(key)] = state_.value(QLatin1String(key));
            QJsonArray open = now["open"].toArray(), before = state_.value(QLatin1String("open")).toArray();
            bool same = open.size() == before.size();
            for (qsizetype i = 0; same && i < open.size(); ++i)
                same = openingWords(open[i].toObject()) == openingWords(before[i].toObject());
            // The word on the rules holds only while the file says the same.
            if (same && now["active"].toString() == QLatin1String("unknown") && !now.contains("file_mistake")) {
                rulesLooked_ = true;
                for (const char *key : {"active", "reason", "next", "locked", "message"})
                    now[QLatin1String(key)] = state_.value(QLatin1String(key));
            }
        }
        state_ = now;
        compare();
    });
}

void FirewallPage::refresh()
{
    if (run_ || view_ != View::List)
        return;
    const bool noticed = !notice_.isEmpty();
    notice_.clear();
    if (state_.isEmpty())
        failure_.clear();
    read(noticed);
    if (state_.isEmpty())
        draw();
}

void FirewallPage::look()
{
    if (waits([this] { look(); }))
        return;
    notice_.clear();
    start({"state", "--json"}, true, tr("Waiting for the administrator password..."),
          [this](Run *run, bool ok, const QJsonObject &answer) {
              if (ok && answer["open"].isArray()) {
                  failure_.clear();
                  state_ = answer;
                  lookedAt_ = QDateTime::currentDateTime();
                  rulesLooked_ = true;
              } else if (refused(run)) {
                  notice_ = tr("The administrator password was not given. Nothing was looked at.");
              } else {
                  notice_ = run->problem().isEmpty() ? tr("recfirewall state gave no answer.") : run->problem();
              }
          });
}

void FirewallPage::check()
{
    if (waits([this] { check(); }))
        return;
    QStringList arguments{"check"};
    if (const QString port = checkPort_.trimmed(); !port.isEmpty())
        arguments << port;
    if (const QString from = checkFrom_.trimmed(); !from.isEmpty())
        arguments << QStringLiteral("--from=") + from;
    arguments << "--json";
    checkAnswer_ = checkError_ = QJsonObject();
    checkNotice_.clear();
    start(arguments, true, tr("Waiting for the administrator password..."),
          [this, arguments](Run *run, bool ok, const QJsonObject &answer) {
              checkCopy_ = copyText(arguments, QString::fromUtf8(run->answer()) + run->problem());
              if (ok && answer.contains("cause"))
                  checkAnswer_ = answer;
              else if (answer["error"].isObject())
                  checkError_ = answer["error"].toObject();
              else if (refused(run))
                  checkNotice_ = tr("The administrator password was not given. Nothing was checked.");
              else
                  checkError_ = QJsonObject{{"message", tr("recfirewall gave no answer.")}};
              focusCheck_ = true;
          });
}

void FirewallPage::openForm(const QString &port)
{
    action_ = QStringLiteral("open");
    port_ = port;
    // Nothing is picked beforehand: `from` has no default.
    from_.clear();
    addresses_.clear();
    why_.clear();
    error_ = QJsonObject();
    notice_.clear();
    view_ = View::Form;
    draw();
}

QStringList FirewallPage::changeArguments() const
{
    QStringList arguments{"change", action_};
    if (const QString port = port_.trimmed(); !port.isEmpty())
        arguments << port;
    if (action_ == QLatin1String("open")) {
        const QString from = from_ == QLatin1String("list") ? addresses_.trimmed() : from_;
        if (!from_.isEmpty())
            arguments << QStringLiteral("--from=") + from;
        if (!why_.trimmed().isEmpty())
            arguments << QStringLiteral("--why=") + why_.trimmed();
    }
    return arguments;
}

void FirewallPage::preview(const QString &action)
{
    if (waits([this, action] { preview(action); }))
        return;
    action_ = action;
    fromForm_ = view_ == View::Form;
    const QStringList arguments = changeArguments() + QStringList{"--preview", "--by", "person", "--json"};
    error_ = QJsonObject();
    notice_.clear();
    start(arguments, false, QString(), [this, arguments](Run *run, bool ok, const QJsonObject &answer) {
        errorCopy_ = copyText(arguments, QString::fromUtf8(run->answer()) + run->problem());
        if (ok && answer.contains("after")) {
            preview_ = answer;
            view_ = View::Preview;
            return;
        }
        error_ = answer["error"].isObject() ? answer["error"].toObject()
                                            : QJsonObject{{"message", tr("recfirewall gave no answer.")}};
        // An error of a close has no form to be shown on.
        if (!fromForm_) {
            preview_ = QJsonObject();
            view_ = View::Preview;
        }
    });
}

void FirewallPage::change()
{
    if (run_)
        return;
    const QStringList arguments = changeArguments() + QStringList{"--by", "person", "--json"};
    error_ = QJsonObject();
    notice_.clear();
    start(arguments, true, tr("Waiting for the administrator password, then for the rules to be loaded..."),
          [this, arguments](Run *run, bool ok, const QJsonObject &answer) {
              errorCopy_ = copyText(arguments, QString::fromUtf8(run->answer()) + run->problem());
              if (ok && answer.contains("after")) {
                  notice_ = answer["message"].toString();
                  view_ = View::List;
                  QTimer::singleShot(0, this, [this] { read(); });
              } else if (answer["error"].isObject()) {
                  error_ = answer["error"].toObject();
              } else if (refused(run)) {
                  notice_ = tr("The administrator password was not given. Nothing was changed.");
              } else {
                  error_ = QJsonObject{{"message", run->problem().isEmpty() ? tr("recfirewall gave no answer.") : run->problem()}};
              }
          });
}

void FirewallPage::leave()
{
    if (run_)
        return;
    view_ = View::List;
    error_ = QJsonObject();
    notice_.clear();
    draw();
}

void FirewallPage::reset()
{
    state_ = preview_ = error_ = checkAnswer_ = checkError_ = QJsonObject();
    lookedAt_ = QDateTime();
    rulesLooked_ = false;
    notice_.clear();
    failure_.clear();
    checkPort_.clear();
    checkFrom_.clear();
    checkNotice_.clear();
    view_ = View::List;
    draw();
}

void FirewallPage::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && view_ != View::List && !run_) {
        leave();
        return;
    }
    QWidget::keyPressEvent(event);
}

// ---------------------------------------------------------------- Drawing

void FirewallPage::draw()
{
    // Where the keyboard was and how far down the page was, across the redraw.
    QString focused;
    if (QWidget *focus = focusWidget(); focus && isAncestorOf(focus))
        focused = focus->objectName();
    const bool sameView = drawn_ == view_ && body_;
    const int scrolled = sameView ? scroll_->verticalScrollBar()->value() : 0;
    drawn_ = view_;
    drawnBusy_ = run_ != nullptr;

    body_ = new QWidget;
    auto *wide = new QHBoxLayout(body_);
    wide->setContentsMargins(28, 20, 28, 16);
    auto *inside = new QWidget;
    inside->setMaximumWidth(ColumnWidth);
    if (bloodLook()) {
        wide->setContentsMargins(32, 22, 32, 20);
        inside->setMaximumWidth(1000);
    }
    auto *column = new QVBoxLayout(inside);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(8);
    wide->addWidget(inside, 100);
    wide->addStretch(1);

    if (view_ == View::Form)
        drawForm(column);
    else if (view_ == View::Preview)
        drawPreview(column);
    else
        drawList(column);
    column->addStretch();

    if (QWidget *old = scroll_->takeWidget()) {
        // A click inside the old body may still be on the stack.
        old->hide();
        old->deleteLater();
    }
    scroll_->setWidget(body_);
    scroll_->verticalScrollBar()->setValue(scrolled);
    if (!focused.isEmpty())
        if (auto *again = body_->findChild<QWidget *>(focused))
            again->setFocus();
    if (focusCheck_ && view_ == View::List) {
        focusCheck_ = false;
        // Once the page has its size.
        QTimer::singleShot(50, this, [this] {
            if (auto *end = body_->findChild<QWidget *>(QStringLiteral("fw-check-end")))
                scroll_->ensureWidgetVisible(end, 0, 16);
        });
    }
}

QPushButton *FirewallPage::lookButton(const QString &name)
{
    QPushButton *button = push(tr("Look"), name, [this] { look(); });
    button->setEnabled(!run_);
    return button;
}

void FirewallPage::drawStatus(QVBoxLayout *column)
{
    const QString active = state_.value(QLatin1String("active")).toString();
    const bool unlooked = active == QLatin1String("unknown") && !rulesLooked_;
    const bool wrong = active == QLatin1String("differs") || active == QLatin1String("missing");
    auto *card = new Card(wrong ? Card::Wrong : Card::Plain);
    QVBoxLayout *inside = card->column();
    inside->setSpacing(6);
    const QString message = state_.value(QLatin1String("message")).toString();
    inside->addWidget(plain(message));
    if (!unlooked && active != QLatin1String("matches")) {
        if (const QString reason = state_.value(QLatin1String("reason")).toString(); !reason.isEmpty() && !message.contains(reason))
            inside->addWidget(plain(reason));
    }
    for (const QJsonValue &left : state_.value(QLatin1String("left_from_firewalld")).toArray())
        inside->addWidget(plain(left.toString()));
    if (!unlooked)
        nextSteps(inside, state_.value(QLatin1String("next")).toArray());

    auto *line = new QHBoxLayout;
    if (unlooked)
        line->addWidget(dim(plain(tr("Whether these rules are active: not looked at yet."))), 1);
    else if (rulesLooked_)
        line->addWidget(dim(plain(tr("Looked at %1.").arg(QLocale().toString(lookedAt_.time(), QLocale::ShortFormat)))), 1);
    if (unlooked || rulesLooked_) {
        line->addWidget(lookButton(QStringLiteral("fw-look-status")));
        inside->addLayout(line);
    } else {
        delete line;
    }
    column->addWidget(card);
}

void FirewallPage::drawList(QVBoxLayout *column)
{
    // The count only where the rules are known to be the file's: otherwise more
    // or less may be open than the file says.
    QString named = tr("Firewall");
    if (failure_.isEmpty() && state_.value(QLatin1String("active")).toString() == QLatin1String("matches")) {
        const qsizetype count = state_.value(QLatin1String("open")).toArray().size();
        named = count == 0   ? tr("Nothing is open")
                : count == 1 ? tr("1 opening")
                             : tr("%1 openings").arg(count);
    }
    column->addWidget(title(named));
    if (!waiting_.isEmpty())
        column->addWidget(bold(waiting_));
    if (!notice_.isEmpty()) {
        auto *card = new Card(Card::On);
        card->setObjectName(QStringLiteral("fw-notice"));
        card->column()->addWidget(plain(notice_));
        column->addWidget(card);
    }
    if (!failure_.isEmpty()) {
        drawError(column, copyText({"state", "--json"}, failure_), QJsonObject{{"message", failure_}});
        return;
    }
    if (state_.isEmpty()) {
        column->addWidget(dim(plain(tr("Asking recfirewall what may reach this computer."))));
        column->addWidget(progressBar(360));
        return;
    }
    drawStatus(column);
    if (bloodLook()) {
        drawDoors(column);
        drawRefused(column);
        return;
    }

    // ---- Open
    QVBoxLayout *open = section(column, tr("Open"));
    const QJsonArray openings = state_.value(QLatin1String("open")).toArray();
    if (openings.isEmpty())
        open->addWidget(plain(tr("Nothing is open.")));
    for (const QJsonValue &value : openings) {
        const QJsonObject o = value.toObject();
        const QString port = o["port"].toString(), listening = o["listening"].toString();
        const QString program = listening.isEmpty() ? tr("Nothing uses this now")
                                : listening == QLatin1String("unknown")
                                    ? tr("A program listens there; this account cannot see which")
                                    : tr("Program: %1").arg(listening);
        QPushButton *close = push(tr("Close..."), QStringLiteral("Close %1").arg(port), [this, port] {
            port_ = port;
            preview(QStringLiteral("close"));
        });
        close->setEnabled(!run_);
        row(open, o["why"].toString(),
            QStringLiteral("%1 \u00b7 %2 \u00b7 %3").arg(port, fromWords(o["from"]), program), close);
    }
    auto *more = new QHBoxLayout;
    QPushButton *another = push(tr("Open..."), QStringLiteral("fw-open"), [this] { openForm(QString()); });
    another->setAccessibleName(tr("Open a port"));
    another->setEnabled(!run_);
    more->addStretch();
    more->addWidget(another);
    open->addWidget(rule());
    open->addLayout(more);

    // ---- Wants to be reached
    const QJsonArray closed = state_.value(QLatin1String("listening_but_closed")).toArray();
    if (!closed.isEmpty()) {
        QVBoxLayout *list = section(column, tr("Wants to be reached"));
        for (const QJsonValue &value : closed) {
            const QJsonObject c = value.toObject();
            const QString port = c["port"].toString(), program = c["program"].toString();
            QPushButton *go = push(tr("Open..."), QStringLiteral("Open %1").arg(port), [this, port] { openForm(port); });
            go->setEnabled(!run_);
            row(list, program == QLatin1String("unknown") ? tr("A program this account cannot see") : program,
                tr("%1 \u00b7 closed to the network").arg(port), go);
        }
    }

    drawRefused(column);
}

// What was refused, what other programs opened, and the check of one device.
void FirewallPage::drawRefused(QVBoxLayout *column)
{
    // ---- Refused in the last hour
    const QJsonValue refusedLately = state_.value(QLatin1String("refused_lately"));
    if (refusedLately.isNull() || !refusedLately.toArray().isEmpty()) {
        QVBoxLayout *list = section(column, tr("Refused in the last hour"));
        if (refusedLately.isNull())
            row(list, tr("Not looked at yet"), QString(), lookButton(QStringLiteral("fw-look-refused")));
        if (!refusedLately.isNull() && !rulesLooked_ && lookedAt_.isValid())
            lookedLine(list, lookedAt_);
        for (const QJsonValue &value : refusedLately.toArray()) {
            const QJsonObject r = value.toObject();
            const QString address = r["address"].toString(), port = r["port"].toString();
            QPushButton *why = push(tr("Why?"), QStringLiteral("Why %1 %2").arg(address, port), [this, address, port] {
                checkPort_ = port;
                checkFrom_ = address;
                checkAnswer_ = checkError_ = QJsonObject();
                checkNotice_.clear();
                focusCheck_ = true;
                draw();
                if (auto *go = body_->findChild<QPushButton *>(QStringLiteral("fw-check")))
                    go->setFocus(Qt::OtherFocusReason);
            });
            why->setEnabled(!run_);
            const int times = r["times"].toInt();
            row(list, address,
                QStringLiteral("%1 \u00b7 %2").arg(port, times == 1 ? tr("once") : tr("%1 times").arg(times)), why);
        }
    }

    // ---- Opened by other programs: to read only
    const QJsonValue others = state_.value(QLatin1String("other_rules"));
    QList<QPair<QString, QString>> published;
    for (const QJsonValue &value : others.toArray()) {
        const QJsonObject t = value.toObject();
        QStringList ports;
        for (const QJsonValue &port : t["ports"].toArray())
            ports << port.toString();
        if (!ports.isEmpty())
            published << qMakePair(t["program"].toString().isEmpty() ? t["table"].toString() : t["program"].toString(),
                                   ports.join(QStringLiteral(", ")));
    }
    if (others.isNull() || !published.isEmpty()) {
        QVBoxLayout *list = section(column, tr("Opened by other programs"));
        if (others.isNull())
            row(list, tr("Not looked at yet"), QString(), lookButton(QStringLiteral("fw-look-others")));
        if (!others.isNull() && !rulesLooked_ && lookedAt_.isValid())
            lookedLine(list, lookedAt_);
        for (const auto &one : std::as_const(published))
            row(list, one.first, one.second, nullptr);
    }

    drawCheck(column);
}

void FirewallPage::drawCheck(QVBoxLayout *column)
{
    QVBoxLayout *inside = section(column, tr("A device cannot connect"));
    auto *line = new QHBoxLayout;
    line->setSpacing(10);
    QLineEdit *port = field(QStringLiteral("fw-check-port"), tr("Port, such as 8096/tcp"), &checkPort_, tr("Port"));
    QLineEdit *from = field(QStringLiteral("fw-check-from"), tr("Device's address, if known"), &checkFrom_,
                            tr("Address of the device, if known"));
    QPushButton *go = push(tr("Check"), QStringLiteral("fw-check"), [this] { check(); });
    go->setEnabled(!run_);
    connect(port, &QLineEdit::returnPressed, go, &QPushButton::click);
    connect(from, &QLineEdit::returnPressed, go, &QPushButton::click);
    line->addWidget(port, 2);
    line->addWidget(from, 3);
    line->addWidget(go);
    inside->addLayout(line);
    if (!checkNotice_.isEmpty())
        inside->addWidget(plain(checkNotice_));
    if (!checkError_.isEmpty())
        drawError(inside, checkCopy_, checkError_);
    if (!checkAnswer_.isEmpty()) {
        inside->addWidget(rule());
        inside->addWidget(plain(checkAnswer_["message"].toString()));
        if (checkAnswer_["cause"].toString() == QLatin1String("no_opening")) {
            const QString wanted = checkAnswer_["port"].toString();
            auto *after = new QHBoxLayout;
            QPushButton *open = push(tr("Open..."), QStringLiteral("fw-check-open"), [this, wanted] { openForm(wanted); });
            open->setAccessibleName(tr("Open %1").arg(wanted));
            open->setEnabled(!run_);
            after->addStretch();
            after->addWidget(open);
            inside->addLayout(after);
        }
    }
    auto *end = new QWidget;
    end->setObjectName(QStringLiteral("fw-check-end"));
    end->setFixedHeight(1);
    column->addWidget(end);
}

void FirewallPage::drawError(QVBoxLayout *column, const QString &copy, const QJsonObject &error)
{
    auto *card = new Card(Card::Wrong);
    card->column()->setSpacing(6);
    card->column()->addWidget(bold(error["message"].toString()));
    nextSteps(card->column(), error["next"].toArray());
    auto *line = new QHBoxLayout;
    QPushButton *button = copyForAgentButton([copy] { return copy; });
    button->setObjectName(QStringLiteral("fw-copy"));
    button->setAutoDefault(true);
    line->addWidget(button);
    line->addStretch();
    card->column()->addLayout(line);
    column->addWidget(card);
}

void FirewallPage::drawForm(QVBoxLayout *column)
{
    column->addWidget(title(tr("Open a port")));

    column->addWidget(bold(tr("Port")));
    QLineEdit *port = field(QStringLiteral("fw-port"), tr("Such as 8096/tcp, 53/udp or 6000-6010/tcp"), &port_, tr("Port"));
    column->addWidget(port);

    column->addSpacing(6);
    column->addWidget(bold(tr("From where")));
    auto *panel = new Panel;
    panel->column()->setSpacing(4);
    const struct {
        const char *key;
        QString name, words;
    } choices[] = {
        {"private", tr("Private addresses"), tr("Devices on the network you are in, also in a caf\u00e9")},
        {"anywhere", tr("Everyone"), tr("Every network this computer is in, also the internet if it reaches you")},
        {"list", tr("Only these addresses"), QString()},
    };
    QLineEdit *addresses = field(QStringLiteral("fw-addresses"), tr("Such as 192.168.1.20, 10.8.0.0/24"), &addresses_,
                                 tr("Addresses"));
    for (const auto &choice : choices) {
        const QString key = QString::fromLatin1(choice.key);
        auto *radio = new QRadioButton(choice.name);
        radio->setObjectName(QStringLiteral("fw-from-") + key);
        radio->setChecked(from_ == key);
        // Fusion rings the empty circle in a darker shade of the window colour,
        // which a dark desktop hides: ring it in a shade of the text colour.
        {
            QPalette p = radio->palette();
            const QColor ground = p.color(QPalette::Window), ink = p.color(QPalette::WindowText);
            if (ground.lightness() < 128) {
                p.setColor(QPalette::Window, QColor((ground.red() + 2 * ink.red()) / 3, (ground.green() + 2 * ink.green()) / 3,
                                                    (ground.blue() + 2 * ink.blue()) / 3));
                radio->setPalette(p);
            }
        }
        connect(radio, &QRadioButton::toggled, this, [this, key](bool on) {
            if (on)
                from_ = key;
        });
        panel->column()->addWidget(radio);
        auto *under = new QHBoxLayout;
        under->setContentsMargins(26, 0, 0, 6);
        if (!choice.words.isEmpty()) {
            under->addWidget(dim(plain(choice.words)), 1);
        } else {
            under->addWidget(addresses, 1);
            connect(addresses, &QLineEdit::textEdited, radio, [radio] { radio->setChecked(true); });
        }
        panel->column()->addLayout(under);
    }
    column->addWidget(panel);

    column->addSpacing(6);
    column->addWidget(bold(tr("What it is for")));
    QLineEdit *why = field(QStringLiteral("fw-why"), tr("Such as: Jellyfin for the television"), &why_, tr("What it is for"));
    column->addWidget(why);

    if (!error_.isEmpty())
        drawError(column, errorCopy_, error_);

    auto *line = new QHBoxLayout;
    line->addWidget(push(tr("Cancel"), QStringLiteral("fw-cancel"), [this] { leave(); }));
    line->addStretch();
    QPushButton *go = push(tr("Show what changes"), QStringLiteral("fw-preview"),
                           [this] { preview(QStringLiteral("open")); });
    go->setDefault(true);
    go->setEnabled(!run_);
    for (QLineEdit *edit : {port, addresses, why})
        connect(edit, &QLineEdit::returnPressed, go, &QPushButton::click);
    line->addWidget(go);
    column->addSpacing(6);
    column->addLayout(line);
}

void FirewallPage::drawPreview(QVBoxLayout *column)
{
    const bool opening = action_ == QLatin1String("open");
    column->addWidget(title(opening ? tr("Open %1?").arg(port_.trimmed()) : tr("Close %1?").arg(port_.trimmed())));
    if (!waiting_.isEmpty())
        column->addWidget(bold(waiting_));
    if (!notice_.isEmpty()) {
        auto *card = new Card(Card::On);
        card->column()->addWidget(plain(notice_));
        column->addWidget(card);
    }
    if (!preview_.isEmpty()) {
        auto *card = new Card(Card::Plain);
        card->column()->addWidget(plain(preview_["message"].toString()));
        // The openings the answer says would go and come.
        QStringList before, after;
        for (const QJsonValue &value : preview_["before"].toArray())
            before << openingWords(value.toObject());
        for (const QJsonValue &value : preview_["after"].toArray())
            after << openingWords(value.toObject());
        QList<QPair<QString, QString>> lines;
        for (const QString &line : std::as_const(before))
            if (!after.contains(line))
                lines << qMakePair(tr("Goes"), line);
        for (const QString &line : std::as_const(after))
            if (!before.contains(line))
                lines << qMakePair(tr("Comes"), line);
        if (!lines.isEmpty())
            card->column()->addWidget(rule());
        for (const auto &line : std::as_const(lines)) {
            auto *both = new QHBoxLayout;
            both->setSpacing(12);
            QLabel *which = dim(plain(line.first));
            which->setFixedWidth(52);
            both->addWidget(which, 0, Qt::AlignTop);
            both->addWidget(plain(line.second), 1);
            card->column()->addLayout(both);
        }
        column->addWidget(card);
    }
    if (!error_.isEmpty())
        drawError(column, errorCopy_, error_);

    auto *line = new QHBoxLayout;
    QPushButton *back = push(fromForm_ ? tr("Back") : tr("Cancel"), QStringLiteral("fw-cancel"), [this] {
        if (run_)
            return;
        if (fromForm_) {
            view_ = View::Form;
            error_ = QJsonObject();
            notice_.clear();
            draw();
        } else {
            leave();
        }
    });
    back->setEnabled(!run_);
    line->addWidget(back);
    line->addStretch();
    if (!preview_.isEmpty()) {
        QPushButton *go = push(opening ? tr("Open it") : tr("Close it"), QStringLiteral("fw-go"), [this] { change(); });
        go->setEnabled(!run_);
        if (bloodLook())
            blood::setKind(go, blood::Kind::Main);
        line->addWidget(go);
    }
    column->addSpacing(6);
    column->addLayout(line);
}

// ---------------------------------------------------------------- For the checks

QString FirewallPage::pageText() const
{
    QStringList all;
    for (QLabel *label : body_->findChildren<QLabel *>())
        all << label->text();
    for (QAbstractButton *button : body_->findChildren<QAbstractButton *>())
        all << button->text();
    QString said = all.join(QLatin1Char('\n'));
    return said.remove(QChar(0x200b));
}

QPushButton *FirewallPage::button(const QString &words, int nth) const
{
    for (QPushButton *button : body_->findChildren<QPushButton *>())
        if ((button->text() == words || button->objectName() == words) && nth-- == 0)
            return button;
    return nullptr;
}
