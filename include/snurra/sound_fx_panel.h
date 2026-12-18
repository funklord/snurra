#ifndef SNURRA_SOUND_FX_PANEL_H
#define SNURRA_SOUND_FX_PANEL_H

#include <QWidget>

#include <array>
#include <functional>

#include "snurra/sound_fx.h"

class QComboBox;
class QGridLayout;
class QLabel;
class QPushButton;
class QTimer;
class snurra_engine;
class snurra_knob;

/*
 * The sound effects' panel (sound_fx.h, project.md #sound-fx): the kit,
 * its five pads to play, the first the big one, and the settings of the
 * pad last played; the quantize, the echo, the level. A pad sounds while
 * it is held, as its trigger says. What is changed from a kit's usual is
 * kept, and only that (sounds/...); "Usual" forgets a pad's.
 */
class snurra_sound_fx_panel : public QWidget {
	Q_OBJECT
public:
	/* `engine`: asked for at the first press. `beat`: the beat of what
	 * plays, as snurra_tile::leading_beat says it. */
	snurra_sound_fx_panel(std::function<snurra_engine *()> engine, std::function<void(int64_t &, double &)> beat,
	                      QWidget *parent = nullptr);
	~snurra_sound_fx_panel() override;

	void press(int pad);
	void release(int pad);
	int kit() const { return m_kit; }
	void set_kit(int kit);
	/* The pad whose settings are shown. */
	int chosen() const { return m_chosen; }
	void choose(int pad);
	/* A pad's sound as played: the kit's usual, or as changed. */
	snurra_sound sound(int pad) const { return m_pads[size_t(pad)]; }
	QPushButton *pad_button(int pad) const { return m_buttons[size_t(pad)]; }
	/* The sounds' maker, once a press has made it; none before. */
	snurra_sound_fx *maker() const { return m_fx; }

private:
	void load_kit();
	void show_chosen();
	void keep_pad(int pad);
	void forget_pad(int pad);
	void set_param(int index, float value);
	void tell_settings();
	void light();

	std::function<snurra_engine *()> m_engine;
	std::function<void(int64_t &, double &)> m_beat;
	snurra_engine *m_engine_used = nullptr;
	snurra_sound_fx *m_fx = nullptr;
	int m_kit = 0;
	int m_chosen = 0;
	std::array<snurra_sound, SNURRA_SOUND_PADS> m_pads;
	std::array<QPushButton *, SNURRA_SOUND_PADS> m_buttons{};
	QComboBox *m_kits = nullptr;
	QComboBox *m_quantize = nullptr;
	QComboBox *m_kind = nullptr;
	QComboBox *m_trigger = nullptr;
	QComboBox *m_echo_time = nullptr;
	snurra_knob *m_level = nullptr;
	snurra_knob *m_echo_feedback = nullptr;
	snurra_knob *m_echo_mix = nullptr;
	std::array<snurra_knob *, SNURRA_SOUND_PARAMS> m_params{};
	QLabel *m_chosen_name = nullptr;
	QPushButton *m_usual = nullptr;
	QTimer *m_tick = nullptr;
	bool m_showing = false;   /* the controls set from a pad, not by a hand */
};

#endif
