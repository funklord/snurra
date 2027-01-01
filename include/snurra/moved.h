#ifndef SNURRA_MOVED_H
#define SNURRA_MOVED_H

#include <QString>
#include <QStringList>

/*
 * A tune moved or renamed outside snurra, known again (project.md
 * #moved-tunes). Its cues, marks, playlists and all that was found of it
 * are kept by its path; sorted into another folder it was a stranger with
 * none of them. Its size and the time it was last changed go with it, and
 * the store (store.h) has both of every tune ever listed: one never seen,
 * as large and as old as one gone from where it was, is that one.
 */

/* Of `paths`, as listed, those the store has never seen looked up so, and
 * all that is kept of each put with where it is now: how many. What was
 * kept for the old place stays, for a disk that comes back. Any thread;
 * not the GUI's, for a large folder. */
int snurra_find_moved(const QStringList &paths);

/* Where the file that was `path` is now: `path` itself where it is there
 * still, or nobody knows. Costs nothing where nothing has moved. */
QString snurra_moved_to(const QString &path);
/* Where `path` was before it came here; empty where it has not moved. */
QString snurra_moved_from(const QString &path);

#endif
