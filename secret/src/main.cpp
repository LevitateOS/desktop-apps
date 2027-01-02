// recsecret-ask: small password prompt helper for recsecret.
// Receives only plain-text caller process name and store label (never a secret).
// Writes each entered password line to stdout and reads "ok\n" or "wrong\n" on stdin,
// so wrong passwords keep the same window open (Q2) without a lockout.
#include <QApplication>
#include <QByteArray>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSocketNotifier>
#include <QString>
#include <QVBoxLayout>

#include <cerrno>
#include <cstring>
#include <unistd.h>
#include <sys/prctl.h>
#include <sys/resource.h>

#include "look.h"
#include "parts.h"

namespace {

void wipeString(QString &s) {
    if (!s.isEmpty()) {
        s.fill(QChar(0));
        s.clear();
    }
}

void wipeBytes(QByteArray &b) {
    if (!b.isEmpty()) {
        explicit_bzero(b.data(), static_cast<size_t>(b.size()));
        b.clear();
    }
}

QString sanitizeLabel(const QString &raw, const QString &fallback) {
    QString out;
    out.reserve(qMin(raw.size(), static_cast<qsizetype>(64)));
    for (const QChar ch : raw) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7f)
            continue;
        out.append(ch);
        if (out.size() >= 64)
            break;
    }
    out = out.trimmed();
    return out.isEmpty() ? fallback : out;
}

void hardenProcess() {
    prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    rlimit zero{0, 0};
    setrlimit(RLIMIT_CORE, &zero);
}

class AskDialog : public QDialog {
public:
    AskDialog(const QString &caller, const QString &store, bool otherPassword)
        : QDialog(nullptr) {
        setWindowTitle(QStringLiteral("Password store"));
        setModal(true);
        setMinimumWidth(420);

        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(20, 18, 20, 18);
        root->setSpacing(12);

        QLabel *title = heading(otherPassword
            ? QStringLiteral("Old password needed")
            : QStringLiteral("Unlock password store"));
        root->addWidget(title);

        QString detailText;
        if (otherPassword) {
            detailText = QStringLiteral(
                "Your login password does not open the %1 store. Enter the old password once to update it.\n"
                "Requested by: %2")
                .arg(store, caller);
        } else {
            detailText = QStringLiteral(
                "%1 asked to open the %2 password store.")
                .arg(caller, store);
        }
        auto *detail = text(detailText, true);
        detail->setTextFormat(Qt::PlainText);
        root->addWidget(detail);

        input_ = new QLineEdit(this);
        input_->setEchoMode(QLineEdit::Password);
        input_->setPlaceholderText(otherPassword
            ? QStringLiteral("Old password")
            : QStringLiteral("Password"));
        root->addWidget(input_);

        error_ = text(QString(), true);
        error_->setTextFormat(Qt::PlainText);
        error_->setVisible(false);
        root->addWidget(error_);

        auto *buttons = new QHBoxLayout();
        buttons->addStretch(1);
        cancelBtn_ = new QPushButton(QStringLiteral("Cancel"), this);
        cancelBtn_->setAutoDefault(false);
        cancelBtn_->setDefault(false);
        unlockBtn_ = new QPushButton(QStringLiteral("Unlock"), this);
        unlockBtn_->setDefault(true);
        buttons->addWidget(cancelBtn_);
        buttons->addWidget(unlockBtn_);
        root->addLayout(buttons);

        connect(cancelBtn_, &QPushButton::clicked, this, [this]() {
            wipeInput();
            reject();
        });
        connect(unlockBtn_, &QPushButton::clicked, this, [this]() { submit(); });
        connect(input_, &QLineEdit::returnPressed, this, [this]() { submit(); });

        notifier_ = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, this);
        connect(notifier_, &QSocketNotifier::activated, this, [this]() { readReply(); });
    }

    ~AskDialog() override {
        wipeInput();
    }

private:
    void wipeInput() {
        QString cur = input_->text();
        wipeString(cur);
        input_->clear();
    }

    void submit() {
        if (waiting_) return;
        QString pw = input_->text();
        QByteArray utf8 = pw.toUtf8();
        wipeString(pw);
        utf8.append('\n');

        waiting_ = true;
        // Keep input_ enabled & focused (read-only) so disabling it mid-Return
        // never shifts focus onto Cancel and triggers reject().
        input_->setReadOnly(true);
        unlockBtn_->setEnabled(false);
        error_->setVisible(false);

        const char *data = utf8.constData();
        ssize_t left = utf8.size();
        while (left > 0) {
            ssize_t n = ::write(STDOUT_FILENO, data, static_cast<size_t>(left));
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0) {
                wipeBytes(utf8);
                wipeInput();
                reject();
                return;
            }
            data += n;
            left -= n;
        }
        wipeBytes(utf8);
    }

    void readReply() {
        char buf[256];
        ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf) - 1);
        if (n <= 0) {
            wipeInput();
            reject();
            return;
        }
        buf[n] = '\0';
        replyBuf_.append(buf, static_cast<int>(n));
        explicit_bzero(buf, sizeof(buf));

        int nl = replyBuf_.indexOf('\n');
        if (nl < 0) return;

        QByteArray line = replyBuf_.left(nl).trimmed();
        replyBuf_.remove(0, nl + 1);

        if (line == "ok") {
            wipeInput();
            accept();
            return;
        }

        // Q2: wrong password keeps the window open and shows a plain message.
        waiting_ = false;
        wipeInput();
        input_->setReadOnly(false);
        unlockBtn_->setEnabled(true);
        input_->setFocus();
        error_->setText(QStringLiteral("That password did not open the store. Try again."));
        QPalette pal = error_->palette();
        pal.setColor(QPalette::WindowText, moodColour(palette(), Mood::Bad));
        error_->setPalette(pal);
        error_->setVisible(true);
    }

    QLineEdit *input_ = nullptr;
    QLabel *error_ = nullptr;
    QPushButton *cancelBtn_ = nullptr;
    QPushButton *unlockBtn_ = nullptr;
    QSocketNotifier *notifier_ = nullptr;
    QByteArray replyBuf_;
    bool waiting_ = false;
};

}  // namespace

int main(int argc, char *argv[]) {
    hardenProcess();
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("recsecret-ask"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Password prompt helper for recsecret"));
    parser.addHelpOption();
    QCommandLineOption callerOpt(QStringLiteral("caller"), QStringLiteral("Calling program name"), QStringLiteral("NAME"), QStringLiteral("A program"));
    QCommandLineOption storeOpt(QStringLiteral("store"), QStringLiteral("Store label"), QStringLiteral("LABEL"), QStringLiteral("Login"));
    QCommandLineOption modeOpt(QStringLiteral("mode"), QStringLiteral("Prompt mode: unlock or other-password"), QStringLiteral("MODE"), QStringLiteral("unlock"));
    QCommandLineOption lookOpt(QStringLiteral("look"), QStringLiteral("Optional palette look"), QStringLiteral("LOOK"), QString());
    parser.addOption(callerOpt);
    parser.addOption(storeOpt);
    parser.addOption(modeOpt);
    parser.addOption(lookOpt);
    parser.process(app);

    takeLook(parser.value(lookOpt));

    const QString caller = sanitizeLabel(parser.value(callerOpt), QStringLiteral("A program"));
    const QString store = sanitizeLabel(parser.value(storeOpt), QStringLiteral("Login"));
    const bool otherPassword = (parser.value(modeOpt) == QStringLiteral("other-password"));

    AskDialog dlg(caller, store, otherPassword);
    return dlg.exec() == QDialog::Accepted ? 0 : 1;
}
