#ifndef SNURRA_DRUM_PANEL_H
#define SNURRA_DRUM_PANEL_H

#include <array>
#include <functional>

#include "snurra/drum_follower.h"
#include "snurra/follower_panel.h"

class QDialog;
class QTimer;
class QToolButton;
class snurra_drum_steps;

/*
 * The drum follower's panel (project.md sec 3g; follower_panel.h): its
 * knobs, the pattern's -- follow, busy, broken, swing, space, ghost,
 * fill, memory, phrase -- and the sound's -- tone, clap, kick, snare,
 * hat, level -- kept as drum/NAME and learned as drum_NAME.
 *
 * And "steps", a bar written by hand (drum_steps.h, project.md
 * #drum-steps) in a window of its own: taken from what plays or begun
 * empty, played as written while "as written" is on. The bar is the
 * person's, kept once a hand has written it (drum/steps), and played as
 * written only while that is on (drum/written; off keeps nothing).
 * Three pads under it strike the kit, and while "record" is on each
 * strike is written on the sixteenth nearest to where it was heard.
 */
class snurra_drum_panel : public snurra_follower_panel {
	Q_OBJECT
public:
	explicit snurra_drum_panel(std::function<snurra_drum_follower *()> follower, QWidget *parent = nullptr, int number = 1);
	/* The parameters as the knobs stand. */
	snurra_drum_params params() const;
	/* The steps' window and its controls, for a test and a view. */
	QDialog *steps_window() const { return m_steps_window; }
	snurra_drum_steps *steps_editor() const { return m_editor; }
	QToolButton *steps_button() const { return m_steps_button; }
	QToolButton *written_button() const { return m_written; }
	QToolButton *record_button() const { return m_record; }
	QToolButton *pad(int part) const { return m_pads[size_t(part)]; }
	/* `part` struck: sounded, and written while recording. Nothing while
	 * the drums are off. */
	void strike(int part);
	/* The bar the follower plays now taken into the steps. */
	void take_playing();

protected:
	void apply(snurra_follower *follower) override;

private:
	void keep_steps();
	std::function<snurra_drum_follower *()> m_drums;
	snurra_drum_bar m_steps{};
	QToolButton *m_steps_button = nullptr;
	QDialog *m_steps_window = nullptr;
	snurra_drum_steps *m_editor = nullptr;
	QToolButton *m_written = nullptr;
	QToolButton *m_record = nullptr;
	std::array<QToolButton *, SNURRA_DRUM_PARTS> m_pads{};
	QTimer *m_playing = nullptr;
	void show_playable();
};

/* The drum pads' sounds of one's own (drum_sounds.h) given to `drums`,
 * kick, snare and hat, now and whenever they change, while `context`
 * lives. */
void snurra_drum_take_pad_sounds(snurra_drum_follower *drums, QObject *context);

#endif
