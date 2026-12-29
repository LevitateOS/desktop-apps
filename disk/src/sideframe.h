// One root while it is read: it fills as far as recab has come, and says so.
#pragma once

#include <QPainter>
#include <QString>
#include <QWidget>

class SideFrame : public QWidget {
public:
    SideFrame() { setMinimumSize(200, 150); }
    virtual void set(double done, const QString &words)
    {
        done_ = done;
        words_ = words;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), palette().color(QPalette::Base));
        QColor ink = palette().color(QPalette::WindowText);
        QColor fill = ink;
        fill.setAlphaF(0.12f);
        painter.fillRect(QRectF(0, 0, width() * qBound(0.0, done_, 1.0), height()), fill);
        ink.setAlphaF(0.66f);
        painter.setPen(ink);
        painter.drawText(rect(), Qt::AlignCenter, words_);
    }

private:
    double done_ = 0;
    QString words_;
};
