#ifndef SNURRA_DECK_HEAD_H
#define SNURRA_DECK_HEAD_H

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

#include <cstdint>

class QWidget;

class QLabel;
class QToolButton;
class snurra_tile;

/*
 * A deck's head, as Traktor's (project.md sec 3f, the holder's trial of
 * 2026-11-24, step 2): the deck's letter in its waveform's colour, the
 * track's title and artist, its tempo large -- the beat as it is heard, at
 * the deck's tempo -- its key as heard, how far the tempo is moved, the
 * time left, and play, cue and sync. Read from the deck's tile ten times a
 * second; its buttons are the tile's own play, cue and sync, so what they
 * do is what a tile does.
 *
 * Its parts are widgets of `parent`'s, each a slot a deck's layout places
 * (layout.h; the holder, 2026-12-08: "make a deck's own controls slots
 * for layouts"): "title" -- the letter, title and artist -- "bpm", "key"
 * -- the key heard and how far the tempo is moved -- "time", left, and
 * "transport", cue, play and sync. The head itself is no widget: what it
 * owns is where the layout put it.
 */
class snurra_deck_head : public QObject {
	Q_OBJECT
public:
	snurra_deck_head(int deck, QWidget *parent);

	/* Its parts by slot name. */
	QHash<QString, QWidget *> parts() const { return m_parts; }

	/* The tile the deck holds, or none. */
	void set_tile(snurra_tile *tile);
	/* What an empty deck's title says, where the layout has no other
	 * place for how to fill it. */
	/* What is to come on the deck, in the artist's place until then. */
	void set_coming(const QString &said);
	void set_empty_text(const QString &said);
	/* The deck its phase meter is read against: the one heard most, set
	 * by the deck view; none, or itself, shows no meter. */
	void set_leader(snurra_tile *leader);
	/* Laid out for a finger: the small words under the key -- the beat
	 * counted, what comes, the tempo's range -- ask no width of the
	 * deck's row, and are drawn where they fit what is left. */
	void set_touch(bool touch);
	/* Which deck the sync goes to, -1 none, and whether it is locked
	 * there: said on every head. */
	void set_sync_lead(int deck, bool locked);
	QString lead_text() const;
	bool lead_framed() const { return m_lead_locked && m_lead_deck == m_deck; }
	/* How far its beat is from the leader's, as the meter under its
	 * tempo shows it: a beat's fraction, -0.5 to 0.5, ahead positive;
	 * NaN where there is nothing to show (Traktor's phase meter). */
	double phase_apart() const { return m_apart; }
	/* What it shows now, as text: for tests and screen readers. */
	QString bpm_text() const;
	QString key_text() const;
	QString left_text() const;
	QString artist_text() const;
	/* The beat counter: "bar.beat" in the part playing where the parts
	 * are known, else in the grid's phrase; and what comes -- "loop 3",
	 * "drop in 4" (bars), "cue 12" -- empty where it cannot be said. */
	QString count_text() const;
	QString ahead_text() const;
	/* The tempo fader's reach shown, "+-8%" with its sign, and whether the padlock
	 * of key lock is. */
	QString range_text() const;
	bool lock_shown() const;
	/* The beat it counts, from the grid's first, and the beats to what
	 * comes, -1 nothing; whether it counts in the track's parts. */
	int64_t beat_counted() const { return m_beat; }
	int beats_ahead() const { return m_ahead_beats; }
	bool counts_parts() const { return m_by_parts; }
	/* Bars a phrase: 8, or 4 where chosen; a click on the count
	 * switches every deck's, kept as `decks/phrase`. */
	static int &phrase_bars();
	static void choose_phrase_bars(int bars);
	/* The time left warning that the end is near: its last ENDING_S
	 * seconds, while it plays. */
	bool ending() const { return m_ending; }
	/* Its key against the deck heard: 1 they mix, 0 they clash, -1
	 * nothing to say (no leader, it is the leader, a key unknown). */
	int key_match() const { return m_key_match; }
	static constexpr double ENDING_S = 30;
	/* The time shown: played, or left (the default); a click on it
	 * switches every deck's, kept as `decks/time`. */
	static bool &elapsed_shown();
	static void choose_elapsed(bool shown);

signals:
	/* Its "LEAD" clicked: the deck view locks the lead here, or lets
	 * it go. */
	void lead_clicked(int deck);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void refresh();
	void mute(QLabel *label);
	void show_ending(bool ending);
	void relay_out_if_wider();
	void show_key_match(int mixes);
	void count_beats(snurra_tile *tile);
	void reserve_words(bool held);

	int m_deck;
	QString m_empty_text;
	QHash<QString, QWidget *> m_parts;
	QPointer<snurra_tile> m_tile;
	QPointer<snurra_tile> m_leader;
	double m_apart;
	bool m_ending = false;
	bool m_ending_lit = false;
	int m_key_match = -1;
	int64_t m_beat = 0;
	bool m_by_parts = false;   /* the count is in the track's parts, not the grid's phrases */
	int m_ahead_beats = -1;
	int m_lead_deck = -2;   /* none said yet */
	bool m_lead_locked = false;
	static constexpr int WIDE = 8;
	int m_wide[WIDE] = { -1, -1, -1, -1, -1, -1, -1, -1 };   /* the numbers' widths last laid out */
	/* The play button's icon as last set, and the style it came from: set
	 * again only when either changes. */
	int m_play_shown = -1;
	const void *m_play_style = nullptr;
	void show_play(bool playing);
	QWidget *m_phase;
	QLabel *m_letter;
	QLabel *m_title;
	QLabel *m_artist = nullptr;
	QLabel *m_bpm;
	QLabel *m_key;
	QLabel *m_tempo;
	QLabel *m_left;
	QLabel *m_count;
	QLabel *m_ahead = nullptr;
	QLabel *m_range = nullptr;
	QLabel *m_lead;
	QWidget *m_lock;
	QWidget *m_under;
	QToolButton *m_play;
	QToolButton *m_cue;
	QToolButton *m_sync;
	bool m_sync_lit = false;
};

#endif
