#include "look.h"

#include "blood/blood.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFont>
#include <QPalette>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStyleFactory>
#include <QTimer>

#include <cstdio>
#include <pwd.h>
#include <unistd.h>

void takeLook(const QString &look)
{
    if constexpr (bloodBuilt) {
        if (blood::wanted(look)) {
            blood::apply();
            return;
        }
    }
    if (!look.isEmpty())
        applyLook(look);
}

void applyLook(const QString &look)
{
    const bool acorn = look == QLatin1String("acorn");
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    QFont font("Noto Sans");
    font.setPointSizeF(10);
    QApplication::setFont(font);

    // These values are copies of each variant's `[look.dark]` in
    // `distro/variants/<id>/distro.toml` of the LevitateOS repo; change them
    // there first. Both distros start dark: LevitateOS in its green, AcornOS
    // in its brown.
    struct Colours {
        const char *surface, *raised, *sunken, *text, *secondary, *muted, *rule, *hairline, *accent, *onAccent,
            *highlight, *button, *bevel, *deep, *shadow, *band;
    };
    static const Colours levitate = {"#14221A", "#1D2D24", "#0D1711", "#F2EEE4", "#BAC5B7", "#9AA89D", "#3A4B40",
                                     "#2A3B31", "#C7D9BA", "#14221A", "#E4CBA6", "#1D2D24", "#4A5E51", "#0A120D",
                                     "#050A07", "#214438"};
    static const Colours acornDark = {"#1F1711", "#2B2019", "#150F0A", "#F2EEE4", "#CDBFAE", "#A89886", "#4D3D30",
                                 "#382B21", "#E4CBA6", "#1F1711", "#C7D9BA", "#2B2019", "#5E4B3B", "#0F0A07",
                                 "#070402", "#644532"};
    const Colours &c = acorn ? acornDark : levitate;

    QPalette p;
    auto set = [&p](QPalette::ColorRole role, const char *colour) { p.setColor(role, QColor(colour)); };
    set(QPalette::Window, c.surface);
    set(QPalette::WindowText, c.text);
    set(QPalette::Base, c.raised);
    set(QPalette::AlternateBase, c.sunken);
    set(QPalette::Text, c.text);
    set(QPalette::Button, c.button);
    set(QPalette::ButtonText, c.text);
    set(QPalette::Highlight, c.accent);
    set(QPalette::HighlightedText, c.onAccent);
    set(QPalette::Link, c.accent);
    set(QPalette::LinkVisited, c.highlight);
    set(QPalette::PlaceholderText, c.muted);
    set(QPalette::ToolTipBase, c.raised);
    set(QPalette::ToolTipText, c.text);
    set(QPalette::Light, c.bevel);
    set(QPalette::Midlight, c.hairline);
    set(QPalette::Mid, c.rule);
    set(QPalette::Dark, c.deep);
    set(QPalette::Shadow, c.shadow);
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, QColor(c.muted));
    QApplication::setPalette(p);
    // The OS's band colour, which no palette role carries (`[look.dark] band`).
    qApp->setProperty("levitate.band", QColor(c.band));
}

void settle(int milliseconds)
{
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

bool waitFor(const std::function<bool()> &holds, int seconds)
{
    QElapsedTimer clock;
    clock.start();
    const qint64 limit = qint64(qMax(seconds * 3, 60)) * 1000;
    while (!holds() && clock.elapsed() < limit)
        settle(50);
    const bool held = holds();
    settle(150);
    return held;
}

namespace {
bool inPictureMode = false; // set by guardPictureMode (stories only)
}

bool pictureMode()
{
    return inPictureMode;
}

#ifndef LEVITATE_NO_STORIES
int guardPictureMode(const QString &program, const QStringList &programs, const QStringList &mayBeEmpty)
{
    QStringList named{"HOME", "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME", "XDG_RUNTIME_DIR"};
    named << programs;
    const QStringList &empty = mayBeEmpty;
    QStringList missing;
    for (const QString &name : std::as_const(named))
        if (qEnvironmentVariable(name.toLatin1().constData()).isEmpty())
            missing << name;
    for (const QString &name : std::as_const(empty))
        if (!qEnvironmentVariableIsSet(name.toLatin1().constData()))
            missing << name;
    QString sentence;
    if (!missing.isEmpty())
        sentence = QStringLiteral("%1 --shots would reach this computer for real, so it does not start. Name these in the "
                                  "environment first, each a stand-in or a folder of scratch space (the root helper may be "
                                  "named empty): %2. The README of the app has the command.")
                       .arg(program, missing.join(QStringLiteral(", ")));
    const passwd *entry = getpwuid(getuid());
    if (sentence.isEmpty() && entry && QDir::cleanPath(qEnvironmentVariable("HOME")) == QDir::cleanPath(QString::fromLocal8Bit(entry->pw_dir)))
        sentence = QStringLiteral("%1 --shots would write into your own home folder, so it does not start. Point HOME and the "
                                  "XDG folders into a folder of scratch space.")
                       .arg(program);
    if (!sentence.isEmpty()) {
        fprintf(stderr, "%s\n", qPrintable(sentence));
        return 2;
    }
    inPictureMode = true;
    return 0;
}

void guardRefuses(const std::function<void(const QString &, bool)> &expect, const QString &folder, const QString &mustName)
{
    // Bare: no stand-in named, nothing but what a shell needs.
    QProcessEnvironment bare;
    bare.insert(QStringLiteral("PATH"), qEnvironmentVariable("PATH"));
    bare.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    const QString pictures = QDir(folder).filePath("refused-pictures");
    QDir(pictures).removeRecursively();
    QProcess process;
    process.setProcessEnvironment(bare);
    process.start(QCoreApplication::applicationFilePath(), {"--shots", pictures});
    process.waitForFinished(120000);
    const QString said = QString::fromUtf8(process.readAllStandardError());
    expect(QStringLiteral("guard: a bare --shots refuses to start, with exit code 2 (%1)").arg(process.exitCode()),
           process.exitStatus() == QProcess::NormalExit && process.exitCode() == 2);
    expect(QStringLiteral("guard: it says what is missing in a sentence (%1)").arg(said.trimmed().left(120)),
           said.contains(QStringLiteral("would reach this computer for real")) && said.contains(mustName));
    expect(QStringLiteral("guard: and it started nothing (no folder for pictures)"), !QDir(pictures).exists());
}
#endif
