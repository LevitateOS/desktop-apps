// Sizes and counts as words. Shared by the front ends.
#pragma once

#include <QString>

QString bytesText(qint64 bytes);
// "1 program" or "4 programs": the words for a count.
QString counted(qsizetype count, const QString &one, const QString &many);
// A name from the disk as it goes into a text for an agent: line breaks and
// other control characters written out, so that it stays inside its line.
QString printable(const QString &name);
// The same in quotes, for a path.
QString quoted(const QString &name);
