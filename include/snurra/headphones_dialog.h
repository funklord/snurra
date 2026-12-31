#ifndef SNURRA_HEADPHONES_DIALOG_H
#define SNURRA_HEADPHONES_DIALOG_H

#include <QDialog>

class QLabel;
class QSlider;
class snurra_choice;
class snurra_dj;

/*
 * The headphones, chosen on screen (project.md #split-cue): none, the one
 * output's own two sides -- the mix on one, the headphones on the other, for
 * a phone or a laptop and a splitter cable -- or another sound device; how
 * loud they are, and how much of the mix they hear beside the deck. At once,
 * with no OK: it is set by ear.
 */
class snurra_headphones_dialog : public QDialog {
	Q_OBJECT
public:
	explicit snurra_headphones_dialog(snurra_dj *decks, bool touch, QWidget *parent = nullptr);

private:
	void show_chosen();

	snurra_dj *m_decks;
	snurra_choice *m_where;
	QLabel *m_said;
	QSlider *m_level, *m_mix;
};

#endif
