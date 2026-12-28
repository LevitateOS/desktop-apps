#include "dialog.h"

#include "blood/blood.h"
#include "parts.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

WarnDialog::WarnDialog(QWidget *parent)
    : QDialog(parent)
{
    setModal(true);
    setFixedWidth(520);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSizeConstraint(QLayout::SetNoConstraint);
}

void WarnDialog::show(const WarnModel &m)
{
    setWindowTitle(m.bar);
    if (body_) {
        body_->hide();
        layout()->removeWidget(body_);
        body_->deleteLater();
    }
    body_ = new QWidget(this);
    layout()->addWidget(body_);
    if (bloodLook()) {
        drawBlood(m);
        return;
    }
    auto *column = new QVBoxLayout(body_);
    column->setContentsMargins(22, 20, 22, 18);
    column->setSpacing(16);

    auto *head = new QHBoxLayout;
    head->setSpacing(16);
    head->addWidget(new Triangle, 0, Qt::AlignTop);
    auto *words = new QVBoxLayout;
    words->setSpacing(6);
    QLabel *title = strong(m.head);
    QFont big = title->font();
    big.setPointSizeF(big.pointSizeF() * 1.2);
    big.setWeight(QFont::DemiBold);
    title->setFont(big);
    title->setWordWrap(true);
    words->addWidget(title);
    words->addWidget(text(m.body, true));
    words->addSpacing(6);

    auto *box = new QFrame;
    box->setFrameShape(QFrame::StyledPanel);
    box->setBackgroundRole(QPalette::Base);
    box->setAutoFillBackground(true);
    auto *around = new QVBoxLayout(box);
    around->setContentsMargins(1, 1, 1, 1);
    auto *inside = new QWidget;
    auto *list = new QVBoxLayout(inside);
    list->setContentsMargins(12, 4, 12, 4);
    list->setSpacing(10);
    for (const auto &one : m.missing) {
        auto *row = new QHBoxLayout;
        row->setSpacing(8);
        auto *name = new MiddleLabel(one.first);
        QFont bold = name->font();
        bold.setBold(true);
        name->setFont(bold);
        name->setMaximumWidth(name->fontMetrics().horizontalAdvance(one.first) + 8);
        row->addWidget(name, 1);
        row->addWidget(text(one.second));
        row->addStretch();
        list->addLayout(row);
    }
    if (m.waiting) {
        auto *row = new QHBoxLayout;
        row->setSpacing(12);
        row->addWidget(new Spinner);
        row->addWidget(text(tr("Looking for changes made by hand..."), true), 1);
        list->addLayout(row);
    }
    if (!m.problem.isEmpty()) {
        list->addWidget(text(m.problem, true));
        auto *row = new QHBoxLayout;
        auto *again = new QPushButton(tr("Look again"));
        again->setAutoDefault(true);
        connect(again, &QPushButton::clicked, this, m.again, Qt::QueuedConnection);
        row->addWidget(again);
        row->addWidget(copyForAgentButton([problem = m.problem] { return problem; }));
        row->addStretch();
        list->addLayout(row);
    }
    // A long list scrolls; the buttons stay.
    if (m.missing.size() > 5) {
        auto *scroll = new QScrollArea;
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->viewport()->setAutoFillBackground(false);
        scroll->setWidget(inside);
        inside->setAutoFillBackground(false);
        scroll->setFixedHeight(220);
        around->addWidget(scroll);
    } else {
        around->addWidget(inside);
    }
    box->setVisible(!m.missing.isEmpty() || m.waiting || !m.problem.isEmpty());
    words->addWidget(box);
    const bool off = m.waiting || (!m.problem.isEmpty() && !m.partial);
    if (off || m.partial) {
        words->addSpacing(4);
        words->addWidget(dim(text(off ? tr("You can choose when the list is complete.") : tr("The list is not complete."), true)));
    }
    head->addLayout(words, 1);
    column->addLayout(head);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addStretch();
    auto *cancel = new QPushButton(tr("Cancel"));
    cancel->setAutoDefault(true);
    cancel->setMinimumHeight(28);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    buttons->addWidget(cancel);
    QPushButton *suggested = cancel;
    for (const Act &act : m.actions) {
        auto *button = new QPushButton(act.label);
        button->setAutoDefault(true);
        button->setEnabled(!off && act.enabled);
        button->setMinimumSize(button->sizeHint().width() + 16, 28);
        connect(button, &QPushButton::clicked, this, act.go, Qt::QueuedConnection);
        buttons->addWidget(button);
        if (button->isEnabled() && !m.partial)
            suggested = button;
    }
    column->addLayout(buttons);
    suggested->setDefault(true);
    body_->show();
    // As high as its wrapped words are at this width: before and after they are polished.
    ensurePolished();
    body_->layout()->activate();
    setFixedHeight(column->totalHeightForWidth(520));
    QDialog::show();
    setFixedHeight(column->totalHeightForWidth(520));
    suggested->setFocus();
}

QString WarnDialog::pageText() const
{
    return body_ ? windowTitle() + QLatin1Char('\n') + wordsIn(body_) : QString();
}

QPushButton *WarnDialog::button(const QString &label) const
{
    return body_ ? buttonIn(body_, label) : nullptr;
}
