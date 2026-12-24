#ifndef SNURRA_KEY_MAP_H
#define SNURRA_KEY_MAP_H

#include <QCoreApplication>
#include <QDialog>
#include <QKeySequence>
#include <QList>
#include <QMap>
#include <QString>

/*
 * The deck view's keys (project.md sec 3f, "Keys"): an action of the
 * decks -- named as a controller's control is, `ch_1_play`, `crossfader`
 * and the few only a key has, `ch_1_tempo_up`, `crossfader_left` -- and
 * the key that moves it.
 *
 * The keys are the build's (built_in, Mixxx's layout: deck 1 on the
 * left hand, deck 2 on the right, decks 3 and 4 the same with Ctrl) until
 * the person chooses another for an action. Only a choice is written, one
 * line an action under `keys/` -- "none" chosen too, as an empty one --
 * so a key the build moves reaches whoever left that action alone, and a
 * choice stays as chosen, the build's old key included.
 */
struct snurra_key_action {
	QString control;    /* ch_1_play ...; as a controller names it */
	QKeySequence key;   /* the build's, empty for none */
	bool repeats = false;   /* held, the key does it again (a nudge, a step) */
};

class snurra_key_map {
	Q_DECLARE_TR_FUNCTIONS(snurra_key_map)

public:
	/* The build's keys for this many decks (1 to 4). */
	static QList<snurra_key_action> built_in(int decks = 4);
	explicit snurra_key_map(QList<snurra_key_action> defaults = built_in());

	/* The person's choices, from the settings (keys/). */
	void load();
	const QList<snurra_key_action> &actions() const { return m_actions; }
	/* The action's key now: chosen, or the build's. */
	QKeySequence key_of(const QString &control) const;
	/* Whether the person chose this action's key. */
	bool chosen(const QString &control) const { return m_chosen.contains(control); }
	/* The action a key pressed moves, empty for none. Shift is let go of
	 * a key that has its own shifted symbol where only that is bound
	 * ("?" is Shift+/ on a US keyboard). */
	QString control_for(const QKeyCombination &key) const;
	bool repeats(const QString &control) const;

	/* A key chosen for an action, written at once; an empty one is "none,
	 * chosen". An action that had the key loses it, as chosen too, so a
	 * key moves one thing. Returns that action, empty for none. */
	QString choose(const QString &control, const QKeySequence &key);
	/* Back to the build's key: the action's line removed. */
	void follow_build(const QString &control);
	/* Every action back to the build's: keys/ removed. */
	void restore_defaults();

	/* What the person reads for an action: "Deck 1: play or pause". */
	static QString words_for(const QString &control);

private:
	QList<snurra_key_action> m_actions;
	QMap<QString, QKeySequence> m_chosen;
};

class QTableWidget;

/*
 * Every action with its key, each changed by pressing another, put back
 * to the build's on its own or all together (Restore Defaults). A change
 * is written as it is made; nothing is written for a row not touched.
 */
class snurra_key_dialog : public QDialog {
	Q_OBJECT

public:
	snurra_key_dialog(snurra_key_map *keys, QWidget *parent = nullptr);

signals:
	void changed();

private:
	void fill();
	snurra_key_map *m_keys;
	QTableWidget *m_table;
};

#endif
