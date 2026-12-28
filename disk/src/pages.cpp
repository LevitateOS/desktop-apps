#include "pages.h"

#include "parts.h"
#include "words.h"

#include <QAbstractButton>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QHeaderView>
#include <QProgressBar>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>

namespace {


QIcon swatch(const QColor &colour)
{
    QPixmap square(12, 12);
    square.fill(colour);
    QIcon icon(square);
    icon.addPixmap(square, QIcon::Selected); // the kind's colour, also on the chosen line
    return icon;
}

QBrush dimmed(const QPalette &palette)
{
    QColor colour = palette.color(QPalette::Text);
    colour.setAlphaF(0.66f);
    return colour;
}

qint64 sum(const QList<Finding> &found)
{
    qint64 total = 0;
    for (const Finding &finding : found)
        total += finding.bytes;
    return total;
}

const int nodeRole = Qt::UserRole + 1;
const int bytesRole = Qt::UserRole + 2; // of the bar's column
const int nameRole = Qt::UserRole + 3;  // of a group: its name, the start of its words

enum Column { What, Kind, Share, Size, Used, Columns };

// What the kind's words add to what the finding itself says.
QString kindLine(const Finding &finding)
{
    return QObject::tr("%1: %2").arg(messKinds().at(finding.kind).title, kindWords(finding.kind));
}

// A list without the branch lines that some styles draw left of the rows.
class PlainTree : public QTreeWidget {
protected:
    void drawBranches(QPainter *, const QRect &, const QModelIndex &) const override {}
};

// Draws what the plain list cannot: a group's line (its name, a few words and
// its total over the columns) and each place's size bar. Colours from the palette.
class MessDelegate : public QStyledItemDelegate {
public:
    explicit MessDelegate(QTreeWidget *list)
        : QStyledItemDelegate(list)
        , list_(list)
    {
    }
    qint64 biggest = 0;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem view = option;
        initStyleOption(&view, index);
        const bool selected = view.state & QStyle::State_Selected;
        const QPalette::ColorGroup group = view.state & QStyle::State_Active ? QPalette::Active : QPalette::Inactive;
        const QColor ink = view.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text);
        QStyle *style = view.widget->style();
        const bool heading = !index.parent().isValid();
        if (index.column() != What && !(index.column() == Share && !heading)) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        painter->save();
        if (heading && !selected) {
            QColor tint = ink;
            tint.setAlphaF(0.08f);
            painter->fillRect(view.rect, tint);
        }
        const QString words = view.text;
        view.text.clear();
        // CE_ItemViewItem draws the cell's panel itself: drawn twice, a row under the
        // mouse is tinted more strongly here than in the other columns.
        if (!heading && index.column() == Share)
            style->drawPrimitive(QStyle::PE_PanelItemViewItem, &view, painter, view.widget);
        // A line without a box keeps its room, so that all lines stand alike.
        if (index.column() == What && !(view.features & QStyleOptionViewItem::HasCheckIndicator)) {
            const int box = style->pixelMetric(QStyle::PM_IndicatorWidth, &view, view.widget)
                            + 2 * style->pixelMetric(QStyle::PM_FocusFrameHMargin, &view, view.widget);
            // That room has the row's panel too.
            painter->save();
            painter->setClipRegion(QRegion(view.rect) - view.rect.adjusted(box, 0, 0, 0));
            style->drawPrimitive(QStyle::PE_PanelItemViewItem, &view, painter, view.widget);
            painter->restore();
            view.rect.adjust(box, 0, 0, 0);
        }
        if (!heading && index.column() == Share) {
            QRectF track(view.rect.adjusted(6, 0, -10, 0));
            track.setTop(view.rect.center().y() - 3);
            track.setHeight(8);
            QColor back = ink;
            back.setAlphaF(selected ? 0.3f : 0.14f);
            painter->fillRect(track, back);
            if (biggest > 0) {
                const double part = double(index.data(bytesRole).toLongLong()) / double(biggest);
                const double width = qMax(2.0, track.width() * part);
                const double left = view.direction == Qt::RightToLeft ? track.right() - width : track.left();
                painter->fillRect(QRectF(left, track.top(), width, track.height()),
                                  // KDE dims the Inactive highlight to the track's shade.
                                  selected ? ink : view.palette.color(QPalette::Active, QPalette::Highlight));
            }
        } else if (!heading) {
            view.text = words;
            style->drawControl(QStyle::CE_ItemViewItem, &view, painter, view.widget);
        } else {
            style->drawControl(QStyle::CE_ItemViewItem, &view, painter, view.widget); // the box
            QRect room = style->subElementRect(QStyle::SE_ItemViewItemText, &view, view.widget).adjusted(3, 0, -3, 0);
            // The total stands under the column of sizes.
            const int at = list_->header()->sectionViewportPosition(Size);
            const QRect total(at, view.rect.top(), list_->header()->sectionSize(Size) - 3, view.rect.height());
            if (view.direction == Qt::RightToLeft)
                room.setLeft(qMax(room.left(), total.right() + 8));
            else
                room.setRight(qMin(room.right(), total.left() - 8));
            QFont bold = view.font;
            bold.setBold(true);
            const QString name = index.data(nameRole).toString();
            const QFontMetrics metrics(bold);
            painter->setFont(bold);
            painter->setPen(ink);
            painter->drawText(total, int(QStyle::visualAlignment(view.direction, Qt::AlignRight) | Qt::AlignVCenter),
                              index.siblingAtColumn(Size).data().toString());
            painter->drawText(room, int(QStyle::visualAlignment(view.direction, Qt::AlignLeft) | Qt::AlignVCenter), name);
            const int taken = metrics.horizontalAdvance(name) + 8;
            if (view.direction == Qt::RightToLeft)
                room.setRight(room.right() - taken);
            else
                room.setLeft(room.left() + taken);
            QColor soft = ink;
            soft.setAlphaF(0.66f);
            painter->setFont(view.font);
            painter->setPen(soft);
            const QString more = index.data().toString().section(QLatin1Char('\n'), 1);
            if (room.width() > 0)
                painter->drawText(room, int(QStyle::visualAlignment(view.direction, Qt::AlignLeft) | Qt::AlignVCenter),
                                  view.fontMetrics.elidedText(more, Qt::ElideRight, room.width()));
        }
        painter->restore();
    }

private:
    QTreeWidget *list_;
};

} // namespace

// ---------------------------------------------------------------- The mess list

void MessPage::showScanning(const QStringList &roots)
{
    QVBoxLayout *column = fresh();
    tree_.reset();
    found_.clear();
    list_ = nullptr;
    foot_ = head_ = what_ = why_ = nullptr;
    show_ = open_ = takeOff_ = never_button_ = copy_ = nullptr;
    panel_ = nullptr;
    told_ = nullptr;
    picked_ = nullptr;
    column->addWidget(heading(tr("Looking for mess")));
    column->addWidget(dim(text(tr("Reading %1. Nothing is changed.").arg(roots.join(tr(", "))), true)));
    auto *bar = new QProgressBar;
    bar->setRange(0, 0);
    bar->setTextVisible(false);
    bar->setFixedHeight(8);
    bar->setMaximumWidth(360);
    column->addWidget(bar);
    progress_ = text(tr("Starting"));
    column->addWidget(progress_);
    column->addStretch();
}

void MessPage::showCount(qint64 files, qint64 bytes)
{
    if (progress_)
        progress_->setText(tr("%1 so far, in %2").arg(bytesText(bytes), counted(files, tr("%1 file"), tr("%1 files"))));
}

void MessPage::show(std::shared_ptr<Node> tree, const QList<Finding> &found, const QStringList &roots, const Space &space,
                    const QString &home, const QStringList &never, qint64 now)
{
    QVBoxLayout *column = fresh();
    column->setSpacing(10);
    progress_ = nullptr;
    tree_ = tree;
    found_ = found;
    roots_ = roots;
    never_ = never;
    home_ = home;
    now_ = now;
    space_ = space;
    picked_ = nullptr;

    auto *header = new QHBoxLayout;
    auto *top = new QVBoxLayout;
    top->setSpacing(1);
    head_ = heading(QString());
    top->addWidget(head_);
    QStringList shortRoots;
    for (const QString &root : roots)
        shortRoots << shortPath(root, home);
    QString under = tr("In %1.").arg(shortRoots.join(tr(", ")));
    if (space.known)
        under += QLatin1Char(' ') + tr("The disk has %1 left of %2.").arg(bytesText(space.free), bytesText(space.total));
    under += QLatin1Char(' ') + tr("This window deletes nothing.");
    top->addWidget(dim(text(under, true)));
    header->addLayout(top, 1);
    auto *again = new QPushButton(tr("Look again"));
    connect(again, &QPushButton::clicked, this, &MessPage::rescan);
    header->addWidget(again, 0, Qt::AlignBottom);
    column->addLayout(header);

    auto *hint = new QHBoxLayout;
    hint->addWidget(strong(tr("Tick the places you want to copy")));
    auto *sure = new ClickLabel(tr("Tick only what is safe to remove"));
    sure->setForegroundRole(QPalette::Link);
    connect(sure, &ClickLabel::clicked, this, &MessPage::tickOnlySure);
    hint->addStretch();
    hint->addWidget(sure);
    column->addLayout(hint);

    list_ = new PlainTree;
    // The lines say what they are, so the names of the columns are not drawn.
    list_->setHeaderLabels({tr("What and where"), tr("Kind"), tr("Share of the biggest"), tr("Size"), tr("Last used")});
    list_->setHeaderHidden(true);
    // A group folds by a double click or the arrow keys.
    list_->setRootIsDecorated(false);
    list_->setIndentation(16);
    list_->setItemDelegate(new MessDelegate(list_));
    list_->setTextElideMode(Qt::ElideMiddle);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(What, QHeaderView::Stretch);
    for (int c = Kind; c < Columns; ++c)
        list_->header()->setSectionResizeMode(c, c == Share ? QHeaderView::Fixed : QHeaderView::ResizeToContents);
    list_->viewport()->installEventFilter(this); // for the width of the bars
    column->addWidget(list_, 1);

    panel_ = new Panel;
    auto *inside = static_cast<Panel *>(panel_)->column();
    inside->setSpacing(4);
    what_ = text(QString(), true);
    what_->setTextFormat(Qt::RichText);
    inside->addWidget(what_);
    why_ = text(QString(), true);
    inside->addWidget(why_);
    auto *actions = new QHBoxLayout;
    show_ = new QPushButton(tr("Show in Browse"));
    connect(show_, &QPushButton::clicked, this, [this] {
        if (picked_)
            emit showInBrowse(picked_);
    });
    open_ = new QPushButton(tr("Open in Files"));
    connect(open_, &QPushButton::clicked, this, [this] {
        if (picked_ && picked_->parent)
            emit openFolder(picked_->dir ? picked_->path() : picked_->parent->path());
    });
    takeOff_ = new QPushButton(tr("Take off the list"));
    connect(takeOff_, &QPushButton::clicked, this, [this] {
        if (picked_)
            emit takeOffRequested(picked_);
    });
    never_button_ = new QPushButton(tr("Never suggest this"));
    connect(never_button_, &QPushButton::clicked, this, [this] {
        if (picked_)
            emit neverRequested(picked_);
    });
    actions->addWidget(show_);
    actions->addWidget(open_);
    actions->addStretch();
    actions->addWidget(never_button_);
    actions->addWidget(takeOff_);
    inside->addLayout(actions);
    column->addWidget(panel_);

    auto *toldBox = new QWidget;
    told_ = new QVBoxLayout(toldBox);
    told_->setContentsMargins(0, 0, 0, 0);
    told_->setSpacing(2);
    column->addWidget(toldBox);

    connect(list_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *line) {
        if (!line || !line->data(0, nodeRole).isValid())
            return;
        picked_ = static_cast<Node *>(line->data(0, nodeRole).value<void *>());
        updatePanel();
    });
    connect(list_, &QTreeWidget::itemChanged, this, [this] { updateFoot(); });

    auto *foot = new QHBoxLayout;
    foot_ = dim(text(QString(), true));
    foot->addWidget(foot_, 1);
    copy_ = copyForAgentButton([this] { return copyText(); });
    foot->addWidget(copy_);
    column->addLayout(foot);
    fillList();
    updatePanel();
    updateTold();
}

void MessPage::setFound(const QList<Finding> &found, const QStringList &never)
{
    found_ = found;
    never_ = never;
    if (!list_)
        return;
    // A place that left the list is no longer chosen.
    bool still = false;
    for (const Finding &finding : found_)
        still = still || finding.node == picked_;
    if (!still)
        picked_ = nullptr;
    fillList();
    updatePanel();
    updateTold();
}

void MessPage::fillList()
{
    // Keep what was unticked: the list is made again when something changes.
    QSet<Node *> unticked;
    for (QTreeWidgetItemIterator it(list_); *it; ++it) {
        if ((*it)->data(0, nodeRole).isValid() && (*it)->checkState(0) != Qt::Checked)
            unticked << static_cast<Node *>((*it)->data(0, nodeRole).value<void *>());
    }
    const QSignalBlocker quiet(list_);
    list_->clear();
    const auto &kinds = messKinds();
    QTreeWidgetItem *current = nullptr;
    qint64 biggest = 0;
    for (const Finding &finding : found_)
        biggest = qMax(biggest, finding.bytes);
    static_cast<MessDelegate *>(list_->itemDelegate())->biggest = biggest;
    const struct {
        Ruling ruling;
        QString name, words;
    } groups[] = {
        {Ruling::Safe, tr("Safe to remove"), tr("comes back by itself, or you already threw it away")},
        {Ruling::Check, tr("Check first"), tr("only you know whether you still need it")},
        {Ruling::Alone, tr("Left alone"), tr("belongs to Recipe, which makes it again")},
    };
    for (const auto &kind : groups) {
        QList<int> members;
        qint64 total = 0;
        for (int index = 0; index < found_.size(); ++index)
            if (rulingOf(found_[index]) == kind.ruling) {
                total += found_[index].bytes;
                members << index;
            }
        if (members.isEmpty())
            continue;
        std::stable_sort(members.begin(), members.end(), [this](int a, int b) { return found_[a].bytes > found_[b].bytes; });
        auto *group = new QTreeWidgetItem(list_, {kind.name + QLatin1Char('\n') + kind.words, QString(), QString(), bytesText(total)});
        group->setData(What, nameRole, kind.name);
        group->setFirstColumnSpanned(true);
        group->setSizeHint(What, QSize(0, list_->fontMetrics().height() + 12));
        group->setToolTip(What, richPlain(kind.name + QLatin1Char('\n') + kind.words));
        // Ticking the group ticks everything in it.
        // Recipe's own folders are listed but never handed over, so there is nothing to tick.
        const bool alone = kind.ruling == Ruling::Alone;
        group->setFlags(alone ? Qt::ItemIsEnabled : Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
        for (int index : members) {
            const Finding &finding = found_[index];
            const QString shown = shortPath(finding.path, home_);
            // A file named by its own name alone is said by its path: the name is at its end.
            const bool named = finding.what != shown && finding.what != finding.path.section(QLatin1Char('/'), -1);
            auto *line = new QTreeWidgetItem(group, {named ? finding.what + QStringLiteral("  ·  ") + shown : shown,
                                                     kinds[finding.kind].title, QString(), bytesText(finding.bytes),
                                                     lastUsedText(finding.node->newest(), now_)});
            line->setData(What, nodeRole, QVariant::fromValue(static_cast<void *>(finding.node)));
            line->setData(Share, bytesRole, finding.bytes);
            line->setIcon(What, swatch(kinds[finding.kind].colour));
            line->setForeground(Kind, dimmed(palette()));
            line->setTextAlignment(Size, Qt::AlignRight | Qt::AlignVCenter);
            if (alone) {
                line->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            } else {
                line->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
                line->setCheckState(What, unticked.contains(finding.node) ? Qt::Unchecked : Qt::Checked);
            }
            line->setToolTip(What, richPlain(finding.path + QLatin1Char('\n') + finding.why + QLatin1Char('\n') + kindLine(finding)
                                             + (finding.sure ? QString() : QLatin1Char('\n') + tr("Check it before removing it."))));
            if (finding.node == picked_)
                current = line;
        }
        group->setExpanded(true);
    }
    if (current) {
        list_->setCurrentItem(current);
        list_->scrollToItem(current);
    }
    head_->setText(found_.isEmpty() ? tr("No mess worth naming")
                                    : tr("%1 look like mess, %2").arg(counted(found_.size(), tr("%1 place"), tr("%1 places")), bytesText(sum(found_))));
    updateFoot();
}

void MessPage::pick(Node *node)
{
    if (!list_)
        return;
    picked_ = nullptr;
    for (QTreeWidgetItemIterator it(list_); *it; ++it)
        if ((*it)->data(0, nodeRole).isValid() && static_cast<Node *>((*it)->data(0, nodeRole).value<void *>()) == node) {
            if ((*it)->parent())
                (*it)->parent()->setExpanded(true);
            list_->setCurrentItem(*it);
            list_->scrollToItem(*it);
            picked_ = node;
        }
    updatePanel();
}

void MessPage::tickOnlySure()
{
    if (!list_)
        return;
    const QSignalBlocker quiet(list_);
    for (QTreeWidgetItemIterator it(list_); *it; ++it) {
        if (!(*it)->data(0, nodeRole).isValid())
            continue;
        const Node *node = static_cast<Node *>((*it)->data(0, nodeRole).value<void *>());
        for (const Finding &finding : found_)
            if (finding.node == node && finding.kind != kindRecipe)
                (*it)->setCheckState(0, finding.sure ? Qt::Checked : Qt::Unchecked);
    }
    // The kinds' own boxes follow their places.
    for (int index = 0; index < list_->topLevelItemCount(); ++index) {
        QTreeWidgetItem *group = list_->topLevelItem(index);
        if (!(group->flags() & Qt::ItemIsUserCheckable))
            continue;
        int on = 0;
        for (int child = 0; child < group->childCount(); ++child)
            on += group->child(child)->checkState(0) == Qt::Checked;
        group->setCheckState(0, on == group->childCount() ? Qt::Checked : on ? Qt::PartiallyChecked : Qt::Unchecked);
    }
    updateFoot();
}

void MessPage::updatePanel()
{
    if (!what_)
        return;
    const Finding *finding = nullptr;
    for (const Finding &one : found_)
        if (one.node == picked_)
            finding = &one;
    show_->setEnabled(finding);
    open_->setEnabled(finding);
    takeOff_->setEnabled(finding);
    never_button_->setEnabled(finding);
    if (!finding) {
        what_->setText(tr("Choose a place to see what it is."));
        why_->setText(found_.isEmpty() ? QString() : tr("What the rules did not name can be added to the list from Browse."));
        return;
    }
    // Where the finding's own words do not say what rule put it here, the kind's do.
    QString facts = bytesText(finding->bytes);
    const bool ruled = finding->kind == kindBuild || finding->kind == kindDownload || finding->kind == kindUntouched;
    if (ruled && !finding->why.contains(kindWords(finding->kind)))
        facts += tr(" · ") + kindLine(*finding);
    what_->setText(QStringLiteral("<b>%1</b> &nbsp; <small>%2</small>")
                       .arg(shortPath(finding->path, home_).toHtmlEscaped(), facts.toHtmlEscaped()));
    QString words = finding->why;
    if (!finding->how.isEmpty())
        words += QLatin1Char(' ') + finding->how;
    if (finding->kind == kindPicked)
        words += QLatin1Char(' ') + tr("Check what it is before removing it.");
    else if (!finding->sure)
        words += QLatin1Char(' ') + tr("Check it before removing it.");
    why_->setText(words);
}

// What the person told the app, as far as the app keeps it.
void MessPage::updateTold()
{
    if (!told_)
        return;
    while (QLayoutItem *item = told_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    told_->addWidget(strong(tr("What you told it")));
    QStringList shortRoots;
    for (const QString &root : roots_)
        shortRoots << shortPath(root, home_);
    told_->addWidget(dim(text(tr("Looked at: %1").arg(shortRoots.join(tr(", "))), true)));
    if (never_.isEmpty()) {
        told_->addWidget(dim(text(tr("Never suggest: nothing yet. Choose a place above and press “Never suggest this”."), true)));
        return;
    }
    told_->addWidget(dim(text(tr("Never suggest: %1").arg(counted(never_.size(), tr("%1 place"), tr("%1 places"))))));
    for (const QString &path : never_) {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(14, 0, 0, 0);
        row->addWidget(text(shortPath(path, home_)));
        auto *again = new ClickLabel(tr("Suggest it again"));
        again->setForegroundRole(QPalette::Link);
        connect(again, &ClickLabel::clicked, this, [this, path] { emit suggestAgain(path); });
        row->addWidget(again);
        row->addStretch();
        auto *holder = new QWidget;
        holder->setLayout(row);
        told_->addWidget(holder);
    }
}

// The bars give their room to the names when the window is narrow.
bool MessPage::eventFilter(QObject *watched, QEvent *event)
{
    if (list_ && watched == list_->viewport() && event->type() == QEvent::Resize)
        list_->header()->resizeSection(Share, qBound(40, list_->viewport()->width() - 540, 150));
    return Page::eventFilter(watched, event);
}

QList<Finding> MessPage::chosen() const
{
    QList<Finding> ticked;
    if (!list_)
        return ticked;
    for (QTreeWidgetItemIterator it(list_); *it; ++it) {
        if (!(*it)->data(0, nodeRole).isValid() || (*it)->checkState(0) != Qt::Checked)
            continue;
        const Node *node = static_cast<Node *>((*it)->data(0, nodeRole).value<void *>());
        for (const Finding &finding : found_)
            if (finding.node == node)
                ticked << finding;
    }
    return ticked;
}

void MessPage::updateFoot()
{
    if (!foot_)
        return;
    const QList<Finding> ticked = chosen();
    copy_->setEnabled(!ticked.isEmpty());
    qint64 certain = 0;
    for (const Finding &finding : ticked)
        if (finding.sure)
            certain += finding.bytes;
    foot_->setText(ticked.isEmpty()
                       ? tr("Nothing is ticked.")
                       : tr("%1 ticked: %2, of which %3 is safe to remove.")
                             .arg(counted(ticked.size(), tr("%1 place"), tr("%1 places")), bytesText(sum(ticked)), bytesText(certain)));
}

// The ticked places and the facts about each, as plain text for "Copy for agent".
QString MessPage::copyText() const
{
    const QList<Finding> ticked = chosen();
    QStringList lines;
    for (const Finding &finding : ticked) {
        QString line = tr("%1 (%2, last used %3): %4").arg(quoted(finding.path), bytesText(finding.bytes),
                                                         lastUsedText(finding.node->newest(), now_), printable(finding.what));
        line += QLatin1Char(' ') + finding.why;
        if (!finding.how.isEmpty())
            line += QLatin1Char(' ') + finding.how;
        line += QLatin1Char(' ') + (finding.kind == kindPicked ? tr("Picked by hand: check what it is first.")
                                    : finding.sure             ? tr("Rules: safe to remove.")
                                                               : tr("Rules: check first."));
        lines << line;
    }
    return tr("These %1 take %2 on the disk and look like leftovers. Say for each whether it can go.\n\nThe places:\n- %3\n")
        .arg(counted(ticked.size(), tr("%1 place"), tr("%1 places")), bytesText(sum(ticked)), lines.join(QStringLiteral("\n- ")));
}
