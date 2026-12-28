#include "blood.h"

#include "look.h"
#include "style.h"

#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QHash>
#include <QPainter>
#include <QPalette>
#include <QPixmapCache>
#include <QSettings>
#include <QStandardPaths>
#include <QSvgRenderer>

namespace {
bool on = false;
}

bool bloodLook()
{
    return on;
}

namespace blood {

bool wanted(const QString &look)
{
    if (!look.isEmpty())
        return look == QLatin1String("blood");
    QFile file(QStringLiteral("/etc/os-release"));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    for (QByteArray line : file.readAll().split('\n')) {
        line = line.trimmed();
        if (line.startsWith("ID="))
            return line.mid(3).replace('"', "").replace('\'', "") == "bloodloss";
    }
    return false;
}

void apply()
{
    on = true;
    for (const char *file : {"Mono", "MonoMedium", "Text", "Tall"})
        QFontDatabase::addApplicationFont(QStringLiteral(":/blood/fonts/%1.ttf").arg(QLatin1String(file)));

    QPalette p;
    auto all = [&p](QPalette::ColorRole role, const QColor &colour) { p.setColor(role, colour); };
    all(QPalette::Window, black);
    all(QPalette::WindowText, bone);
    all(QPalette::Base, black);
    all(QPalette::AlternateBase, black);
    all(QPalette::Text, bone);
    all(QPalette::Button, black);
    all(QPalette::ButtonText, bone);
    all(QPalette::BrightText, bone);
    all(QPalette::Highlight, bone);
    all(QPalette::HighlightedText, black);
    all(QPalette::Link, bone);
    all(QPalette::LinkVisited, soft);
    all(QPalette::PlaceholderText, grey);
    all(QPalette::ToolTipBase, black);
    all(QPalette::ToolTipText, soft);
    all(QPalette::Light, line);
    all(QPalette::Midlight, line);
    all(QPalette::Mid, line);
    all(QPalette::Dark, line);
    all(QPalette::Shadow, black);
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, QColor(0x6f, 0x69, 0x65));
    QApplication::setStyle(new BloodStyle);
    QApplication::setPalette(p);

    QApplication::setFont(read(16));
    for (const char *type : {"QAbstractButton", "QLineEdit", "QComboBox", "QMenu", "QAbstractItemView", "QHeaderView", "QTabBar",
                             "QPlainTextEdit"})
        QApplication::setFont(mono(16), type);
    QApplication::setFont(read(15), "QTipLabel");
}

namespace {
QFont font(const QStringList &families, qreal px)
{
    QFont font(families);
    // In points, so that letters follow the desktop's own setting for them.
    font.setPointSizeF(px * 0.75);
    return font;
}
} // namespace

QFont mono(qreal px, bool medium)
{
    QFont f = font({QStringLiteral("BloodLoss Mono"), QStringLiteral("JetBrains Mono"), QStringLiteral("monospace")}, px);
    f.setStyleHint(QFont::Monospace);
    if (medium)
        f.setWeight(QFont::Medium);
    return f;
}

bool isMono(const QFont &font)
{
    return !font.families().isEmpty() && font.families().first() == QLatin1String("BloodLoss Mono");
}

QFont read(qreal px)
{
    return font({QStringLiteral("BloodLoss Text"), QStringLiteral("Inter"), QStringLiteral("sans-serif")}, px);
}

QFont tall(qreal px)
{
    return font({QStringLiteral("BloodLoss Tall"), QStringLiteral("serif")}, px);
}

QString small(const QString &words)
{
    QString out = words;
    for (qsizetype at = 0; at < out.size();) {
        // One word: from a space to the next.
        qsizetype end = at;
        while (end < out.size() && !out[end].isSpace())
            ++end;
        qsizetype from = at, to = end;
        while (from < to && out[from].isPunct() && out[from] != QLatin1Char('/'))
            ++from;
        while (to > from && out[to - 1].isPunct() && out[to - 1] != QLatin1Char('/'))
            --to;
        // Only an ordinary word is written small: not "A", "GIMP", "LevitateOS", a path or a file name.
        bool ordinary = to - from > 1 && out[from].isUpper();
        for (qsizetype i = from + 1; ordinary && i < to; ++i)
            ordinary = out[i].isLower() || out[i] == QLatin1Char('\'') || out[i] == QChar(0x2019);
        if (ordinary)
            out[from] = out[from].toLower();
        at = end + 1;
    }
    return out;
}

// ---------------------------------------------------------------- Pictures

namespace {

const QHash<QString, const char *> &lines()
{
    static const QHash<QString, const char *> table = {
        {"folder", "M3 6h6l2 2.5h10V19H3z"},
        {"chat", "M4 5h16v11H11l-4 4v-4H4z M8 9h8 M8 12.5h5"},
        {"term", "M3 5h18v14H3z M7 9.5l3 2.5-3 2.5 M12 15h5"},
        {"jar", "M8 3h8v3H8z M7 6h10v0c1.5 1 2 2 2 3.5V20H5V9.5C5 8 5.5 7 7 6z M5 13h14"},
        {"hearts", "M9 18C5 14.5 3 12.5 3 10a3 3 0 0 1 6-1 3 3 0 0 1 6 1c0 2.5-2 4.5-6 8z M15.5 7.2A3 3 0 0 1 21 10c0 2.5-2 4.5-6 8"},
        {"sliders", "M3 7h10 M17 7h4 M3 17h4 M11 17h10 M15 5v4 M9 15v4"},
        {"home", "M4 11l8-7 8 7v9H4z"},
        {"doc", "M6 3h9l4 4v14H6z M9 11h7 M9 15h7"},
        {"down", "M12 4v11 M7.5 11l4.5 4.5 4.5-4.5 M4 20h16"},
        {"trash", "M4 7h16 M9 7V4h6v3 M6 7l1 13h10l1-13"},
        {"up", "M6 14l6-5 6 5"},
        {"open", "M6 10l6 5 6-5"},
        {"x", "M6 6l12 12 M18 6L6 18"},
        {"search", "M11 4a7 7 0 1 1 0 14 7 7 0 0 1 0-14z M16 16l5 5"},
        {"lock", "M6 11h12v9H6z M8.5 11V8a3.5 3.5 0 0 1 7 0v3"},
        {"re", "M19 12a7 7 0 1 1-2.5-5.4 M17 3v4h-4"},
        {"bell", "M6 17V11a6 6 0 0 1 12 0v6z M4 17h16 M10 20h4"},
        {"bt", "M7 7.5l10 9-5 4.5V3l5 4.5-10 9"},
        {"plus", "M12 5v14 M5 12h14"},
        {"web", "M12 3a9 9 0 1 1 0 18 9 9 0 0 1 0-18z M3 12h18 M12 3c5 5 5 13 0 18 M12 3c-5 5-5 13 0 18"},
        {"check", "M5 13l4.5 4.5L19 7"},
        {"pic", "M3 5h18v14H3z M3 16l5-5 4 4 3-3 6 5"},
        {"brush", "M14 4l6 6-8 8H6v-6z"},
        {"user", "M12 4a4 4 0 1 1 0 8 4 4 0 0 1 0-8z M4 21c1-5 4-6.5 8-6.5s7 1.5 8 6.5"},
        {"key", "M8 8a4 4 0 1 1 0 8 4 4 0 0 1 0-8z M12 12h9v4 M17 12v3"},
        {"copy", "M8 8h12v12H8z M16 8V4H4v12h4"},
    };
    return table;
}

} // namespace

QPixmap icon(const QString &name, int px, const QColor &colour, qreal ratio)
{
    const QString key = QStringLiteral("blood-icon/%1/%2/%3/%4").arg(name).arg(px).arg(colour.name()).arg(ratio);
    QPixmap picture;
    if (QPixmapCache::find(key, &picture))
        return picture;
    const char *path = lines().value(name, nullptr);
    if (!path)
        return picture;
    picture = QPixmap(QSize(px, px) * ratio);
    picture.fill(Qt::transparent);
    const QString svg = QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\"><path d=\"%1\" fill=\"none\" "
                                       "stroke=\"%2\" stroke-width=\"%3\" stroke-linejoin=\"round\" stroke-linecap=\"round\"/></svg>")
                            .arg(QLatin1String(path), colour.name(), name == QLatin1String("check") && px < 18 ? "2.6" : "1.6");
    QPainter painter(&picture);
    QSvgRenderer(svg.toUtf8()).render(&painter);
    painter.end();
    picture.setDevicePixelRatio(ratio);
    QPixmapCache::insert(key, picture);
    return picture;
}

QPixmap dots(const QString &name, int px, qreal ratio)
{
    const QString key = QStringLiteral("blood-dots/%1/%2/%3").arg(name).arg(px).arg(ratio);
    QPixmap picture;
    if (QPixmapCache::find(key, &picture))
        return picture;
    const QImage art(QStringLiteral(":/blood/art/%1.png").arg(name));
    if (art.isNull())
        return picture;
    const int times = qMax(1, int(px * ratio / qMax(art.width(), art.height())));
    picture = QPixmap::fromImage(art.scaled(art.size() * times, Qt::IgnoreAspectRatio, Qt::FastTransformation));
    picture.setDevicePixelRatio(ratio);
    QPixmapCache::insert(key, picture);
    return picture;
}

QString programArt(const QString &name, const QString &category)
{
    // The same things the icon theme "Blood" draws for these programs.
    static const QHash<QString, QString> programs = [] {
        const QList<QPair<QString, QStringList>> sets = {
            {"lens", {"ripgrep", "fd", "fzf", "kfind", "krunner"}},
            {"papers", {"onlyoffice", "libreoffice", "okular"}},
            {"cube", {"blender"}},
            {"palette", {"krita", "gimp", "kolourpaint"}},
            {"thermometer", {"htop"}},
            {"compass", {"inkscape"}},
            {"die", {"steam"}},
            {"camera", {"obs-studio", "obs", "mpv", "vlc", "haruna", "dragonplayer"}},
            {"table", {"plasma", "lxqt"}},
            {"books", {"desktop-libs", "desktop-runtime", "lib32"}},
            {"keys", {"kwalletmanager", "lockscreen", "login-screen"}},
            {"parcel", {"ark", "lxqt-archiver"}},
            {"folder", {"dolphin", "pcmanfm-qt"}},
            {"ear", {"claude-code", "codex", "opencode", "pi", "muse", "antigravity"}},
            {"jar", {"recipe", "rec-apps"}},
            {"two-hearts", {"recab"}},
            {"sieve", {"filelight", "disk", "recdirstat"}},
            {"hammer", {"konsole", "qterminal", "yakuake"}},
            {"eye", {"gwenview", "koko", "lximage-qt"}},
            {"pen", {"vim", "kate", "kwrite", "micro", "mousepad"}},
            {"stethoscope", {"btop", "resources", "plasma-systemmonitor", "qps"}},
            {"inner-ear", {"elisa", "juk", "audio", "pavucontrol-qt", "spotify"}},
            {"world", {"firefox", "chrome", "chromium", "falkon"}},
        };
        QHash<QString, QString> table;
        for (const auto &set : sets)
            for (const QString &program : set.second)
                table.insert(program, set.first);
        return table;
    }();
    static const QHash<QString, QString> kinds = {{"office", "papers"}, {"chat", "ear"}, {"web", "world"},
                                                  {"media", "camera"}, {"graphics", "palette"}, {"games", "die"}};
    const QString art = programs.value(name.toLower());
    return art.isEmpty() ? kinds.value(category) : art;
}

bool still()
{
    if (pictureMode())
        return true;
    // Plasma's own switch: Animation speed at "Instant".
    static const bool off = [] {
        const QString file = QStandardPaths::locate(QStandardPaths::GenericConfigLocation, QStringLiteral("kdeglobals"));
        return !file.isEmpty()
               && QSettings(file, QSettings::IniFormat).value(QStringLiteral("KDE/AnimationDurationFactor"), 1.0).toDouble() <= 0;
    }();
    return off;
}

} // namespace blood
