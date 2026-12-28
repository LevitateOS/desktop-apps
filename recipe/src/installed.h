// What both looks of the Installed page say, computed once: see InstalledPage in pages.h.
#pragma once

#include "model.h"

#include <QStringList>

class QVBoxLayout;

namespace installed {

// "Update all" and what it leaves out. One run for everyone, then one for the person; a program
// whose newer recipe asks for more than the installed one is left out by name, and one whose
// changes Recipe does not know is included and named as such.
struct UpdateAll {
    QStringList forEveryone, forMe, leftOut, unknown, cannotRun;
    QStringList notes() const; // a sentence for each kind that is not simply updated
};
UpdateAll updateAllOf(const Catalog &catalog);
// How many programs there are and where, what could not be read, what upstream said: a line each.
QStringList summary(const Catalog &catalog);
// What a place means for the software in it, and how much is there. Only when there are two places.
QString groupTitle(const Catalog &catalog, Place place, const QList<const InstalledItem *> &here);
// The recipe's own words, where it is, what needs it, why it cannot be removed, how it is run.
QString about(const Catalog &catalog, const InstalledItem &item);
// What else in the root a change goes into needs it: while they are installed it stays.
QStringList blockers(const Catalog &catalog, const InstalledItem &item);
// The software a shared part of the system comes with; empty for software of its own.
QStringList comesWith(const Catalog &catalog, const InstalledItem &item);
QString baseAbout();
QString updateMark(const UpdateItem *update);
QString upstreamMark(const Catalog &catalog, const InstalledItem &item);
void addUpstream(QVBoxLayout *into, const Catalog &catalog, const QString &name, Place place);

} // namespace installed
