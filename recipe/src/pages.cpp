#include "pages.h"

#include "installed.h"

#include "blood/blocks.h"
#include "blood/views.h"
#include "client.h"
#include "parts.h"
#include "progpath.h"
#include "words.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QLocale>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QStyledItemDelegate>
#include <QTextBlock>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace {

// A named group on a program's page: a framed panel, in the BLOODLOSS look a name over a line.
QVBoxLayout *group(QVBoxLayout *into, const QString &title)
{
    if (bloodLook()) {
        QVBoxLayout *column = blood::section(into, title);
        column->setSpacing(8);
        return column;
    }
    auto *panel = new Panel;
    panel->column()->addWidget(strong(title));
    into->addWidget(panel);
    return panel->column();
}

// A run's output, in the BLOODLOSS look in a box with its word; and whether it shows.
void addOutput(QVBoxLayout *into, QLabel *title, QPlainTextEdit *view)
{
    if (bloodLook()) {
        blood::Box *box = blood::outputBox(view, title);
        box->setMinimumHeight(140);
        into->addWidget(box, 1);
    } else {
        into->addWidget(title);
        into->addWidget(view, 1);
    }
}

void showOutputOf(QLabel *title, QPlainTextEdit *view, bool on)
{
    title->setVisible(on);
    view->setVisible(on);
    if (bloodLook())
        view->parentWidget()->setVisible(on);
}

// Asked for, the output is under what the page scrolls: it comes into sight.
void reveal(QPlainTextEdit *view, bool on)
{
    if (!bloodLook() || !on)
        return;
    QWidget *box = view->parentWidget();
    QTimer::singleShot(0, box, [box] {
        for (QWidget *at = box->parentWidget(); at; at = at->parentWidget())
            if (auto *area = qobject_cast<QScrollArea *>(at)) {
                area->ensureWidgetVisible(box, 0, 0);
                return;
            }
    });
}

QPushButton *primary(const QString &words)
{
    auto *button = new QPushButton(words);
    button->setDefault(true);
    if (bloodLook())
        blood::setKind(button, blood::Kind::Main);
    return button;
}

// "A, B and C": the shown names of programs, in a sentence.
// A reason as one sentence: it ends with a full stop.
QString sentence(QString reason)
{
    reason = reason.trimmed();
    return reason.endsWith(QLatin1Char('.')) ? reason : reason + QLatin1Char('.');
}

QString namesList(const QStringList &names)
{
    if (names.size() <= 1)
        return names.join(QString());
    return QObject::tr("%1 and %2").arg(QStringList(names.mid(0, names.size() - 1)).join(QObject::tr(", ")), names.last());
}

// The top of a page about one recipe: its picture, name and one line, with
// the page's buttons on the right.
QHBoxLayout *recipeHeader(const Recipe &recipe, const QString &title, QLabel **titleOut = nullptr,
                          const QString &from = QString())
{
    auto *row = new QHBoxLayout;
    row->setSpacing(16);
    row->addWidget(new Tile(recipe.shown(), QString(), 60));
    auto *words = new QVBoxLayout;
    words->setSpacing(1);
    QLabel *name = heading(title);
    if (titleOut)
        *titleOut = name;
    words->addWidget(name);
    words->addWidget(text(recipe.description));
    QString line = recipe.category.isEmpty() ? QObject::tr("Version %1").arg(recipe.version)
                                             : QObject::tr("Version %1 · %2").arg(recipe.version, categoryTitle(recipe.category));
    if (!from.isEmpty())
        line += QObject::tr(" · from %1").arg(from);
    words->addWidget(dim(text(line)));
    row->addLayout(words);
    row->addStretch();
    return row;
}

QLabel *tinted(QLabel *label, Mood mood)
{
    // Inside a Panel (whose background is the view colour) a label's text is the Text role.
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText, moodColour(palette, mood));
    palette.setColor(QPalette::Text, moodColour(palette, mood));
    label->setPalette(palette);
    return label;
}

// "host (port 443)" and the list of them.
QString endpointText(const QString &endpoint)
{
    const qsizetype colon = endpoint.lastIndexOf(':');
    if (colon < 0)
        return endpoint;
    return QObject::tr("%1 (port %2)").arg(endpoint.left(colon), endpoint.mid(colon + 1));
}

QString endpointsText(const QStringList &endpoints)
{
    QStringList shown;
    for (const QString &endpoint : endpoints)
        shown << endpointText(endpoint);
    return shown.join(QObject::tr(", "));
}

// Where an install goes and what that means, said beside the Install button: the place, whether
// it asks for the administrator password, when it is active, and what is not touched.
QString placeSentences(const Catalog &catalog, const Places &places, Place place, bool systemOnly)
{
    const QString password = places.password ? QObject::tr("Asks for the administrator password.")
                                             : QObject::tr("This window makes the change itself; no password is asked.");
    const QString root = catalog.otherRoot.isEmpty() ? QObject::tr("that root") : QObject::tr("root %1").arg(catalog.otherRoot);
    if (places.one)
        return QObject::tr("It goes into the one store this window was started with, the only place this window changes.");
    if (systemOnly)
        // Software of the system itself has no other place: one sentence says why.
        return (catalog.ab ? QObject::tr("It becomes part of the system, so it is written into %1 and is active when %2 is started. "
                                         "The running root is not touched.")
                                 .arg(catalog.otherWords(), root)
                           : QObject::tr("It becomes part of the system, so it is written into this computer's root and is active at "
                                         "once; programs that are already running may need a restart."))
               + QLatin1Char(' ') + password;
    if (place == Place::Me)
        return QObject::tr("For me: into your own folder. It works at once, for you only. No password.");
    if (catalog.ab)
        return QObject::tr("For everyone: written into %1, not into the running root. It becomes active, for everyone, when %2 is "
                           "started. The running root is not touched. %3")
            .arg(catalog.otherWords(), root, password);
    return QObject::tr("For everyone: written into this computer's system. It is active at once; programs that are already running "
                       "may need a restart. %1")
        .arg(password);
}

// One change of what a recipe may use, as `recipe updates` reported it.
QString changeWords(const Change &change)
{
    if (!change.isList()) {
        const QString how = change.kind == QLatin1String("raised")    ? QObject::tr("more than before")
                            : change.kind == QLatin1String("lowered") ? QObject::tr("less than before")
                                                                      : QObject::tr("changed");
        return QObject::tr("%1 → %2 (%3)").arg(Change::amount(change.before), Change::amount(change.after), how);
    }
    const bool network = change.field == QLatin1String("network");
    auto shown = [network](const QStringList &names) { return network ? endpointsText(names) : names.join(QObject::tr(", ")); };
    QStringList parts;
    if (!change.added().isEmpty())
        parts << QObject::tr("New: %1.").arg(shown(change.added()));
    if (!change.removed().isEmpty())
        parts << QObject::tr("No longer: %1.").arg(shown(change.removed()));
    if (!change.stays().isEmpty())
        parts << QObject::tr("As before: %1.").arg(shown(change.stays()));
    return parts.join(QLatin1Char(' '));
}

// The flag shown before an install: proprietary software is chosen knowingly.
QString proprietaryWords(const Recipe &recipe)
{
    return QObject::tr("Proprietary software. Its licence: %1.").arg(recipe.license);
}

QString fetchSentence(const Recipe &recipe)
{
    if (recipe.sources.isEmpty())
        return recipe.needs.network.isEmpty()
                   ? QObject::tr("Nothing is fetched from the network.")
                   : QObject::tr("Fetches over the network, from the hosts listed beside this and no others.");
    QStringList parts;
    for (const Source &source : recipe.sources)
        parts << QObject::tr("from %1, %2").arg(source.host(), source.pin());
    return QObject::tr("Gets the source %1.").arg(parts.join(QObject::tr("; and ")));
}

QString buildSentence(const Recipe &recipe)
{
    if (!recipe.compiles())
        return QObject::tr("The recipe has no build step.");
    QString sentence = QObject::tr("Runs the recipe's build step on this computer. It sees none of your files.");
    if (!recipe.buildDeps.isEmpty())
        sentence += QObject::tr(" Builds first: %1.").arg(recipe.buildDeps.join(QObject::tr(", ")));
    return sentence;
}

// What it adds, as the end of a sentence.
QString addsWords(const Recipe &recipe)
{
    QStringList parts;
    if (!recipe.menu.isEmpty())
        parts << QObject::tr("the menu entry %1").arg(recipe.menu.join(QObject::tr(", ")));
    if (recipe.programs.size() == 1)
        parts << QObject::tr("the program %1").arg(recipe.programs.first());
    else if (recipe.programs.size() > 1)
        parts << QObject::tr("the programs %1").arg(recipe.programs.join(QObject::tr(", ")));
    return parts.join(QObject::tr(" and "));
}

QString installSentence(const Recipe &recipe)
{
    const QString adds = addsWords(recipe);
    QString sentence = adds.isEmpty() ? QObject::tr("Puts its files in place.") : QObject::tr("Adds %1.").arg(adds);
    if (recipe.afterInstall == QLatin1String("restart"))
        sentence += QObject::tr(" The computer must be restarted afterwards.");
    else if (recipe.afterInstall == QLatin1String("log-in-again"))
        sentence += QObject::tr(" You must log in again afterwards.");
    return sentence;
}

// What a program holds on disk beside its installed files: from its receipt line when it is installed, else
// from the kinds of `recipe storage` that name it (downloaded, built, unfinished).
OnDisk onDiskOf(const Catalog &catalog, const QString &name, Place place)
{
    if (const InstalledItem *item = catalog.installedItem(name, place); item && item->inStore)
        return item->onDisk;
    OnDisk disk;
    if (place == Place::Other)
        return disk;
    const StorageInfo &storage = catalog.stores[int(place)].storage;
    auto of = [&](const char *kind) {
        qint64 bytes = 0;
        if (const StorageKind *found = storage.kind(QLatin1String(kind)))
            for (const auto &program : found->programs)
                if (program.first == name)
                    bytes += program.second;
        return bytes;
    };
    disk.downloads = of("downloaded");
    disk.build = of("built");
    disk.unfinished = of("unfinished");
    return disk;
}

// "Newer upstream", never mixed up with "Update": the recipe does not name this version yet. Nothing to
// press; Recipe never changes a recipe. The facts can be copied, like those of a failed run.
void addUpstreamMark(QVBoxLayout *into, const Catalog &catalog, const QString &name, Place place)
{
    const UpstreamItem *found = catalog.upstreamOf(name, place);
    if (!found)
        return;
    if (!found->error.isEmpty()) {
        into->addWidget(dim(text(QObject::tr("Upstream could not be asked about this one: %1").arg(found->error), true)));
        return;
    }
    if (!found->newer)
        return;
    const UpstreamItem up = *found;
    const InstalledItem *installed = catalog.installedItem(name, place);
    if (!installed)
        installed = catalog.installedItem(name);
    const Recipe *recipe = catalog.recipe(name, place);
    const QString recipeVersion = up.recipeVersion.isEmpty() && recipe ? recipe->version : up.recipeVersion;
    into->addWidget(tinted(strong(QObject::tr("Newer upstream: upstream has %1, this recipe installs %2")
                                      .arg(up.latest, recipeVersion)),
                           Mood::Warn));
    into->addWidget(dim(text(QObject::tr("Nothing to press here. Recipe never changes a recipe: the recipe has to be updated "
                                         "by hand, or by your own agent in your own window."),
                             true)));
    const QString issue = QObject::tr("The recipe for %1 installs %2, but upstream has %3.").arg(name, recipeVersion, up.latest);
    QStringList facts;
    facts << QObject::tr("The recipe installs version %1.").arg(recipeVersion);
    facts << QObject::tr("Upstream has version %1.").arg(up.latest);
    if (installed)
        facts << QObject::tr("Installed here: %1.").arg(installed->version);
    if (!up.how.isEmpty())
        facts << QObject::tr("How Recipe asked upstream: %1.").arg(up.how);
    if (recipe && !recipe->path.isEmpty())
        facts << QObject::tr("The recipe file: %1").arg(recipe->path);
    facts << QObject::tr("Recipe pins one version and its checksum; changing the version means changing the pin and the checksum.");
    const QString copied = QObject::tr("The issue:\n%1\n\nThe facts:\n- %2\n").arg(issue, facts.join(QStringLiteral("\n- ")));
    auto *row = new QHBoxLayout;
    row->addWidget(copyForAgentButton([copied] { return copied; }));
    row->addStretch();
    into->addLayout(row);
}

// Values side by side, each large with its word under it; they wrap into more rows when
// the page is too narrow for one.
class ValueRow : public QWidget {
public:
    ValueRow()
        : grid_(new QGridLayout(this))
    {
        grid_->setContentsMargins(0, 0, 0, 0);
        grid_->setHorizontalSpacing(bloodLook() ? 0 : 24);
        grid_->setVerticalSpacing(bloodLook() ? 0 : 10);
    }
    void add(const QString &value, const QString &word, const QString &tip = QString())
    {
        auto *cell = new QWidget;
        auto *column = new QVBoxLayout(cell);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(1);
        QLabel *large = ::text(value);
        QFont font = large->font();
        font.setPointSizeF(font.pointSizeF() * 1.3);
        large->setFont(font);
        column->addWidget(large);
        column->addWidget(dim(::text(word)));
        if (bloodLook()) {
            column->setContentsMargins(12, 12, 12, 12);
            column->setSpacing(4);
            large->setFont(blood::mono(18));
        }
        if (!tip.isEmpty())
            cell->setToolTip(richPlain(tip));
        cells_ << cell;
        arrange(int(cells_.size()));
    }
    QSize minimumSizeHint() const override
    {
        return {cellWidth(), QWidget::minimumSizeHint().height()};
    }

protected:
    // The lines of the BLOODLOSS look: above and below, and between the values.
    void paintEvent(QPaintEvent *event) override
    {
        QWidget::paintEvent(event);
        if (!bloodLook())
            return;
        QPainter painter(this);
        painter.fillRect(0, 0, width(), 1, blood::line);
        painter.fillRect(0, height() - 1, width(), 1, blood::line);
        for (const QWidget *cell : cells_) {
            if (cell->x() > 0)
                painter.fillRect(cell->x(), cell->y(), 1, cell->height(), blood::line);
            if (cell->y() > 0)
                painter.fillRect(cell->x(), cell->y(), cell->width(), 1, blood::line);
        }
    }
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        const int gap = grid_->horizontalSpacing();
        // One row when each at its own width fits; more rows are of equal columns.
        int all = -gap;
        for (const QWidget *cell : cells_)
            all += cell->sizeHint().width() + gap;
        arrange(all <= width() ? int(cells_.size()) : qBound(1, (width() + gap) / qMax(1, cellWidth() + gap), int(cells_.size())));
    }

private:
    int cellWidth() const
    {
        int widest = 0;
        for (const QWidget *cell : cells_)
            widest = qMax(widest, cell->sizeHint().width());
        return widest;
    }
    void arrange(int columns)
    {
        if (columns == columns_ && grid_->count() == cells_.size())
            return;
        while (QLayoutItem *item = grid_->takeAt(0))
            delete item;
        for (int column = 0; column <= qMax(columns, columns_); ++column)
            grid_->setColumnStretch(column, column < columns ? 1 : 0);
        columns_ = columns;
        for (int i = 0; i < cells_.size(); ++i)
            grid_->addWidget(cells_[i], i / columns, i % columns, Qt::AlignTop);
    }
    QGridLayout *grid_;
    QList<QWidget *> cells_;
    int columns_ = 0;
};

// The marks of an installed row ("Update to 2.0", "upstream has 2.1") follow its name in the
// warn colour. The item's own text holds both, so it is read as one.
class MarkedName : public QStyledItemDelegate {
public:
    enum { Name = Qt::UserRole + 2, Marks };
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const QString marks = index.data(Marks).toString();
        if (marks.isEmpty()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem item = option;
        initStyleOption(&item, index);
        item.text.clear();
        QStyle *style = item.widget ? item.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &item, painter, item.widget);
        const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &item, item.widget) + 1;
        const QRect room = style->subElementRect(QStyle::SE_ItemViewItemText, &item, item.widget).adjusted(margin, 0, -margin, 0);
        const QFontMetrics metrics(item.font);
        const int gap = metrics.horizontalAdvance(QLatin1Char(' ')) * 2;
        const QString name = metrics.elidedText(index.data(Name).toString(), Qt::ElideRight,
                                                qMax(room.width() / 2, room.width() - gap - metrics.horizontalAdvance(marks)));
        const int used = metrics.horizontalAdvance(name) + gap;
        const bool chosen = item.state & QStyle::State_Selected;
        const bool rtl = item.direction == Qt::RightToLeft;
        const int side = int(Qt::AlignVCenter) | int(rtl ? Qt::AlignRight : Qt::AlignLeft) | int(Qt::AlignAbsolute);
        painter->save();
        painter->setFont(item.font);
        painter->setPen(item.palette.color(chosen ? QPalette::HighlightedText : QPalette::Text));
        painter->drawText(room, side, name);
        if (!chosen)
            painter->setPen(moodColour(item.palette, Mood::Warn));
        painter->drawText(rtl ? room.adjusted(0, 0, -used, 0) : room.adjusted(used, 0, 0, 0), side,
                          metrics.elidedText(marks, Qt::ElideRight, qMax(0, room.width() - used)));
        painter->restore();
    }
};

QTreeWidget *table(const QStringList &columns)
{
    auto *tree = new QTreeWidget;
    tree->setHeaderLabels(columns);
    tree->setRootIsDecorated(false);
    tree->setUniformRowHeights(true);
    tree->setAllColumnsShowFocus(true);
    tree->setIndentation(0);
    tree->header()->setMinimumSectionSize(96);
    tree->header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < columns.size(); ++column)
        tree->header()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    return tree;
}

void clear(QLayout *layout)
{
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            widget->deleteLater();
        if (QLayout *child = item->layout())
            clear(child);
        delete item;
    }
}

// What a system change reports on its standard output (tools/recipe system_route.rs): `packages` (what
// was written), `present` (already there), the settings files left as they were and the new versions
// written beside them, the accounts created, the state folders made, and how rebuilding the system's
// caches ended (`effects.status`). Only what is not empty is said.
QStringList stringsOf(const QJsonValue &value)
{
    QStringList out;
    for (const QJsonValue &item : value.toArray())
        out << item.toString();
    return out;
}

// Recipe names these `kept_config`, `new_config_beside`, `accounts_created` and `var_seeded`; the
// plain names are read as well.
QJsonValue answerField(const QJsonObject &answer, std::initializer_list<const char *> names)
{
    for (const char *name : names)
        if (answer.contains(QLatin1String(name)))
            return answer[QLatin1String(name)];
    return QJsonValue();
}

QString rooted(const QString &path)
{
    return path.startsWith(QLatin1Char('/')) ? path : QLatin1Char('/') + path;
}

QStringList systemResultLines(const QJsonObject &answer, const Catalog &catalog)
{
    QStringList lines;
    auto joined = [](const QStringList &names) { return names.join(QObject::tr(", ")); };
    const QStringList written = stringsOf(answer["packages"]);
    if (!written.isEmpty())
        lines << QObject::tr("Written into the system: %1.").arg(joined(catalog.shownNames(written)));
    const QStringList present = stringsOf(answer["present"]);
    if (!present.isEmpty())
        lines << QObject::tr("Already there, so not written again: %1.").arg(joined(catalog.shownNames(present)));
    QStringList kept;
    for (const QString &path : stringsOf(answerField(answer, {"kept_config", "kept"})))
        kept << rooted(path);
    if (!kept.isEmpty())
        lines << QObject::tr("Settings files that were changed on this computer were left as they are: %1.").arg(joined(kept));
    QStringList beside;
    for (QString path : stringsOf(answerField(answer, {"new_config_beside", "beside"}))) {
        if (!path.endsWith(QLatin1String(".recipe-new")))
            path += QStringLiteral(".recipe-new");
        beside << rooted(path);
    }
    if (!beside.isEmpty())
        lines << QObject::tr("The new versions of settings files were written beside them, ending in .recipe-new: %1.")
                     .arg(joined(beside));
    QStringList accounts;
    for (const QJsonValue &value : answerField(answer, {"accounts_created", "created"}).toArray()) {
        if (value.isString()) {
            accounts << value.toString();
            continue;
        }
        const QJsonObject o = value.toObject();
        accounts << (o["group"].toString().isEmpty() ? QObject::tr("%1 %2").arg(o["kind"].toString(), o["name"].toString())
                                                     : QObject::tr("the user %1 added to the group %2").arg(o["name"].toString(), o["group"].toString()));
    }
    if (!accounts.isEmpty())
        lines << QObject::tr("Accounts created: %1.").arg(joined(accounts));
    QStringList seeded;
    for (const QString &path : stringsOf(answerField(answer, {"var_seeded", "seeded"})))
        seeded << rooted(path);
    if (!seeded.isEmpty())
        lines << QObject::tr("State folders made: %1.").arg(joined(seeded));
    if (answer["effects"]["status"].toString() == QLatin1String("done"))
        lines << QObject::tr("The system's caches (menus, icons and fonts) were rebuilt.");
    return lines;
}

QString cachesFailedWords()
{
    return QObject::tr("The system's caches (menus, icons and fonts) could not be rebuilt, so the software may not show in menus or "
                       "have its icons yet. The next system change tries again.");
}

// Why installed software has no recipe: none anywhere, or none in the list of the place it is in.
QString goneWords(const Catalog &catalog, const InstalledItem &item)
{
    if (!catalog.recipe(item.name))
        return QObject::tr("Its recipe is gone: no recipe for it is in the collection or the sources any more.");
    return item.place == Place::Me
               ? QObject::tr("Its recipe is gone from the sources of software \u201cFor me\u201d. Only those of software for everyone have one.")
               : QObject::tr("Its recipe is gone from the sources of software for everyone. Only those of software \u201cFor me\u201d have one.");
}

bool matches(const Recipe &recipe, const QString &search)
{
    return recipe.name.contains(search, Qt::CaseInsensitive) || recipe.title.contains(search, Qt::CaseInsensitive)
           || recipe.description.contains(search, Qt::CaseInsensitive);
}

} // namespace

// ---------------------------------------------------------------- Output

OutputView::OutputView()
{
    setReadOnly(true);
    setUndoRedoEnabled(false);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFont(fixedFont());
    timer_.setSingleShot(true);
    timer_.setInterval(100);
    connect(&timer_, &QTimer::timeout, this, &OutputView::flush);
    // Only a move of the bar tells whether someone reads further up. Its end also moves away by itself, when the
    // sideways bar appears.
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this](int value) { following_ = value >= verticalScrollBar()->maximum(); });
}

void OutputView::add(const QString &line)
{
    // An empty line above everything is not shown (appendPlainText leaves an empty text as it is).
    if (line.isEmpty() && held_.isEmpty() && document()->isEmpty())
        return;
    held_ << line;
    if (held_.size() >= 2 * mostLines)
        held_.remove(0, held_.size() - mostLines);
    if (!timer_.isActive())
        timer_.start();
}

void OutputView::flush()
{
    timer_.stop();
    if (held_.isEmpty())
        return;
    if (held_.size() > mostLines)
        held_.remove(0, held_.size() - mostLines);
    QScrollBar *bar = verticalScrollBar();
    const bool following = following_ || bar->value() >= bar->maximum();
    const QTextCursor top(firstVisibleBlock());
    QTextCursor last(document()->lastBlock());
    last.setKeepPositionOnInsert(true);
    // Not a newline: a line that ends in a carriage return would lose it to that.
    appendPlainText(held_.join(QChar(QChar::ParagraphSeparator)));
    held_.clear();
    // The oldest go. setMaximumBlockCount would measure each of them once more.
    if (blockCount() > mostLines) {
        QTextCursor oldest(document());
        oldest.setPosition(document()->findBlockByNumber(blockCount() - mostLines).position(), QTextCursor::KeepAnchor);
        oldest.removeSelectedText();
    }
    // A line that was never in sight has no width yet: measure the longest, so that the bar below reaches its end.
    QTextBlock longest = last.block();
    for (QTextBlock block = longest; block.isValid(); block = block.next())
        if (block.length() > longest.length())
            longest = block;
    blockBoundingRect(longest);
    // The end stays in sight; someone reading further up keeps the same lines in sight.
    if (isVisible())
        bar->setValue(following ? bar->maximum() : top.blockNumber());
    following_ = following;
}

QString OutputView::text()
{
    flush();
    return toPlainText();
}

// What came while it was in sight is placed before it goes.
void OutputView::setVisible(bool on)
{
    flush();
    QPlainTextEdit::setVisible(on);
}

// ---------------------------------------------------------------- Browse

BrowsePage::BrowsePage(QWidget *parent)
    : Page(parent)
{
    top_ = new QWidget;
    auto *column = new QVBoxLayout(top_);
    column->setContentsMargins(28, 20, 28, 0);
    column->setSpacing(14);
    auto *words = new QVBoxLayout;
    words->setSpacing(1);
    title_ = heading(QString());
    subtitle_ = dim(text(QString()));
    words->addWidget(title_);
    words->addWidget(subtitle_);
    column->addLayout(words);
    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    search_ = new QLineEdit;
    search_->setPlaceholderText(tr("Search by name or by what it does"));
    search_->setClearButtonEnabled(true);
    search_->setAccessibleName(tr("Search software"));
    row->addWidget(search_, 1);
    auto *find = new QShortcut(QKeySequence::Find, this);
    connect(find, &QShortcut::activated, this, [this] {
        search_->setFocus(Qt::ShortcutFocusReason);
        search_->selectAll();
    });
    // Which source's recipes are shown: all of them, or one.
    from_ = new QComboBox;
    from_->setAccessibleName(tr("Recipes from"));
    row->addWidget(from_);
    category_ = new QComboBox;
    category_->setAccessibleName(tr("Kind of software"));
    row->addWidget(category_);
    column->addLayout(row);
    // Above the list, which `fresh` puts last; the header must not grow with the window.
    top_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    static_cast<QVBoxLayout *>(layout())->insertWidget(0, top_);
    if (bloodLook())
        dressTop();
}

void BrowsePage::showLoading(const QString &title, const QString &words)
{
    top_->hide();
    listed_.clear();
    list_ = nullptr;
    cells_ = notHere_ = nullptr;
    Page::showLoading(title, words);
}

void BrowsePage::show(const Catalog &catalog, const QString &category, const QString &search, const QString &origin)
{
    top_->show();
    listed_.clear();
    title_->setText(!search.isEmpty() ? tr("Search: %1").arg(search)
                    : category.isEmpty() ? tr("All software") : categoryTitle(category));
    const Origin *from = origin.isEmpty() ? nullptr : catalog.origin(origin);
    // A source's recipe of a name can be the one of the place the row is not about: then the row is about that place.
    auto isFrom = [&catalog, from](const Recipe *recipe) { return recipe && catalog.originOf(*recipe) == from; };
    QString subtitle = tr("Each one is installed from a recipe you can read.");
    if (!search.isEmpty() && !category.isEmpty())
        subtitle = tr("Only in %1. %2").arg(categoryTitle(category), subtitle);
    if (from)
        subtitle = tr("Only what %1 has. %2").arg(from->shown(), subtitle);
    subtitle_->setText(subtitle);

    QList<Line> lines;
    QSet<qsizetype> wanted;
    for (qsizetype at = 0; at < catalog.recipes.size(); ++at) {
        const Recipe &each = catalog.recipes.at(at);
        const Recipe *shown = &each;
        if (from && !isFrom(shown))
            shown = catalog.recipe(each.name, each.place == Place::Me ? Place::Computer : Place::Me);
        if (from && !isFrom(shown))
            continue;
        if (!shown->listed() || (!category.isEmpty() && shown->category != category))
            continue;
        if (!search.isEmpty() && !matches(*shown, search))
            continue;
        listed_ << shown->name;
        lines << Line{shown, shown != &each, at};
        wanted << at;
    }
    if (bloodLook()) {
        showCells(catalog, category, search, origin, lines);
        return;
    }

    // The rows of a list that is still true stay, and the ones not asked for are hidden: making them again at
    // every letter of a search takes far longer. A row that was not made before means making the list again.
    const auto held = std::count_if(rows_.cbegin(), rows_.cend(), [&wanted](const Row &row) { return wanted.contains(row.at); });
    if (!list_ || held != wanted.size() || origin != origin_ || QApplication::palette() != palette_
        || QApplication::font() != font_ || catalog != catalog_) {
        catalog_ = catalog;
        origin_ = origin;
        palette_ = QApplication::palette();
        font_ = QApplication::font();
        drawRows(lines);
    }
    QWidget *inner = list_->widget();
    auto *grid = static_cast<QGridLayout *>(inner->layout());
    if (message_) {
        // A click inside it may still be on the stack.
        message_->hide();
        message_->deleteLater();
        message_ = nullptr;
    }
    if (listed_.isEmpty()) {
        message_ = noMatch(catalog, search, !category.isEmpty() || !origin.isEmpty());
        grid->addWidget(message_, 2 * int(rows_.size()), 0, 1, 5, search.isEmpty() && category.isEmpty() && origin.isEmpty() ? Qt::AlignCenter : Qt::Alignment());
    }
    bool first = true, hidden = false;
    for (Row &row : rows_) {
        const bool shown = wanted.contains(row.at), ruled = shown && !first;
        first = first && !shown;
        if (shown == row.shown && ruled == row.ruled)
            continue;
        // Hidden meanwhile: in sight, the list would be laid out again for every widget.
        if (!hidden)
            inner->hide();
        hidden = true;
        row.rule->setVisible(ruled);
        if (shown != row.shown)
            for (QWidget *widget : std::as_const(row.widgets))
                widget->setVisible(shown);
        grid->setRowMinimumHeight(row.line, shown ? 58 : 0);
        row.shown = shown;
        row.ruled = ruled;
    }
    if (hidden)
        inner->show();
    list_->verticalScrollBar()->setValue(0);
    list_->horizontalScrollBar()->setValue(0);
}

QWidget *BrowsePage::action(const Recipe &recipe, bool turned)
{
    const Catalog &catalog = catalog_;
    const QString name = recipe.name;
    const Place place = recipe.place;
    // Software can be in several places; the button is for what is next to do.
    QList<const InstalledItem *> held = catalog.installedEverywhere(name);
    const UpdateItem *newer = catalog.update(name);
    if (turned) {
        held.removeIf([place](const InstalledItem *item) { return (item->place == Place::Me) != (place == Place::Me); });
        newer = catalog.update(name, place);
        if (!newer && place == Place::Computer)
            newer = catalog.update(name, Place::Other);
    }
    const QList<Place> places = catalog.installPlaces(name);
    const bool inOther = catalog.inOtherRoot(name) && !(turned && place == Place::Me);
    bool onlyOther = !held.isEmpty();
    for (const InstalledItem *item : held)
        onlyOther = onlyOther && item->place == Place::Other;
    if (newer) {
        const Place where = newer->place;
        auto *button = new QPushButton(tr("Update"));
        connect(button, &QPushButton::clicked, this, [this, name, where] { emit update(name, where); });
        return button;
    }
    if (held.isEmpty() && !inOther && (!catalog.unavailable(name, place).isEmpty() || !places.contains(place)))
        return dim(text(tr("Not available")));
    if (held.isEmpty() && !inOther && place == Place::Computer && !catalog.computerProblem.isEmpty())
        return dim(text(tr("Not read")));
    if (held.isEmpty() && !inOther) {
        // The row is about the place it goes to: "for me" when it is offered.
        auto *button = new QPushButton(tr("Install"));
        connect(button, &QPushButton::clicked, this, [this, name, place] { emit install(name, place); });
        return button;
    }
    if (const InstalledItem *mine = catalog.installedItem(name, Place::Me); held.contains(mine) && mine->inStore && !mine->menu.isEmpty()) {
        // The rule of the program's page and of Installed: only software with a menu entry has
        // something to open.
        auto *button = new QPushButton(tr("Open"));
        button->setAccessibleName(tr("Open %1").arg(recipe.shown()));
        connect(button, &QPushButton::clicked, this, [this, name] { emit open(name, Place::Me); });
        return button;
    }
    return dim(text(onlyOther || held.isEmpty()
                        ? (catalog.otherRoot.isEmpty() ? tr("In the other root") : tr("In root %1").arg(catalog.otherRoot))
                        : tr("Installed")));
}

// Every row of `lines`, all in sight.
void BrowsePage::drawRows(const QList<Line> &lines)
{
    const Catalog &catalog = catalog_;
    rows_.clear();
    message_ = nullptr; // goes with the list
    QVBoxLayout *column = fresh();
    // The header above has the page's top margin already: only the usual gap is left.
    column->setContentsMargins(28, 14, 28, 16);
    // More than one source: say on every line which one it is from.
    int sourcesWithRecipes = 0;
    for (const Origin &o : catalog.origins)
        sourcesWithRecipes += catalog.countFrom(o) > 0;

    list_ = new QScrollArea;
    list_->setWidgetResizable(true);
    list_->setFrameShape(QFrame::StyledPanel);
    auto *inner = new QWidget;
    inner->setBackgroundRole(QPalette::Base);
    inner->setAutoFillBackground(true);
    auto *grid = new QGridLayout(inner);
    grid->setContentsMargins(14, 2, 14, 2);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(0);
    grid->setColumnStretch(1, 1);
    grid->setColumnMinimumWidth(2, 150);
    grid->setColumnMinimumWidth(3, 70);
    grid->setColumnMinimumWidth(4, 100);

    for (const Line &line : lines) {
        const Recipe &recipe = *line.recipe;
        const bool turned = line.turned;
        const int row = 2 * int(rows_.size()) + 1;
        const qsizetype before = inner->children().size();
        QWidget *above = rule();
        grid->addWidget(above, row - 1, 0, 1, 5);
        grid->setRowMinimumHeight(row, 58);
        const QString name = recipe.name;
        const Place place = recipe.place;

        grid->addWidget(new Tile(recipe.shown(), QString(), 36), row, 0);
        auto *words = new QVBoxLayout;
        words->setSpacing(0);
        auto *link = new ClickLabel(recipe.shown());
        QFont bold = link->font();
        bold.setBold(true);
        link->setFont(bold);
        connect(link, &ClickLabel::clicked, this, [this, name, place] { emit openRecipe(name, place); });
        words->addStretch();
        words->addWidget(link, 0, Qt::AlignLeft);
        words->addWidget(dim(new ElidedLabel(recipe.description)));
        // What a person should know before the button: proprietary, or not runnable here.
        const QString unavailable = catalog.unavailable(name, place);
        if (recipe.proprietary())
            words->addWidget(tinted(text(tr("Proprietary software")), Mood::Warn));
        if (!unavailable.isEmpty())
            words->addWidget(dim(new ElidedLabel(catalog.unavailableLine(name, place)))); // the C library or ABOUT.systems: one line either way
        words->addStretch();
        grid->addLayout(words, row, 1);
        const Origin *its = catalog.originOf(recipe);
        grid->addWidget(dim(text(sourcesWithRecipes > 1 && its
                                     ? tr("%1\nfrom %2").arg(categoryTitle(recipe.category), its->shown())
                                     : categoryTitle(recipe.category))),
                        row, 2);
        grid->addWidget(dim(text(recipe.version)), row, 3);

        grid->addWidget(action(recipe, turned), row, 4, Qt::AlignRight);
        QList<QWidget *> widgets;
        for (QObject *child : inner->children().mid(before))
            if (child->isWidgetType() && child != above)
                widgets << static_cast<QWidget *>(child);
        rows_ << Row{line.at, row, above, widgets};
    }
    grid->setRowStretch(2 * int(rows_.size()) + 1, 1);
    list_->setWidget(inner);
    column->addWidget(list_, 1);
}

QString BrowsePage::request(const Catalog &catalog, const QString &search, const QString &issue) const
{
    QStringList libraries;
    for (const Recipe &recipe : catalog.recipes)
        if (!search.isEmpty() && !recipe.listed() && matches(recipe, search))
            libraries << recipe.name;
    QStringList read, notRead, facts;
    for (const Origin &origin : catalog.origins)
        (origin.problem.isEmpty() ? read : notRead) << origin.shown();
    if (!search.isEmpty())
        facts << tr("Searched for: %1").arg(search);
    if (!read.isEmpty())
        facts << tr("Sources read: %1.").arg(read.join(tr(", ")));
    if (!notRead.isEmpty())
        facts << tr("Sources with a problem: %1.").arg(notRead.join(tr(", ")));
    if (catalog.unreadable)
        facts << counted(catalog.unreadable, tr("%1 recipe could not be read."), tr("%1 recipes could not be read."));
    if (!libraries.isEmpty())
        facts << tr("Libraries that match, which Browse does not list: %1.").arg(libraries.join(tr(", ")));
    const QStringList own = catalog.ownFolders();
    facts << (own.size() == 1
                  ? tr("Your own recipes are in %1. A new one goes there, one .rhai file for each.").arg(own.first())
              : own.size() > 1
                  ? tr("Your own recipes are in %1. A new one goes into one of these, one .rhai file for each.").arg(namesList(own))
                  : tr("A folder of your own recipes, one .rhai file for each, is read after `recipe source add --path FOLDER`."));
    facts << tr("A recipe pins one version and its checksum.");
    facts << tr("`recipe info FILE` reads a recipe file without running it and says what it is missing.");
    return tr("The issue:\n%1\n\nThe facts:\n- %2\n").arg(issue, facts.join(QStringLiteral("\n- ")));
}

QWidget *BrowsePage::noMatch(const Catalog &catalog, const QString &search, bool filtered)
{
    bool elsewhere = false;
    for (const Recipe &recipe : catalog.recipes)
        elsewhere = elsewhere || (recipe.listed() && matches(recipe, search));
    auto *outer = new QWidget;
    auto *centred = new QHBoxLayout(outer);
    centred->setContentsMargins(0, bloodLook() ? 8 : 36, 0, 16);
    auto *block = new QWidget;
    block->setMaximumWidth(560);
    auto *column = new QVBoxLayout(block);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(10);
    if (bloodLook())
        block->setMaximumWidth(860);
    else
        centred->addStretch(1);
    centred->addWidget(block, 100, Qt::AlignTop);
    centred->addStretch(1);
    auto *clearSearch = new QPushButton(tr("Clear the search"));
    connect(clearSearch, &QPushButton::clicked, this, [this] {
        search_->clear();
        search_->setFocus();
    });
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    const QString titleText = filtered && elsewhere
                                  ? (search.isEmpty() ? tr("Nothing matches the chosen source or kind.")
                                                      : tr("No recipe matches “%1” here").arg(search))
                                  : (search.isEmpty() ? tr("No recipes in the added sources yet")
                                                      : tr("No recipe matches “%1”").arg(search));
    QLabel *title = heading(titleText);
    title->setWordWrap(true);
    column->addWidget(title);
    if (filtered && elsewhere) {
        column->addWidget(dim(text(tr("It matches outside the chosen source or kind."), true)));
        auto *clearBoth = new QPushButton(tr("Clear the filters"));
        connect(clearBoth, &QPushButton::clicked, this, &BrowsePage::clearFilters);
        buttons->addWidget(clearBoth);
    } else {
        column->addWidget(dim(text(tr("Your own agent can write one. Copy this request and paste it to your agent. The program "
                                      "shows up here once its recipe is in a folder Recipe reads and the recipes are read again."),
                                   true)));
        const QString issue = search.isEmpty()
                                  ? tr("No recipes in the added sources yet. Write one.")
                                  : tr("No recipe matches “%1”. Write one.").arg(search);
        const QString copied = request(catalog, search, issue);
        auto *panel = new Panel;
        QLabel *words = text(copied.trimmed(), true);
        words->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        panel->column()->addWidget(words);
        column->addWidget(panel);
        buttons->addWidget(copyForAgentButton([copied] { return copied; }));
    }
    buttons->addWidget(clearSearch);
    buttons->addStretch();
    column->addLayout(buttons);
    return outer;
}

void BrowsePage::showProblem(const QString &problem)
{
    QVBoxLayout *column = fresh();
    top_->hide();
    listed_.clear();
    list_ = nullptr;
    cells_ = notHere_ = nullptr;
    if (bloodLook()) {
        auto *broken = new blood::Failure(tr("The recipes could not be read"), problem);
        QPushButton *again = blood::button(tr("Try again"), blood::Kind::Line, 48);
        connect(again, &QPushButton::clicked, this, &BrowsePage::retry);
        QPushButton *copy = copyForAgentButton([problem] { return tr("The recipes could not be read.\n\n%1\n").arg(problem); });
        blood::setKind(copy, blood::Kind::Bone, 48);
        broken->buttons()->addWidget(copy);
        broken->buttons()->addWidget(again);
        broken->buttons()->addStretch();
        column->addWidget(broken, 1);
        return;
    }
    column->addWidget(heading(tr("The recipes could not be read")));
    column->addWidget(text(problem, true));
    auto *again = new QPushButton(tr("Try again"));
    connect(again, &QPushButton::clicked, this, &BrowsePage::retry);
    column->addWidget(again, 0, Qt::AlignLeft);
    column->addWidget(copyForAgentButton([problem] { return tr("The recipes could not be read.\n\n%1\n").arg(problem); }), 0,
                      Qt::AlignLeft);
    column->addStretch();
}

// ---------------------------------------------------------------- A recipe

namespace {

// A titled panel of rows: a name with its words under it, and a button or two
// on the right.
struct Rows {
    Panel *panel = new Panel;
    QGridLayout *grid = new QGridLayout;
    int row = 0;
    Rows()
    {
        grid->setHorizontalSpacing(14);
        grid->setVerticalSpacing(8);
        grid->setColumnStretch(0, 1);
        panel->column()->addLayout(grid);
    }
    void add(const QString &title, const QString &words, QList<QPushButton *> buttons = {})
    {
        if (bloodLook()) {
            auto *line = new blood::Row(title, words, QString(), 72);
            line->layout()->setContentsMargins(0, 13, 0, 13);
            auto *side = new QBoxLayout(QBoxLayout::LeftToRight);
            side->setSpacing(8);
            for (QPushButton *button : buttons)
                side->addWidget(button);
            line->right()->addLayout(side);
            blood::stackWhenNarrow(line, side);
            panel->setFrameShape(QFrame::NoFrame);
            panel->setBackgroundRole(QPalette::Window); // so that grey words are grey
            panel->column()->setContentsMargins(0, 0, 0, 0);
            panel->column()->setSpacing(0);
            panel->column()->addWidget(line);
            ++row;
            return;
        }
        if (row)
            grid->addWidget(rule(), row++, 0, 1, 2);
        auto *column = new QVBoxLayout;
        column->setSpacing(1);
        column->addWidget(strong(title));
        if (!words.isEmpty())
            column->addWidget(dim(text(words, true)));
        grid->addLayout(column, row, 0);
        auto *right = new QHBoxLayout;
        right->setSpacing(6);
        for (QPushButton *button : buttons)
            right->addWidget(button);
        grid->addLayout(right, row, 1, Qt::AlignRight | Qt::AlignVCenter);
        ++row;
    }
};

} // namespace

void RecipePage::show(const Catalog &catalog, const Places &places, const QString &name, bool keep, int asked)
{
    QVBoxLayout *column = fresh();
    const QList<const InstalledItem *> held = catalog.installedEverywhere(name);
    const QList<Place> free = catalog.installPlaces(name);
    // Whose recipe the page shows: each place has its own list, and the two may hold different ones of this name.
    QList<Place> candidates;
    if (asked >= 0)
        candidates << Place(asked);
    if (free.size() > 1 && scopeChoice_.contains(name))
        candidates << Place(scopeChoice_.value(name));
    for (const InstalledItem *item : held)
        candidates << item->place;
    candidates << free << Place::Me << Place::Computer;
    // Asked for software whose own list has no recipe for it: the page of its receipt.
    const Recipe *found = nullptr;
    if (asked < 0 || !catalog.installedItem(name, Place(asked)))
        for (Place each : candidates)
            found = found ? found : catalog.recipe(name, each);
    else
        found = catalog.recipe(name, Place(asked));
    if (!found) {
        // Installed software outlives its recipe: what its receipt says is shown, and what still works.
        if (!catalog.installedEverywhere(name).isEmpty()) {
            showReceipt(catalog, name);
            return;
        }
        auto *backLink = new ClickLabel(tr("‹ All software"));
        dim(backLink);
        connect(backLink, &ClickLabel::clicked, this, &RecipePage::back);
        column->addWidget(backLink, 0, Qt::AlignLeft);
        column->addWidget(heading(tr("No recipe named %1").arg(name)));
        column->addWidget(dim(text(tr("No recipe in the added sources has this name, and nothing installed carries it. It may have "
                                      "been removed from its source, or never had one: your own agent can write it (see Sources), "
                                      "and it will show up here."),
                                   true)));
        column->addStretch();
        return;
    }
    const Recipe recipe = *found;
    const Place shownPlace = recipe.place;
    const bool same = catalog.sameRecipe(name);
    const bool several = held.size() > 1;
    // "for me", "for everyone": which place a button or a line is about.
    auto where = [&catalog](Place place) {
        if (!catalog.twoPlaces)
            return QString();
        return place == Place::Me ? tr("for me") : place == Place::Computer ? tr("for everyone") : tr("in the other root");
    };
    const QString unavailable = catalog.unavailable(name, shownPlace);

    auto *backLink = new ClickLabel(tr("‹ All software"));
    dim(backLink);
    connect(backLink, &ClickLabel::clicked, this, &RecipePage::back);
    if (!bloodLook())
        column->addWidget(backLink, 0, Qt::AlignLeft);

    auto *inner = new QWidget;
    auto *body = new QVBoxLayout(inner);
    body->setContentsMargins(0, 0, 2, 0);
    body->setSpacing(14);
    // In the BLOODLOSS look the page and "One step at a time" take turns.
    QWidget *whole = nullptr;
    if (bloodLook()) {
        body->setContentsMargins(0, 0, 0, 0);
        whole = new QWidget;
        auto *page = new QVBoxLayout(whole);
        page->setContentsMargins(0, 0, 0, 0);
        page->setSpacing(18);
        body->addWidget(whole);
        body->addStretch();
        body = page;
    }

    // The top: what it is, and what can be done with it as a whole.
    const Origin *its = catalog.originOf(recipe);
    auto *header = new QHBoxLayout;
    header->setSpacing(bloodLook() ? 28 : 16);
    if (bloodLook())
        header->addWidget(blood::snugPicture(recipe.name, recipe.category, 144), 0, Qt::AlignTop);
    else
        header->addWidget(new Tile(recipe.shown(), QString(), 52), 0, Qt::AlignTop);
    auto *words = new QVBoxLayout;
    words->setSpacing(bloodLook() ? 8 : 1);
    words->addWidget(bloodLook() ? new blood::Headline(recipe.shown(), 84) : heading(recipe.shown()));
    words->addWidget(bloodLook() ? blood::sentence(recipe.description, 19) : text(recipe.description, true));
    QString line = tr("Version %1 in the recipe").arg(recipe.version);
    if (!recipe.category.isEmpty())
        line += tr(" · %1").arg(categoryTitle(recipe.category));
    if (its)
        line += tr(" · from %1").arg(its->shown());
    words->addWidget(dim(text(line, true)));
    // Said before anything can be installed: proprietary software is chosen knowingly, and a
    // recipe this system cannot run is not offered.
    if (recipe.proprietary())
        words->addWidget(tinted(text(proprietaryWords(recipe), true), Mood::Warn));
    if (!unavailable.isEmpty() && free.size() && held.isEmpty())
        words->addWidget(text(tr("Not available on this system. %1").arg(catalog.unavailableLine(name, shownPlace)), true));
    // Software of the system itself whose recipe only the person's list has: no place takes it.
    const bool nowhere = free.isEmpty() && held.isEmpty();
    if (nowhere)
        words->addWidget(text(tr("It becomes part of the system, and only the sources of software \u201cFor me\u201d have its recipe. "
                                 "It can be installed once a source for everyone has it."),
                              true));
    header->addLayout(words, 1);
    // On its own line: beside the headline it would take the width a narrow window needs.
    if (bloodLook())
        body->addWidget(backLink, 0, Qt::AlignRight);

    auto *actions = new QVBoxLayout;
    actions->setSpacing(6);
    QLayout *buttons = bloodLook() ? static_cast<QLayout *>(new blood::Flow) : new QHBoxLayout;
    QWidget *choices = nullptr; // the places as boxes, in the BLOODLOSS look
    // What it does for each place that holds it; with two, the button says which.
    auto named = [&](const QString &text, Place place) {
        return several || (catalog.twoPlaces && place == Place::Other) ? tr("%1 %2").arg(text, where(place)) : text;
    };
    bool openOffered = false;
    for (const InstalledItem *item : held) {
        const Place place = item->place;
        // Software only the other root holds, or the booted root's list on an A/B system, has nothing
        // to open: the sentences under "Where it is" say why.
        if (!openOffered && item->inStore && place != Place::Other && !item->menu.isEmpty()) {
            openOffered = true;
            // The update is the page's main button when there is one to offer.
            bool offered = false;
            for (const InstalledItem *other : held) {
                offered = offered || catalog.update(name, other->place);
            }
            auto *open = offered ? new QPushButton(tr("Open")) : primary(tr("Open"));
            connect(open, &QPushButton::clicked, this, [this, name, place] { emit this->open(name, place); });
            buttons->addWidget(open);
        }
    }
    bool anyUpdate = false;
    for (const InstalledItem *item : held) {
        const UpdateItem *update = catalog.update(name, item->place);
        if (!update)
            continue;
        anyUpdate = true;
        const Place place = item->place;
        auto *go = primary(named(tr("Update"), place));
        go->setToolTip(richPlain(update->sameVersion ? tr("The recipe has changed for the installed version %1").arg(update->from)
                                                     : tr("Installs %1, which the recipe now names").arg(update->to)));
        connect(go, &QPushButton::clicked, this, [this, name, place] { emit this->update(name, place); });
        buttons->addWidget(go);
    }
    // Where an install goes, and what that means: said beside the button, because Install starts at once.
    QLabel *installWords = nullptr;
    // A choice between two recipes stays when this system cannot run the one shown.
    const Place first = free.contains(shownPlace) ? shownPlace : free.isEmpty() ? Place::Computer : free.first();
    const bool installs = !free.isEmpty() && catalog.unavailable(name, first).isEmpty();
    if (installs || (free.size() > 1 && !same)) {
        // Installed in one place and free in the other: the page offers that other place.
        // Two free places ("for me" and "for everyone"): the person picks beside the button; "for me" is the default.
        const bool systemOnly = catalog.intoSystemOnly(name, Place::Computer);
        QMap<int, QString> said;
        for (Place each : free) {
            QString words = placeSentences(catalog, places, each, systemOnly && each != Place::Me);
            // The page shows the recipe of where the software is; the other place can have another one.
            if (const Recipe *other = catalog.recipe(name, each); !same && other->place != shownPlace && free.size() == 1) {
                const Origin *from = catalog.originOf(*other);
                words += from ? tr(" It installs version %1, from %2.").arg(other->version, from->shown())
                              : tr(" It installs version %1.").arg(other->version);
            }
            said.insert(int(each), words);
        }
        installWords = dim(text(said.value(int(first)), true));
        QComboBox *scope = nullptr;
        if (free.size() > 1) {
            scope = new QComboBox;
            for (Place each : free)
                scope->addItem(placeTitle(each), int(each));
            scope->setToolTip(tr("Where Install puts it"));
            if (!bloodLook())
                buttons->addWidget(scope);
            // The page is drawn again when the window is returned to: the choice stays.
            scope->setCurrentIndex(qMax(0, scope->findData(same ? scopeChoice_.value(name, int(first)) : int(first))));
            installWords->setText(said.value(scope->currentData().toInt()));
            connect(scope, &QComboBox::currentIndexChanged, installWords, [this, name, installWords, scope, said, same] {
                const int picked = scope->currentData().toInt();
                scopeChoice_.insert(name, picked);
                installWords->setText(said.value(picked));
                // Not from inside the box's own signal: drawing the page again drops the box.
                if (!same)
                    QTimer::singleShot(0, scope, [this, name, picked, scope] {
                        scopeFocus_ = scope->hasFocus();
                        if (bloodLook())
                            for (const QRadioButton *box : scope->parentWidget()->findChildren<QRadioButton *>())
                                scopeFocus_ = scopeFocus_ || box->hasFocus();
                        emit placePicked(name, Place(picked));
                    });
            });
            if (bloodLook()) {
                // A box for each place, with what it means; they set the picker, which is not shown.
                choices = new QWidget;
                auto *row = new QHBoxLayout(choices);
                row->setContentsMargins(0, 0, 0, 0);
                row->setSpacing(14);
                for (int i = 0; i < free.size(); ++i) {
                    auto *box = new blood::ChoiceBox(placeTitle(free[i]), said.value(int(free[i])));
                    row->addWidget(box);
                    box->setChecked(scope->currentIndex() == i);
                    connect(box, &QRadioButton::toggled, scope, [scope, i](bool on) {
                        if (on)
                            scope->setCurrentIndex(i);
                    });
                    connect(scope, &QComboBox::currentIndexChanged, box, [box, i](int now) {
                        if (now == i)
                            box->setChecked(true);
                    });
                    if (asked >= 0 && !same && scopeFocus_ && box->isChecked())
                        QTimer::singleShot(0, box, [box] { box->setFocus(); });
                }
                scope->setParent(choices);
                scope->hide();
                scope->setProperty("behindChoices", true);
            }
            if (!bloodLook() && asked >= 0 && !same && scopeFocus_)
                QTimer::singleShot(0, scope, [scope] { scope->setFocus(); });
            scopeFocus_ = false;
        }
        if (installs) {
            auto *go = held.isEmpty() ? primary(tr("Install")) : new QPushButton(tr("Install %1").arg(where(first)));
            connect(go, &QPushButton::clicked, this, [this, name, scope, first] {
                emit install(name, scope ? Place(scope->currentData().toInt()) : first);
            });
            buttons->addWidget(go);
        }
    }
    // Remove: the program and whatever is left of its download and build (the second main button).
    // The state and the single steps are of one place: where it is or would go first, unless that is another recipe
    // than the one shown.
    Place stepPlace = !held.isEmpty() ? held.first()->place : free.isEmpty() ? shownPlace : free.first();
    if (!same && (stepPlace == Place::Me) != (shownPlace == Place::Me))
        stepPlace = shownPlace;
    const Recipe &ofStep = *(catalog.recipe(name, stepPlace) ? catalog.recipe(name, stepPlace) : found);
    for (const InstalledItem *item : held) {
        if (item->base || item->partOfSystem || item->leavesOther)
            continue;
        // What else in the root the change goes into needs it: it stays while they are installed.
        if (!item->inStore && !catalog.neededBy(name, catalog.systemTarget()).isEmpty())
            continue;
        const Place place = item->place;
        auto *remove = new QPushButton(named(tr("Remove"), place));
        remove->setToolTip(tr("Removes the program and whatever is left of its download and build"));
        connect(remove, &QPushButton::clicked, this, [this, name, place] { emit this->remove(name, place); });
        buttons->addWidget(remove);
    }
    // Recipe downloads, builds and cleans up on their own only for the person and in the one store
    // a window is started with, not for the system.
    const bool singleSteps = !nowhere && (places.one || stepPlace == Place::Me);
    if (singleSteps && held.isEmpty() && ofStep.state != State::None) {
        auto *remove = new QPushButton(tr("Remove"));
        remove->setToolTip(tr("Deletes what is left of its download and build"));
        connect(remove, &QPushButton::clicked, this, [this, name, stepPlace] { emit this->cleanup(name, stepPlace, Cleanup::Everything); });
        buttons->addWidget(remove);
    }
    QString note = installs ? tr("Install starts at once") : tr("Update starts at once");
    if (held.isEmpty() && !installs)
        note = tr("Not available on this system");
    else if (!held.isEmpty() && !anyUpdate)
        note = tr("Installed");
    ClickLabel *stepsLink = nullptr;
    // Several buttons, each saying where, do not fit beside the name: they take a row of their own.
    if (bloodLook()) {
        body->addLayout(header);
        if (choices)
            body->addWidget(choices);
        // A recipe this system cannot run can still be read.
        if (!recipe.path.isEmpty() || !recipe.runsHere) {
            auto *read = new QPushButton(tr("Read it"));
            connect(read, &QPushButton::clicked, this, [this, name, shownPlace] { emit readRecipe(name, shownPlace); });
            buttons->addWidget(read);
        }
        stepsLink = linkLabel(tr("One step at a time ›"));
        buttons->addWidget(stepsLink);
        body->addLayout(buttons);
        body->addWidget(blood::note(note));
    } else if (buttons->count() > 2 || held.size() > 1) {
        body->addLayout(header);
        auto *row = new QHBoxLayout;
        row->addWidget(dim(text(note, true)), 1);
        row->addLayout(buttons);
        body->addLayout(row);
    } else {
        actions->addLayout(buttons);
        actions->addWidget(dim(text(note)), 0, Qt::AlignRight);
        header->addLayout(actions);
        body->addLayout(header);
    }
    // Said under the buttons: where the install goes and what that means, before the person presses.
    if (installWords) {
        body->addWidget(installWords);
        // The boxes say it.
        if (choices)
            installWords->hide();
    }
    // Update starts at once, so what the newer recipe may use is said here, under its button.
    for (const InstalledItem *item : held) {
        const UpdateItem *update = catalog.update(name, item->place);
        if (!update || !update->changesKnown)
            continue;
        QStringList changed;
        for (const Change &change : update->changes)
            changed << tr("%1: %2").arg(change.title(), changeWords(change));
        QLabel *words = text(changed.isEmpty() ? tr("What it may use is the same as before: the update asks for nothing new.")
                                               : tr("What it may use changes: %1").arg(changed.join(tr(" "))),
                             true);
        body->addWidget(changed.isEmpty() ? dim(words) : tinted(words, Mood::Warn));
    }
    // What it may use, first: a row of values.
    QVBoxLayout *uses = nullptr;
    if (bloodLook()) {
        uses = group(body, tr("What it may use"));
        uses->addWidget(blood::note(tr("What the recipe declares it needs while it runs."), 15));
    } else {
        auto *panel = new Panel;
        auto *usesTitle = new QVBoxLayout;
        usesTitle->setSpacing(0);
        usesTitle->addWidget(strong(tr("What it may use")));
        usesTitle->addWidget(dim(text(tr("What the recipe declares it needs while it runs."), true)));
        panel->column()->addLayout(usesTitle);
        uses = panel->column();
        body->addWidget(panel);
    }
    auto *values = new ValueRow;
    if (recipe.needs.networkMaxBytes)
        values->add(tr("up to %1").arg(bytesText(recipe.needs.networkMaxBytes)), tr("download"));
    if (recipe.needs.timeoutSecs)
        values->add(counted(recipe.needs.timeoutSecs / 60, tr("up to %1 minute"), tr("up to %1 minutes")), tr("time"));
    if (recipe.needs.memoryMib)
        values->add(tr("up to %1").arg(bytesText(recipe.needs.memoryMib * 1048576)), tr("memory"));
    if (recipe.needs.storageMaxBytes)
        values->add(tr("up to %1").arg(bytesText(recipe.needs.storageMaxBytes)), tr("disk while it builds"));
    else
        values->add(tr("standard limit"), tr("disk"));
    const QStringList &network = recipe.needs.network;
    if (network.isEmpty()) {
        values->add(tr("none"), tr("network"));
    } else if (network.size() == 1) {
        const QString &only = network.first();
        const qsizetype colon = only.lastIndexOf(':');
        values->add(colon < 0 ? only : only.left(colon), tr("network"), endpointsText(network));
    } else {
        // Several host names would widen every column to the longest: the count here, the names below.
        values->add(counted(network.size(), tr("%1 site"), tr("%1 sites")), tr("network"), endpointsText(network));
    }
    uses->addWidget(values);
    if (!bloodLook())
        uses->addWidget(rule());
    // The row has no room for every host and its port: all of them are named here.
    if (!network.isEmpty())
        uses->addWidget(dim(text(tr("Network: %1.").arg(endpointsText(network)), true)));
    uses->addWidget(dim(text(tr("Your files: none while it is built."), true)));

    if (!recipe.details.isEmpty())
        body->addWidget(text(recipe.details, true));

    // Below: the state of the program here and where it is, and beside them what comes with it.
    auto *pair = new QHBoxLayout;
    pair->setSpacing(14);
    auto *left = new QVBoxLayout;
    left->setSpacing(14);
    blood::Columns *columns = nullptr;
    if (bloodLook()) {
        columns = new blood::Columns;
        delete left;
        left = columns->right();
    }

    // The state of the program here and the two marks, never mixed up.
    const OnDisk disk = onDiskOf(catalog, name, stepPlace);
    {
        QVBoxLayout *statePanel = group(left, tr("State"));
        QString now;
        switch (ofStep.state) {
        case State::None:
            now = disk.total() > 0 ? tr("Nothing is installed. Part of its downloads or an unfinished run is here.") : tr("Nothing of it is here.");
            break;
        case State::Downloaded:
            now = tr("Downloaded. Not built or installed.");
            break;
        case State::Built:
            now = tr("Built. Not installed.");
            break;
        case State::Installed:
            now = ofStep.installedVersion.isEmpty() ? tr("Installed.") : tr("Installed, version %1.").arg(ofStep.installedVersion);
            break;
        }
        // `recipe list` speaks for the store it was asked of: software held only for me, or only in the
        // running system, is installed all the same, and the held list says so.
        if (ofStep.state != State::Installed || (catalog.twoPlaces && !held.isEmpty())) {
            QStringList heldWords;
            for (const InstalledItem *item : held) {
                if (item->place == Place::Other)
                    continue;
                heldWords << (catalog.twoPlaces ? tr("Installed %1, version %2.").arg(item->place == Place::Me ? tr("for me") : tr("for everyone"), item->version)
                                                : tr("Installed, version %1.").arg(item->version));
            }
            if (!heldWords.isEmpty()) {
                now = heldWords.join(QLatin1Char(' '));
            } else if (ofStep.state == State::None && disk.total() == 0) {
                for (const InstalledItem *item : held) {
                    if (item->place == Place::Other) {
                        now = catalog.otherRoot.isEmpty()
                                  ? tr("Not in the running root. Present in the other root.")
                                  : tr("Not in the running root. Present in root %1.").arg(catalog.otherRoot);
                        break;
                    }
                }
            }
        }
        statePanel->addWidget(text(now, true));
        if (disk.total() > 0) {
            QStringList parts;
            if (disk.downloads)
                parts << tr("downloads %1").arg(bytesText(disk.downloads));
            if (disk.build)
                parts << tr("build %1").arg(bytesText(disk.build));
            if (disk.unfinished)
                parts << tr("unfinished run %1").arg(bytesText(disk.unfinished));
            statePanel->addWidget(dim(text(tr("On disk beside the installed files: %1.").arg(parts.join(tr(", "))), true)));
        }
        for (const InstalledItem *item : held) {
            const UpdateItem *update = catalog.update(name, item->place);
            if (update)
                statePanel->addWidget(strong(update->sameVersion
                                                           ? tr("Update: the recipe has changed for the installed version %1.").arg(item->version)
                                                           : tr("Update: the recipe installs %1, the installed version is %2.").arg(update->to, item->version)));
            if (!item->hidden.isEmpty())
                statePanel->addWidget(tinted(text(tr("Its commands come before %1 on your PATH. Run the full path for the system one.")
                                                                .arg(item->hidden.join(tr(", "))), true),
                                                       Mood::Warn));
            const QStringList needed = !item->inStore && !item->base ? catalog.neededBy(name, catalog.systemTarget()) : QStringList();
            if (!needed.isEmpty())
                statePanel->addWidget(dim(text(tr("Needed by %1, so it cannot be removed while they are installed. Remove those first.")
                                                              .arg(catalog.shownNames(needed).join(tr(", "))), true)));
        }
        addUpstreamMark(statePanel, catalog, name, shownPlace);
        const UpstreamItem *up = catalog.upstreamOf(name, shownPlace);
        if (recipe.upstream.declared()) {
            auto *row = new QHBoxLayout;
            auto *check = new QPushButton(tr("Check for updates"));
            check->setToolTip(tr("Asks upstream, over the network, for the newest version. Nothing is installed or changed."));
            connect(check, &QPushButton::clicked, this, [this, name, shownPlace] { emit checkUpstream(name, shownPlace); });
            row->addWidget(check);
            if (up && up->error.isEmpty() && !up->newer)
                row->addWidget(dim(text(tr("Upstream has nothing newer than %1.").arg(up->recipeVersion.isEmpty() ? recipe.version : up->recipeVersion))));
            row->addStretch();
            statePanel->addLayout(row);
        } else {
            statePanel->addWidget(dim(text(tr("This recipe does not say where its newest version is, so Recipe cannot look for one."), true)));
        }
    }

    whereItIs(left, catalog, name);
    left->addStretch();
    if (!bloodLook())
        pair->addLayout(left, 1);

    blood::Facts *facts = nullptr;
    auto fact = [&facts](QFormLayout *into, const QString &label, const QString &value) {
        if (bloodLook())
            facts->add(label, value);
        else
            into->addRow(dim(text(label)), text(value, true));
    };
    QWidget *comes = nullptr;
    QVBoxLayout *comesColumn = nullptr;
    if (bloodLook()) {
        comesColumn = group(columns->left(), tr("What comes with it"));
        facts = new blood::Facts(120);
        comesColumn->addWidget(facts);
        columns->left()->addStretch();
        facts->add(tr("Version"), recipe.version);
    } else {
        auto *panel = new Panel;
        panel->column()->addWidget(strong(tr("What comes with it")));
        comes = panel;
        comesColumn = panel->column();
    }
    auto *with = new QFormLayout;
    with->setHorizontalSpacing(16);
    with->setVerticalSpacing(7);
    with->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    const QString adds = addsWords(recipe);
    fact(with, tr("It adds"), adds.isEmpty() ? tr("its files only") : adds);
    if (recipe.afterInstall == QLatin1String("restart"))
        fact(with, tr("Afterwards"), tr("The computer must be restarted."));
    else if (recipe.afterInstall == QLatin1String("log-in-again"))
        fact(with, tr("Afterwards"), tr("You must log in again."));
    auto shownNames = [&catalog, shownPlace](const QStringList &names) {
        QStringList shown;
        for (const QString &each : names)
            shown << catalog.shownName(each, shownPlace);
        return shown.join(QObject::tr(", "));
    };
    if (!recipe.deps.isEmpty())
        fact(with, tr("Needs"), tr("%1, installed with it").arg(shownNames(recipe.deps)));
    QStringList buildOnly;
    for (const QString &each : recipe.buildDeps)
        if (!recipe.deps.contains(each))
            buildOnly << each;
    if (!buildOnly.isEmpty())
        fact(with, tr("To build it"), shownNames(buildOnly));
    if (!recipe.keeps.isEmpty())
        fact(with, tr("It keeps"), tr("its settings in %1. They stay when it is removed.").arg(recipe.keeps.join(tr(", "))));
    if (!recipe.license.isEmpty())
        fact(with, tr("Licence"), recipe.proprietary() ? tr("%1 (proprietary, not free software)").arg(recipe.license) : recipe.license);
    if (safeLink(recipe.homepage)) {
        auto *home = new QLabel(QStringLiteral("<a href=\"%1\">%2</a>")
                                    .arg(recipe.homepage.toHtmlEscaped(), QUrl(recipe.homepage).host().toHtmlEscaped()));
        home->setOpenExternalLinks(true);
        if (bloodLook()) {
            home->setFont(blood::mono(16));
            facts->add(tr("Home page"), home);
        } else {
            with->addRow(dim(text(tr("Home page"))), home);
        }
    } else if (!recipe.homepage.isEmpty()) {
        fact(with, tr("Home page"), recipe.homepage);
    }
    if (recipe.details.isEmpty() && recipe.homepage.isEmpty() && recipe.license.isEmpty()) {
        if (bloodLook())
            facts->add(tr("About"), tr("This recipe says nothing about itself yet."));
        else
            with->addRow(dim(text(tr("About"))), dim(text(tr("This recipe says nothing about itself yet."), true)));
    }
    if (bloodLook()) {
        delete with;
        delete pair;
        body->addWidget(columns);
    } else {
        comesColumn->addLayout(with);
        comesColumn->addStretch();
        pair->addWidget(comes, 1);
        body->addLayout(pair);
    }

    // The recipe: where it is from, and what each step does.
    auto *recipePanel = new Panel;
    auto *recipeHead = new QHBoxLayout;
    recipeHead->setSpacing(12);
    recipeHead->addWidget(strong(tr("The recipe")));
    if (!recipe.path.isEmpty()) {
        auto *file = new QLabel(QFileInfo(recipe.path).fileName());
        file->setTextFormat(Qt::PlainText);
        file->setFont(fixedFont());
        recipeHead->addWidget(file);
    }
    if (its)
        recipeHead->addWidget(dim(text(tr("from %1").arg(its->shown()))));
    recipeHead->addStretch();
    // A recipe this system cannot run can still be read.
    if (!bloodLook() && (!recipe.path.isEmpty() || !recipe.runsHere)) {
        auto *read = new QPushButton(tr("Read it"));
        connect(read, &QPushButton::clicked, this, [this, name, shownPlace] { emit readRecipe(name, shownPlace); });
        recipeHead->addWidget(read);
    }
    recipePanel->column()->addLayout(recipeHead);
    // The single steps are hidden behind a link.
    if (!bloodLook()) {
        stepsLink = linkLabel(tr("One step at a time ›"));
        recipePanel->column()->addWidget(stepsLink, 0, Qt::AlignLeft);
    } else {
        recipePanel->setFrameShape(QFrame::NoFrame);
        recipePanel->setBackgroundRole(QPalette::Window); // so that grey words are grey
        recipePanel->column()->setContentsMargins(0, 8, 0, 0);
    }
    body->addWidget(recipePanel);

    Rows steps;
    auto authorNote = [&recipe](const char *step) {
        const QString written = recipe.notes.value(QLatin1String(step));
        return written.isEmpty() ? QString() : tr(" The author's note: %1").arg(written);
    };
    auto button = [this](const QString &words, std::function<void()> then, bool enabled = true) {
        auto *each = new QPushButton(words);
        each->setEnabled(enabled);
        connect(each, &QPushButton::clicked, this, [then] { then(); });
        return each;
    };
    if (singleSteps && recipe.hasStep(QStringLiteral("download")))
        steps.add(tr("Download"),
                  tr("%1 Holds %2 on disk.%3").arg(fetchSentence(recipe), bytesText(disk.downloads), authorNote("download")),
                  {button(tr("Download"), [this, name, stepPlace] { emit runStep(name, stepPlace, QStringLiteral("download")); }),
                   button(tr("Remove the download"), [this, name, stepPlace] { emit cleanup(name, stepPlace, Cleanup::Downloads); },
                          disk.downloads > 0)});
    if (singleSteps && recipe.compiles())
        steps.add(tr("Build"),
                  tr("%1 Holds %2 on disk.%3").arg(buildSentence(recipe), bytesText(disk.build + disk.unfinished), authorNote("build")),
                  {button(tr("Build"), [this, name, stepPlace] { emit runStep(name, stepPlace, QStringLiteral("build")); }),
                   button(tr("Remove the build"), [this, name, stepPlace] { emit cleanup(name, stepPlace, Cleanup::Build); },
                          disk.build + disk.unfinished > 0)});
    const InstalledItem *firstHeld = held.isEmpty() ? nullptr : held.first();
    const bool removable = firstHeld && !firstHeld->base && !firstHeld->partOfSystem && !firstHeld->leavesOther
                           && (firstHeld->inStore || catalog.neededBy(name, catalog.systemTarget()).isEmpty());
    steps.add(tr("Install"),
              tr("%1%2%3").arg(installSentence(recipe), firstHeld ? tr(" Holds %1 on disk.").arg(bytesText(firstHeld->sizeBytes)) : QString(),
                               authorNote("install")),
              {button(tr("Install"), [this, name, stepPlace] { emit runStep(name, stepPlace, QStringLiteral("install")); }, !nowhere),
               button(tr("Remove only the program"),
                      [this, name, firstHeld] { emit removeProgramOnly(name, firstHeld->place); }, removable)});
    if (singleSteps)
        steps.add(tr("Clean up"),
              tr("Deletes its downloads and build material. The installed program stays. Holds %1 on disk.").arg(bytesText(disk.total())),
              {button(tr("Clean up"), [this, name, stepPlace] { emit cleanup(name, stepPlace, Cleanup::Everything); }, disk.total() > 0)});
    auto *keepBox = new QCheckBox(tr("Keep downloads and build after installing"));
    keepBox->setChecked(keep);
    QString keepTip = tr("Off: an install deletes them when it is done. On: they stay, and Storage lists them as kept.");
    if (catalog.twoPlaces)
        keepTip += tr(" An install or update for everyone keeps none.");
    keepBox->setToolTip(keepTip);
    connect(keepBox, &QCheckBox::toggled, this, [this, name](bool on) { emit keepChanged(name, on); });
    steps.panel->column()->addWidget(keepBox);
    if (bloodLook()) {
        // A page of its own in the place of the program's: back, the name, the steps.
        auto *view = new QWidget;
        auto *page = new QVBoxLayout(view);
        page->setContentsMargins(0, 0, 0, 0);
        page->setSpacing(16);
        auto *top = new QHBoxLayout;
        top->setSpacing(20);
        auto *leave = linkLabel(tr("One step at a time ‹"));
        top->addWidget(leave);
        top->addWidget(new blood::Name(recipe.shown(), 18), 1);
        page->addLayout(top);
        page->addWidget(new blood::Headline(tr("One step at a time")));
        page->addWidget(steps.panel);
        view->hide();
        static_cast<QVBoxLayout *>(inner->layout())->insertWidget(1, view);
        // One red button on each of the two: the step's Install here.
        for (QPushButton *each : steps.panel->findChildren<QPushButton *>())
            if (each->text() == tr("Install"))
                blood::setKind(each, blood::Kind::Main);
        blood::oneMain(whole);
        connect(stepsLink, &ClickLabel::clicked, this, [whole, view] {
            whole->hide();
            view->show();
        });
        connect(leave, &ClickLabel::clicked, this, [whole, view] {
            view->hide();
            whole->show();
        });
    } else {
        steps.panel->setVisible(false);
        body->addWidget(steps.panel);
        connect(stepsLink, &ClickLabel::clicked, this, [stepsLink, panel = steps.panel] {
            panel->setVisible(!panel->isVisibleTo(panel->parentWidget()));
            stepsLink->setText(panel->isVisibleTo(panel->parentWidget()) ? tr("One step at a time ‹") : tr("One step at a time ›"));
        });
        body->addStretch();
    }

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(inner);
    column->addWidget(scroll, 1);
}

void RecipePage::whereItIs(QVBoxLayout *body, const Catalog &catalog, const QString &name)
{
    QVBoxLayout *rooms = group(body, tr("Where it is"));
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(6);
    grid->setColumnStretch(1, 1);
    int row = 0;
    for (Place place : {Place::Me, Place::Computer, Place::Other}) {
        const InstalledItem *item = catalog.installedItem(name, place);
        if (place == Place::Other && !item)
            continue;
        if (!catalog.twoPlaces && place != Place::Computer)
            continue;
        // Software of the system itself is never for one person: no "for me" row to say it is not there.
        if (place == Place::Me && !item && (catalog.intoSystemOnly(name, Place::Me) || catalog.intoSystemOnly(name, Place::Computer)))
            continue;
        const QString label = catalog.ab && place == Place::Computer ? tr("For everyone, in %1").arg(catalog.bootedWords())
                              : catalog.twoPlaces ? placeTitle(place, catalog.otherRoot)
                                                  : tr("In this store");
        QString state;
        if (!item) {
            state = tr("Not installed");
        } else {
            QStringList parts{tr("Version %1").arg(item->version)};
            if (item->installedOn.isValid())
                parts << tr("installed on %1").arg(QLocale().toString(item->installedOn, "d MMMM yyyy"));
            if (item->sizeBytes)
                parts << bytesText(item->sizeBytes);
            if (place == Place::Other)
                parts << tr("active when %1 is started").arg(catalog.otherRoot.isEmpty() ? tr("that root") : tr("root %1").arg(catalog.otherRoot));
            state = parts.join(tr(" · "));
            QStringList sentences;
            if (item->leavesOther)
                sentences << tr("%1 no longer holds it.").arg(catalog.otherWords().left(1).toUpper() + catalog.otherWords().mid(1));
            if (place == Place::Other)
                sentences << tr("It cannot be opened until then.");
            else if (!item->inStore && !item->partOfSystem)
                sentences << catalog.cannotOpenWords();
            // What else installed in that root needs it.
            if (!item->inStore && !item->base) {
                const QStringList needed = catalog.neededBy(name, place == Place::Other ? Place::Other : Place::Computer);
                if (!needed.isEmpty())
                    sentences << tr("Needed by: %1.").arg(catalog.shownNames(needed).join(tr(", ")));
            }
            const UpdateItem *update = catalog.update(name, place);
            if (update)
                sentences << tr("%1 is ready.").arg(update->to);
            if (!sentences.isEmpty())
                state += tr(". %1").arg(sentences.join(QLatin1Char(' ')));
        }
        grid->addWidget(dim(text(label)), row, 0, Qt::AlignTop);
        QLabel *value = text(state, true);
        if (!item)
            dim(value);
        grid->addWidget(value, row, 1);
        ++row;
    }
    rooms->addLayout(grid);
}

void RecipePage::actionRows(QVBoxLayout *body, const Catalog &catalog, const QString &name,
                            const QList<const InstalledItem *> &held)
{
    const bool several = held.size() > 1;
    auto where = [&catalog](Place place) {
        if (!catalog.twoPlaces)
            return QString();
        return place == Place::Me ? tr("for me") : place == Place::Computer ? tr("for everyone") : tr("in the other root");
    };
    if (!held.isEmpty()) {
        Rows rows;
        for (const InstalledItem *item : held) {
            const Place place = item->place;
            const QString at = several ? tr(" (%1)").arg(where(place)) : QString();
            // The base is the system itself: it is replaced by a newer release, never removed.
            if (item->base || item->partOfSystem || item->leavesOther)
                continue;
            // What else in the root the change goes into needs it: it stays while they are installed.
            const QStringList needed = item->inStore ? QStringList() : catalog.neededBy(name, catalog.systemTarget());
            if (!needed.isEmpty()) {
                rows.add(tr("Remove%1").arg(at),
                         tr("Needed by %1, so it cannot be removed while they are installed. Remove those first.")
                             .arg(catalog.shownNames(needed).join(tr(", "))));
                continue;
            }
            auto *remove = new QPushButton(tr("Remove…"));
            connect(remove, &QPushButton::clicked, this, [this, name, place] { emit this->remove(name, place); });
            const QString removed = !item->inStore ? catalog.takenOutWords(*item) : tr("No longer installed.");
            rows.add(tr("Remove%1").arg(at), removed, {remove});
        }
        // Nothing here can be removed: no empty panel.
        if (rows.row)
            body->addWidget(rows.panel);
        else
            delete rows.panel;
    }
}

void RecipePage::showReceipt(const Catalog &catalog, const QString &name)
{
    QVBoxLayout *column = fresh();
    const QList<const InstalledItem *> held = catalog.installedEverywhere(name);
    const bool several = held.size() > 1;

    auto *backLink = new ClickLabel(tr("‹ Installed"));
    dim(backLink);
    connect(backLink, &ClickLabel::clicked, this, &RecipePage::backToInstalled);
    column->addWidget(backLink, 0, Qt::AlignLeft);

    auto *inner = new QWidget;
    auto *body = new QVBoxLayout(inner);
    body->setContentsMargins(0, 0, 2, 0);
    body->setSpacing(14);

    // The top: what the receipt calls it. There is no recipe to say more.
    auto *header = new QHBoxLayout;
    header->setSpacing(bloodLook() ? 28 : 16);
    if (bloodLook())
        header->addWidget(blood::snugPicture(name, QString(), 144), 0, Qt::AlignTop);
    else
        header->addWidget(new Tile(name, QString(), 52), 0, Qt::AlignTop);
    auto *words = new QVBoxLayout;
    words->setSpacing(1);
    words->addWidget(heading(name));
    // Another place's list may still have one; a run for this place does not look there.
    const bool elsewhere = catalog.recipe(name);
    const auto gone = std::find_if(held.cbegin(), held.cend(), [&](const InstalledItem *item) { return !catalog.recipe(name, item->place); });
    if (held.first()->partOfSystem)
        words->addWidget(text(tr("It is part of this system: an update replaces it, and it is not removed."), true));
    else
        words->addWidget(text((elsewhere && gone != held.cend() ? goneWords(catalog, **gone)
                                     : tr("Its recipe is gone: no recipe for it is in the collection or in the sources any more."))
                              + tr(" This page says what its receipt says."),
                          true));
    words->addWidget(dim(text(tr("Version %1").arg(held.first()->version))));
    header->addLayout(words, 1);
    auto *buttons = new QHBoxLayout;
    for (const InstalledItem *item : held) {
        if (item->inStore && item->place != Place::Other && !item->menu.isEmpty()) {
            const Place place = item->place;
            auto *open = primary(tr("Open"));
            connect(open, &QPushButton::clicked, this, [this, name, place] { emit this->open(name, place); });
            buttons->addWidget(open);
            break;
        }
    }
    header->addLayout(buttons);
    body->addLayout(header);

    whereItIs(body, catalog, name);

    // What the receipt holds, for each place that has one.
    for (const InstalledItem *item : held) {
        QString title = tr("What its receipt says");
        if (several)
            title = tr("What its receipt says (%1)").arg(placeTitle(item->place, catalog.otherRoot).toLower());
        QVBoxLayout *panel = group(body, title);
        auto *form = new QFormLayout;
        form->setHorizontalSpacing(16);
        form->setVerticalSpacing(7);
        auto fact = [form](const QString &label, QLabel *value) { form->addRow(dim(text(label)), value); };
        fact(tr("Name"), text(item->name, true));
        fact(tr("Version"), text(item->version, true));
        if (item->installedOn.isValid())
            fact(tr("Installed on"), text(QLocale().toString(item->installedOn, "d MMMM yyyy"), true));
        if (item->sizeBytes)
            fact(tr("Size"), text(bytesText(item->sizeBytes), true));
        QString from;
        if (item->source.isEmpty()) {
            from = tr("The receipt names no source: Recipe records one only for a recipe fetched from a remote source.");
        } else {
            const Origin *origin = catalog.origin(item->source, item->place);
            from = origin ? tr("The source %1").arg(origin->shown()) : tr("The source %1, which is not among the sources any more").arg(item->source);
            if (!item->commit.isEmpty())
                from += tr(", at commit %1").arg(item->commit);
        }
        fact(tr("It came from"), text(from, true));
        if (!item->receiptRecipe.isEmpty()) {
            QLabel *file = text(item->receiptRecipe, true);
            file->setFont(fixedFont());
            form->addRow(dim(text(tr("Its recipe file"))), file);
            form->addRow(QString(), dim(text(elsewhere && QFileInfo::exists(item->receiptRecipe) ? tr("The file is still there.")
                                             : QFileInfo::exists(item->receiptRecipe)
                                                 ? tr("The file is still there, but no source or recipe folder lists it.")
                                                 : tr("The file is not there any more."),
                                             true)));
        }
        panel->addLayout(form);
    }

    // Remove works from the receipt.
    actionRows(body, catalog, name, held);
    body->addStretch();

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(inner);
    column->addWidget(scroll, 1);
}

// ---------------------------------------------------------------- A run

void RunPage::begin(const Catalog &catalog, const QString &name, Run *run, Place place, bool system, const QString &doing,
                    const QString &done, const QString &step)
{
    all_ = false;
    singleStep_ = step;
    catalog_ = catalog;
    name_ = name;
    run_ = run;
    concluded_ = false;
    system_ = system;
    answer_ = QJsonObject();
    marks_.clear();
    planned_.clear();
    stepMessage_.clear();
    lines_.clear();
    log_.clear();
    doneWords_ = done;
    doingWords_ = doing;
    stepsTotal_ = stepsStarted_ = 0;
    const Recipe *found = catalog_.recipe(name, place);
    const UpdateItem *update = catalog_.update(name, place);
    Recipe recipe = found ? *found : Recipe{};
    if (!found) { // one of the system's own programs, or one whose recipe is gone
        recipe.name = name;
        recipe.version = update ? update->to : QString();
    }
    // An update where the window runs one: what the other root does not hold is installed there.
    const InstalledItem *installed = catalog_.installedItem(name, place);
    const bool updating = installed && !installed->leavesOther;
    updatingFrom_ = updating && doing.isEmpty() ? installed->version : QString();
    place_ = place;

    QVBoxLayout *whole = whole_ = fresh();
    column_ = bloodLook() ? blood::scrolled(whole, 16) : whole;
    const QString heading_ = !doing.isEmpty()              ? doing
                             : updatingFrom_.isEmpty() ? tr("Installing %1").arg(recipe.shown())
                                                       : tr("Updating %1").arg(recipe.shown());
    QHBoxLayout *header = nullptr;
    if (bloodLook()) {
        // The headline alone, and under it what it is.
        header = new QHBoxLayout;
        head_ = new QWidget;
        auto *words = new QVBoxLayout(head_);
        words->setContentsMargins(0, 0, 0, 0);
        words->setSpacing(6);
        title_ = new blood::Headline(heading_);
        words->addWidget(title_);
        if (!recipe.description.isEmpty())
            words->addWidget(blood::sentence(recipe.description, 18));
        words->addWidget(blood::note(recipe.category.isEmpty() ? QObject::tr("Version %1").arg(recipe.version)
                                                               : QObject::tr("Version %1 · %2").arg(recipe.version, categoryTitle(recipe.category)), 15));
        header->addWidget(head_, 1);
    } else {
        header = recipeHeader(recipe, heading_, &title_);
    }
    auto *actions = new QVBoxLayout;
    actions->setSpacing(6);
    stop_ = new QPushButton(tr("Stop"));
    connect(stop_, &QPushButton::clicked, this, [this, run] {
        stop_->setText(tr("Stopping…"));
        stop_->setEnabled(false);
        stopNote_->setText(tr("It stops after the current step. What is already fetched and built is kept."));
        run->stop();
    });
    connect(run, &Run::stoppabilityChanged, this, [this, run] {
        // Asked already: the stop takes effect at the next safe point.
        if (run != run_ || !stop_ || !stop_->isVisible() || stop_->text() == tr("Stopping…"))
            return;
        if (run->stoppable()) {
            stop_->setEnabled(true);
            stopNote_->setText(tr("Stopping keeps what is already fetched and built"));
        } else if (!run->stopPart().isEmpty()) {
            stop_->setEnabled(false);
            stopNote_->setText(tr("%1 cannot be stopped once begun. It takes up to %2 s.")
                                   .arg(run->stopPart())
                                   .arg(run->stopSeconds()));
        }
    });
    stopNote_ = dim(text(tr("Stopping keeps what is already fetched and built"), bloodLook()));
    if (bloodLook()) {
        // Stop is under the output, with its note beside it.
        delete actions;
        column_->addLayout(header);
    } else {
        actions->addWidget(stop_, 0, Qt::AlignRight);
        actions->addWidget(stopNote_);
        header->addLayout(actions);
        column_->addLayout(header);
    }

    auto *planPanel = new Panel;
    planBox_ = planPanel;
    plan_ = new QGridLayout;
    plan_->setHorizontalSpacing(10);
    plan_->setVerticalSpacing(10);
    plan_->setColumnStretch(7, 1);
    planPanel->column()->addLayout(plan_);
    bar_ = progressBar();
    state_ = dim(text(tr("Starting"), bloodLook()));
    if (bloodLook()) {
        // The pulse, what is being done, then the steps under thin lines.
        planPanel->setFrameShape(QFrame::NoFrame);
        planPanel->setBackgroundRole(QPalette::Window); // so that grey words are grey
        planPanel->column()->setContentsMargins(0, 0, 0, 0);
        planPanel->column()->setSpacing(8);
        planPanel->column()->insertWidget(0, bar_);
        planPanel->column()->insertWidget(1, state_);
        plan_->setColumnStretch(7, 0);
        plan_->setColumnStretch(2, 1);
    } else {
        planPanel->column()->addWidget(bar_);
        planPanel->column()->addWidget(state_);
    }
    column_->addWidget(planPanel);

    outputTitle_ = strong(tr("Output"));
    output_ = new OutputView;
    addOutput(column_, outputTitle_, output_);
    if (bloodLook()) {
        stop_->setMinimumHeight(48);
        auto *row = new QHBoxLayout;
        row->setSpacing(12);
        row->addWidget(stop_);
        row->addWidget(stopNote_, 1);
        whole->addLayout(row);
    }

    connect(run, &Run::event, this, [this, run](const QJsonObject &event) {
        if (run == run_)
            onEvent(event);
    });
    connect(run, &Run::output, this, [this, run](const QString &line) {
        if (run != run_)
            return;
        output_->add(line);
        lines_ << line;
        if (lines_.size() > 400)
            lines_.removeFirst();
        // `recipe` says where it keeps the log and the retained record of a run, in a plain line:
        // "recipe: diagnostics: DIRECTORY" (tools/recipe, invocation_log.rs).
        static const QRegularExpression where(QStringLiteral(R"(diagnostics:\s+(/\S.*?)\s*$)"));
        const QRegularExpressionMatch found = where.match(line);
        if (found.hasMatch())
            log_ = found.captured(1);
    });
    // The command's exit ends the run when no last event did (or the run is written into the
    // other root afterwards). A command that lingers after its last event changes nothing.
    connect(run, &Run::finished, this, [this, run](bool ok) {
        if (run == run_)
            conclude(ok);
        run->deleteLater();
    });
    emit status(tr("Starting %1").arg(recipe.shown()));
}

// ---------------------------------------------------------------- Update all

// "Update all": one run for everyone, then one for the person, on one page. Each phase has its own
// plan and progress; the output is one box, read in the order the runs wrote it.
void RunPage::beginAll(const Catalog &catalog, const QStringList &forEveryone, const QStringList &forMe)
{
    all_ = true;
    phase_ = 0;
    everyone_ = forEveryone;
    mine_ = forMe;
    results_.clear();
    marks_.clear();
    planned_.clear();
    stepMessage_.clear();
    lines_.clear();
    log_.clear();
    recipeFailure_.clear();
    phaseNames_.clear();
    stepsTotal_ = stepsStarted_ = 0;
    concluded_ = false;
    anyFailed_ = anyUpdated_ = broke_ = false;
    answer_ = QJsonObject();
    catalog_ = catalog;
    run_ = nullptr;
    name_.clear();
    singleStep_.clear();
    updatingFrom_.clear();
    doneWords_.clear();
    doingWords_.clear();
    system_ = false;
    title_ = nullptr;
    plan_ = nullptr;
    bar_ = nullptr;
    state_ = nullptr;
    stop_ = nullptr;
    stopNote_ = nullptr;

    column_ = whole_ = fresh();
    if (bloodLook())
        column_ = blood::scrolled(whole_, 16);
    QStringList parts;
    if (!forEveryone.isEmpty())
        parts << tr("%1 for everyone").arg(counted(forEveryone.size(), tr("%1 program"), tr("%1 programs")));
    if (!forMe.isEmpty())
        parts << tr("%1 for you").arg(counted(forMe.size(), tr("%1 program"), tr("%1 programs")));
    auto *top = new QVBoxLayout;
    top->setSpacing(1);
    top->addWidget(heading(tr("Updating %1")
                               .arg(counted(forEveryone.size() + forMe.size(), tr("%1 program"), tr("%1 programs")))));
    QString line = parts.join(tr(", then ")) + QLatin1Char('.');
    if (!forEveryone.isEmpty() && !forMe.isEmpty())
        line += tr(" The run for everyone comes first: if its password is turned down, nothing else starts.");
    top->addWidget(dim(text(line, true)));
    column_->addLayout(top);

    auto *phases = new QWidget;
    phaseColumn_ = new QVBoxLayout(phases);
    phaseColumn_->setContentsMargins(0, 0, 0, 0);
    phaseColumn_->setSpacing(10);
    column_->addWidget(phases);

    outputTitle_ = strong(tr("Output"));
    output_ = new OutputView;
    addOutput(column_, outputTitle_, output_);

    emit status(tr("Updating %1")
                    .arg(counted(forEveryone.size() + forMe.size(), tr("%1 program"), tr("%1 programs"))));
}

void RunPage::followPhase(Run *run, Place place, bool system)
{
    run_ = run;
    place_ = place;
    system_ = system;
    phaseStarted_ = false;
    ++phase_;
    phaseNames_ = place == Place::Me ? mine_ : everyone_;
    const QString root = catalog_.otherRoot.isEmpty() ? tr("that root") : tr("root %1").arg(catalog_.otherRoot);
    const QString title = place == Place::Me ? tr("For me · your own store, active at once")
                          : catalog_.ab
                              ? tr("For everyone · written into %1, active when %2 is started").arg(catalog_.otherWords(), root)
                              : tr("For everyone · written into the system, active at once");
    startAllPhase(title, run);
}

void RunPage::startAllPhase(const QString &title, Run *run)
{
    auto *panel = new Panel;
    if (bloodLook())
        panel->setBackgroundRole(QPalette::Window);
    QLabel *head = strong(title);
    head->setWordWrap(bloodLook());
    panel->column()->addWidget(head);
    plan_ = new QGridLayout;
    plan_->setHorizontalSpacing(10);
    plan_->setVerticalSpacing(10);
    plan_->setColumnStretch(7, 1);
    panel->column()->addLayout(plan_);
    bar_ = progressBar();
    panel->column()->addWidget(bar_);
    state_ = dim(text(tr("Starting")));
    panel->column()->addWidget(state_);
    auto *row = new QHBoxLayout;
    stopNote_ = dim(text(tr("Stopping keeps what is already fetched and built")));
    stop_ = new QPushButton(tr("Stop"));
    connect(stop_, &QPushButton::clicked, this, [this, run] {
        stop_->setText(tr("Stopping…"));
        stop_->setEnabled(false);
        stopNote_->setText(tr("It stops after the current step. What is already fetched and built is kept."));
        run->stop();
    });
    connect(run, &Run::stoppabilityChanged, this, [this, run] {
        if (run != run_ || !stop_ || !stop_->isVisible() || stop_->text() == tr("Stopping…"))
            return;
        if (run->stoppable()) {
            stop_->setEnabled(true);
            stopNote_->setText(tr("Stopping keeps what is already fetched and built"));
        } else if (!run->stopPart().isEmpty()) {
            stop_->setEnabled(false);
            stopNote_->setText(tr("%1 cannot be stopped once begun. It takes up to %2 s.")
                                   .arg(run->stopPart())
                                   .arg(run->stopSeconds()));
        }
    });
    row->addWidget(stopNote_, 1);
    row->addWidget(stop_, 0, Qt::AlignRight);
    panel->column()->addLayout(row);
    phaseColumn_->addWidget(panel);

    connect(run, &Run::event, this, [this, run](const QJsonObject &event) {
        if (run != run_)
            return;
        phaseStarted_ = true;
        onEvent(event);
    });
    connect(run, &Run::output, this, [this, run](const QString &line) {
        if (run != run_)
            return;
        // Not a sign that the run began: a refused password prints a line of its own and nothing else.
        output_->add(line);
        lines_ << line;
        if (lines_.size() > 400)
            lines_.removeFirst();
        // `recipe` says where it keeps the log and the retained record of a run, in a plain line.
        static const QRegularExpression where(QStringLiteral(R"(diagnostics:\s+(/\S.*?)\s*$)"));
        const QRegularExpressionMatch found = where.match(line);
        if (found.hasMatch())
            log_ = found.captured(1);
    });
    connect(run, &Run::finished, this, [this, run](bool ok) {
        if (run == run_)
            endAllPhase(run, ok);
        run->deleteLater();
    });
}

void RunPage::endAllPhase(Run *run, bool ok)
{
    answer_ = QJsonDocument::fromJson(run->answer()).object();
    // The run began once it sent its first event; a line of output is not that (a password turned
    // down prints one and exits 126 or 127).
    const bool started = phaseStarted_;
    const bool stopped = run->stopped();
    // Asked to stop, whether or not the run ended before it could: what follows it does not start.
    const bool stopping = run->stopping();
    const int exitCode = run->exitCode();
    const QString problem = run->problem();
    const QStringList names = phaseNames_;
    if (bar_)
        bar_->hide();
    if (stop_)
        stop_->hide();
    if (stopNote_)
        stopNote_->hide();
    for (StepMark *stepMark : marks_)
        if (stepMark->state() == StepMark::Running)
            stepMark->setState(ok ? StepMark::Done : StepMark::Failed);
    // The person's own run follows the one for everyone, unless that one never started (the
    // password was turned down) or was stopped (Stop ends the whole update): then nothing else
    // starts. When only the person's own programs were updated, there was no first phase for
    // everyone.
    const bool more = phase_ == 1 && place_ != Place::Me && !mine_.isEmpty();
    if (started) {
        recordPhase(names, stopped, problem);
    } else {
        const bool refused = place_ != Place::Me && pkexecRefused(exitCode);
        if (refused) {
            results_ << tr("The administrator password was not given; nothing was updated.");
        } else {
            results_ << tr("Nothing in this place was updated: the run did not start.");
            if (!problem.isEmpty())
                results_ << problem;
        }
        recordNotStarted(names, QString());
        anyFailed_ = true;
        broke_ = broke_ || (!refused && !stopping);
    }
    if (state_) {
        if (!started)
            state_->setText(tr("It did not start."));
        else if (stopped)
            state_->setText(tr("Stopped."));
        else
            state_->setText(ok ? tr("Done.") : tr("It did not finish."));
    }
    run_ = nullptr;
    if (more && started && !stopping) {
        emit status(tr("Updating the programs of your own store"));
        emit nextPhase();
        return;
    }
    if (more)
        recordNotStarted(mine_, started ? tr("you asked to stop") : tr("the run for everyone did not start"));
    finishAll();
}

void RunPage::recordNotStarted(const QStringList &names, const QString &why)
{
    if (names.isEmpty())
        return;
    QStringList shown;
    for (const QString &name : names)
        shown << catalog_.shownName(name, names == mine_ ? Place::Me : place_);
    results_ << (why.isEmpty() ? tr("Not started: %1.").arg(namesList(shown))
                               : tr("Not started: %1, because %2.").arg(namesList(shown), why));
    anyFailed_ = true;
}

// Each program of the run is named with its fate, from what the command itself said: its
// `outcomes` (one entry per name, with `ok`, and `changed` and `version`, or `error`; `not_in_release` and
// its `reason` for one kept as it is). A run that was stopped prints its answer too (`stopped: true`, the
// finished names `ok`, the others `ok: false, stopped: true`); the step marks are read only when it printed none.
void RunPage::recordPhase(const QStringList &names, bool stopped, const QString &problem)
{
    QMap<QString, QJsonObject> outcomes;
    for (const QJsonValue &value : answer_["outcomes"].toArray()) {
        const QJsonObject outcome = value.toObject();
        outcomes.insert(outcome["name"].toString(), outcome);
    }
    QStringList updated, current, stoppedNames, notReached;
    for (const QString &name : names) {
        const QString shown = catalog_.shownName(name, place_);
        bool failedStep = false, pending = false, any = false;
        for (auto it = marks_.cbegin(); it != marks_.cend(); ++it) {
            if (!it.key().startsWith(name + QLatin1Char(':')))
                continue;
            any = true;
            const StepMark::State state = it.value()->state();
            failedStep = failedStep || state == StepMark::Failed;
            pending = pending || state == StepMark::Pending || state == StepMark::Running;
        }
        auto failed = [&](const QString &why) {
            results_ << (why.isEmpty() ? tr("%1 did not update.").arg(shown) : tr("%1 did not update: %2.").arg(shown, why));
            anyFailed_ = broke_ = true;
        };
        if (outcomes.contains(name)) {
            const QJsonObject outcome = outcomes.value(name);
            if (!outcome["ok"].toBool()) {
                if (outcome["stopped"].toBool())
                    stoppedNames << shown;
                else
                    failed(outcome["error"].toString());
            } else if (outcome["not_in_release"].toBool()) {
                const QString reason = outcome["reason"].toString();
                results_ << (reason.isEmpty() ? tr("%1 was not changed.").arg(shown)
                                              : tr("%1 was not changed: %2").arg(shown, sentence(reason)));
            } else if (!outcome["changed"].toBool()) {
                current << shown;
            } else {
                updated << shown;
            }
            continue;
        }
        if (stopped) {
            // No answer was printed (the command went away): what was finished is what its marks say.
            if (!system_ && any && !pending && !failedStep)
                updated << shown;
            else
                stoppedNames << shown;
            continue;
        }
        // No outcome for it: Recipe's own words, as the run's events gave them.
        if (failedStep || recipeFailure_.contains(name)) {
            failed(!recipeFailure_.value(name).isEmpty() ? recipeFailure_.value(name)
                   : !stepMessage_.value(name).isEmpty() ? stepMessage_.value(name) : problem);
            continue;
        }
        notReached << shown;
    }
    if (!updated.isEmpty()) {
        results_ << tr("Updated %1.").arg(namesList(updated));
        anyUpdated_ = true;
    }
    if (!current.isEmpty())
        results_ << tr("Already up to date: %1.").arg(namesList(current));
    if (!stoppedNames.isEmpty()) {
        results_ << tr("Stopped before they finished: %1.").arg(namesList(stoppedNames));
        anyFailed_ = true;
    }
    if (!notReached.isEmpty()) {
        results_ << tr("Not reached: %1.").arg(namesList(notReached));
        anyFailed_ = true;
    }
    // What was really written into the root, as the command's answer says: not whether it ended well.
    if (system_ && !answer_["packages"].toArray().isEmpty()) {
        const QString other = answer_["other_root"].toString();
        if (!other.isEmpty())
            results_ << tr("Written into the other root (%1). It becomes active when root %1 is started.").arg(other);
        else
            results_ << tr("Written into the system. It is active at once; programs that are already running may need a restart.");
        anyUpdated_ = true;
    }
    if (system_ && answer_.value(QLatin1String("effects")).toObject().value(QLatin1String("status")).toString() == QLatin1String("failed")) {
        results_ << cachesFailedWords();
        anyFailed_ = true;
    }
}

void RunPage::finishAll()
{
    concluded_ = true;
    emit status(QString());
    for (StepMark *stepMark : marks_)
        if (stepMark->state() == StepMark::Running)
            stepMark->setState(StepMark::Pending);
    bar_->hide();
    stop_->hide();
    stopNote_->hide();

    const QString headline = !anyFailed_ ? tr("Everything that could be updated is updated")
                             : anyUpdated_ ? tr("Updated what it could; the programs below did not update")
                                           : tr("Nothing was updated");
    QVBoxLayout *said = nullptr;
    QWidget *about = nullptr;
    if (bloodLook()) {
        // The drop only where something went wrong, not where the person stopped it.
        if (broke_) {
            auto *broken = new blood::Broken(headline, QString());
            said = broken->column();
            column_->insertWidget(1, broken);
        } else {
            auto *plain = new QWidget;
            said = new QVBoxLayout(plain);
            said->setContentsMargins(0, 0, 0, 0);
            said->addWidget(new blood::Headline(headline));
            column_->insertWidget(1, plain);
        }
        // The headline says what the page is now; what was to be updated goes under the results.
        QLayout *top = column_->itemAt(0)->layout();
        top->itemAt(0)->widget()->hide();
        about = top->takeAt(1)->widget();
    } else {
        auto *verdict = anyFailed_ ? static_cast<Panel *>(new Verdict) : new Panel;
        verdict->setFrameShape(QFrame::NoFrame);
        verdict->column()->addWidget(strong(headline));
        said = verdict->column();
        column_->insertWidget(1, verdict);
    }
    if (results_.isEmpty())
        said->addWidget(text(tr("Nothing was updated."), true));
    for (const QString &line : results_)
        said->addWidget(text(line, true));
    if (about)
        said->addWidget(about);

    auto *showOutput = new QPushButton(tr("Show the output"));
    showOutput->setCheckable(true);
    connect(showOutput, &QPushButton::toggled, this, [this](bool on) {
        showOutputOf(outputTitle_, output_, on);
        reveal(output_, on);
    });
    auto *leave = new QPushButton(tr("Back"));
    connect(leave, &QPushButton::clicked, this, &RunPage::back);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(showOutput);
    buttons->addWidget(leave);
    buttons->addStretch();
    if (bloodLook()) {
        delete buttons;
        blood::setKind(showOutput, blood::Kind::Line, 48);
        blood::setKind(leave, blood::Kind::Quiet, 48);
        blood::foot(whole_, {showOutput, leave});
    } else {
        said->addLayout(buttons);
    }
    showOutputOf(outputTitle_, output_, false);
    column_->addStretch();
    emit allEnded(anyFailed_);
}

void RunPage::addPlanRow(const QString &recipe, const QStringList &steps)
{
    const int row = plan_->rowCount();
    const Recipe *found = catalog_.recipe(recipe, place_);
    // The effects recipe is the system's own: its steps rebuild the caches after the change.
    const QString effects = recipe == QLatin1String("effects") && !found ? tr("System caches") : recipe;
    QLabel *name = recipe == name_ ? strong(found ? found->shown() : recipe) : dim(text(effects));
    name->setMinimumWidth(110);
    if (bloodLook() && recipe == name_ && !steps.isEmpty()) {
        // The program's own steps under one another; its name is the headline.
        delete name;
        int at = plan_->rowCount();
        for (int index = 0; index < steps.size(); ++index) {
            auto *stepMark = new StepMark(index + 1);
            marks_.insert(recipe + ':' + steps[index], stepMark);
            plan_->addWidget(blood::thinLine(), at++, 0, 1, -1);
            // A row of its own, so another recipe's name column does not part the mark from its words.
            auto *line = new QHBoxLayout;
            line->setSpacing(16);
            line->addWidget(stepMark);
            line->addWidget(blood::value(stepTitle(steps[index]), 17), 1);
            plan_->addLayout(line, at++, 0, 1, -1);
        }
        stepsTotal_ += steps.size();
        return;
    }
    plan_->addWidget(name, row, 0);
    planned_.insert(recipe);
    if (steps.isEmpty())
        plan_->addWidget(dim(text(tr("no steps to run"))), row, 1, 1, 6);
    int column = 1;
    for (int index = 0; index < steps.size(); ++index) {
        auto *stepMark = new StepMark(index + 1);
        marks_.insert(recipe + ':' + steps[index], stepMark);
        plan_->addWidget(stepMark, row, column++);
        QLabel *label = text(stepTitle(steps[index]));
        label->setMinimumWidth(70);
        plan_->addWidget(label, row, column++);
    }
    stepsTotal_ += steps.size();
}

StepMark *RunPage::mark(const QString &recipe, const QString &step)
{
    // A `recipe` that sends no plan still gets its rows, as its steps appear.
    if (!planned_.contains(recipe) && !marks_.contains(recipe + ':' + step) && !marks_.contains(recipe + QStringLiteral(":download"))
        && !marks_.contains(recipe + QStringLiteral(":build")) && !marks_.contains(recipe + QStringLiteral(":install")))
        addPlanRow(recipe, {"download", "build", "install", "cleanup"});
    return marks_.value(recipe + ':' + step);
}

void RunPage::onEvent(const QJsonObject &event)
{
    const QString kind = event["event"].toString();
    const QString recipe = event["recipe"].toString();
    const Recipe *found = catalog_.recipe(recipe, place_);
    const bool effects = !found && recipe == QLatin1String("effects");
    const QString shown = found ? found->shown() : effects ? tr("the system's caches") : recipe;

    if (kind == QLatin1String("plan")) {
        for (const QJsonValue &value : event["recipes"].toArray()) {
            QStringList steps;
            for (const QJsonValue &step : value.toObject()["steps"].toArray())
                steps << step.toString();
            // Several names send one plan with all, then each recipe's own again: merged, one row each.
            if (!planned_.contains(value.toObject()["name"].toString()))
                addPlanRow(value.toObject()["name"].toString(), steps);
        }
        // One recipe's own plan, once its checks have run: the steps it does
        // not name are not needed this time.
        if (!recipe.isEmpty() && event["steps"].isArray()) {
            QStringList needed;
            for (const QJsonValue &step : event["steps"].toArray())
                needed << step.toString();
            for (const QString &step : {QStringLiteral("download"), QStringLiteral("build"), QStringLiteral("install"), QStringLiteral("cleanup")}) {
                StepMark *stepMark = needed.contains(step) ? nullptr : mark(recipe, step);
                if (stepMark)
                    stepMark->setState(StepMark::Skipped);
            }
        }
    } else if (kind == QLatin1String("step")) {
        const QString step = event["step"].toString();
        const QString outcome = event["status"].toString();
        // The cause of the run as a whole (no recipe's own): the page has no step for it.
        if (recipe.isEmpty())
            return;
        if (outcome.contains("fail") && !event["msg"].toString().isEmpty())
            stepMessage_.insert(recipe, event["msg"].toString());
        if (step != QLatin1String("download") && step != QLatin1String("build") && step != QLatin1String("install")
            && step != QLatin1String("cleanup"))
            return;
        StepMark *stepMark = mark(recipe, step);
        if (!stepMark)
            return;
        if (outcome.contains("run")) {
            stepMark->setState(StepMark::Running);
            ++stepsStarted_;
            bar_->setRange(0, 0);
            const QString doing = step == QLatin1String("download") ? tr("Downloading %1").arg(shown)
                                  : step == QLatin1String("build") ? tr("Building %1").arg(shown)
                                  : step == QLatin1String("cleanup") ? tr("Cleaning up after %1").arg(shown)
                                                                      : tr("Installing %1").arg(shown);
            state_->setText(doing);
            emit status(tr("%1, step %2 of %3").arg(doing).arg(stepsStarted_).arg(qMax(stepsTotal_, stepsStarted_)));
        } else if (outcome.contains("skip") || outcome == QLatin1String("already") || outcome == QLatin1String("none")) {
            stepMark->setState(StepMark::Skipped);
        } else if (outcome.contains("fail")) {
            stepMark->setState(StepMark::Failed);
        } else if (outcome == QLatin1String("done")) {
            stepMark->setState(StepMark::Done);
        }
    } else if (kind == QLatin1String("fetch")) {
        const qint64 bytes = event["bytes"].toInteger(), total = event["total"].toInteger();
        if (total > 0) {
            bar_->setRange(0, int(total / 1024));
            bar_->setValue(int(bytes / 1024));
            state_->setText(tr("Fetching %1: %2 of %3").arg(shown, bytesText(bytes), bytesText(total)));
        } else {
            state_->setText(tr("Fetching %1: %2 so far").arg(shown, bytesText(bytes)));
        }
    } else if (kind == QLatin1String("progress")) {
        bar_->setRange(0, event["total"].toInt());
        bar_->setValue(event["done"].toInt());
        state_->setText(tr("Building %1: %2 of %3").arg(shown).arg(event["done"].toInt()).arg(event["total"].toInt()));
    } else if (kind == QLatin1String("say")) {
        state_->setText(event["text"].toString());
    } else if (kind == QLatin1String("not_connected")) {
        output_->add(tr("%1 brings %2, which has no effect here: %3.")
                                     .arg(event["package"].toString(), event["path"].toString(), event["why"].toString()));
    } else if (kind == QLatin1String("done")) {
        // The recipe's last event. For a system change the writing into the root (and then the
        // rebuilding of its caches) is still to come: say so, and wait for the command to exit.
        // "Update all" names one program after another: its last event is each program's, so it too
        // waits for the command to exit. So does an update: whether it changed anything is in the answer,
        // which may arrive after this event. Otherwise this is the end, whenever the command exits.
        for (StepMark *stepMark : marks_)
            if (stepMark->state() == StepMark::Running)
                stepMark->setState(StepMark::Done);
        if (system_) {
            bar_->setRange(0, 0);
            if (effects) {
                state_->setText(tr("Rebuilding the system's caches…"));
                emit status(tr("Rebuilding the system's caches"));
            } else if (all_) {
                const QString into = catalog_.ab ? catalog_.otherWords() : tr("the system");
                state_->setText(tr("The recipes are ready. Writing them into %1…").arg(into));
                emit status(tr("Writing the programs into %1").arg(into));
            } else {
                const QString into = catalog_.ab ? catalog_.otherWords() : tr("the system");
                state_->setText(tr("%1 is ready. Writing it into %2…").arg(shown, into));
                emit status(tr("Writing %1 into %2").arg(shown, into));
            }
        } else if (!all_ && updatingFrom_.isEmpty()) {
            conclude(true);
        }
    } else if (kind == QLatin1String("failed")) {
        // `Run` has the reason and the step by now. A system change still says more (nothing was
        // written, or only the caches failed, which the effects recipe reports as its own `failed`),
        // so its exit is waited for. "Update all" does the same: one program's failure does not end
        // the run, and the others go on.
        if (!recipe.isEmpty())
            recipeFailure_.insert(recipe, event["reason"].toString());
        // Nor while it is being stopped: whether it counts as stopped is known when it has exited.
        if (!system_ && !all_ && !run_->stopping())
            conclude(false);
    }
}

void RunPage::conclude(bool ok)
{
    if (concluded_)
        return;
    concluded_ = true;
    onFinished(ok);
}

bool RunPage::showsRunning() const
{
    return stop_ && stop_->isVisibleTo(this) && bar_ && bar_->isVisibleTo(this);
}

QString RunPage::stateWords() const
{
    return state_ ? state_->text() : QString();
}

QString RunPage::pageText() const
{
    QStringList words;
    for (const QLabel *label : findChildren<QLabel *>())
        if (label->isVisibleTo(this))
            words << label->text();
    for (const QAbstractButton *button : findChildren<QAbstractButton *>())
        if (button->isVisibleTo(this))
            words << QString(button->text()).remove(QLatin1Char('&'));
    return words.join(QLatin1Char('\n'));
}

QString RunPage::unchangedWords() const
{
    const QJsonArray fates = answer_["outcomes"].toArray();
    if (fates.size() != 1)
        return QString();
    const QJsonObject fate = fates.first().toObject();
    if (!fate["ok"].toBool() || fate["changed"].toBool())
        return QString();
    const Recipe *found = catalog_.recipe(name_, place_);
    const QString shown = found ? found->shown() : name_;
    if (fate["not_in_release"].toBool())
        return fate["reason"].toString().isEmpty()
                   ? tr("%1 was not changed: the release this system was made from does not carry a newer one.").arg(shown)
                   : tr("%1 was not changed: %2").arg(shown, sentence(fate["reason"].toString()));
    return updatingFrom_.isEmpty() ? QString() : tr("%1 already is at the version its recipe names.").arg(shown);
}

void RunPage::onFinished(bool ok)
{
    emit status(QString());
    if (ok) {
        // Shown now, not when the lists have been read again: the run is over.
        const Recipe *found = catalog_.recipe(name_, place_);
        const QString shown = found ? found->shown() : name_;
        answer_ = QJsonDocument::fromJson(run_->answer()).object();
        for (StepMark *stepMark : marks_)
            if (stepMark->state() == StepMark::Running)
                stepMark->setState(StepMark::Done);
        bar_->hide();
        stop_->hide();
        stopNote_->hide();
        title_->setText(!doneWords_.isEmpty()      ? doneWords_
                        : updatingFrom_.isEmpty() ? tr("Installed %1").arg(shown)
                                                  : tr("Updated %1").arg(shown));
        const bool nothingWritten = system_ && answer_["packages"].toArray().isEmpty();
        // The run's own word for this program, when it changed nothing: kept as it is (not in the release the
        // system was made from) or already at the version the recipe names.
        const QString unchanged = unchangedWords();
        if (!unchanged.isEmpty()) {
            title_->setText(answer_["outcomes"].toArray().first().toObject()["not_in_release"].toBool() ? tr("Nothing to change")
                                                                                                           : tr("Already up to date"));
            state_->setText(unchanged);
        } else if (answer_.contains("other_root"))
            state_->setText(nothingWritten
                                ? tr("Nothing needed writing: %1 holds it already.").arg(catalog_.otherWords())
                                : tr("Written into the other root (%1). It becomes active when root %1 is started.")
                                      .arg(answer_["other_root"].toString()));
        else if (system_)
            state_->setText(nothingWritten
                                ? tr("Nothing needed writing: it was already in the system.")
                                : tr("Written into the system. It is active at once; programs that are already running may need a "
                                     "restart."));
        else
            state_->setText(tr("Done."));
        // The window moves on once the lists are read again. When they cannot be read, this is what stays.
        auto *leave = new QPushButton(tr("Back"));
        connect(leave, &QPushButton::clicked, this, &RunPage::back);
        column_->insertWidget(2, leave, 0, Qt::AlignLeft);
        // What the change did besides: only what is not empty.
        const QStringList lines = system_ ? systemResultLines(answer_, catalog_) : QStringList();
        if (!lines.isEmpty()) {
            auto *result = new Panel;
            result->column()->addWidget(strong(tr("What was done")));
            for (const QString &line : lines)
                result->column()->addWidget(text(line, true));
            column_->insertWidget(2, result);
        }
        emit succeeded(name_);
        return;
    }
    // Everything the command did is written and only the last step failed: the software is installed.
    if (system_) {
        const QJsonObject answer = QJsonDocument::fromJson(run_->answer()).object();
        if (answer["effects"]["status"].toString() == QLatin1String("failed")) {
            cachesFailed(answer);
            return;
        }
    }
    const QJsonObject failure = run_->failure();
    // Dismissed or refused administrator prompt before Recipe started is not a
    // Recipe failure: never show "Copy for agent".
    const bool passwordRefused = place_ != Place::Me && !phaseStarted_ && pkexecRefused(run_->exitCode());
    // "Stopped" only once the run has exited carrying the stopped class. When
    // the run finished anyway, the page shows that real result instead.
    const bool stoppedByUser = run_->stopped();
    const Recipe *found = catalog_.recipe(name_, place_);
    const QString shown = found ? found->shown() : name_;
    const UpdateItem *update = catalog_.update(name_, place_);
    const QString version = found ? found->version : update ? update->to : QString();
    const QString name = name_;
    bar_->hide();
    stop_->hide();
    stopNote_->hide();
    state_->setText(passwordRefused ? tr("Not started") : stoppedByUser ? tr("Stopped") : tr("Stopped at this step"));
    title_->setText(shown);

    const QString reason = failure["reason"].toString();

    // What happened, and what it left.
    QString what;
    if (passwordRefused)
        what = tr("The administrator password was not given");
    else if (stoppedByUser)
        what = tr("You stopped it");
    else if (!doingWords_.isEmpty())
        what = tr("%1 was stopped").arg(doingWords_);
    else if (updatingFrom_.isEmpty())
        what = tr("Installing %1 was stopped").arg(shown);
    else
        what = tr("The update to %1 was stopped").arg(version);
    // What is true after a stop depends on the step: a download or a build installs nothing, but
    // leaves what it had fetched or made; only an install that wrote nothing changed nothing.
    const QString unchanged =
        singleStep_ == QLatin1String("download")
            ? tr("Nothing was installed. What was already downloaded stays; Clean up on the program's page deletes it.")
        : singleStep_ == QLatin1String("build")
            ? tr("Nothing was installed. What was already downloaded or built stays; Clean up on the program's page deletes it.")
        : updatingFrom_.isEmpty() ? tr("Nothing on this computer was changed.")
                                  : tr("%1 %2 is still installed and works as before.").arg(shown, updatingFrom_);
    QVBoxLayout *said = nullptr;
    if (bloodLook()) {
        if (passwordRefused || stoppedByUser) {
            drawStopped(what, passwordRefused ? tr("Nothing was changed.") : tr("What was already fetched and built is kept."), name);
            emit failed(name_);
            return;
        }
    } else {
        auto *verdict = new Verdict;
        verdict->setFrameShape(QFrame::NoFrame);
        verdict->column()->addWidget(strong(what));
        verdict->column()->addWidget(
            text(passwordRefused ? tr("Nothing was changed.")
                 : stoppedByUser ? tr("What was already fetched and built is kept.")
                                 : unchanged, true));
        column_->insertWidget(1, verdict);
        said = verdict->column();
    }

    auto *buttons = new QHBoxLayout;
    auto *again = new QPushButton(tr("Try again"));
    auto *leave = new QPushButton(tr("Back"));
    connect(again, &QPushButton::clicked, this, [this, name] { emit retry(name); });
    connect(leave, &QPushButton::clicked, this, &RunPage::back);
    if (passwordRefused || stoppedByUser) {
        buttons->addWidget(again);
        buttons->addWidget(leave);
        buttons->addStretch();
        said->addLayout(buttons);
        emit failed(name_);
        return;
    }

    // The page puts together the issue and the facts; "Copy for agent" puts them
    // on the clipboard with the whole output.
    const QString step = failure["step"].toString();
    const QString doing = !doingWords_.isEmpty() ? doingWords_
                          : updatingFrom_.isEmpty() ? tr("Installing %1 %2").arg(shown, version)
                                                    : tr("Updating %1 from %2 to %3").arg(shown, updatingFrom_, version);
    const QString issue = step.isEmpty() ? tr("%1 stopped.").arg(doing)
                                         : tr("%1 stopped in the %2 step.").arg(doing, stepTitle(step).toLower());
    QStringList facts;
    if (!reason.isEmpty())
        facts << tr("Recipe's own message: %1").arg(reason);
    if (found && !found->path.isEmpty())
        facts << tr("The recipe: %1").arg(found->path);
    if (!log_.isEmpty())
        facts << tr("Recipe keeps the log and the retained record of this run in %1").arg(log_);
    // The last lines of what the run printed: a bounded number, each cut short.
    // The whole output is in the log when `recipe` named one, and is copied in full.
    QString outputFact;
    if (!lines_.isEmpty()) {
        constexpr int most = 20, widest = 240;
        const QStringList last = lines_.mid(qMax<qsizetype>(0, lines_.size() - most));
        QStringList shownLines;
        for (const QString &each : last)
            shownLines << QStringLiteral("    ") + (each.size() > widest ? each.left(widest - 1) + QStringLiteral("…") : each);
        outputFact = tr("The last %1 of the run's output (%2 in all):\n%3")
                         .arg(counted(last.size(), tr("%1 line"), tr("%1 lines")))
                         .arg(lines_.size() >= 400 ? tr("more than 400 lines") : counted(lines_.size(), tr("%1 line"), tr("%1 lines")),
                              shownLines.join(QLatin1Char('\n')));
        facts << outputFact;
    }
    facts << unchanged;

    // The full text for "Copy for agent": the issue, the facts, then the whole output.
    QStringList copied = facts;
    copied.removeAll(outputFact);
    auto copyText = [this, issue, copied] {
        return tr("The issue:\n%1\n\nThe facts:\n- %2\n\nThe output:\n%3\n")
            .arg(issue, copied.join(QStringLiteral("\n- ")), output_->text());
    };

    auto *showOutput = new QPushButton(tr("Show the output"));
    showOutput->setCheckable(true);
    connect(showOutput, &QPushButton::toggled, this, [this](bool on) {
        showOutputOf(outputTitle_, output_, on);
        reveal(output_, on);
    });
    if (bloodLook()) {
        // The drop, the facts, and the buttons with "Copy for agent" first.
        QList<QPair<QString, QString>> rows;
        rows << qMakePair(tr("What it did"), doing);
        if (!step.isEmpty())
            rows << qMakePair(tr("Stopped at"), stepTitle(step));
        if (!reason.isEmpty())
            rows << qMakePair(tr("It said"), reason);
        // Where the recipe and the log are: long paths, under the rows.
        QStringList told;
        for (const QString &fact : facts.mid(reason.isEmpty() ? 0 : 1))
            if (fact != outputFact && fact != unchanged)
                told << fact;
        QPushButton *copy = copyForAgentButton(copyText);
        blood::setKind(copy, blood::Kind::Bone, 48);
        blood::setKind(again, blood::Kind::Line, 48);
        blood::setKind(showOutput, blood::Kind::Quiet, 48);
        blood::setKind(leave, blood::Kind::Quiet, 48);
        drawBroken(what, unchanged, rows, told, {copy, again, showOutput, leave});
        delete buttons;
        showOutputOf(outputTitle_, output_, false);
        emit failed(name_);
        return;
    }
    if (!updatingFrom_.isEmpty()) {
        // What stopped, and what Recipe recorded, are said.
        said->addWidget(text(issue, true));
        for (const QString &fact : facts.mid(0, facts.size() - 1)) // the last is `unchanged`, said above
            if (fact != outputFact) // the output is one click away, under "Show the output"
                said->addWidget(dim(text(fact, true)));
        buttons->addWidget(showOutput);
        buttons->addWidget(again);
        buttons->addWidget(leave);
        buttons->addStretch();
        buttons->addWidget(copyForAgentButton(copyText));
        said->addLayout(buttons);
        showOutputOf(outputTitle_, output_, false);
        column_->addStretch();
        emit failed(name_);
        return;
    }

    auto *account = new Panel;
    account->column()->addWidget(text(issue, true));
    for (const QString &fact : facts.mid(0, facts.size() - 1)) // the last is `unchanged`, said above
        if (fact != outputFact) // the output is one click away, under "Show the output"
            account->column()->addWidget(dim(text(fact, true)));

    buttons->addWidget(showOutput);
    buttons->addWidget(again);
    buttons->addWidget(leave);
    buttons->addStretch();
    buttons->addWidget(copyForAgentButton(copyText));
    // The facts can be long: they scroll, and the buttons stay in reach below them.
    auto *promptScroll = new QScrollArea;
    promptScroll->setWidgetResizable(true);
    promptScroll->setFrameShape(QFrame::NoFrame);
    promptScroll->setWidget(account);
    column_->insertWidget(2, promptScroll, 1);
    auto *buttonRow = new QWidget;
    buttonRow->setLayout(buttons);
    buttons->setContentsMargins(0, 0, 0, 0);
    column_->insertWidget(3, buttonRow);

    // The output stays one click away.
    showOutputOf(outputTitle_, output_, false);
    column_->addStretch();
    emit failed(name_);
}

// The change is in the system; only rebuilding the caches (the effects recipe) failed. That is not a
// failed install: the page says so, gives Recipe's error and "Copy for agent", and the lists are read
// as after any install.
void RunPage::cachesFailed(const QJsonObject &answer)
{
    concluded_ = true;
    answer_ = answer;
    const Recipe *found = catalog_.recipe(name_, place_);
    const QString shown = found ? found->shown() : name_;
    for (StepMark *stepMark : marks_)
        if (stepMark->state() == StepMark::Running)
            stepMark->setState(StepMark::Done);
    bar_->hide();
    stop_->hide();
    stopNote_->hide();
    title_->setText(updatingFrom_.isEmpty() ? tr("Installed %1").arg(shown) : tr("Updated %1").arg(shown));
    state_->setText(tr("%1 is in the system. Rebuilding the system's caches did not finish.").arg(shown));

    const QString error = answer["effects"]["error"].toString();
    const QStringList lines = systemResultLines(answer, catalog_);
    const QString half = tr("%1 is installed, but one step after it did not finish").arg(shown);
    QVBoxLayout *said = nullptr;
    if (bloodLook()) {
        // The headline says it is installed; beside the plaster, what did not finish.
        auto *broken = new QWidget;
        auto *row = new QHBoxLayout(broken);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(28);
        auto *drop = new blood::Art(QStringLiteral("drop-plaster"), 190);
        drop->setFixedSize(drop->maximumSize());
        row->addWidget(drop, 0, Qt::AlignTop);
        said = new QVBoxLayout;
        said->setSpacing(10);
        said->addWidget(blood::value(half, 18));
        said->addWidget(blood::sentence(cachesFailedWords()));
        row->addLayout(said, 1);
        column_->insertWidget(1, broken);
    } else {
        auto *verdict = new Verdict;
        verdict->setFrameShape(QFrame::NoFrame);
        verdict->column()->addWidget(strong(half));
        verdict->column()->addWidget(text(cachesFailedWords(), true));
        said = verdict->column();
        column_->insertWidget(1, verdict);
    }
    if (!error.isEmpty())
        said->addWidget(dim(text(tr("Recipe's own message: %1").arg(error), true)));
    for (const QString &line : lines)
        said->addWidget(text(line, true));

    const QString issue = tr("%1 was written into the system, but rebuilding the system's caches failed.").arg(shown);
    QStringList facts{tr("The software is installed; this is not a failed install."),
                      tr("The caches (menus, icons and fonts) are rebuilt after every system change; the next system change tries again.")};
    if (!error.isEmpty())
        facts << tr("Recipe's own message: %1").arg(error);
    facts << lines;
    auto copyText = [this, issue, facts] {
        return tr("The issue:\n%1\n\nThe facts:\n- %2\n\nThe output:\n%3\n")
            .arg(issue, facts.join(QStringLiteral("\n- ")), output_->text());
    };
    auto *showOutput = new QPushButton(tr("Show the output"));
    showOutput->setCheckable(true);
    connect(showOutput, &QPushButton::toggled, this, [this](bool on) {
        showOutputOf(outputTitle_, output_, on);
        reveal(output_, on);
    });
    auto *leave = new QPushButton(tr("Back"));
    connect(leave, &QPushButton::clicked, this, &RunPage::back);
    auto *buttons = new QHBoxLayout;
    if (bloodLook()) {
        delete buttons;
        QPushButton *copy = copyForAgentButton(copyText);
        blood::setKind(copy, blood::Kind::Bone, 48);
        blood::setKind(showOutput, blood::Kind::Line, 48);
        blood::setKind(leave, blood::Kind::Quiet, 48);
        blood::foot(whole_, {copy, showOutput, leave});
    } else {
        buttons->addWidget(showOutput);
        buttons->addWidget(leave);
        buttons->addStretch();
        buttons->addWidget(copyForAgentButton(copyText));
        said->addLayout(buttons);
    }
    showOutputOf(outputTitle_, output_, false);
    column_->addStretch();
    emit succeededWithoutCaches(name_);
}

// ---------------------------------------------------------------- A short change

void ChangePage::begin(const Words &words, Run *run)
{
    words_ = words;
    run_ = run;
    QVBoxLayout *whole = whole_ = fresh();
    column_ = bloodLook() ? blood::scrolled(whole, 16) : whole;

    auto *header = new QHBoxLayout;
    auto *top = new QVBoxLayout;
    top->setSpacing(1);
    top->addWidget(bloodLook() ? new blood::Headline(words.title) : heading(words.title));
    if (!words.subtitle.isEmpty())
        top->addWidget(dim(text(words.subtitle, true)));
    header->addLayout(top, 1);
    auto *side = new QVBoxLayout;
    side->setSpacing(6);
    stop_ = new QPushButton(tr("Stop"));
    connect(stop_, &QPushButton::clicked, this, [this, run] {
        stop_->setText(tr("Stopping…"));
        stop_->setEnabled(false);
        stopNote_->setText(tr("It stops after the current step."));
        run->stop();
    });
    connect(run, &Run::stoppabilityChanged, this, [this, run] {
        // Asked already: the stop takes effect at the next safe point.
        if (run != run_ || !stop_ || !stop_->isVisible() || stop_->text() == tr("Stopping…"))
            return;
        if (run->stoppable()) {
            stop_->setEnabled(true);
            stopNote_->setText(words_.stopNote);
        } else if (!run->stopPart().isEmpty()) {
            stop_->setEnabled(false);
            stopNote_->setText(tr("%1 cannot be stopped once begun. It takes up to %2 s.")
                                   .arg(run->stopPart())
                                   .arg(run->stopSeconds()));
        }
    });
    stopNote_ = dim(text(words.stopNote, true));
    if (bloodLook()) {
        delete side; // Stop is under the output, with its note beside it
        column_->addLayout(header);
    } else {
        side->addWidget(stop_, 0, Qt::AlignRight);
        stopNote_->setMaximumWidth(340);
        side->addWidget(stopNote_);
        header->addLayout(side);
        column_->addLayout(header);
    }
    // A run that cannot be stopped from here has no Stop.
    if (!run->stoppable()) {
        stop_->hide();
        stopNote_->hide();
    }

    auto *panel = new Panel;
    progress_ = panel;
    panel->column()->addWidget(progressBar());
    panel->column()->addWidget(dim(text(words.doing, true)));
    if (bloodLook()) {
        panel->setFrameShape(QFrame::NoFrame);
        panel->setBackgroundRole(QPalette::Window); // so that grey words are grey
        panel->column()->setContentsMargins(0, 0, 0, 0);
    }
    column_->addWidget(panel);

    outputTitle_ = strong(tr("Output"));
    output_ = new OutputView;
    addOutput(column_, outputTitle_, output_);
    if (bloodLook()) {
        stop_->setMinimumHeight(48);
        auto *row = new QHBoxLayout;
        row->setSpacing(12);
        row->addWidget(stop_);
        row->addWidget(stopNote_, 1);
        whole->addLayout(row);
    }

    connect(run, &Run::output, this, [this, run](const QString &line) {
        if (run == run_)
            output_->add(line);
    });
    connect(run, &Run::finished, this, [this, run](bool ok) {
        if (run == run_)
            onFinished(ok);
    });
}

void ChangePage::onFinished(bool ok)
{
    if (ok) {
        // The window leaves this page once the lists are read again, and says in the status line
        // that it worked. When they cannot be read, this is what stays.
        progress_->hide();
        stop_->hide();
        stopNote_->hide();
        column_->insertWidget(1, strong(words_.done));
        auto *leave = new QPushButton(tr("Back"));
        connect(leave, &QPushButton::clicked, this, &ChangePage::back);
        column_->insertWidget(2, leave, 0, Qt::AlignLeft);
        return;
    }
    const QJsonObject failure = run_->failure();
    // "Stopped" only once the run has exited carrying the stopped class. When
    // the run finished anyway, the page shows that real result instead.
    const bool stoppedByUser = run_->stopped();
    progress_->hide();
    stop_->hide();
    stopNote_->hide();

    // A system change that was made, and only rebuilding the system's caches failed: the change
    // stands, and the page says so (the command's final answer carries `effects.status`).
    const QJsonObject answer = QJsonDocument::fromJson(run_->answer()).object();
    if (!stoppedByUser && answer["effects"]["status"].toString() == QLatin1String("failed")) {
        const QString error = answer["effects"]["error"].toString();
        const QString half = tr("The change was made, but one step after it did not finish");
        QWidget *done = nullptr;
        QVBoxLayout *said = nullptr;
        if (bloodLook()) {
            auto *broken = new blood::Broken(half, QString(), QStringLiteral("drop-plaster"));
            done = broken;
            said = broken->column();
            column_->itemAt(0)->layout()->itemAt(0)->layout()->itemAt(0)->widget()->hide();
        } else {
            auto *verdict = new Verdict;
            verdict->setFrameShape(QFrame::NoFrame);
            verdict->column()->addWidget(strong(half));
            done = verdict;
            said = verdict->column();
        }
        said->addWidget(text(cachesFailedWords(), true));
        if (!error.isEmpty())
            said->addWidget(dim(text(tr("Recipe's own message: %1").arg(error), true)));
        const QString issue = tr("%1, but rebuilding the system's caches failed.").arg(words_.title);
        const QStringList facts{tr("The change itself was made; this is not a failed change."),
                                tr("The next system change rebuilds the caches again."),
                                tr("Recipe's own message: %1").arg(error)};
        auto copyText = [this, issue, facts] {
            return tr("The issue:\n%1\n\nThe facts:\n- %2\n\nThe output:\n%3\n")
                .arg(issue, facts.join(QStringLiteral("\n- ")), output_->text());
        };
        auto *row = new QHBoxLayout;
        auto *leave = new QPushButton(tr("Back"));
        connect(leave, &QPushButton::clicked, this, &ChangePage::back);
        QPushButton *copy = copyForAgentButton(copyText);
        if (bloodLook()) {
            delete row;
            blood::setKind(copy, blood::Kind::Bone, 48);
            blood::setKind(leave, blood::Kind::Quiet, 48);
            blood::foot(whole_, {copy, leave});
        } else {
            row->addWidget(leave);
            row->addStretch();
            row->addWidget(copy);
            said->addLayout(row);
        }
        column_->insertWidget(1, done);
        const bool printed = !output_->text().isEmpty();
        showOutputOf(outputTitle_, output_, printed);
        if (!printed)
            column_->addStretch();
        return;
    }

    // The command's own words first (`recipe`'s reason, `recab`'s message); when it gave none, the
    // output below ends with them.
    const QString reason = failure.contains("reason") ? failure["reason"].toString() : failure["message"].toString();
    const QString headline = stoppedByUser ? tr("You stopped it") : words_.failed;
    QVBoxLayout *said = nullptr;
    QWidget *shown = nullptr; // what goes under the header
    if (bloodLook()) {
        if (stoppedByUser) {
            shown = new QWidget;
            said = new QVBoxLayout(shown);
            said->setContentsMargins(0, 0, 0, 0);
            said->addWidget(new blood::Headline(headline));
        } else {
            auto *broken = new blood::Broken(headline, words_.left, QStringLiteral("drop-plaster"));
            broken->addFact(tr("It said"), !reason.isEmpty()            ? reason
                                           : output_->text().isEmpty() ? tr("It gave no reason and printed nothing.")
                                                                       : tr("The output below ends with the reason."));
            shown = broken;
            said = broken->column();
        }
        // The headline says it: the one of the running change goes, and what it does is said under it.
        QLayout *top = column_->itemAt(0)->layout()->itemAt(0)->layout();
        top->itemAt(0)->widget()->hide();
        if (top->count() > 1)
            said->addWidget(top->takeAt(1)->widget());
    } else {
        auto *verdict = new Verdict;
        verdict->setFrameShape(QFrame::NoFrame);
        verdict->column()->addWidget(strong(headline));
        said = verdict->column();
        shown = verdict;
    }
    if (!stoppedByUser && !bloodLook())
        said->addWidget(text(!reason.isEmpty() ? reason
                             : output_->text().isEmpty() ? tr("It gave no reason and printed nothing.")
                                                         : tr("The output below ends with the reason."),
                             true));
    if (stoppedByUser || !bloodLook())
        said->addWidget(text(words_.left, true));
    auto *buttons = new QHBoxLayout;
    auto *again = primary(tr("Try again"));
    auto *leave = new QPushButton(tr("Back"));
    connect(again, &QPushButton::clicked, this, &ChangePage::retry);
    connect(leave, &QPushButton::clicked, this, &ChangePage::back);
    buttons->addWidget(again);
    buttons->addWidget(leave);
    buttons->addStretch();
    QPushButton *copy = nullptr;
    if (!stoppedByUser) {
        const QString issue = words_.failed + QLatin1Char('.');
        const QStringList facts{reason.isEmpty() ? tr("It gave no reason.") : tr("Its own message: %1").arg(reason), words_.left};
        copy = copyForAgentButton([this, issue, facts] {
            return tr("The issue:\n%1\n\nThe facts:\n- %2\n\nThe output:\n%3\n")
                .arg(issue, facts.join(QStringLiteral("\n- ")), output_->text());
        });
        buttons->addWidget(copy);
    }
    if (bloodLook()) {
        delete buttons;
        blood::setKind(again, blood::Kind::Line, 48);
        blood::setKind(leave, blood::Kind::Quiet, 48);
        QList<QPushButton *> row{again, leave};
        if (copy) {
            blood::setKind(copy, blood::Kind::Bone, 48);
            row.prepend(copy);
        }
        blood::foot(whole_, row);
    } else {
        said->addLayout(buttons);
    }
    column_->insertWidget(1, shown);

    // What the command printed is shown as it is; nothing to show when it printed nothing.
    const bool printed = !output_->text().isEmpty();
    showOutputOf(outputTitle_, output_, printed);
    if (!printed)
        column_->addStretch();
}

// ---------------------------------------------------------------- Installed

namespace {

// Where a row is, in the words of a sentence about what the place means for
// this software, said only when there are two places to tell apart.
QString whereSentence(const InstalledItem &item, const Catalog &catalog)
{
    const QString other = catalog.otherWords();
    switch (item.place) {
    case Place::Me:
        return QObject::tr("It is in your own store: only you have it.");
    case Place::Computer:
        if (!item.inStore && !catalog.ab) // `recipe --system installed` on a computer with one root
            return QObject::tr("It is part of this computer's system, for everyone, and active now. ") + catalog.cannotOpenWords();
        if (!item.inStore) // `recipe --system installed` on an A/B system: the booted root
            return (item.leavesOther ? QObject::tr("It is in %1, for everyone, and active now. %2 no longer holds it.")
                                           .arg(catalog.bootedWords(), other.left(1).toUpper() + other.mid(1))
                                     : QObject::tr("It is in %1, for everyone, and active now.").arg(catalog.bootedWords()))
                   + QLatin1Char(' ') + catalog.cannotOpenWords();
        return QObject::tr("It is on this computer, for everyone.");
    case Place::Other:
        break;
    }
    return QObject::tr("Only %1 holds it. It becomes active when %2 is started, and cannot be opened until then.")
        .arg(other, catalog.otherRoot.isEmpty() ? QObject::tr("that root") : QObject::tr("root %1").arg(catalog.otherRoot));
}

// What a row says about the two marks, each in its own column.
QString updateCell(const UpdateItem *update)
{
    if (!update)
        return QString();
    return update->sameVersion ? QObject::tr("Update, another recipe") : QObject::tr("Update to %1").arg(update->to);
}

QString upstreamCell(const Catalog &catalog, const InstalledItem &item)
{
    const UpstreamItem *up = catalog.newerUpstream(item.name, item.place);
    return up ? QObject::tr("upstream has %1").arg(up->latest) : QString();
}

} // namespace

namespace installed {

QStringList summary(const Catalog &catalog)
{
    // What Recipe says the stores take; summed from the list for a store it could not measure.
    qint64 size = catalog.installedBytes();
    if (!size)
        for (const InstalledItem &item : catalog.installed)
            size += item.sizeBytes;
    QString summary;
    if (catalog.softwareCount() == 0 && !catalog.installed.isEmpty()) {
        summary = QObject::tr("Only the base system is installed. Software comes from recipes.");
    } else if (catalog.installed.isEmpty()) {
        summary = QObject::tr("Nothing is installed from recipes yet.");
    } else if (!catalog.twoPlaces) {
        summary = QObject::tr("%1, %2.").arg(counted(catalog.softwareCount(), QObject::tr("%1 program"), QObject::tr("%1 programs")), bytesText(size));
    } else {
        // Sizes only where a store measured them: the system's list has none. The base is the system, not a program.
        int me = 0, computer = 0, other = 0;
        for (const InstalledItem &item : catalog.installed) {
            if (item.base)
                continue;
            (item.place == Place::Me ? me : item.place == Place::Computer ? computer : other)++;
        }
        summary = QObject::tr("%1: %2 for me, %3 for everyone.")
                      .arg(counted(me + computer, QObject::tr("%1 program"), QObject::tr("%1 programs")),
                           QString::number(me), QString::number(computer));
        if (other)
            summary += QObject::tr(" %1 more only in %2.").arg(other).arg(catalog.otherWords());
    }
    QStringList lines{summary};
    if (!catalog.computerProblem.isEmpty())
        lines << QObject::tr("This computer's own software could not be read: %1").arg(catalog.computerProblem);
    if (!catalog.systemChange.isEmpty())
        lines << catalog.systemChange;
    if (!catalog.systemUpdatesProblem.isEmpty())
        lines << QObject::tr("What can be updated for everyone could not be read: %1. No mark for the system's software is shown, and Update all leaves it out.")
                                    .arg(catalog.systemUpdatesProblem);
    if (catalog.upstreamChecked) {
        int newer = 0;
        for (const UpstreamItem &each : catalog.upstream)
            newer += each.newer;
        // A program's own page asks about any program, so not every answer has to be about one for me.
        const bool forMe = catalog.twoPlaces
                           && std::all_of(catalog.upstream.begin(), catalog.upstream.end(), [&catalog](const UpstreamItem &each) {
                                  return catalog.installedItem(each.name, Place::Me);
                              });
        QString words = upstreamWords(catalog.upstream, forMe);
        if (newer)
            words += QLatin1Char(' ') + QObject::tr("Nothing to press for those: the recipe has to be updated first.");
        lines << words;
    }
    return lines;
}

UpdateAll updateAllOf(const Catalog &catalog)
{
    UpdateAll all;
    for (const UpdateItem &update : catalog.updates) {
        const QString shown = catalog.shownName(update.name, update.place);
        // This system cannot run the newer recipe: it is not updated, and not left out silently.
        if (!catalog.unavailable(update.name, update.place).isEmpty()) {
            all.cannotRun << shown;
            continue;
        }
        if (update.changesKnown && update.asksMore()) {
            all.leftOut << shown;
            continue;
        }
        if (!update.changesKnown)
            all.unknown << shown;
        (update.place == Place::Me ? all.forMe : all.forEveryone) << update.name;
    }
    return all;
}

QStringList UpdateAll::notes() const
{
    QStringList said;
    if (!leftOut.isEmpty())
        said << QObject::tr("Left out of Update all: %1. The newer recipe asks for more than the installed one; open each and press Update there.")
                 .arg(namesList(leftOut));
    if (!cannotRun.isEmpty())
        said << QObject::tr("Left out of Update all: %1. This system cannot run the newer recipe; each program's page says why.")
                 .arg(namesList(cannotRun));
    if (!unknown.isEmpty())
        said << QObject::tr("Recipe does not know what changed for %1; Update all includes it.").arg(namesList(unknown));
    return said;
}

QString groupTitle(const Catalog &catalog, Place place, const QList<const InstalledItem *> &here)
{
    const bool inStore = here.first()->inStore;
    const QString start = catalog.otherRoot.isEmpty() ? QObject::tr("that root") : QObject::tr("root %1").arg(catalog.otherRoot);
    QString title = place == Place::Me ? QObject::tr("For me · works at once, for you only")
                    : place == Place::Computer ? (inStore ? QObject::tr("For everyone · works at once")
                                                          : catalog.ab ? QObject::tr("For everyone · in %1, active now").arg(catalog.bootedWords())
                                                                       : QObject::tr("For everyone · part of the system, active now"))
                                               : QObject::tr("%1 · active when %2 is started").arg(placeTitle(Place::Other, catalog.otherRoot), start);
    int programs = 0;
    for (const InstalledItem *each : here)
        programs += !each->base;
    title += QObject::tr(" · %1").arg(counted(programs, QObject::tr("%1 program"), QObject::tr("%1 programs")));
    if (catalog.stores[int(place)].has && place != Place::Other)
        title += QObject::tr(", %1").arg(bytesText(catalog.stores[int(place)].installedBytes()));
    return title;
}

QStringList blockers(const Catalog &catalog, const InstalledItem &item)
{
    return item.inStore ? QStringList() : catalog.neededBy(item.name, catalog.systemTarget());
}

QStringList comesWith(const Catalog &catalog, const InstalledItem &item)
{
    const Recipe *recipe = catalog.recipe(item.name, item.place);
    if (item.inStore || !recipe || !recipe->isLibrary())
        return {};
    return catalog.neededBy(item.name, item.place == Place::Other ? Place::Other : Place::Computer);
}

QString about(const Catalog &catalog, const InstalledItem &item)
{
    const Recipe *recipe = catalog.recipe(item.name, item.place);
    QString about = recipe ? recipe->description + QObject::tr(".") : QString();
    if (!recipe && !item.partOfSystem) {
        // The recipe is gone from the collection and the sources of its place: only the receipt speaks.
        about = goneWords(catalog, item);
        if (!item.source.isEmpty())
            about += QObject::tr(" It came from the source %1%2.")
                         .arg(item.source, catalog.origin(item.source, item.place) ? QString() : QObject::tr(", which is not among the sources any more"));
    }
    if (item.partOfSystem)
        about += (about.isEmpty() ? QString() : QObject::tr(" ")) + QObject::tr("It is part of this system: an update replaces it, and it is not removed.");
    else if (catalog.twoPlaces)
        about += (about.isEmpty() ? QString() : QObject::tr(" ")) + whereSentence(item, catalog);
    // System software: what else installed in its root needs it, and so keeps it.
    QStringList needed;
    if (!item.inStore) {
        needed = catalog.neededBy(item.name, item.place == Place::Other ? Place::Other : Place::Computer);
        if (recipe && recipe->isLibrary() && !needed.isEmpty())
            about += QObject::tr(" It is a shared part: it comes with %1, and is not software of its own.")
                         .arg(catalog.shownNames(needed).join(QObject::tr(", ")));
        else if (!needed.isEmpty())
            about += QObject::tr(" Needed by: %1.").arg(catalog.shownNames(needed).join(QObject::tr(", ")));
    }
    // Removing is held back while something needs it, in the root the change would go into.
    const QStringList blockers = installed::blockers(catalog, item);
    if (!blockers.isEmpty())
        about += QObject::tr(" It cannot be removed while %1 %2 installed: remove %3 first.")
                     .arg(catalog.shownNames(blockers).join(QObject::tr(", ")), blockers.size() == 1 ? QObject::tr("is") : QObject::tr("are"),
                          blockers.size() == 1 ? QObject::tr("it") : QObject::tr("them"));
    if (item.menu.isEmpty() && !item.programs.isEmpty())
        about += QObject::tr(" Run it in a terminal as %1.").arg(item.programs.join(QObject::tr(", ")));
    return about;
}

QString baseAbout()
{
    return QObject::tr("The files of the system release this computer runs. A newer release replaces it as a "
              "whole; it is not updated or removed like a program. \"Check for "
              "updates\" says whether there is one.");
}

QString updateMark(const UpdateItem *update)
{
    return updateCell(update);
}

QString upstreamMark(const Catalog &catalog, const InstalledItem &item)
{
    return item.base ? QString() : upstreamCell(catalog, item);
}

void addUpstream(QVBoxLayout *into, const Catalog &catalog, const QString &name, Place place)
{
    addUpstreamMark(into, catalog, name, place);
}

} // namespace installed

void InstalledPage::show(const Catalog &catalog, const QString &selectedName, int selectedPlace)
{
    QVBoxLayout *column = fresh();
    if (bloodLook()) {
        drawBlood(column, catalog, selectedName, selectedPlace);
        return;
    }
    // Everything above the panel of the chosen row is one page that scrolls once.
    auto *scrolled = new QWidget;
    auto *page = new QVBoxLayout(scrolled);
    page->setContentsMargins(0, 0, 2, 0);
    page->setSpacing(14);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(scrolled);
    column->addWidget(scroll, 1);

    auto *headerRow = new QHBoxLayout;
    auto *top = new QVBoxLayout;
    top->setSpacing(1);
    top->addWidget(heading(catalog.updates.isEmpty()
                               ? tr("Installed")
                               : counted(int(catalog.updates.size()), tr("%1 update"), tr("%1 updates"))));
    for (const QString &line : installed::summary(catalog))
        top->addWidget(dim(text(line, true)));
    headerRow->addLayout(top, 1);
    const installed::UpdateAll all_ = installed::updateAllOf(catalog);
    const QStringList forEveryone = all_.forEveryone, forMe = all_.forMe;
    auto *side = new QVBoxLayout;
    side->setSpacing(4);
    auto *check = new QPushButton(tr("Check for updates"));
    check->setToolTip(tr("Asks upstream, over the network, for each program's newest version. Nothing is installed."));
    connect(check, &QPushButton::clicked, this, &InstalledPage::checkUpstream);
    side->addWidget(check, 0, Qt::AlignRight);
    if (catalog.twoPlaces) {
        side->addWidget(dim(text(tr("Asks about software \u201cFor me\u201d only."))), 0, Qt::AlignRight);
        auto *system = new QPushButton(tr("Look for system updates"));
        system->setToolTip(tr("Asks, over the network, for newer versions of the system's programs. It asks for the administrator password. Nothing is installed."));
        connect(system, &QPushButton::clicked, this, &InstalledPage::lookForSystemUpdates);
        side->addWidget(system, 0, Qt::AlignRight);
    }
    side->addStretch();
    headerRow->addLayout(side);
    page->addLayout(headerRow);

    // What can be updated now: Update all with what it leaves out, and one row for each.
    if (!catalog.updates.isEmpty()) {
        auto *card = new Card(Card::Ready);
        auto *cardHead = new QHBoxLayout;
        cardHead->setSpacing(12);
        cardHead->addWidget(strong(tr("Can be updated now")));
        cardHead->addStretch();
        if (!forEveryone.isEmpty() || !forMe.isEmpty()) {
            // Not the window's default button: Enter must not start a change on a page of rows.
            auto *all = new QPushButton(tr("Update all"));
            all->setToolTip(tr("Updates every program whose recipe names a newer version: one run for everyone, then one for you. Nothing else is changed."));
            connect(all, &QPushButton::clicked, this, [this, forEveryone, forMe] { emit updateAll(forEveryone, forMe); });
            cardHead->addWidget(all);
        }
        card->column()->addLayout(cardHead);
        for (const QString &words : all_.notes())
            card->column()->addWidget(dim(text(words, true)));
        for (const UpdateItem &update : catalog.updates) {
            const QString shown = catalog.shownName(update.name, update.place);
            const QString name = update.name;
            const Place place = update.place;
            card->column()->addWidget(rule());
            auto *line = new QHBoxLayout;
            line->setSpacing(14);
            line->addWidget(new Tile(shown, QString(), 36), 0, Qt::AlignTop);
            auto *words = new QVBoxLayout;
            words->setSpacing(1);
            QLabel *what = strong(update.sameVersion ? tr("%1 %2 \u00b7 the recipe has changed").arg(shown, update.from)
                                                     : tr("%1 %2 \u2192 %3").arg(shown, update.from, update.to));
            what->setWordWrap(true);
            words->addWidget(what);
            if (catalog.twoPlaces) {
                const QString into = catalog.otherRoot.isEmpty() ? tr("the other root") : tr("root %1").arg(catalog.otherRoot);
                words->addWidget(dim(text(place == Place::Me ? tr("For me.")
                                          : catalog.ab       ? tr("For everyone, into %1.").arg(into)
                                                             : tr("For everyone."),
                                          true)));
            }
            const bool cannot = !catalog.unavailable(name, place).isEmpty();
            const bool more = update.changesKnown && update.asksMore();
            if (cannot)
                words->addWidget(tinted(text(tr("This system cannot run the newer recipe."), true), Mood::Warn));
            else if (more)
                words->addWidget(tinted(text(tr("It asks for more than the installed one."), true), Mood::Warn));
            else
                words->addWidget(dim(text(update.changesKnown ? tr("It asks for nothing more than the installed one.")
                                                              : tr("Recipe does not know what changed."),
                                          true)));
            line->addLayout(words, 1);
            auto *button = new QPushButton(cannot ? tr("See why\u2026") : more ? tr("See what it asks\u2026") : tr("Update"));
            button->setAccessibleName(cannot ? tr("See why %1 cannot be updated").arg(shown)
                                      : more ? tr("See what the update of %1 asks").arg(shown)
                                             : tr("Update %1").arg(shown));
            if (cannot || more)
                connect(button, &QPushButton::clicked, this, [this, name, place] { emit openPage(name, place); });
            else
                connect(button, &QPushButton::clicked, this, [this, name, place] { emit this->update(name, place); });
            line->addWidget(button, 0, Qt::AlignVCenter);
            card->column()->addLayout(line);
        }
        page->addWidget(card);
    }
    if (catalog.installed.isEmpty()) {
        page->addStretch();
        return;
    }

    bool anyDate = false, anySize = false;
    for (const InstalledItem &item : catalog.installed) {
        anyDate = anyDate || item.installedOn.isValid();
        anySize = anySize || item.sizeBytes;
    }
    auto shared = std::make_shared<Catalog>(catalog);

    // One list for all places. The groups are rows of their own that cannot be chosen; each says
    // what its place means.
    QTreeWidget *tree = table({tr("Name"), tr("Version"), tr("Size"), tr("Installed")});
    tree->setAccessibleName(tr("Installed software"));
    tree->setUniformRowHeights(false);
    tree->setItemDelegateForColumn(0, new MarkedName(tree));
    tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tree->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QTreeWidgetItem *chosenLine = nullptr, *firstLine = nullptr;
    for (Place place : {Place::Me, Place::Computer, Place::Other}) {
        QList<const InstalledItem *> here;
        for (const InstalledItem &item : catalog.installed)
            if (item.place == place)
                here << &item;
        if (here.isEmpty())
            continue;
        if (catalog.twoPlaces) {
            const QString title = installed::groupTitle(catalog, place, here);
            auto *group = new QTreeWidgetItem(tree, {title});
            group->setFlags(Qt::NoItemFlags);
            group->setFirstColumnSpanned(true);
            QFont bold = tree->font();
            bold.setBold(true);
            group->setFont(0, bold);
            // Disabled so the keyboard passes over it, and still read as a heading.
            group->setForeground(0, tree->palette().brush(QPalette::Active, QPalette::Text));
            group->setBackground(0, tree->palette().brush(QPalette::Active, QPalette::AlternateBase));
            group->setToolTip(0, richPlain(title));
            group->setSizeHint(0, QSize(0, 32));
        }
        for (const InstalledItem *item : here) {
            const UpdateItem *update = catalog.update(item->name, item->place);
            // The base is one row for the system itself; a library of a system group is a part that
            // comes with the software that needs it, not software of its own.
            QString shownName = catalog.shownName(item->name, item->place);
            if (item->base) {
                shownName = catalog.baseWords(*item);
            } else if (const QStringList with = installed::comesWith(catalog, *item); !with.isEmpty()) {
                shownName = tr("%1 · comes with %2").arg(shownName, catalog.shownNames(with).join(tr(", ")));
            }
            QString sizeCell = item->sizeBytes ? bytesText(item->sizeBytes) : QString();
            if (item->onDisk.total() > 0)
                sizeCell += tr(" + %1").arg(bytesText(item->onDisk.total()));
            QStringList marks{updateCell(update), item->base ? QString() : upstreamCell(catalog, *item)};
            marks.removeAll(QString());
            const QString marked = marks.join(tr(" \u00b7 "));
            auto *line = new QTreeWidgetItem(tree, {marked.isEmpty() ? shownName : tr("%1 \u00b7 %2").arg(shownName, marked),
                                                    item->base ? QString() : item->version, sizeCell,
                                                    QLocale().toString(item->installedOn, "d MMM yyyy")});
            line->setData(0, Qt::UserRole, item->name);
            line->setData(1, Qt::UserRole, int(item->place));
            line->setData(0, MarkedName::Name, shownName);
            line->setData(0, MarkedName::Marks, marked);
            line->setToolTip(0, richPlain(line->text(0)));
            line->setSizeHint(0, QSize(0, 32));
            if (!firstLine)
                firstLine = line;
            if (item->name == selectedName && (selectedPlace < 0 || int(item->place) == selectedPlace) && !chosenLine)
                chosenLine = line;
        }
    }
    // A receipt written before Recipe recorded it has no date; recab's list has none of these.
    tree->setColumnHidden(2, !anySize);
    tree->setColumnHidden(3, !anyDate);
    // As tall as its rows: the page scrolls, not the list.
    tree->ensurePolished();
    int height = tree->header()->sizeHint().height() + 2 * tree->frameWidth();
    for (int row = 0; row < tree->topLevelItemCount(); ++row)
        height += tree->sizeHintForRow(row);
    tree->setFixedHeight(height);
    page->addWidget(tree);
    page->addStretch();

    auto *chosen = new Panel;
    auto *row = new QHBoxLayout;
    chosen->column()->addLayout(row);
    column->addWidget(chosen);

    auto fill = [this, row, shared](QTreeWidgetItem *line) {
        clear(row);
        if (!line)
            return;
        const QString name = line->data(0, Qt::UserRole).toString();
        const Place place = Place(line->data(1, Qt::UserRole).toInt());
        const InstalledItem *item = shared->installedItem(name, place);
        const Recipe *recipe = shared->recipe(name, place);
        const UpdateItem *update = shared->update(name, place);
        if (!item)
            return;
        auto *words = new QVBoxLayout;
        words->setSpacing(1);
        if (item->base) {
            // The system itself: replaced as a whole by a newer release, so no Update or Remove. The frame's release page says whether a newer release exists.
            words->addWidget(strong(shared->baseWords(*item)));
            words->addWidget(dim(text(installed::baseAbout(), true)));
            row->addLayout(words, 1);
            auto *release = primary(tr("Check for updates"));
            connect(release, &QPushButton::clicked, this, &InstalledPage::openRelease);
            row->addWidget(release);
            emit selected(name, place);
            return;
        }
        const QString title = shared->shownName(name, place);
        words->addWidget(strong(tr("%1 %2").arg(title, item->version)));
        QString about = installed::about(*shared, *item);
        // Removing is held back while something needs it, in the root the change would go into.
        const QStringList blockers = installed::blockers(*shared, *item);
        if (item->onDisk.total() > 0)
            about += tr(" It also holds %1 of downloads and build material (the size column adds it after a plus).")
                         .arg(bytesText(item->onDisk.total()));
        words->addWidget(dim(text(about, true)));
        if (update)
            words->addWidget(strong(update->sameVersion ? tr("Update: the recipe has changed for the installed version %1.").arg(item->version)
                                                        : tr("Update: the recipe installs %1.").arg(update->to)));
        if (!item->base)
            addUpstreamMark(words, *shared, name, place);
        row->addLayout(words, 1);
        if (!recipe && !item->partOfSystem) {
            auto *receipt = new QPushButton(tr("Its receipt"));
            connect(receipt, &QPushButton::clicked, this, [this, name, place] { emit openPage(name, place); });
            row->addWidget(receipt);
        }
        // A command-line tool has nothing to open; it is used from a terminal. Only software in a
        // store that is in effect has programs to start.
        if (!item->menu.isEmpty() && item->inStore && place != Place::Other) {
            auto *open = new QPushButton(tr("Open"));
            connect(open, &QPushButton::clicked, this, [this, name, place] { emit this->open(name, place); });
            row->addWidget(open);
        }
        if (blockers.isEmpty() && !item->partOfSystem && !item->leavesOther) {
            auto *remove = new QPushButton(tr("Remove…"));
            connect(remove, &QPushButton::clicked, this, [this, name, place] { emit this->remove(name, place); });
            row->addWidget(remove);
        }
        if (update) {
            auto *newer = primary(tr("Update"));
            connect(newer, &QPushButton::clicked, this, [this, name, place] { emit this->update(name, place); });
            row->addWidget(newer);
        }
        emit selected(name, place);
    };
    // The page follows the row the keyboard is on.
    auto follow = [column, chosen, scroll, scrolled, tree](QTreeWidgetItem *line) {
        // The panel was just filled: give it its height now. Left to the event loop it
        // is empty for a moment first, the page's viewport grows, and the scroll
        // position is cut back so that the last rows stay below the panel.
        for (QWidget *each : chosen->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
            each->show();
        chosen->column()->activate();
        column->invalidate();
        column->activate();
        const QRect at = tree->visualItemRect(line);
        const QPoint middle = tree->viewport()->mapTo(scrolled, at.center());
        scroll->ensureVisible(0, middle.y(), 0, at.height());
    };
    connect(tree, &QTreeWidget::currentItemChanged, this, [fill, follow](QTreeWidgetItem *line) {
        if (!line || !line->data(0, Qt::UserRole).isValid())
            return;
        fill(line);
        follow(line);
    });
    QTreeWidgetItem *start = chosenLine ? chosenLine : firstLine;
    if (start) {
        tree->setCurrentItem(start);
        // Once the page is laid out; the first row leaves the page at its top.
        if (start != firstLine)
            QTimer::singleShot(0, tree, [follow, start] { follow(start); });
    }
}

// ---------------------------------------------------------------- Remove

RemoveDialog::RemoveDialog(const Recipe &recipe, const InstalledItem &item, const QString &takenOut, const QString &lastDesktop,
                           QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Remove %1").arg(recipe.shown()));
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(22, 20, 22, 18);
    column->setSpacing(12);
    QLabel *question = strong(tr("Remove %1 %2?").arg(recipe.shown(), item.version));
    QFont larger = question->font();
    larger.setPointSizeF(larger.pointSizeF() * 1.2);
    question->setFont(larger);
    column->addWidget(question);
    QString words;
    if (!item.inStore) {
        // On an A/B system the change goes into the other root.
        words = takenOut;
    } else {
        words = recipe.menu.isEmpty()
                    ? tr("It is no longer installed.")
                    : tr("%1 leaves the applications menu and is no longer installed.").arg(recipe.shown());
    }
    words += tr(" Whatever is left of its downloads and build is removed with it.");
    words += recipe.keeps.isEmpty()
                 ? tr(" What it wrote in your home folder stays.")
                 : tr(" What it wrote in your home folder stays: %1.").arg(recipe.keeps.join(tr(", ")));
    QLabel *explained = text(words, true);
    explained->setMinimumWidth(420);
    column->addWidget(explained);
    if (bloodLook()) {
        // The same question and words, under the program's picture and the one headline.
        column->removeWidget(question);
        column->removeWidget(explained);
        delete question;
        delete explained;
        column->setContentsMargins(32, 26, 32, 26);
        column->setSpacing(18);
        auto *top = new QHBoxLayout;
        top->setSpacing(24);
        top->addWidget(blood::snugPicture(recipe.name, recipe.category, 96));
        top->addWidget(new blood::Headline(tr("Remove %1 %2?").arg(recipe.shown(), item.version)), 1);
        column->addLayout(top);
        QLabel *said = blood::sentence(words, 18);
        said->setMinimumWidth(560);
        column->addWidget(said);
        if (!lastDesktop.isEmpty()) {
            auto *box = new blood::Box;
            box->column()->addWidget(blood::sentence(lastDesktop, 18));
            column->addWidget(box);
        }
        column->addStretch();
        QPushButton *remove = blood::button(tr("Remove"), blood::Kind::Main, 48);
        QPushButton *cancel = blood::button(tr("Cancel"), blood::Kind::Line, 48);
        remove->setAutoDefault(false);
        cancel->setDefault(true);
        connect(remove, &QPushButton::clicked, this, &QDialog::accept);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        column->addLayout(blood::buttonRow({remove, cancel}));
        cancel->setFocus();
        // One width, and as high as the wrapped words need at it.
        setFixedWidth(624);
        setMinimumHeight(column->totalHeightForWidth(624));
        return;
    }
    // Said before the button: removing is still allowed.
    if (!lastDesktop.isEmpty()) {
        column->addWidget(tinted(text(lastDesktop, true), Mood::Warn));
    }
    column->addStretch();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->addButton(tr("Remove"), QDialogButtonBox::AcceptRole);
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    column->addWidget(buttons);
}

