#include "words.h"

#include <QLocale>
#include <QObject>

QString bytesText(qint64 bytes)
{
    const double mib = bytes / 1048576.0;
    if (mib >= 1024) {
        const double gib = mib / 1024;
        const bool whole = qAbs(gib - qRound(gib)) < 0.05;
        return QObject::tr("%1 GiB").arg(QLocale().toString(gib, 'f', whole ? 0 : 1));
    }
    // Something smaller than half a MiB is not "0 MiB".
    if (bytes > 0 && mib < 0.5)
        return QObject::tr("%1 KiB").arg(QLocale().toString(qMax(1, qRound(bytes / 1024.0))));
    return QObject::tr("%1 MiB").arg(QLocale().toString(qRound(mib)));
}

QString counted(qsizetype count, const QString &one, const QString &many)
{
    return (count == 1 ? one : many).arg(count);
}

QString printable(const QString &name)
{
    QString out;
    for (const QChar c : name) {
        if (c == u'\n')
            out += QLatin1String("\\n");
        else if (c == u'\r')
            out += QLatin1String("\\r");
        else if (c == u'\t')
            out += QLatin1String("\\t");
        else if (c == u'\\' || c == u'"')
            out += QLatin1Char('\\') + QString(c);
        else if (c.category() == QChar::Other_Control || c.category() == QChar::Separator_Line
                 || c.category() == QChar::Separator_Paragraph)
            out += QStringLiteral("\\u%1").arg(int(c.unicode()), 4, 16, QLatin1Char('0'));
        else
            out += c;
    }
    return out;
}

QString quoted(const QString &name)
{
    return QLatin1Char('"') + printable(name) + QLatin1Char('"');
}
