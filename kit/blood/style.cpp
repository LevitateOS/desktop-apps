#include "style.h"

#include "blocks.h"

#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QStyleFactory>
#include <QStyleOption>
#include <QToolButton>

using namespace blood;

namespace {

bool has(const QStyleOption *option, QStyle::StateFlag flag)
{
    return option->state & flag;
}

Kind kindOf(const QStyleOption *option, const QWidget *widget)
{
    if (widget)
        if (const QVariant kind = widget->property(kindProperty); kind.isValid())
            return Kind(kind.toInt());
    const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
    if (button && (button->features & QStyleOptionButton::Flat))
        return Kind::Quiet;
    // The button a page or a dialog marks as its own way on, when nobody chose: bone, never red.
    if (button && (button->features & QStyleOptionButton::DefaultButton))
        return Kind::Bone;
    return Kind::Line;
}

int heightOf(const QWidget *widget)
{
    const int height = widget ? widget->property(heightProperty).toInt() : 0;
    return height > 0 ? height : 44;
}

void picture(QPainter *painter, const QString &name, int px, const QRect &in, const QColor &colour)
{
    const QPixmap map = blood::icon(name, px, colour, painter->device()->devicePixelRatio());
    painter->drawPixmap(in.x() + (in.width() - px) / 2, in.y() + (in.height() - px) / 2, map);
}

const QColor off(0x6f, 0x69, 0x65);

} // namespace

BloodStyle::BloodStyle()
    : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
{
}

void BloodStyle::polish(QWidget *widget)
{
    QProxyStyle::polish(widget);
    if (qobject_cast<QAbstractButton *>(widget) || widget->inherits("QScrollBar") || widget->inherits("QComboBox")
        || widget->inherits("QTabBar"))
        widget->setAttribute(Qt::WA_Hover);
    if (auto *field = qobject_cast<QLineEdit *>(widget))
        field->setPlaceholderText(small(field->placeholderText()));
}

QIcon BloodStyle::standardIcon(StandardPixmap icon, const QStyleOption *option, const QWidget *widget) const
{
    if (icon == SP_LineEditClearButton)
        return lineIcon(QStringLiteral("x"));
    return QProxyStyle::standardIcon(icon, option, widget);
}

int BloodStyle::pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const
{
    switch (metric) {
    case PM_DefaultFrameWidth:
    case PM_ComboBoxFrameWidth:
    case PM_MenuPanelWidth:
    case PM_ToolTipLabelFrameWidth:
        return metric == PM_ToolTipLabelFrameWidth ? 9 : 1;
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
        return 20;
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight:
        return 18;
    case PM_CheckBoxLabelSpacing:
    case PM_RadioButtonLabelSpacing:
        return 12;
    case PM_ScrollBarExtent:
        return 10;
    case PM_ScrollView_ScrollBarSpacing:
    case PM_ButtonShiftHorizontal:
    case PM_ButtonShiftVertical:
    case PM_ButtonDefaultIndicator:
    case PM_TabBarTabShiftVertical:
    case PM_TabBarTabShiftHorizontal:
    case PM_TabBarBaseOverlap:
        return 0;
    case PM_TabBarTabOverlap:
        return 1;
    default:
        return QProxyStyle::pixelMetric(metric, option, widget);
    }
}

int BloodStyle::styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returnData) const
{
    switch (hint) {
    case SH_EtchDisabledText:
    case SH_ComboBox_Popup:
    case SH_DialogButtonBox_ButtonsHaveIcons:
    case SH_Widget_Animation_Duration:
    case SH_ScrollBar_Transient:
    case SH_TabBar_Alignment:
        return 0;
    case SH_ItemView_ShowDecorationSelected:
    case SH_ItemView_ActivateItemOnSingleClick:
        return hint == SH_ItemView_ShowDecorationSelected;
    case SH_ToolTipLabel_Opacity:
        return 255;
    default:
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
}

QSize BloodStyle::sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget) const
{
    switch (type) {
    case CT_PushButton: {
        const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
        if (!button)
            break;
        const int height = heightOf(widget);
        const QString words = small(QString(button->text).remove(QLatin1Char('&')));
        int width = option->fontMetrics.horizontalAdvance(words) + 2 * (height > 44 ? 21 : 17);
        if (!button->icon.isNull())
            width += button->iconSize.width() + (words.isEmpty() ? 0 : 10);
        return {width, qMax(height, option->fontMetrics.height() + 12)};
    }
    case CT_LineEdit: {
        const QSize base = QProxyStyle::sizeFromContents(type, option, size, widget);
        return {base.width() + 20, qMax(44, base.height())};
    }
    case CT_ComboBox: {
        const QSize base = QProxyStyle::sizeFromContents(type, option, size, widget);
        return {qMax(size.width() + 54, base.width() + 16), qMax(44, base.height())};
    }
    case CT_CheckBox:
    case CT_RadioButton: {
        const QSize base = QProxyStyle::sizeFromContents(type, option, size, widget);
        return {base.width(), qMax(30, base.height())};
    }
    case CT_TabBarTab: {
        const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
        if (!tab)
            break;
        return {option->fontMetrics.horizontalAdvance(small(tab->text)) + 38, 44};
    }
    case CT_MenuItem: {
        const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        if (item && item->menuItemType == QStyleOptionMenuItem::Separator)
            return {size.width(), 9};
        return {size.width() + 64, qMax(38, size.height() + 12)};
    }
    case CT_ItemViewItem: {
        const QSize base = QProxyStyle::sizeFromContents(type, option, size, widget);
        return {base.width() + 8, qMax(36, base.height())};
    }
    case CT_HeaderSection: {
        const QSize base = QProxyStyle::sizeFromContents(type, option, size, widget);
        return {base.width() + 8, qMax(34, base.height())};
    }
    case CT_ToolButton: {
        const QSize base = QProxyStyle::sizeFromContents(type, option, size, widget);
        return {base.width() + 10, base.height()};
    }
    default:
        break;
    }
    return QProxyStyle::sizeFromContents(type, option, size, widget);
}

QRect BloodStyle::subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const
{
    switch (element) {
    case SE_LineEditContents: {
        const auto *panel = qstyleoption_cast<const QStyleOptionFrame *>(option);
        const QRect rect = QProxyStyle::subElementRect(element, option, widget);
        return panel && panel->lineWidth > 0 ? rect.adjusted(10, 0, -10, 0) : rect;
    }
    case SE_PushButtonContents:
    case SE_PushButtonFocusRect:
        return option->rect.adjusted(3, 3, -3, -3);
    default:
        return QProxyStyle::subElementRect(element, option, widget);
    }
}

QRect BloodStyle::subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl part, const QWidget *widget) const
{
    const QRect r = option->rect;
    if (control == CC_ComboBox) {
        if (part == SC_ComboBoxEditField)
            return visualRect(option->direction, r, r.adjusted(14, 1, -36, -1));
        if (part == SC_ComboBoxArrow)
            return visualRect(option->direction, r, QRect(r.right() - 34, r.top(), 34, r.height()));
    }
    if (control == CC_ScrollBar) {
        const auto *bar = qstyleoption_cast<const QStyleOptionSlider *>(option);
        if (bar) {
            const bool flat = bar->orientation == Qt::Horizontal;
            const int length = flat ? r.width() : r.height();
            const int range = bar->maximum - bar->minimum;
            const int size = range > 0 ? qBound(qMin(32, length), int(qint64(bar->pageStep) * length / qMax(1, range + bar->pageStep)), length)
                                       : length;
            const int at = sliderPositionFromValue(bar->minimum, bar->maximum, bar->sliderPosition, length - size, bar->upsideDown);
            auto stretch = [&](int from, int to) {
                return flat ? QRect(r.left() + from, r.top(), to - from, r.height()) : QRect(r.left(), r.top() + from, r.width(), to - from);
            };
            switch (part) {
            case SC_ScrollBarSubLine:
            case SC_ScrollBarAddLine:
                return {};
            case SC_ScrollBarGroove:
                return r;
            case SC_ScrollBarSlider:
                return stretch(at, at + size);
            case SC_ScrollBarSubPage:
                return stretch(0, at);
            case SC_ScrollBarAddPage:
                return stretch(at + size, length);
            default:
                break;
            }
        }
    }
    return QProxyStyle::subControlRect(control, option, part, widget);
}

void BloodStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const QRect r = option->rect;
    const bool enabled = has(option, State_Enabled);
    switch (element) {
    case PE_FrameFocusRect: {
        // Seen on the ground it stands on: bone on black, black on bone.
        const auto *focus = qstyleoption_cast<const QStyleOptionFocusRect *>(option);
        const bool light = focus && focus->backgroundColor.isValid() && focus->backgroundColor.lightness() > 128;
        frame(painter, r, light ? black : bone);
        return;
    }
    case PE_Frame:
    case PE_FrameGroupBox:
    case PE_FrameTabWidget:
    case PE_FrameWindow:
        frame(painter, r, widget && widget->hasFocus() ? bone : line);
        return;
    case PE_FrameMenu:
        frame(painter, r, grey);
        return;
    case PE_PanelMenu:
        painter->fillRect(r, black);
        frame(painter, r, grey);
        return;
    case PE_PanelTipLabel:
        painter->fillRect(r, black);
        frame(painter, r, grey);
        return;
    case PE_FrameLineEdit:
        frame(painter, r, has(option, State_HasFocus) ? bone : enabled ? grey : line, has(option, State_HasFocus) ? 2 : 1);
        return;
    case PE_PanelLineEdit: {
        painter->fillRect(r, black);
        const auto *panel = qstyleoption_cast<const QStyleOptionFrame *>(option);
        if (panel && panel->lineWidth > 0)
            proxy()->drawPrimitive(PE_FrameLineEdit, option, painter, widget);
        return;
    }
    case PE_IndicatorCheckBox:
    case PE_IndicatorItemViewItemCheck: {
        const bool set = has(option, State_On), part = has(option, State_NoChange);
        const QRect box(r.x(), r.y() + (r.height() - 20) / 2, 20, 20);
        painter->fillRect(box, set ? (enabled ? bone : off) : black);
        frame(painter, box, !enabled ? line : set || has(option, State_HasFocus) ? bone : grey);
        if (set)
            picture(painter, QStringLiteral("check"), 16, box, black);
        else if (part)
            painter->fillRect(box.adjusted(5, 9, -5, -9), bone);
        return;
    }
    case PE_IndicatorRadioButton: {
        const QRect box(r.x(), r.y() + (r.height() - 18) / 2, 18, 18);
        const bool set = has(option, State_On);
        painter->fillRect(box, black);
        frame(painter, box, !enabled ? line : set || has(option, State_HasFocus) ? bone : grey);
        if (set)
            painter->fillRect(box.adjusted(4, 4, -4, -4), enabled ? bone : off);
        return;
    }
    case PE_PanelButtonTool:
        if (has(option, State_On) || has(option, State_Sunken))
            painter->fillRect(r, line);
        else if (has(option, State_MouseOver) && enabled)
            painter->fillRect(r, raised);
        return;
    case PE_PanelItemViewItem:
    case PE_PanelItemViewRow: {
        if (element == PE_PanelItemViewRow && !has(option, State_Selected))
            return;
        if (has(option, State_Selected))
            painter->fillRect(r, bone);
        else if (has(option, State_MouseOver) && enabled)
            painter->fillRect(r, raised);
        return;
    }
    case PE_IndicatorHeaderArrow:
    case PE_IndicatorArrowDown:
    case PE_IndicatorArrowUp: {
        const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option);
        const bool up = header ? header->sortIndicator == QStyleOptionHeader::SortUp : element == PE_IndicatorArrowUp;
        picture(painter, up ? QStringLiteral("up") : QStringLiteral("open"), 16, r, grey);
        return;
    }
    case PE_IndicatorBranch:
        if (has(option, State_Children))
            picture(painter, has(option, State_Open) ? QStringLiteral("open") : QStringLiteral("plus"), 16, r,
                    has(option, State_Selected) ? black : grey);
        return;
    case PE_FrameDefaultButton:
        return;
    default:
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }
}

void BloodStyle::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const QRect r = option->rect;
    const bool enabled = has(option, State_Enabled);
    switch (element) {
    case CE_PushButton:
        proxy()->drawControl(CE_PushButtonBevel, option, painter, widget);
        proxy()->drawControl(CE_PushButtonLabel, option, painter, widget);
        return;
    case CE_PushButtonBevel: {
        const Kind kind = kindOf(option, widget);
        const bool over = has(option, State_MouseOver) && enabled, held = has(option, State_Sunken), set = has(option, State_On);
        QColor ground = black, edge = grey;
        if (kind == Kind::Main)
            ground = edge = held ? red : over ? wrong : fill;
        else if (kind == Kind::Bone || set)
            ground = edge = held ? grey : over ? QColor(Qt::white) : bone;
        else if (kind == Kind::Quiet)
            edge = Qt::transparent;
        if ((kind == Kind::Line || kind == Kind::Quiet) && !set && (over || held))
            ground = held ? line : raised;
        if (!enabled) {
            ground = black;
            edge = kind == Kind::Quiet ? QColor(Qt::transparent) : line;
        }
        painter->fillRect(r, ground);
        // One of several side by side shares its line with the one before it.
        frame(painter, widget && widget->property(joinedProperty).toBool() ? r.adjusted(-1, 0, 0, 0) : r, edge);
        if (has(option, State_HasFocus) && enabled) {
            const bool light = kind == Kind::Main || kind == Kind::Bone || set;
            if (light)
                frame(painter, r.adjusted(3, 3, -3, -3), black);
            else
                frame(painter, r, bone, 2);
        }
        return;
    }
    case CE_PushButtonLabel: {
        const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
        if (!button)
            break;
        const Kind kind = kindOf(option, widget);
        const bool filled = kind == Kind::Main || kind == Kind::Bone || has(option, State_On);
        painter->save();
        if (filled) {
            QFont strong = painter->font();
            strong.setWeight(QFont::Medium);
            painter->setFont(strong);
        }
        painter->setPen(!enabled ? off : filled ? black : kind == Kind::Quiet && !has(option, State_MouseOver) ? soft : bone);
        QRect words = r;
        const QString said = small(QString(button->text).remove(QLatin1Char('&')));
        if (!button->icon.isNull()) {
            const int size = button->iconSize.width();
            const int all = size + (said.isEmpty() ? 0 : 10 + painter->fontMetrics().horizontalAdvance(said));
            const QRect at(r.x() + (r.width() - all) / 2, r.y(), size, r.height());
            button->icon.paint(painter, at, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
            words.setLeft(at.right() + 11);
            painter->drawText(words, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, said);
        } else {
            painter->drawText(words, Qt::AlignCenter | Qt::TextSingleLine, said);
        }
        painter->restore();
        return;
    }
    case CE_CheckBoxLabel:
    case CE_RadioButtonLabel: {
        const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
        if (!button)
            break;
        painter->setPen(enabled ? bone : off);
        painter->drawText(r, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, small(QString(button->text).remove(QLatin1Char('&'))));
        return;
    }
    case CE_ToolButtonLabel: {
        const auto *button = qstyleoption_cast<const QStyleOptionToolButton *>(option);
        if (!button)
            break;
        QStyleOptionToolButton own = *button;
        own.text = small(own.text);
        own.palette.setColor(QPalette::ButtonText, !enabled ? off : has(option, State_MouseOver) ? bone : soft);
        QProxyStyle::drawControl(element, &own, painter, widget);
        return;
    }
    case CE_ComboBoxLabel: {
        const auto *box = qstyleoption_cast<const QStyleOptionComboBox *>(option);
        if (!box || box->editable)
            break;
        const QRect edit = proxy()->subControlRect(CC_ComboBox, box, SC_ComboBoxEditField, widget);
        painter->setPen(enabled ? bone : off);
        painter->drawText(edit, Qt::AlignVCenter | Qt::AlignLeft,
                          painter->fontMetrics().elidedText(small(box->currentText), Qt::ElideRight, edit.width()));
        return;
    }
    case CE_TabBarTabShape: {
        const bool set = has(option, State_Selected);
        painter->fillRect(r, set ? bone : has(option, State_MouseOver) ? raised : black);
        frame(painter, r, set ? bone : grey);
        if (has(option, State_HasFocus))
            frame(painter, r.adjusted(3, 3, -3, -3), set ? black : bone);
        return;
    }
    case CE_TabBarTabLabel: {
        const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
        if (!tab)
            break;
        painter->setPen(has(option, State_Selected) ? black : enabled ? bone : off);
        painter->drawText(r, Qt::AlignCenter, small(tab->text));
        return;
    }
    case CE_HeaderSection:
        painter->fillRect(r, black);
        painter->fillRect(r.left(), r.bottom(), r.width(), 1, line);
        return;
    case CE_HeaderEmptyArea:
        painter->fillRect(r, black);
        painter->fillRect(r.left(), r.bottom(), r.width(), 1, line);
        return;
    case CE_HeaderLabel: {
        const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option);
        if (!header)
            break;
        painter->save();
        painter->setFont(mono(15));
        painter->setPen(grey);
        painter->drawText(r, int(header->textAlignment) | Qt::AlignVCenter,
                          painter->fontMetrics().elidedText(small(header->text), Qt::ElideRight, r.width()));
        painter->restore();
        return;
    }
    case CE_MenuItem: {
        const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        if (!item)
            break;
        if (item->menuItemType == QStyleOptionMenuItem::Separator) {
            painter->fillRect(r.left(), r.center().y(), r.width(), 1, line);
            return;
        }
        const bool set = has(option, State_Selected) && enabled;
        painter->fillRect(r, set ? bone : black);
        const QColor ink = !enabled ? off : set ? black : bone;
        if (item->checked)
            picture(painter, QStringLiteral("check"), 18, QRect(r.left() + 6, r.top(), 24, r.height()), ink);
        else if (!item->icon.isNull())
            item->icon.paint(painter, QRect(r.left() + 8, r.top(), 20, r.height()));
        const QStringList words = item->text.split(QLatin1Char('\t'));
        const QRect line = r.adjusted(36, 0, -16, 0);
        painter->setFont(item->font);
        painter->setPen(ink);
        painter->drawText(line, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextHideMnemonic, small(words.first()));
        if (words.size() > 1) {
            painter->setPen(set ? black : grey);
            painter->drawText(line, Qt::AlignVCenter | Qt::AlignRight, words.last());
        }
        if (item->menuItemType == QStyleOptionMenuItem::SubMenu)
            painter->drawText(line, Qt::AlignVCenter | Qt::AlignRight, QStringLiteral(">"));
        return;
    }
    case CE_ProgressBar: {
        // A bar the kit did not make: the line at rest, the share in red, a square at its end.
        const auto *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(option);
        if (!bar)
            break;
        const int y = r.center().y(), range = bar->maximum - bar->minimum;
        const int to = range > 0 ? int(qint64(r.width() - 7) * (qMax(bar->progress, bar->minimum) - bar->minimum) / range) : r.width();
        painter->fillRect(r.left(), y, r.width(), 2, line);
        painter->fillRect(r.left(), y, to, 2, red);
        if (range > 0)
            painter->fillRect(r.left() + to, y - 2, 7, 7, bone);
        return;
    }
    default:
        break;
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}

void BloodStyle::drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    const QRect r = option->rect;
    if (control == CC_ComboBox) {
        const bool focus = has(option, State_HasFocus);
        painter->fillRect(r, has(option, State_MouseOver) && has(option, State_Enabled) ? raised : black);
        frame(painter, r, focus ? bone : has(option, State_Enabled) ? grey : line, focus ? 2 : 1);
        picture(painter, QStringLiteral("open"), 18, proxy()->subControlRect(control, option, SC_ComboBoxArrow, widget), grey);
        return;
    }
    if (control == CC_ScrollBar) {
        painter->fillRect(r, black);
        const auto *bar = qstyleoption_cast<const QStyleOptionSlider *>(option);
        if (!bar || bar->maximum <= bar->minimum)
            return;
        const bool busy = has(option, State_Sunken) || has(option, State_MouseOver);
        const QRect handle = proxy()->subControlRect(control, option, SC_ScrollBarSlider, widget);
        painter->fillRect(bar->orientation == Qt::Horizontal ? handle.adjusted(0, 4, 0, 0) : handle.adjusted(4, 0, 0, 0), busy ? grey : off.darker(150));
        return;
    }
    QProxyStyle::drawComplexControl(control, option, painter, widget);
}
