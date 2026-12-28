#ifndef SNURRA_STEMS_CACHE_H
#define SNURRA_STEMS_CACHE_H

#include <QCoreApplication>
#include <QStringList>

#include <functional>

class QMenu;
class QWidget;

/*
 * The stems kept in the cache, as a person sees and clears them
 * (project.md sec 3e, *The cache's stems at a press*): their count and
 * size on a menu, and two removals, each asked first -- the stems no
 * tune answers to, and all of them. Stems beside the music are not the
 * cache's and neither touches them. Only ever at a press: nothing here
 * runs at a start or in the background, as making stems again costs
 * Demucs minutes to hours a tune, and whether they may go by themselves
 * is the holder's to say (dirigent snurra/44).
 */
class snurra_stems_cache {
	Q_DECLARE_TR_FUNCTIONS(snurra_stems_cache)
public:
	/* A submenu of `into`: "Stems in the cache: N tunes, X", and the
	 * two removals under it. `tunes` gives the tunes the person has --
	 * the library's -- when one is pressed; the music folder's are
	 * added to them. */
	static void add_menu(QMenu *into, QWidget *parent, const std::function<QStringList()> &tunes);
	/* Those no tune answers to: looked for off the GUI's thread, with a
	 * progress that can stop it, then named in a question. */
	static void remove_unanswered(QWidget *parent, const QStringList &tunes);
	/* All the cache's stems, asked first. */
	static void remove_all(QWidget *parent);
	/* Every file to play under `folder`, hidden folders left out as the
	 * library leaves them, a folder linked to twice walked once. */
	static QStringList tunes_under(const QString &folder);
};

#endif
