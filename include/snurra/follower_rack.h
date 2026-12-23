#ifndef SNURRA_FOLLOWER_RACK_H
#define SNURRA_FOLLOWER_RACK_H

#include <QPointer>
#include <QWidget>

#include <functional>
#include <memory>
#include <vector>

#include "snurra/live_input.h"

class QBoxLayout;
class QFrame;
class QLabel;
class QScrollArea;
class QTimer;
class QToolButton;
class snurra_engine;
class snurra_follower;
class snurra_follower_panel;
class snurra_tile;

/*
 * The followers as a rack of devices (project.md sec 3g, the holder
 * 2026-12-16: "an increasable array of devices in a row or stack, and
 * allow for multiple of the same"): any number of basses, drums, chords,
 * guitars and organs up to MOST, each with its panel and a line of its
 * own. In a row where the rack is wider than tall, each device as narrow
 * as its knobs allow at that height; else a stack, each as tall as its
 * knobs need at that width.
 *
 * All of them play side by side, each added to the decks' sum before the
 * master's effects, EQ and limiter: a follower makes sound and takes none
 * in, so there is no order for sound to pass through them in, and moving
 * one changes only where it stands.
 *
 * A device is named by its word -- "bass", and "bass2", "bass3" for more
 * of them, the lowest number free -- which its settings (WORD/NAME) and a
 * controller's names (WORD_NAME) go by. Which there are is kept as
 * followers/devices once the person has changed it; until then, one of
 * each. One taken out leaves its knobs' settings, and has them again when
 * it is added again.
 *
 * The followers themselves are made at the first turning on, and taken
 * out of the engine with their device or the rack.
 */
class snurra_follower_rack : public QWidget {
	Q_OBJECT
public:
	static constexpr int MOST = 16;
	/* `engine`: asked for when a follower is first made. `tiles`: what it
	 * may follow, asked twenty times a second once there is one. */
	snurra_follower_rack(std::function<snurra_engine *()> engine, std::function<QList<snurra_tile *>()> tiles, QWidget *parent = nullptr);
	~snurra_follower_rack() override;

	/* What they follow where no tile leads: sound coming in (live_input.h);
	 * false, nothing. */
	std::function<bool(snurra_live_input::lead_t &)> other_lead;

	/* The kinds there are: bass, drum, chord, guitar, organ. */
	static QStringList kinds();
	/* The devices' words, in their order. */
	QStringList devices() const;
	/* One more of `kind` at the end; its word, or empty for a kind there
	 * is none of, or a full rack. */
	QString add(const QString &kind);
	bool remove(const QString &word);
	/* `by` places along, stopping at either end. */
	bool move(const QString &word, int by);

	snurra_follower_panel *panel(const QString &word) const;
	/* A device in a word, for a narrow strip: "bass", "pad 2". */
	QString short_name(const QString &word) const;
	/* The device's follower, made if it is not yet; null for no such
	 * device, or an engine with no room. */
	snurra_follower *follower(const QString &word);
	/* The same where it is made already, else null: for a view, which is
	 * no reason to make one. */
	snurra_follower *made(const QString &word) const;
	/* Its device scrolled into sight. */
	void show_device(const QString &word);
	/* Every device at once on the bars to come (follower_overview.h),
	 * over them where there is the height. */
	class snurra_follower_overview *overview() const { return m_overview; }
	/* Those that are on, made again with the same knobs and the same
	 * draws, for a render to play (snurra_desk::followers). */
	std::vector<std::shared_ptr<snurra_follower>> for_render() const;
	template <typename T>
	T *follower_as(const char *word) {
		return dynamic_cast<T *>(follower(QString::fromLatin1(word)));
	}

	/*
	 * A fill by all of them that are on, at the next half bar or beat and
	 * into the next bar together (fill.h), the gestures in turn, so no two
	 * in a row are the same; false with none of them following anything.
	 * Or by itself, every 4, 8 or 16 bars; 0, by hand only. Kept as
	 * followers/fill_every where chosen.
	 */
	bool fill();
	/* Whether a fill pressed starts at the next sixteenth rather than on
	 * the next beat; kept. */
	void set_fill_at_once(bool now);
	bool fill_at_once() const { return m_fill_at_once; }
	void set_fill_every(int bars);
	int fill_every() const { return m_fill_every; }
	QToolButton *fill_button() const { return m_fill; }
	/* Whether they play by what part of the track they are in (arrange.h);
	 * they do until PARTS is let up, kept as followers/by_parts then. */
	void set_by_parts(bool by);
	bool by_parts() const { return m_by_parts; }
	QToolButton *parts_button() const { return m_parts; }

	/* Every device's controls (follower_panel.h), and a controller's
	 * message for one; false for a name of none of them. */
	QList<QPair<QString, QWidget *>> controls() const;
	bool take(const QString &control, double at, int step, bool relative, bool off);

	/* Its buttons and scroll bars for a finger. */
	void set_touch(bool touch);

	/* Why those that are on are silent -- nothing plays, nothing is heard,
	 * or what is has no beats known -- or empty: shown over the rack's
	 * foot while it is so, since silent and on looked broken. */
	QString waiting() const;

	QSize minimumSizeHint() const override;
	QSize sizeHint() const override;

signals:
	/* One added, taken out or moved. */
	void devices_changed();

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	struct device_t {
		QString word;
		int kind = 0, number = 1;
		QFrame *frame = nullptr;
		snurra_follower_panel *panel = nullptr;
		QToolButton *fold = nullptr, *before = nullptr, *after = nullptr, *out = nullptr;
		snurra_follower *follower = nullptr;   /* the engine's */
		/* What its follower's connections hang on: gone with the device
		 * at once, where the frame waits for the event loop. */
		std::unique_ptr<QObject> held;
	};
	device_t *device(const QString &word) const;
	device_t *make(int kind, int number);
	void let_go(device_t &device);
	void keep() const;
	void arrange();
	void size_head(device_t &one);
	bool m_touch = false;
	void tell();
	void say_waiting();
	void place_waiting();
	QLabel *m_waiting = nullptr;
	class snurra_follower_overview *m_overview = nullptr;
	bool m_live = false;   /* what comes in leads them now */
	QPointer<snurra_tile> m_led;   /* the deck they follow now, held over one heard alike */
	int m_waited = 0;   /* tells in a row it has been so */

	std::function<snurra_engine *()> m_engine_of;
	std::function<QList<snurra_tile *>()> m_tiles;
	snurra_engine *m_engine = nullptr;
	std::vector<std::unique_ptr<device_t>> m_devices;
	QBoxLayout *m_outer = nullptr, *m_line = nullptr;
	QScrollArea *m_scroll = nullptr;
	QToolButton *m_add = nullptr;
	QWidget *m_tools = nullptr;      /* the fill's button and choice, and "+" */
	QBoxLayout *m_tools_line = nullptr;
	QToolButton *m_fill = nullptr;
	class QComboBox *m_every = nullptr;
	bool m_fill_at_once = false;
	int m_fill_every = 0;
	bool m_by_parts = true;
	QToolButton *m_parts = nullptr;
	int m_fills = 0;                 /* asked so far: the next one's gesture */
	QTimer *m_timer = nullptr;
};

#endif
