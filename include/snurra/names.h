#ifndef SNURRA_NAMES_H
#define SNURRA_NAMES_H

#include <QObject>
#include <QString>

class QMenu;

/*
 * How a file's name is shown where it plays and where it is listed -- a
 * window's bar and title, a tile, a deck, the library -- one way for all
 * of them (project.md sec 3b, "Names shown"). Shown only: no file is
 * renamed. Each part a choice of its own (the holder, 2026-12-14:
 * "everything about displayed name should be configurable"):
 *
 *   stamp   a leading download stamp left out, "20261002T140010Z_"
 *           (default on);
 *   spaces  underscores shown as spaces (default on);
 *   ending  the file's ending shown, ".webm" (default off: the library
 *           never showed it);
 *   id      a YouTube ID kept, "[ftQQAvj74KI]" (default on: the holder,
 *           2026-11-13, the ID above all).
 *
 * A choice is kept only where it was made; "Names as by default" forgets
 * them all, so a default changed later reaches whoever made none.
 */
struct snurra_name_rules {
	bool stamp = true;
	bool spaces = true;
	bool ending = false;
	bool id = true;
};

/* The rules chosen, read once and again after a change. */
snurra_name_rules snurra_name_rules_chosen();
/* `name` (a file name, or a path, whose directory is not shown) as the
 * rules show it; a name the rules would leave empty is shown whole. */
QString snurra_shown_name(const QString &name, const snurra_name_rules &rules);
QString snurra_shown_name(const QString &name);

/* Says when a choice changes, for whatever shows a name. */
class snurra_names : public QObject {
	Q_OBJECT
public:
	static snurra_names &changes();
signals:
	void changed();
};

/* "Names shown", a submenu of `into`: each choice, and the defaults. */
void snurra_add_names_menu(QMenu *into);

#endif
