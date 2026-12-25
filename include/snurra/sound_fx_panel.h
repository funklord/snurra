#ifndef SNURRA_SOUND_FX_PANEL_H
#define SNURRA_SOUND_FX_PANEL_H

#include <QPointer>
#include <QWidget>

#include <array>
#include <atomic>
#include <functional>
#include <memory>

#include "snurra/sound_fx.h"

class QGridLayout;
class snurra_choice;
class QLabel;
class QPushButton;
class QToolButton;
class QTimer;
class QVBoxLayout;
class snurra_engine;
class snurra_knob;
class QMenu;

/*
 * The sound effects' panel (sound_fx.h, project.md #sound-fx): every
 * kit's pads on one page, a group each -- dub, trance and hard house,
 * jungle -- its first the big one; the settings of the pad last played;
 * the quantize, the echo, the level. A pad sounds while it is held, as its
 * trigger says. What is changed from a group's usual is kept, and only
 * that (sounds/...); "Usual" forgets a pad's.
 *
 * Beneath them the sampler (project.md #sampler): slots of one's own
 * files, a page of 16 at a time, 32 on a large screen, each loaded by a
 * drag from the library or a file chosen, played once, gated or looped,
 * synced to the beat of what plays where the file has beats -- by its
 * speed, or with its key kept -- at its own
 * level, to the master or to the headphones. A slot keeps its file, and
 * of the rest only what a hand set (sampler/slotN/...).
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
	/* The pad whose settings are shown. */
	int chosen() const { return m_chosen; }
	void choose(int pad);
	/* A pad's sound as played: the kit's usual, or as changed. */
	snurra_sound sound(int pad) const { return m_pads[size_t(pad)]; }
	QPushButton *pad_button(int pad) const { return m_buttons[size_t(pad)]; }
	/* For a finger (a phone's section): the pads, a row a group, and the
	 * quantize in a menu; a pad's settings are the desktop's. */
	void set_touch(bool touch);
	/* The sounds' maker, once a press has made it; none before. */
	snurra_sound_fx *maker() const { return m_fx; }
	/* Whether anything of the pads or the slots sounds now. */
	bool going() const;

	/* ---- the sampler ---- */
	/* The headphones' engine, for a slot played to the cue: asked at each
	 * press; none, and such a slot is not heard. */
	void set_cue_engine(std::function<snurra_engine *()> cue) { m_cue_engine = std::move(cue); }
	/* The cue's maker, once a slot has played there. */
	snurra_sound_fx *cue_maker() const { return m_cue_used ? m_cue_fx : nullptr; }
	static constexpr int SLOT_COLUMNS = 8;
	/* A file into `slot` (empty: none); decoded on another thread, its
	 * beats found there too. */
	void load_slot(int slot, const QString &path);
	QString slot_path(int slot) const { return m_slots[size_t(slot)].path; }
	/* Decoded and ready to play. */
	bool slot_ready(int slot) const { return m_slots[size_t(slot)].sample != nullptr; }
	/* A slot's sound as a press plays it. */
	snurra_sound slot_sound(int slot) const;
	void set_slot_mode(int slot, snurra_sound::trigger_t mode);
	void set_slot_cue(int slot, bool cue);
	void set_slot_sync(int slot, bool sync);
	/* Synced with its key kept rather than by its speed; off, the usual. */
	void set_slot_key_lock(int slot, bool key_lock);
	void set_slot_level(int slot, int percent);
	QPushButton *slot_button(int slot) const { return m_slot_buttons[size_t(slot)]; }
	/* 32 to a page where the screen is large, else 16. */
	void set_large(bool large);
	int slots_a_page() const { return m_touch || !m_large ? 16 : 32; }
	int page() const { return m_page; }
	void show_page(int page);
	/* The slot whose settings are shown below; -1 a pad's are. */
	int chosen_slot() const { return m_chosen_slot; }
	void choose_slot(int slot);
	/* A slot's menu: load, its mode, its output, sync, level, clear. */
	QMenu *slot_menu(int slot);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	void showEvent(QShowEvent *event) override;

private:
	void load_all();
	void show_chosen();
	void keep_pad(int pad);
	void forget_pad(int pad);
	void set_param(int index, float value);
	void tell_settings();
	void light();
	snurra_sound_fx *made(bool cue);
	void press_slot(int slot);
	void release_slot(int slot);
	void pick_slot(int slot);
	void keep_slot(int slot);
	void show_slot(int slot);
	void show_chosen_slot();
	void arrange_slots();
	void read_slot_file(int slot);

	struct slot_t {
		QString path;
		std::shared_ptr<const snurra_sample> sample;
		double beat = 0, first = 0;   /* seconds; 0 no beat */
		bool failed = false;
		int asked = 0;   /* counted: an older file's decoding comes to nothing */
		snurra_sound::trigger_t mode = snurra_sound::ONCE;
		bool cue = false;
		bool sync = true;
		bool key_lock = false;
		int level = 100;
	};
	std::array<slot_t, SNURRA_SAMPLER_SLOTS> m_slots;
	std::array<QPushButton *, SNURRA_SAMPLER_SLOTS> m_slot_buttons{};
	std::function<snurra_engine *()> m_cue_engine;
	QPointer<snurra_engine> m_cue_used;
	snurra_sound_fx *m_cue_fx = nullptr;
	std::shared_ptr<std::atomic<bool>> m_stop;
	QGridLayout *m_slot_grid = nullptr;
	QLabel *m_sampler_name = nullptr;
	QToolButton *m_page_button = nullptr;   /* the next page */
	QToolButton *m_set = nullptr;           /* a finger's: a tap sets a slot rather than plays it */
	int m_page = 0;
	bool m_large = false;
	bool m_large_told = false;   /* set from outside: the screen is not asked */
	int m_chosen_slot = -1;
	QWidget *m_pad_editing = nullptr;    /* the chosen pad's kind and knobs */
	QWidget *m_slot_editing = nullptr;   /* the chosen slot's */
	QLabel *m_slot_name = nullptr;
	snurra_choice *m_slot_mode = nullptr;
	snurra_choice *m_slot_output = nullptr;
	QPushButton *m_slot_sync = nullptr;
	QPushButton *m_slot_key_lock = nullptr;
	snurra_knob *m_slot_level = nullptr;
	QPushButton *m_slot_load = nullptr;
	QPushButton *m_slot_clear = nullptr;

	std::function<snurra_engine *()> m_engine;
	std::function<void(int64_t &, double &)> m_beat;
	snurra_engine *m_engine_used = nullptr;
	snurra_sound_fx *m_fx = nullptr;
	int m_chosen = 0;
	std::array<snurra_sound, SNURRA_SOUND_ALL> m_pads;
	std::array<QPushButton *, SNURRA_SOUND_ALL> m_buttons{};
	std::array<QLabel *, SNURRA_SOUND_KITS> m_group_names{};
	snurra_choice *m_quantize = nullptr;
	snurra_choice *m_kind = nullptr;
	snurra_choice *m_trigger = nullptr;
	snurra_choice *m_echo_time = nullptr;
	QGridLayout *m_pad_grid = nullptr;
	QWidget *m_editing = nullptr;   /* the chosen pad's row, its knobs, the echo */
	QWidget *m_top = nullptr;       /* the quantize, as a list */
	QToolButton *m_more = nullptr;  /* the quantize in a menu, for a finger */
	QVBoxLayout *m_column = nullptr;
	bool m_touch = false;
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
