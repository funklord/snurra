#ifndef SNURRA_INPUT_PANEL_H
#define SNURRA_INPUT_PANEL_H

#include <QDateTime>
#include <QHash>
#include <QWidget>

#include <functional>
#include <memory>

#include "snurra/eq.h"
#include "snurra/live_input.h"

class QBoxLayout;
class QGridLayout;
class QLabel;
class QProgressBar;
class QTimer;
class QToolButton;
class snurra_choice;
class snurra_knob;

/*
 * Sound coming in, on screen (live_input.h, project.md #direct-input):
 * where from, whether it is listened to, whether it is heard, whether the
 * decks keep to its beat; its level and what is heard in it; its knobs.
 * Nothing is opened until LISTEN is pressed, and that is not kept: a
 * program that opens a microphone by itself when it starts is none to
 * trust. Which input and where its knobs are, is (input/...), once chosen.
 */
class snurra_input_panel : public QWidget {
	Q_OBJECT
public:
	/* `engine`: the one it is heard in, asked for when it first is.
	 * `phones`: a listener's headphones, null for none. */
	/* Out of the headphones it is heard in, which are about to go. */
	void leave_phones();
	snurra_input_panel(std::function<std::shared_ptr<snurra_engine>()> engine, std::function<snurra_engine *()> phones, QWidget *parent = nullptr);
	~snurra_input_panel() override;

	/* LISTEN, after asking for the microphone where that is asked for. */
	void set_listening(bool on);
	bool listening() const { return bool(m_input); }
	std::shared_ptr<snurra_live_input> input() const { return m_input; }
	/* HEAR: into the mix. Not what the computer plays itself. */
	bool heard() const;
	/* The decks are to keep to it. */
	bool leads_decks() const;
	/* Its beat as it is heard in the room: a beat at `at_us`, each
	 * `seconds` long; false with none known. */
	bool beat(int64_t &at_us, double &seconds) const;
	int key() const;
	/* What the followers follow, where it has a beat (follower.h's lead,
	 * in live_input's words); `at_us` as heard in the room. */
	bool lead(snurra_live_input::lead_t &lead) const;

	/* For a finger. */
	void set_touch(bool touch);
	/* What a controller may be bound to: a name and the widget. */
	QList<QPair<QString, QWidget *>> controls() const;

signals:
	/* Listening or not any more, or to another. */
	void changed();
	/* SHOW: the tune it was found to be, a file's path. */
	void tune_asked(const QString &path);
	/* A tune named for ten seconds on end, once each time it comes, and
	 * when it was first named: for a list of what was heard. */
	void tune_heard(const QString &path, const QDateTime &since);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	struct knob_t {
		const char *key;
		snurra_knob *knob = nullptr;
		QLabel *name = nullptr;
	};
	void open();
	void close();
	void say(const QString &text);
	void begin();
	void tick();
	void tell();
	void fill_choices();
	void arrange();
	QString spec() const;
	bool plays_itself() const;
	int64_t later_us() const;
	snurra_input_channel *channel_in(snurra_engine *engine);
	void leave(snurra_engine *&engine, snurra_input_channel *&channel);
	int value(const char *key) const;

	std::function<std::shared_ptr<snurra_engine>()> m_engine_of;
	std::function<snurra_engine *()> m_phones_of;
	std::shared_ptr<snurra_live_input> m_input;
	snurra_engine *m_engine = nullptr, *m_phones = nullptr;
	snurra_input_channel *m_channel = nullptr, *m_cue = nullptr;   /* the engines' */
	snurra_choice *m_from = nullptr, *m_side = nullptr;
	QToolButton *m_listen = nullptr, *m_hear = nullptr, *m_lock = nullptr, *m_phone = nullptr;
	QProgressBar *m_meter = nullptr;
	QLabel *m_said = nullptr;
	QToolButton *m_show = nullptr;   /* there while a tune is named */
	QString m_tune;
	void name(const QString &tune);
	struct named_t {
		QDateTime since;
		bool told = false;
	};
	QHash<QString, named_t> m_named;   /* what is named now, by its path */
	void note(const std::vector<snurra_live_input::heard_t::tune_t> &tunes);
	QGridLayout *m_knob_grid = nullptr;
	std::vector<knob_t> m_knobs;
	QTimer *m_timer = nullptr;
	int m_ticks = 0, m_lost_ticks = 0;
	int64_t m_came = 0;   /* how much had come, half a second ago */
	bool m_dry = false;
	bool m_touch = false, m_wanted = false;
	int m_columns = 0;
};

#endif
