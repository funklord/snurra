#ifndef SNURRA_LAYOUT_H
#define SNURRA_LAYOUT_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QString>
#include <QWidget>

/*
 * The deck view's layout from a Qt Designer file (project.md sec 3f,
 * step 6: "the person's layout is what is saved -- which slots exist, in
 * which order and place on screen"; the holder, 2026-12-08: "maybe the qt
 * designer could be used to create custom layouts?"). A layout is a .ui
 * file as Designer writes it: box, grid and form layouts with their
 * stretches, splitters, spacers, plain containers (QWidget, QFrame,
 * QGroupBox), and the slots themselves as empty QWidgets named after the
 * slot -- "waves", "decks", "browser" and the rest (snurra_dj's
 * layout_slots). snurra reads that subset itself rather than linking Qt's
 * UiTools (546 KB more, in every program that links the library): only
 * where things go is read, never a widget of Designer's own choosing.
 *
 * Built into `host`, whose own layout it replaces; the slots are moved
 * into their places, those the file does not name hidden, never deleted.
 * A name that is no slot and holds nothing is an empty space. False, with
 * nothing changed and the reason in `error`, for a file that is not a
 * layout or names a slot twice.
 *
 * `inside` names a widget of the file -- a slot of it, as a rule -- whose
 * own layout is the one laid out, in place of the top widget's: a deck's
 * own parts are laid out inside the view's "decks" slot, as Designer
 * shows one deck there. Where that widget has no layout, the file has
 * nothing to lay out and says so.
 */
class snurra_layout {
public:
	bool apply(QWidget *host, const QByteArray &ui, const QHash<QString, QWidget *> &named, QString *error,
	           const QString &inside = QString());
	/* The slots `ui` places, by name, without building anything: what a
	 * check of a file says before it is used. */
	static QStringList placed(const QByteArray &ui, const QHash<QString, QWidget *> &named, QString *error,
	                          const QString &inside = QString());

private:
	QList<QPointer<QWidget>> m_made;   /* containers made by the last apply, gone at the next */
	QList<QPointer<QWidget>> m_left_out;   /* slots it hid, shown again where the next places them */
};

#endif
