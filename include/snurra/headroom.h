#ifndef SNURRA_HEADROOM_H
#define SNURRA_HEADROOM_H

#include <QObject>
#include <QList>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

class QTimer;

/*
 * Headroom kept by turning things after snurra up (project.md #headroom;
 * the holder, 2026-12-18: "if we run out of headroom we reduce main output
 * and increase the amp volume instead. Like on this machine the amp is
 * controlled by a normal local alsa mixer. But it could be hooked up in
 * various other ways, regardless we take into account the possibility of
 * having multiple stages").
 *
 * The stages are what comes after the program, in the order the sound
 * goes through them: a sound card's mixer, an amplifier's volume. When
 * what goes out comes near full scale, the first with room is turned up by
 * whole steps and snurra's own output down by exactly as much, timed so
 * the two are heard together: as loud in the room, with the headroom
 * back. Given back when the music has been quieter for a while, and all
 * of it when the keeper ends -- and, after a crash, when it next starts:
 * an amplifier left turned up is the next program's surprise.
 */
class snurra_gain_stage {
public:
	virtual ~snurra_gain_stage() = default;
	/* For a log and a panel: "ALSA NVidia Master". */
	virtual QString name() const = 0;
	/* Where it may be read: false, it is not turned. */
	virtual bool ready() = 0;
	/* The smallest change it makes, in dB. */
	virtual double step_db() const = 0;
	/* Turned by `db` (up or down, whole steps); what it was turned by in
	 * fact, as read back where it can be, else as asked; 0 for nothing. */
	virtual double turn(double db) = 0;
	/* How long a turn takes to be heard, from the call, and how long it
	 * takes to be heard whole (a knob turned by a motor). */
	virtual double latency_s() const { return 0; }
	virtual double move_s() const { return 0; }
	/* The most it may be turned up from where the person left it. */
	double ceiling_db = 6;
};

/* An ALSA mixer's playback control, `card` (a card's name, or empty for
 * the default) and `control` ("Master"). In dB where the control says
 * how; one only in per cent takes `db_per_percent`, which the person
 * states, and is refused without it. */
std::unique_ptr<snurra_gain_stage> snurra_alsa_gain_stage(const QString &card, const QString &control, double db_per_percent);
/* A command run for each turn, `{steps}` in it the steps, as
 * "technics-ir up {steps}" and "technics-ir down {steps}"; `step_db` what
 * a step is; it cannot be read back. */
std::unique_ptr<snurra_gain_stage> snurra_command_gain_stage(const QString &up, const QString &down, double step_db, double latency_s,
                                                             double move_s);

/* The playback controls of the machine's sound cards, as an ALSA stage
 * names them -- read, never set -- and whether each says its dB. */
struct snurra_alsa_control {
	QString card, control;
	bool in_db = false;
};
QList<snurra_alsa_control> snurra_alsa_controls();

class snurra_engine;
/* The engine's keeper made again from the settings, the old one giving
 * back what it turned up first; none where headroom/on is not set. */
void snurra_headroom_remake(snurra_engine *engine);

class snurra_headroom : public QObject {
	Q_OBJECT
public:
	/* What went out since asked last: its loudest sample, and the least
	 * gain the limiter let through (1, none). */
	struct measure_t {
		float peak = 0;
		float reduction = 1;
	};
	/* `measure`: asked ten times a second. `trim`: snurra's own output's
	 * gain to set. `latency_s`: how long snurra's output takes to be
	 * heard. A keeper made from settings: snurra_headroom::from_settings. */
	snurra_headroom(std::function<measure_t()> measure, std::function<void(float)> trim, std::function<double()> latency_s,
	                QObject *parent = nullptr);
	~snurra_headroom() override;

	/* The stages, in the order the sound goes through them; each named
	 * by `id` for what was left turned up (headroom/raised/ID). */
	void add_stage(const QString &id, std::unique_ptr<snurra_gain_stage> stage);
	/* Near full scale from `trigger_db` (-1 dBFS); brought back to `aim_db`
	 * (-4). Given back after `give_back_s` (20 s) below aim - 6 dB. */
	void set_levels(double trigger_db, double aim_db, double give_back_s);
	/* By hand where a test drives it: one tick, `seconds` after the last. */
	void tick(double seconds);
	/* All turned back now: the stages to where the person left them,
	 * snurra's output to full. */
	void give_all_back();
	/* What snurra's output is trimmed by now, in dB (0 or less), and what
	 * each stage is turned up by. */
	double trim_db() const { return m_trim_db; }
	double raised_db(int stage) const;
	int stages() const { return int(m_stages.size()); }

	/* As headroom/... says; none where headroom/on is not set. */
	static snurra_headroom *from_settings(std::function<measure_t()> measure, std::function<void(float)> trim,
	                                      std::function<double()> latency_s, QObject *parent);

signals:
	void changed();

private:
	struct stage_t;
	void raise(double need_db);
	void lower_one();
	void set_trim(double db);
	void keep_raised(const stage_t &stage);

	std::function<measure_t()> m_measure;
	std::function<void(float)> m_trim;
	std::function<double()> m_latency_s;
	std::vector<std::unique_ptr<stage_t>> m_stages;
	QTimer *m_timer = nullptr;
	double m_trigger_db = -1, m_aim_db = -4, m_give_back_s = 20;
	double m_trim_db = 0;
	double m_quiet_s = 0;      /* how long it has stayed well below aim */
	double m_settle_s = 0;     /* after a turn, while it is heard taking effect */
	bool m_short_said = false;
};

#endif
