#include "snurra/embed.h"
#include "snurra/traktor_s4.h"
#include "snurra/motion.h"
#if SNURRA_GL
#include "snurra/video_gl.h"
#endif
#include "snurra/in_window.h"
#include "snurra/key_map.h"
#include "snurra/eq_knobs.h"
#ifdef CONFIG_SNURRA_EQ_LINE
#include "snurra/eq_line.h"
#endif
#include "snurra/scan.h"
#include "snurra/scan_steps.h"
#include "snurra/scanner.h"
#include "snurra/scan_badges.h"
#include <QJsonArray>
#include <QJsonObject>
#include "qtkit/qtkit_flow_layout.h"
#include "qtkit/qtkit_picked.h"
#include "qtkit/qtkit_plain.h"

#include <QAbstractButton>
#include <QApplication>
#include <QShortcut>
#include "snurra/node.h"
#include <QAbstractSpinBox>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QAction>
#include <QDial>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QMessageBox>
#include <QProgressDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QSpinBox>
#include "snurra/file_dialog.h"
#include <QElapsedTimer>
#include <QTimer>
#include <QThreadPool>
#include <QUuid>
#include <QHash>
#include <QComboBox>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QToolTip>
#include <QCursor>
#include <QMouseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QList>
#include <QLoggingCategory>
#include <QMenu>

#include <map>
#include <QPainter>
#include <QMimeData>
#include <QPointer>
#include <QSet>
#include <QScreen>
#include <QSettings>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

#include <atomic>
#include <cmath>
#include <random>

#ifdef CONFIG_SNURRA_FOLLOWERS
#include "snurra/follower_drawer.h"
#include "snurra/follower_panel.h"
#include "snurra/follower_rack.h"
#endif
#include "snurra/beats.h"
#include "snurra/clock.h"
#include "snurra/record_button.h"
#ifdef CONFIG_SNURRA_BROADCAST
#include "snurra/broadcast.h"
#include "snurra/broadcast_button.h"
#endif
#include "snurra/recording.h"
#include "snurra/render.h"
#include "snurra/set_file.h"
#include "snurra/ride.h"
#ifdef CONFIG_SNURRA_STEMS
#include "snurra/separate.h"
#include "snurra/stems_cache.h"
#endif
#include "snurra/layout.h"
#include "snurra/deck.h"
#include "snurra/engine.h"
#include "snurra/own_sound.h"
#include "snurra/headphones_dialog.h"
#include "snurra/output.h"
#include "snurra/library.h"
#include "snurra/midi.h"
#include "snurra/palette.h"
#include "snurra/subtitles.h"
#include "snurra/tile.h"
#include "snurra/deck_waves.h"
#include "snurra/fx_panel.h"
#include "snurra/sound_fx_panel.h"
#include "snurra/input_panel.h"
#include "snurra/touch_pad.h"
#include "snurra/drum_sounds.h"
#include "snurra/wave_style.h"
#include "snurra/deck_head.h"
#include "snurra/mixer.h"
#include "snurra/rating.h"
#include "snurra/sound_ends.h"
#include "snurra/balance.h"
#include "snurra/tone.h"
#include "snurra/tap.h"
#include "snurra/controls.h"
#include "snurra/peaks.h"
#include "snurra/wire.h"
#include "snurra/timeline.h"
#ifdef CONFIG_SNURRA_LYRICS
#include "snurra/lyrics.h"
#ifdef CONFIG_SNURRA_LRCLIB
#include "snurra/lrclib.h"
#endif
#include "snurra/lyric_strip.h"
#include "snurra/lyrics_maker.h"
#include "snurra/screen.h"
#endif

Q_LOGGING_CATEGORY(decks_log, "snurra.decks", QtInfoMsg)
Q_LOGGING_CATEGORY(continuous_log, "snurra.decks.continuous", QtInfoMsg)
Q_LOGGING_CATEGORY(rated_log, "snurra.decks.rated", QtInfoMsg)

namespace {

/* Every event, to a hook: the deck view's keys, wherever in it they are
 * pressed (key_map.h). */
class key_hook : public QObject {
public:
	explicit key_hook(std::function<bool(QObject *, QEvent *)> hook, QObject *parent) : QObject(parent), m_hook(std::move(hook)) {}
	bool eventFilter(QObject *watched, QEvent *event) override { return m_hook(watched, event); }

private:
	std::function<bool(QObject *, QEvent *)> m_hook;
};

/* A widget the arrows move something in, once the keyboard is in it: a
 * list its line, a tree its folders, a knob or a slider itself. */
bool moves_by_arrows(QWidget *widget, const QKeyEvent &key) {
	if (key.modifiers() & ~Qt::KeypadModifier) return false;
	if (qobject_cast<QAbstractSlider *>(widget) || qobject_cast<QComboBox *>(widget) || qobject_cast<QTabBar *>(widget) || qobject_cast<QMenu *>(widget)
	    || widget->inherits("snurra_drum_steps"))
		return true;
	QAbstractItemView *view = qobject_cast<QAbstractItemView *>(widget);
	if (!view) view = qobject_cast<QAbstractItemView *>(widget->parentWidget());
	if (!view) return false;
	const bool across = key.key() == Qt::Key_Left || key.key() == Qt::Key_Right;
	return !across || (qobject_cast<QTreeView *>(view) && view->model() && view->model()->hasChildren(view->currentIndex().siblingAtColumn(0)) && view->currentIndex().isValid());
}

/* A widget that a key is typed into, whose keys are its own. */
bool typed_into(QWidget *widget) {
	if (QComboBox *box = qobject_cast<QComboBox *>(widget)) return box->isEditable();
	return qobject_cast<QLineEdit *>(widget) || qobject_cast<QTextEdit *>(widget) || qobject_cast<QPlainTextEdit *>(widget)
	       || qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QKeySequenceEdit *>(widget);
}

/*
 * The room in a listener's headphones (a DJ mixer's cue mix and master
 * cue): what the room's engine sent out, read where the room hears it at
 * the moment the headphones do, added at its share -- and what the
 * listener's plug gave before it, turned down to the plug's share. Run
 * after the listener's decks, as every generator is; what comes after
 * it (the input's own cue) stays at its level. On the callback: it reads
 * the room's ring and nothing else.
 */
class room_in_phones : public snurra_generator {
public:
	/* `in_step`: rendered in the room's own callback (snurra_engine::split),
	 * so what the room has just made is what it hears now. */
	room_in_phones(std::shared_ptr<snurra_engine> room, bool in_step) : m_room(std::move(room)), m_own(&m_room->own_sound()), m_in_step(in_step) {
		m_own->set_on(true);
	}
	~room_in_phones() override { m_own->set_on(false); }
	std::atomic<float> plug_share{ 1 }, room_share{ 0 };
	void render_add(float *out, int frames, int rate, int64_t present_us) override {
		const float plug = plug_share.load(std::memory_order_relaxed), room = room_share.load(std::memory_order_relaxed);
		if (plug != 1)
			for (int i = 0; i < 2 * frames; ++i) out[i] *= plug;
		double frame = 0;
		const int from_rate = m_own->rate();
		if (room <= 0 || rate <= 0 || from_rate <= 0 || !m_own->frame_at(present_us, frame)) {
			m_next = -1;
			return;
		}
		/* At the room's rate, nearest frame, read on from where the last
		 * block left off -- the clocks' word on where the room is jitters,
		 * and followed a block at a time it is heard as clicks; drawn
		 * toward it a little at a time it is heard as a pitch -- and
		 * caught up at once only where that is 100 ms away. Kept 50 ms
		 * short of what the room has made, which comes in blocks of its
		 * own size and late on a loaded machine -- a room that renders
		 * ahead of what it plays, as an output does, is read where it is
		 * heard; what it has not made yet is silence, never a stretch
		 * read twice. */
		const double step = double(from_rate) / rate;
		const int64_t newest = m_own->newest();
		const double target = std::min(frame, double(newest) - frames * step - (m_in_step ? 0 : from_rate * 0.05));
		double first = m_next >= 0 && std::abs(m_next - target) < from_rate * 0.1 ? m_next : target;
		const double oldest = double(newest - snurra_own_sound::FRAMES) + 1;
		if (first < oldest) first = oldest;
		if (first < 0) first = 0;
		for (int i = 0; i < frames; ++i) {
			const int64_t at = int64_t(first + i * step);
			if (at >= newest) break;
			out[2 * i] += room * m_own->sample(at, 0);
			out[2 * i + 1] += room * m_own->sample(at, 1);
		}
		m_next = first + frames * step;
	}

private:
	std::shared_ptr<snurra_engine> m_room;
	snurra_own_sound *m_own;
	bool m_in_step;
	double m_next = -1;   /* the room's frame the next block begins on; -1 none yet */
};

/* A controller's name for an effect panel's control, by what it says it
 * is; empty for one that is not learned. */
QString effect_control(const QString &said) {
	static const QHash<QString, QString> NAMES{
		{ QStringLiteral("Effect on"), QStringLiteral("fx_on") },         { QStringLiteral("Effect amount"), QStringLiteral("fx_amount") },
		{ QStringLiteral("Effect knob"), QStringLiteral("fx_knob") },     { QStringLiteral("Reverse"), QStringLiteral("fx_reverse") },
		{ QStringLiteral("Gate"), QStringLiteral("fx_gate") },            { QStringLiteral("Brake"), QStringLiteral("fx_brake") },
		{ QStringLiteral("Backspin"), QStringLiteral("fx_backspin") },    { QStringLiteral("Echo out"), QStringLiteral("fx_echo_out") },
		{ QStringLiteral("Kick"), QStringLiteral("fx_kick") },            { QStringLiteral("Snare"), QStringLiteral("fx_snare") },
		{ QStringLiteral("Clap"), QStringLiteral("fx_clap") },            { QStringLiteral("Hat"), QStringLiteral("fx_hat") },
		{ QStringLiteral("Effects on the lows"), QStringLiteral("fx_low") },   { QStringLiteral("Effects on the mids"), QStringLiteral("fx_mid") },
		{ QStringLiteral("Effects on the highs"), QStringLiteral("fx_high") }, { QStringLiteral("Drum loop"), QStringLiteral("drum_loop") },
		{ QStringLiteral("Drum mute"), QStringLiteral("drum_mute") },          { QStringLiteral("Drum level"), QStringLiteral("drum_level") },
		{ QStringLiteral("Drum pitch"), QStringLiteral("drum_pitch") },        { QStringLiteral("Effect last knob"), QStringLiteral("fx_extra") },
		{ QStringLiteral("Effect"), QStringLiteral("fx_select") },
	};
	if (said.startsWith(QLatin1String("Roll "))) return QStringLiteral("roll_") + said.mid(5).replace(QLatin1Char('/'), QLatin1Char('_'));
	return NAMES.value(said);
}

}

/* ---- the DJ player (embed.h 3) --------------------------------------- */

namespace {

/* A deck's place: what it plays, or a word saying how to give it some;
 * a tune dropped on it loads there. */
class dj_deck : public QFrame {
public:
	dj_deck(const QString &name, QWidget *parent) : QFrame(parent) {
		setFrameShape(QFrame::StyledPanel);
		setAcceptDrops(true);
		/* The deck's tempo, a long fader at its edge, as Traktor's and a
		 * turntable's (sec 3f, step 2b): slower at the top, faster toward
		 * the hand, as Technics' and CDJs' run; +-16 %, the middle 0 and
		 * caught within half a per cent, a double-click back to it. Beside
		 * the mixer it is the deck's tempo, the panel's not shown. */
		tempo = new snurra_fader(Qt::Vertical, this);
		tempo->setObjectName(QStringLiteral("snurra-deck-tempo"));
		tempo->setAccessibleName(QObject::tr("Deck %1 tempo").arg(name));
		tempo->setToolTip(QObject::tr("Tempo: up slower, down faster; a double-click puts it back"));
		tempo->setRange(-160, 160);
		tempo->set_home(0);
		/* Said as the tile's tempo is, the change in per cent with its
		 * sign: a step down the fader is a tenth of a per cent faster. */
		snurra_say_value(tempo, [](int step) {
			return step == 0 ? QObject::tr("0 %, as recorded") : QObject::tr("%1%2 %").arg(step < 0 ? QStringLiteral("+") : QStringLiteral("-")).arg(std::abs(step) / 10.0, 0, 'f', 1);
		});
		tempo->setEnabled(false);
		/* No width owed where there is no room: it hides with the mixer
		 * (a phone upright), so it asks nothing of the narrowest view. */
		tempo->setMinimumWidth(1);
		QObject::connect(tempo, &QSlider::valueChanged, this, [this](int step) {
			if (!tile) return;
			if (tempo->isSliderDown() && std::abs(step) <= 5) step = 0;
			tile->set_tempo(1.0f - float(step) / 1000);
		});
		QTimer *follow = new QTimer(this);
		follow->setInterval(100);
		QObject::connect(follow, &QTimer::timeout, this, [this] {
			tempo->setEnabled(tile != nullptr);
			/* Here, as the next tune comes onto the same tile too. */
			scanned->set_path(tile && tile->state().player.empty() ? tile->state().sound_source() : QString());
			if (!tile || tempo->isSliderDown()) return;
			const int step = int(std::lround((1.0f - tile->tempo()) * 1000));
			if (step == tempo->value()) return;
			tempo->blockSignals(true);
			tempo->setValue(step);
			tempo->blockSignals(false);
		});
		follow->start();
		/* A tempo moves by a hand, a controller or a sync: only while
		 * something does (motion.h). */
		snurra_motion::shared().follow(follow);
		/* Its head, as Traktor's (sec 3f step 2): what plays, its tempo,
		 * key and time left, play, cue and sync. */
		head = new snurra_deck_head(name.isEmpty() ? 0 : name.at(0).toLatin1() - 'A', this);
		/* What is rarely pressed, on one row rather than a line each (the
		 * audit, 2026-12-08: at 768 px the deck's own controls were pushed
		 * off its bottom), wherever the deck's layout puts the row: the
		 * way out and back on the left, the plug and the crossfader side
		 * on the right. */
		QWidget *tools_part = new QWidget(this);
		tools_part->setObjectName(QStringLiteral("snurra-deck-tools"));
		/* As high as its buttons' flow asks at its width: held to its
		 * one line's height (Maximum), the second line was laid under
		 * the row's foot, "tone" and the crossfader side cut off in
		 * compact at 1024 x 600 (2026-12-24). For a finger held to its
		 * line again (touch_deck). */
		tools_part->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
		QHBoxLayout *tools = new QHBoxLayout(tools_part);
		tools->setContentsMargins(0, 0, 0, 0);
		/* Its side of the crossfader: left, right or thru. This row's
		 * buttons framed, as the bar's: flat, "Into a window" and "A: left
		 * (default)" read as the deck's state, not as things to press
		 * (seen 2026-12-13). */
		side = new QToolButton(this);
		side->setAccessibleName(QObject::tr("Crossfader side"));
		side->setToolTip(QObject::tr("Which side of the crossfader this deck is on, or thru, out of its reach"));
		/* The plug's socket here: a listener's headphones hear this deck. */
		listen = new QToolButton(this);
		listen->setText(QObject::tr("listen"));
		listen->setAccessibleName(QObject::tr("Listen here"));
		listen->setToolTip(QObject::tr("Your headphones hear this deck, before its fader and the crossfader"));
		listen->setCheckable(true);
		listen->hide();
		/* Continuous play (the holder, 2026-12-16): the tune after. */
		onward = new QToolButton(this);
		onward->setObjectName(QStringLiteral("snurra-deck-continuous"));
		onward->setText(QObject::tr("continuous"));
		onward->setAccessibleName(QObject::tr("Continuous play"));
		onward->setToolTip(QObject::tr("When this tune ends the next one follows on the same deck with no pause: the next track of the mix, or the next tune in the music below; silence at either end is left out"));
		onward->setCheckable(true);
		/* Tone matching, a switch a deck (the holder, 2026-12-19), kept. */
		evened = new QToolButton(this);
		evened->setObjectName(QStringLiteral("snurra-deck-tone"));
		evened->setText(QObject::tr("tone"));
		evened->setAccessibleName(QObject::tr("Tone matching"));
		evened->setToolTip(QObject::tr("This deck's bass, middle and treble brought to the balance of the tune playing on the other, set while this one is not heard"));
		evened->setCheckable(true);
		/* On either's menu what a phone has no room to show beside it
		 * (show_tools): tone matching on both, continuous play on "listen". */
		for (QToolButton *held : { onward, listen }) {
			held->setContextMenuPolicy(Qt::CustomContextMenu);
			snurra_menu_on_hold(held);
			QObject::connect(held, &QWidget::customContextMenuRequested, this, [this, held](const QPoint &at) {
				QMenu menu(this);
				auto choice = [&menu](const QString &said, QToolButton *button) {
					QAction *one = menu.addAction(said);
					one->setCheckable(true);
					one->setChecked(button->isChecked());
					QObject::connect(one, &QAction::triggered, button, &QAbstractButton::setChecked);
				};
				if (held == listen) choice(QObject::tr("Continuous play"), onward);
				choice(QObject::tr("Tone matching"), evened);
				snurra_exec_menu(&menu, this, held->mapToGlobal(at));
			});
		}
		/* A deck in a player unfolded: gather it back into one deck. */
		fold = new QToolButton(this);
		fold->setText(QObject::tr("Fold back into one deck"));
		fold->setAccessibleName(fold->text());
		fold->hide();
		/* A deck holding a whole player: spread it over the decks. */
		unfold = new QToolButton(this);
		unfold->setText(QObject::tr("Unfold across the decks"));
		unfold->setAccessibleName(unfold->text());
		unfold->hide();
		/* The way back (sec 3f): what the deck holds into a window of its
		 * own -- an unfolded player gathered first. */
		out = new QToolButton(this);
		out->setObjectName(QStringLiteral("snurra-deck-out"));
		out->setText(QObject::tr("Into a window"));
		out->setAccessibleName(out->text());
		out->setToolTip(QObject::tr("What this deck plays, into a player window of its own -- a player spread over the decks gathered first"));
		out->hide();
		tools->addWidget(out);
		tools->addWidget(fold);
		tools->addWidget(unfold);
		/* What was scanned of its tune, in the room between: as many as
		 * fit, asking none. */
		scanned = new snurra_badge_strip(tools_part);
		scanned->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		/* On the right, and one under another where they do not fit
		 * beside: on the Fold3's cover screen with large text the row
		 * asked 160 px of a deck's 158 (2026-12-18). */
		QWidget *right = new QWidget(tools_part);
		right->setObjectName(QStringLiteral("snurra-deck-tools-right"));
		qtkit_flow_layout *flow = new qtkit_flow_layout(right, 0);
		flow->addWidget(onward);
		flow->addWidget(evened);
		flow->addWidget(listen);
		flow->addWidget(side);
		/* No gap between, where there is no room for a badge: the 6 px of
		 * one had pushed the crossfader's side onto a second row, out of
		 * sight, in a deck 143 px wide. */
		QHBoxLayout *rest = new QHBoxLayout;
		rest->setSpacing(0);
		rest->addWidget(scanned, 1);
		rest->addWidget(right);
		tools->addLayout(rest, 1);
		/* Where its tile goes, and what is said while it has none. */
		QWidget *tile_part = new QWidget(this);
		tile_part->setObjectName(QStringLiteral("snurra-deck-tile"));
		column = new QVBoxLayout(tile_part);
		column->setContentsMargins(0, 0, 0, 0);
		empty = new QLabel(QObject::tr("Deck %1 -- double-click a tune below, or drop one here").arg(name), tile_part);
		empty->setAlignment(Qt::AlignCenter);
		empty->setWordWrap(true);
		snurra_mute(empty);
		column->addWidget(empty);
		/* What height is left, under the deck's tile (`place`). */
		column->addStretch(0);
		/* Its tile's rows -- the hot cue pads, the EQ, ... -- where the
		 * layout puts them apart from the tile: lent while it holds one
		 * (seat_rows). Made after the tile's part, so a tile going with
		 * the deck takes what it lent before these go. */
		parts = head->parts();
		for (const QString &name : snurra_tile::row_names()) {
			QWidget *row_part = new QWidget(this);
			row_part->setObjectName(QStringLiteral("snurra-deck-") + name);
			row_part->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
			QVBoxLayout *in = new QVBoxLayout(row_part);
			in->setContentsMargins(0, 0, 0, 0);
			rows.insert(name, in);
			parts.insert(name, row_part);
		}
		/* Each a slot of the deck's own layout (lay_out). */
		parts.insert(QStringLiteral("tempo"), tempo);
		parts.insert(QStringLiteral("tools"), tools_part);
		/* The tune chosen in the browser onto this deck: where there is
		 * no room to drop one, a phone's. */
		load = new QToolButton(this);
		load->setObjectName(QStringLiteral("snurra-deck-load"));
		load->setText(QObject::tr("load"));
		load->setAccessibleName(QObject::tr("Load on deck %1").arg(name));
		load->setToolTip(QObject::tr("The tune chosen in the music onto deck %1").arg(name));
		parts.insert(QStringLiteral("load"), load);
		/* Four decks on a phone, two at a time: the deck behind this one
		 * on its side brought forward, as a four-deck controller's deck
		 * button (snurra_dj's place_decks). Hidden but there. */
		layer = new QToolButton(this);
		layer->setObjectName(QStringLiteral("snurra-deck-layer"));
		layer->setHidden(true);
		parts.insert(QStringLiteral("layer"), layer);
		/* Its effects (fx_panel.h), a part of its own for the layouts. */
		effects = new snurra_fx_panel(this);
		effects->keep_as(QStringLiteral("effects/deck_") + name.toLower());
		parts.insert(QStringLiteral("fx"), effects);
		/* Their drums apart, where a layout has a place for them. */
		QWidget *drums_part = new QWidget(this);
		drums_part->setObjectName(QStringLiteral("snurra-deck-drums"));
		drums_part->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
		drums = new QVBoxLayout(drums_part);
		drums->setContentsMargins(0, 0, 0, 0);
		parts.insert(QStringLiteral("drums"), drums_part);
		parts.insert(QStringLiteral("tile"), tile_part);
	}
	~dj_deck() override { drop_next(); }
	/* What was to follow on this deck, let go: nothing waits, and what is
	 * still being looked for is not wanted. */
	void drop_next() {
		++next_asked;
		next_looking = false;
		if (next_stop) next_stop->store(true);
		next_stop.reset();
		if (!cutting.isEmpty()) {
			cutting.clear();
			if (tile) {
				tile->set_end_us(cut_end_was);
				head->set_tile(tile);
			}
		}
		if (tile) {
			tile->deck()->set_sound_end(0);
			tile->deck()->set_beyond({});
		}
		if (!next) return;
		next->deck()->stop_reading();
		delete next.data();
	}
	/*
	 * The deck's parts as the layout file arranges one deck: the layout
	 * inside its "decks" slot (layout.h), where it has one, else snurra's
	 * own deck. Parts it leaves out are hidden; false, the deck as it was,
	 * where `ui` has no deck in it.
	 */
	bool lay_out(const QByteArray &ui, QString *error) {
		const QStringList placed = snurra_layout::placed(ui, parts, error, QStringLiteral("decks"));
		if (placed.isEmpty() || !arranged.apply(this, ui, parts, error, QStringLiteral("decks"))) return false;
		placed_parts = placed;
		tempo->setVisible(tempo_wanted && placed.contains(QStringLiteral("tempo")));
		/* With no place for the tile itself, nor for the words an empty
		 * deck has there: its title says how to fill it. */
		head->set_empty_text(placed.contains(QStringLiteral("tile")) ? QString() : QObject::tr("load a tune"));
		effects->lend_drums(placed.contains(QStringLiteral("drums")) ? drums : nullptr);
		seat_rows();
		return true;
	}
	/* Each of the tile's rows into its part where the layout has one,
	 * else back in the tile. */
	void seat_rows() {
		if (!tile) return;
		for (auto it = rows.constBegin(); it != rows.constEnd(); ++it) {
			if (placed_parts.contains(it.key())) tile->lend_row(it.key(), it.value());
			else tile->take_row_back(it.key());
		}
	}
	/* The tempo fader shown beside the mixer (on_shown), where the
	 * deck's layout has a place for it. */
	void show_tempo(bool shown) {
		tempo_wanted = shown;
		tempo->setVisible(shown && placed_parts.contains(QStringLiteral("tempo")));
	}
	/* Eight lines at least, an empty deck's room, and what its controls
	 * need beyond that. A fixed least height had told the layout eight
	 * lines where a loaded deck needs some eighteen, so four decks were
	 * cut off at their pads -- in the compact layout too, with the
	 * browser below holding empty rows (2026-12-08). Four decks with the
	 * waveforms now ask some 1020 px; a shorter screen has `compact`. */
	QSize minimumSizeHint() const override {
		/* On a phone, what the section shown leaves it: the music's list
		 * has better use for the rest. */
		if (touched) return QFrame::minimumSizeHint();
		return QFrame::minimumSizeHint().expandedTo(QSize(0, fontMetrics().height() * 8));
	}
	bool touched = false;   /* laid out for a finger */
	std::function<void(const QString &path, qint64 from_us, qint64 to_us)> on_drop;   /* a mix's track, or 0 and -1 */
	/* A tile of a window dropped here, as the drag carries it: its
	 * process's socket and its index there (snurra_wire::TILE_MIME). */
	std::function<void(const QString &giver, int index)> on_tile_drop;
	/* Whether the deck view is on the wire, where a giver can be asked:
	 * off it a tile's drag is refused -- taken, it said to the window it
	 * came from that it was, and nothing came. */
	std::function<bool()> on_wire;
	QVBoxLayout *column;   /* the tile part's: the text while empty, the tile */
	snurra_deck_head *head;
	snurra_badge_strip *scanned = nullptr;   /* what was scanned of its tune */
	QHash<QString, QWidget *> parts;
	QHash<QString, QVBoxLayout *> rows;   /* the tile's rows' parts, by name */
	snurra_fx_panel *effects = nullptr;
	QVBoxLayout *drums = nullptr;   /* their place apart */
	snurra_layout arranged;
	QStringList placed_parts;
	bool tempo_wanted = true;
	snurra_fader *tempo;
	QToolButton *side;
	/* "listen" where there are headphones. A phone's deck has room for two
	 * of the four beside each other: held, the one shown has the others'
	 * choices. With all three the crossfader's side went onto a line out of
	 * sight, on phones 360 px wide and less (2026-12-31). */
	void show_tools(bool headphones) {
		listen->setVisible(headphones);
		onward->setVisible(!touched || !headphones);
		evened->setVisible(!touched);
	}
	QToolButton *layer;   /* on a phone with four, the deck behind it brought forward */
	QToolButton *listen;
	QToolButton *onward;
	/* Tone matching (tone.h): its switch, and what its tune was heard to be. */
	QToolButton *evened;
	snurra_tone tone;
	QString tone_of;
	bool tone_set = false;   /* for the tune on it now */
	/*
	 * Continuous play (play_on): the tune to follow, a tile with no place
	 * yet whose deck waits for this one's last frame; where this one's
	 * sound ends, by a reader of its own, for the source in `ends_of`; and
	 * what the browser listed as this tune was loaded, for when it lists
	 * something else by the time it ends.
	 */
	QPointer<snurra_tile> next;
	QStringList listed;
	/* What continuous play went through to get here, the last at the end:
	 * wound back past this one's start, the mix is in those. */
	struct before_t {
		QString path;
		int64_t end = 0, length = 0;   /* where its sound ended, and its length, frames */
	};
	std::vector<before_t> before;
	QString ends_of;
	qint64 sound_end = 0, sound_length = 0;   /* frames; 0 not known */
	bool ends_known = false, next_looking = false, next_none = false;
	int next_asked = 0;
	std::shared_ptr<std::atomic<bool>> next_stop;
	/* A file dropped while this plays (cut_to): what it is, and where this
	 * one was to end before it was made to end there. */
	QString cutting;
	qint64 cut_end_was = -1;
	QMenu *listen_menu = nullptr;   /* a player's tracks, while it holds one */
	QToolButton *fold;
	QToolButton *unfold;
	QToolButton *out;
	QToolButton *load;
	QLabel *empty;
	QPointer<snurra_tile> tile;
	/* Its sync holds, whichever tune is on it (keep_synced); and the tune
	 * and its tempo as that last left them: another tempo is a hand's. */
	bool sync_held = false;
	QString held_source;
	float held_tempo = 1;
	QString name;
	/* A deck of an unfolded player: "Into a window" gathers the player
	 * back and hands it over whole (the switch, sec 3f). */
	bool unfolded = false;
	/* Its scrolling waveform's peaks (snurra_deck_waves), read for the
	 * track in `fine_of`. */
	std::unique_ptr<snurra_peaks> fine;
	QString fine_of;
	/* Its stems read finely too, once its lane is opened into them
	 * (deck_waves.h): from `stems_of`, a stem file, a track a stem. */
	std::unique_ptr<snurra_peaks> stem_fine[4];
	QString stems_of;
	QStringList stem_names;
	/* Where its stems are, looked for once a track and a count of stems
	 * the deck has (fill_wave), not on each frame: that goes to the
	 * music's filesystem, where a mount stalled stalls the waveforms. */
	QString stems_looked_for;
	int stems_looked_count = -1;
	QString stems_found;
	/* A controller's jog wheel (sec 3f, c3 step 4): touched, where the
	 * hand has the record, a track frame; and the let-go of a turn made
	 * without a touch. */
	bool jog_touched = false;
	double jog_hand = 0;
	QTimer *jog_release = nullptr;
	/* A bend button held: which way, and how long since the last of it. */
	QTimer *bending = nullptr;
	int bend_way = 0;
	QElapsedTimer bent;

private:
	bool tile_drag(const QMimeData *mime) const {
		return on_tile_drop && on_wire && mime->hasFormat(QLatin1String(snurra_wire::TILE_MIME)) && on_wire();
	}

protected:
	/* A tile is moved here, as a window's drag of it says; a file is
	 * copied, whatever its giver offers -- taken as a move, a file manager
	 * may delete what it gave (XDND's move). */
	void dragEnterEvent(QDragEnterEvent *event) override {
		if (tile_drag(event->mimeData())) {
			event->acceptProposedAction();
		} else if (on_drop && snurra_drop_offers(event->mimeData())) {
			event->setDropAction(Qt::CopyAction);
			event->accept();
		}
	}
	void dropEvent(QDropEvent *event) override {
		if (tile_drag(event->mimeData())) {
			const QString data = QString::fromUtf8(event->mimeData()->data(QLatin1String(snurra_wire::TILE_MIME)));
			event->acceptProposedAction();
			on_tile_drop(data.section(QLatin1Char('\n'), 0, 0), data.section(QLatin1Char('\n'), 1, 1).toInt());
			return;
		}
		const QStringList files = snurra_dropped(event->mimeData());
		if (files.isEmpty() || !on_drop) return;
		event->setDropAction(Qt::CopyAction);
		event->accept();
		qint64 from = 0, to = -1;
		snurra_dropped_part(event->mimeData(), from, to);
		on_drop(files.first(), from, to);
	}
};

}

/*
 * The player the decks play, seen as its timeline while it is unfolded
 * (sec 3f: "both show the one timeline"): a row a channel -- a deck --
 * each track a bar from where it comes in to where it ends, named, the
 * ones the decks sound now filled, and a line where the player is. So
 * the prepared mix's shape -- what comes next, on which deck, when -- is
 * there while the decks play it. Asked what to draw at each paint.
 */
class snurra_dj_set_view : public QWidget {
public:
	struct track {
		int channel = 0;
		int64_t start = 0, end = 0;
		QString name;
		bool sounding = false;
	};
	std::function<void(std::vector<track> &, int64_t &now)> fill;
	/* Pressed: the player to there, a share of its length -- to hear a
	 * crossing again, or go on to the next. */
	std::function<void(double share)> on_seek;

	explicit snurra_dj_set_view(QWidget *parent) : QWidget(parent) {
		setObjectName(QStringLiteral("snurra-set-view"));
		setAccessibleName(QObject::tr("The player on the decks"));
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		m_tick.setInterval(100);
		QObject::connect(&m_tick, &QTimer::timeout, this, [this] { update(); });
		snurra_motion::shared().follow(&m_tick);
	}
	void set_channels(int channels) {
		const int line = fontMetrics().height() + 2;
		setFixedHeight(std::max(1, channels) * line + 2);
	}

protected:
	void mousePressEvent(QMouseEvent *event) override {
		if (event->button() != Qt::LeftButton || !on_seek || width() <= 2) return;
		on_seek(std::clamp((event->position().x() - 1) / (width() - 2), 0.0, 1.0));
	}
	void showEvent(QShowEvent *) override { m_tick.start(); }
	void hideEvent(QHideEvent *) override { m_tick.stop(); }
	void paintEvent(QPaintEvent *) override {
		std::vector<track> tracks;
		int64_t now = -1;
		if (fill) fill(tracks, now);
		QPainter painter(this);
		painter.fillRect(rect(), palette().color(QPalette::Base));
		int64_t length = 1;
		for (const track &one : tracks) length = std::max(length, one.end);
		const int line = fontMetrics().height() + 2;
		auto x_of = [&](int64_t at) { return double(at) / double(length) * (width() - 2) + 1; };
		QColor ahead = palette().color(QPalette::Highlight);
		ahead.setAlphaF(0.3f);
		for (const track &one : tracks) {
			const QRectF bar(x_of(one.start), 1 + one.channel * line, std::max(2.0, x_of(one.end) - x_of(one.start)), line - 2);
			painter.fillRect(bar, one.sounding ? palette().color(QPalette::Highlight) : ahead);
			painter.setPen(palette().color(one.sounding ? QPalette::HighlightedText : QPalette::Text));
			painter.drawText(bar.adjusted(3, 0, -2, 0), Qt::AlignLeft | Qt::AlignVCenter,
			                 fontMetrics().elidedText(one.name, Qt::ElideRight, int(bar.width()) - 5));
		}
		setProperty("tracks", int(tracks.size()));
		if (now >= 0) {
			const double x = x_of(now);
			painter.setPen(QPen(palette().color(QPalette::Text), 2));
			painter.drawLine(QPointF(x, 0), QPointF(x, height()));
			setProperty("now_x", x);
		}
	}

private:
	QTimer m_tick;
};

/* The browser's preview, seen (rekordbox's small waveform): the tune's
 * whole shape under the list, what has been heard of it drawn in the
 * highlight, and a click or a finger on it heard from there -- past the
 * intro a third in does not skip, or to the drop. Shown only while a
 * preview plays. */
class preview_strip : public QWidget {
public:
	static constexpr int COLUMNS = 400;
	explicit preview_strip(QWidget *parent) : QWidget(parent) {
		setObjectName(QStringLiteral("snurra-preview-strip"));
		setAccessibleName(QCoreApplication::translate("snurra_dj", "The tune previewed"));
		setToolTip(QCoreApplication::translate("snurra_dj", "The tune in the headphones: a click hears it from there"));
		setFixedHeight(fontMetrics().height() * 2);
		setCursor(Qt::PointingHandCursor);
		hide();
		connect(&m_tick, &QTimer::timeout, this, [this] { update(); });
		snurra_motion::shared().follow(&m_tick);
	}
	/* The preview's deck, or none: hidden. */
	void show_for(snurra_deck *deck, const QString &path) {
		m_reader.reset();
		m_values.assign(COLUMNS, snurra_peak());
		m_deck = deck;
		if (!deck) {
			m_tick.stop();
			hide();
			return;
		}
		QPointer<preview_strip> to(this);
		m_reader = std::make_unique<snurra_peaks>(path, deck->rate(), COLUMNS, [to](int first, const std::vector<snurra_peak> &values) {
			QMetaObject::invokeMethod(
			        to, [to, first, values] {
				        if (to) to->take(first, values);
			        },
			        Qt::QueuedConnection);
		});
		m_tick.start(50);
		show();
	}

protected:
	void paintEvent(QPaintEvent *) override {
		QPainter painter(this);
		painter.fillRect(rect(), palette().color(QPalette::Base));
		const double at = played();
		const QColor heard = palette().color(QPalette::Highlight), ahead = palette().color(QPalette::Mid);
		const int w = std::max(1, width()), middle = height() / 2;
		for (int x = 0; x < w; ++x) {
			const snurra_peak &peak = m_values[size_t(std::min(COLUMNS - 1, x * COLUMNS / w))];
			const int half = int(std::min(1.0f, peak.all) * float(middle));
			if (half <= 0) continue;
			painter.setPen(double(x) / w < at ? heard : ahead);
			painter.drawLine(x, middle - half, x, middle + half);
		}
		if (at >= 0) {
			painter.setPen(QPen(palette().color(QPalette::Text), 2));
			const int x = int(at * w);
			painter.drawLine(x, 0, x, height());
		}
	}
	void mousePressEvent(QMouseEvent *event) override { hear_from(event); }
	void mouseMoveEvent(QMouseEvent *event) override {
		if (event->buttons() & Qt::LeftButton) hear_from(event);
	}

private:
	void take(int first, const std::vector<snurra_peak> &values) {
		for (size_t i = 0; i < values.size() && first + int(i) < COLUMNS; ++i) m_values[size_t(first) + i] = values[i];
		update();
	}
	/* Where the preview stands, 0 to 1; -1 before its length is known. */
	double played() const {
		if (!m_deck || m_deck->length() <= 0) return -1;
		return std::clamp(double(m_deck->position_at(snurra_clock_us())) / double(m_deck->length()), 0.0, 1.0);
	}
	void hear_from(QMouseEvent *event) {
		if (!m_deck || m_deck->length() <= 0 || event->button() == Qt::RightButton) return;
		const double at = std::clamp(event->position().x() / std::max(1, width()), 0.0, 1.0);
		m_deck->seek(int64_t(at * double(m_deck->length())));
		update();
	}

	snurra_deck *m_deck = nullptr;
	std::vector<snurra_peak> m_values = std::vector<snurra_peak>(COLUMNS);
	std::unique_ptr<snurra_peaks> m_reader;
	QTimer m_tick;
};

/* The decks' buttons, what the row has no room for folded into "more"
 * (as a window's bar does, snurra_node::fit_bar): the last first, a
 * recording going never. It wishes for every button's room, folded or
 * not, so the layout offers what there is and it unfolds as the window
 * widens. A button hidden by a layout of the phone's is not offered. */
class button_row : public QWidget {
public:
	explicit button_row(QWidget *parent) : QWidget(parent) {
		row = new QHBoxLayout(this);
		row->setContentsMargins(0, 0, 0, 0);
		more = new QToolButton(this);
		more->setObjectName(QStringLiteral("snurra-buttons-more"));
		more->setText(QStringLiteral("⋯"));
		more->setAccessibleName(QCoreApplication::translate("snurra_dj", "More of the decks' buttons"));
		more->setToolTip(more->accessibleName());
		more->hide();
		row->addWidget(more);
		connect(more, &QToolButton::clicked, this, [this] { show_more(); });
	}
	QHBoxLayout *row = nullptr;
	QToolButton *more = nullptr;
	/* Never folded while it says so: a recording going. */
	std::function<bool(QToolButton *)> keep;
	/* On a finger's layouts it shares a row with the sections' bar, and
	 * wishing for every button's room took the sections': a turned
	 * phone's ten section names need 436 of its 852 pixels on one line,
	 * which at the row's 3:2 for sections and crossfader leaves the
	 * buttons some 115 -- two of them; a third (SCREEN, then GUITAR) put
	 * the names on a second line, past the phone's height. There it
	 * wishes for one and "more"; what else fits is still shown. */
	bool modest = false;

	QSize sizeHint() const override {
		int wide = 0, high = 0, counted = 0;
		for (QToolButton *one : buttons()) {
			if (modest && counted++ >= 1) continue;
			wide += one->sizeHint().width() + row->spacing();
			high = std::max(high, height_of(one));
		}
		if (modest) wide += more->sizeHint().width();
		return { wide, std::max(high, height_of(more)) };
	}
	QSize minimumSizeHint() const override { return { more->sizeHint().width(), height_of(more) }; }
	/* As made for a finger too, which is asked as a least height: the
	 * hint alone left "record" 24 of its 42 pixels (2026-12-17). */
	static int height_of(const QToolButton *one) { return std::max(one->sizeHint().height(), one->minimumHeight()); }

	/* A button the layout offers on the row, or not -- a phone's that has
	 * its section, or none for a finger -- as against one folded here. */
	static void offer(QToolButton *one, bool offered) {
		one->setProperty("snurra_unoffered", !offered);
		one->setProperty("snurra_folded", false);
		one->setVisible(offered);
	}
	/* Its buttons in their order, "more" aside, as offered. */
	QList<QToolButton *> buttons() const {
		QList<QToolButton *> all;
		for (int i = 0; i < row->count(); ++i) {
			QToolButton *one = qobject_cast<QToolButton *>(row->itemAt(i)->widget());
			if (one && one != more && !one->property("snurra_unoffered").toBool() && (one->property("snurra_folded").toBool() || !one->isHidden()))
				all << one;
		}
		return all;
	}

	void fit() {
		/* "more" last, whatever was added after it. */
		if (row->indexOf(more) != row->count() - 1) {
			row->removeWidget(more);
			row->addWidget(more);
		}
		const QList<QToolButton *> all = buttons();
		const int gap = row->spacing();
		int room = width(), wanted = 0;
		for (QToolButton *one : all) wanted += one->sizeHint().width() + gap;
		const bool fold = wanted > room + gap;
		if (fold) room -= more->sizeHint().width();
		bool folded = false;
		for (QToolButton *one : all) {
			bool shown = true;
			if (fold) {
				const int wide = one->sizeHint().width() + gap;
				if ((wide <= room && !folded) || (keep && keep(one))) room -= wide;
				else {
					shown = false;
					folded = true;
				}
			}
			one->setProperty("snurra_folded", !shown);
			if (one->isVisibleTo(this) != shown) one->setVisible(shown);
		}
		if (more->isVisibleTo(this) != folded) more->setVisible(folded);
	}

protected:
	void resizeEvent(QResizeEvent *event) override {
		QWidget::resizeEvent(event);
		fit();
	}
	/* A button added, or hidden by a layout: fitted again. Idempotent, so
	 * the request its own changes post ends there. */
	bool event(QEvent *event) override {
		const bool done = QWidget::event(event);
		if (event->type() == QEvent::LayoutRequest) fit();
		return done;
	}

private:
	/* Each folded button as it would act on the row: its menu, or a
	 * press. */
	void show_more() {
		QMenu menu(this);
		menu.setObjectName(QStringLiteral("snurra-buttons-more-menu"));
		for (QToolButton *one : buttons()) {
			if (!one->property("snurra_folded").toBool()) continue;
			QAction *action = menu.addAction(one->accessibleName().isEmpty() ? one->text() : one->accessibleName());
			action->setObjectName(one->objectName());
			if (one->menu()) {
				action->setMenu(one->menu());
				continue;
			}
			action->setCheckable(one->isCheckable());
			action->setChecked(one->isChecked());
			QPointer<QToolButton> button(one);
			connect(action, &QAction::triggered, this, [button] {
				if (button) button->click();
			});
		}
		if (!menu.isEmpty()) snurra_exec_menu(&menu, this, more->mapToGlobal(QPoint(0, more->height())));
	}
};

/* A section's button asks its name and four pixels each side, not the
 * style's twenty or so: ten names then fit one row on a phone (442
 * pixels with the style's at 404). The row shares what is left over. */
class section_button : public QToolButton {
public:
	using QToolButton::QToolButton;
	QSize sizeHint() const override {
		return { fontMetrics().horizontalAdvance(text()) + 8, QToolButton::sizeHint().height() };
	}
	QSize minimumSizeHint() const override { return { 1, QToolButton::minimumSizeHint().height() }; }
};

/* The name a section's button shows: the layout file's word, which the
 * code goes by, in the reader's language where it is one of the known
 * ones; a name only a layout of somebody's own has, as it is written. */
static QString section_title(const QString &name) {
	static const char *const known[] = { QT_TRANSLATE_NOOP("snurra_dj", "music"),     QT_TRANSLATE_NOOP("snurra_dj", "cues"),
		                             QT_TRANSLATE_NOOP("snurra_dj", "EQ"),        QT_TRANSLATE_NOOP("snurra_dj", "FX"),
		                             QT_TRANSLATE_NOOP("snurra_dj", "drums"),     QT_TRANSLATE_NOOP("snurra_dj", "pad"),
		                             QT_TRANSLATE_NOOP("snurra_dj", "followers"), QT_TRANSLATE_NOOP("snurra_dj", "sfx"),
		                             QT_TRANSLATE_NOOP("snurra_dj", "master"),    QT_TRANSLATE_NOOP("snurra_dj", "input") };
	for (const char *one : known)
		if (name == QLatin1String(one)) return QCoreApplication::translate("snurra_dj", one);
	return name;
}

/* The section a button of the row opens, by the layout's own word. */
static QString section_of(const QToolButton *button) {
	return button->property("snurra_section").toString();
}

class snurra_dj_private {
public:
	snurra_dj *q = nullptr;
	std::shared_ptr<snurra_engine> engine;

	/* ---- on the wire, as a deck view (project.md sec 3f, step 3) ---- */
	QLocalServer *server = nullptr;
	QString path;
	/* A handover being taken onto a deck: its tile silent and in step
	 * with the giver until COMMIT names the moment to fade in. */
	struct taking_t {
		QPointer<QLocalSocket> socket;
		QPointer<snurra_tile> tile;
		qint64 since = 0;
		QTimer *timer = nullptr;
		bool ready = false;
	};
	QHash<QString, taking_t> taking;
	QString adopted;   /* the token of a player asked for by adopt(): unfolded when taken */
	/* A deck being given to a window: it plays on until READY. */
	struct giving_t {
		QPointer<QLocalSocket> socket;
		int deck = -1;
		QPointer<snurra_tile> tile;   /* the one offered: another loaded since is not given */
		QTimer *expiry = nullptr;
	};
	QHash<QString, giving_t> giving;
	qint64 last_started = 0;   /* the last crossfade taken: its start */
	qint64 last_stopped = 0;   /* and its end */

	void install(int deck, snurra_tile *tile, const QString &name);
	/* The curve the decks of an unfolded player show and edit (show_curve). */
	int curve_shown = snurra_tile::CURVE_NONE;
	bool pencil = false;
	int pencil_shape = snurra_tile::PENCIL_HAND;
	/* Curves drawn on the decks, to take back: whose, which, and as it was
	 * before and after. Forgotten with the player, and where a window
	 * following it draws the same. */
	struct curve_step {
		int track, curve;
		QList<QPair<qint64, float>> before, after;
	};
	QList<curve_step> drawn, undrawn;
	void forget_drawn(const char *why);
	bool step_drawn(bool back);
	QShortcut *undo_key = nullptr, *redo_key = nullptr;
	void show_drawn();
	void watch(QLocalSocket *socket);
	void send(QLocalSocket *socket, const snurra_wire::message &m);
	void handle(QLocalSocket *socket, const snurra_wire::message &m);
	int deck_at(const QPoint &global) const;
	void take(QLocalSocket *socket, const snurra_wire::message &m);
	void check_ready(const QString &token);
	void fade_in(const QString &token, qint64 start_us, qint64 length_us);
	void end_take(const QString &token);
	void release(int deck, const QPoint &at);
	void offer(QLocalSocket *socket, const QString &token, int deck);
	void complete_give(QLocalSocket *socket, const snurra_wire::message &ready);
	void abort_give(const QString &token);
	/* The deck's tile gone from it, its deck left to the engine's retire. */
	void detach(int deck);

	/* ---- continuous play (sec 3f) ---- */
	QTimer *onward = nullptr;   /* while any deck plays on */
	void play_on(int deck);
	void run_onward();
	/* Each deck's tune heard for its balance, and one that asks for it
	 * brought to the other's: twice a second. */
	void even_tones();
	void mend_each();
	int mend_count = 0;
	int even_count = 0;
	/* Something put on a deck that plays, switched to at the best moment. */
	void cut_to(int deck, const snurra_media &media);
	void set_cut(int deck, const snurra_media &media, int64_t first, int64_t length, const snurra_beat_grid &grid, const std::vector<float> &begins);
	void find_ends(int deck);
	void look_next(int deck);
	void set_next(int deck, const QString &path, int64_t first, int64_t length, const std::vector<float> &begins);
	void take_next(int deck);
	void loaded(const QString &path);   /* a file now on a deck: its stems, its words */

	/* ---- a player unfolded across the decks (sec 3f, step 4) ---- */
	struct score_t {
		std::vector<snurra_tile_state> states;   /* timeline order */
		snurra_timeline timeline{ 48000 };
		std::vector<int> channel;                /* by track: its deck */
		std::vector<int64_t> start, end, in, out;   /* frames of the player's time */
		int64_t time0 = 0;                       /* the player's time at t0_us */
		qint64 t0_us = 0;
		bool playing = false;
		std::vector<int> on_deck;                /* by deck: the track it holds, -1 */
		std::vector<bool> started;               /* by track */
		std::vector<int> stage;                  /* by track: 0 its fade in set, 1 its fade out */
		std::vector<bool> held;                  /* by deck: a hand on its fader */
		/* Auto DJ's (mix): each put in tempo with the one before as its
		 * beats are found, if they were not known; by track, once. */
		bool match = false;
		std::vector<bool> matched;
		/* By deck: a fader ridden while held -- the level the hand found,
		 * and (track frame, gain) as it moved -- written into the track's
		 * envelope when let go (step 5). */
		struct ride_t {
			int track = -1;
			int level = 100;
			std::vector<std::pair<int64_t, float>> points;
		};
		std::vector<ride_t> rides;
		/* By track: its fader as the hands had it while it played -- the
		 * mixer's, a controller's -- kept beside the automation, and
		 * written into the track when it leaves its deck (write_ride). */
		std::vector<snurra_ride> ridden;
		/* And the crossfader over it, which is the hand's alone and no
		 * track's: for a render (desk_now). */
		std::vector<snurra_ride> crossed;
		/* By track: the tone its deck gave it (even_tones), for a render. */
		QHash<int, std::array<float, 3>> toned;
		QTimer *timer = nullptr;
	};
	std::unique_ptr<score_t> score;
	snurra_dj_set_view *set_view = nullptr;
	/* The player also in a window, following it (sec 3f): beside the
	 * strip, where a window can be started. */
	QToolButton *set_window = nullptr;
	QToolButton *master_button = nullptr;
	void show_set(bool shown) {
		set_view->setVisible(shown);
#ifdef Q_OS_ANDROID
		set_window->setVisible(false);
#else
		/* Not both views at once, for now (sec 3f, 2026-11-24). */
		(void)shown;
		set_window->setVisible(false);
#endif
	}

	/* ---- listeners (sec 3f, step 7) ---- */
	/* A listener: headphones of their own -- an engine on another output
	 * -- and a plug in one deck at a time, heard there as a mirror of that
	 * deck, before its fader and the crossfader. */
	struct listener_t {
		/* The engine whose other side this one plays on, where it does:
		 * before it, so that it goes after it. */
		std::shared_ptr<snurra_engine> split_of;
		std::unique_ptr<snurra_engine> engine;
		QString spec;        /* as chosen on screen; empty for add_listener's */
		snurra_deck *mirror = nullptr;
		int deck = -1;
		/* Or one track of the player that deck plays (sec 3f, "a nested
		 * player inside a deck"): -1 the deck itself. */
		int track = -1;
		QPointer<snurra_tile> tapped;
		bool playing = false;
		float tempo = 1;
		/* Or a tile of another process's (a window's): followed by asking
		 * its status, its state the mirror's guide. */
		QString remote;
		int remote_index = -1;
		QPointer<QLocalSocket> socket;
		std::shared_ptr<QByteArray> buffer;
		snurra_tile_state state;
		float trim = 1;
		/* The room beside the plug (a mixer's cue mix, 0 the plug alone,
		 * 1 the room alone, both whole at the middle) and the master cue
		 * (the room whole whatever the mix): live, as the knob stands,
		 * not kept. Made the first time the room is asked for. */
		float room_mix = 0;
		bool room_cued = false;
		room_in_phones *room = nullptr;
	};
	std::vector<std::unique_ptr<listener_t>> listeners;
	void hear_room(listener_t &one);
	listener_t *phones() const {
		return chosen_listener >= 0 && size_t(chosen_listener) < listeners.size() ? listeners[size_t(chosen_listener)].get() : nullptr;
	}
	void drop_listener(size_t which);
	/* The headphones' dialog, for deck `deck`'s cue: plugged in there once
	 * there are some; -1 for none. */
	void ask_headphones(int deck);
	int phones_for = -1;
	void begin_following();
	QToolButton *phones_button = nullptr;
	/* The browser's preview: its deck on a listener's engine. */
	snurra_deck *preview = nullptr;
	snurra_engine *preview_engine = nullptr;
	QString previewing;
	preview_strip *preview_seen = nullptr;
#ifdef CONFIG_SNURRA_FOLLOWERS
	/* The followers' rack (follower_rack.h), in a window its button opens,
	 * or in a layout's slot "followers" (a phone's section). */
	snurra_follower_rack *rack = nullptr;
	QDialog *rack_window = nullptr;
	QToolButton *rack_button = nullptr;
	/* Its levels, pulled out beside the mixer (follower_drawer.h). */
	snurra_follower_drawer *drawer = nullptr;
	bool rack_placed = false;
	void show_rack(bool on) {
		if (rack_placed) return;
		if (on) {
			rack_window->layout()->addWidget(rack);
			rack->show();
		}
		snurra_show_over(rack_window, on);
	}
#endif
	/* The sound effects played by hand (sound_fx_panel.h), in a window its
	 * button opens. */
	snurra_sound_fx_panel *sounds = nullptr;
	QDialog *sounds_window = nullptr;
	QToolButton *sounds_button = nullptr;
	/* Or in a layout's slot "sounds" (a phone's section). */
	bool sounds_placed = false;
	void show_sounds(bool on) {
		if (sounds_placed) return;
		if (on) {
			sounds_window->layout()->addWidget(sounds);
			sounds->show();
		}
		snurra_show_over(sounds_window, on);
	}
	/* Sound coming in (input_panel.h), in a window its button opens or a
	 * layout's slot "input"; and the decks kept on its beat, a few times a
	 * second, while that is asked. */
	snurra_input_panel *input = nullptr;
	QDialog *input_window = nullptr;
	QToolButton *input_button = nullptr;
	bool input_placed = false;
	void show_input(bool on) {
		if (input_placed) return;
		if (on) {
			input_window->layout()->addWidget(input);
			input->show();
		}
		snurra_show_over(input_window, on);
	}
	void keep_to_input();
	void keep_synced();
	void hold_sync(int deck, bool held);
	/* What the rating listens to: what goes out; or the input, where that
	 * is on and no deck has been heard for a while. */
	std::shared_ptr<snurra_live_input> rated_input;
	QString rates;   /* "", by itself; "output"; "input" */
	void choose_rated();
	void stop_preview();
	/* The arrows: the whole mix wound, every deck that plays by the same
	 * time, or the set unfolded on them along its timeline. */
	void wind(int step, bool large, qint64 far_us);
	bool wind_before(int deck, int64_t short_of);
	int64_t wound_to = -1;   /* the set's: where the last winding went, and when */
	qint64 wound_us = 0;
	/* Space: all that plays paused, and the same again from where it was. */
	void pause_all();
	std::vector<QPointer<snurra_tile>> paused;   /* by it, in step */
	bool paused_score = false;
	int chosen_listener = 0;     /* the one a "listen here" moves */
	QTimer *follow = nullptr;
	void plug(int listener, int deck, int track = -1);
	/* Where the tapped track is, in its own frames, when its deck is
	 * heard at `us`; false when the plug is in no track. */
	bool track_frame(const listener_t &one, qint64 us, double &frame, double &tempo) const;
	void plug_remote(int listener, const QString &path, int index);
	void follow_remote(listener_t &one, const snurra_tile_state &state);
	void mirror(listener_t &one);
	void unmirror(listener_t &one);
	void anchor(listener_t &one);
	void follow_taps();
	void show_plugs();

	/* ---- controllers (sec 3f, step 6) ---- */
	snurra_controller *controller = nullptr;
	snurra_traktor_s4 *s4 = nullptr;   /* a Traktor Kontrol S4, read beside MIDI */
	void name_controls(int deck);
	void name_effects(snurra_fx_panel *panel, const QString &slot);
	bool apply_effect(snurra_fx_panel *panel, const QString &what, bool off, bool relative, double at, int step, bool key);
	/* The master's effects: open with the MASTER section, where the
	 * layout has a place for them. */
	snurra_fx_panel *master_fx = nullptr;
	bool master_fx_placed = false;
	bool master_fx_open = false;
	/* On a phone's layout its section is what opens it. */
	snurra_touch_pad *pad = nullptr;
	QDialog *pad_window = nullptr;
	QToolButton *pad_button = nullptr;
#ifdef CONFIG_SNURRA_LYRICS
	snurra_screen *dance_screen = nullptr;
	QToolButton *screen_button = nullptr;
#endif
	bool pad_placed = false;
	/* The set rated as it is played (rating.h): its button says the number,
	 * its window the rest; the window closed, it goes on. */
	std::unique_ptr<snurra_rating> rating;
	snurra_rating_view *rating_view = nullptr;
	QDialog *rating_window = nullptr;
	QToolButton *rating_button = nullptr;
	void rate(bool on);
	void rate_voice_of(snurra_tile *leader);
	QString voice_of;
	void show_rating();
	/* Into its window, or away; where a layout has it, it is there. */
	void name_targets() {
		if (!pad) return;
		QStringList on;
		for (int i = 0; i < decks.size(); ++i) on << QString(QChar(QLatin1Char(char('A' + i))));
		pad->set_targets(on << snurra_dj::tr("all"));
	}
	void show_pad(bool on) {
		if (pad_placed) return;
		if (on) {
			pad_window->layout()->addWidget(pad);
			pad->show();
		}
		snurra_show_over(pad_window, on);
	}
	void show_master_fx() { master_fx->setVisible(master_fx_placed && (master_fx_open || layout.touch())); }
	/* The beat of the deck the room hears most -- playing, its fader and
	 * crossfader up the furthest -- as when one fell on the shared clock
	 * and how long it is; 0 seconds for none. */
	void leading_beat(int64_t &at_us, double &seconds) const;
	void mark_matches();
	void control_widget(QWidget *widget, const QString &name) {
		if (controller) controller->name_widget(widget, name);
	}
	void apply(const QString &control, snurra_control_kind kind, const snurra_midi_event &event);
	/* The keys (key_map.h, sec 3f "Keys"): the person's and the build's,
	 * taken from anywhere in the view but a text field. */
	std::unique_ptr<snurra_key_map> keys;
	QObject *key_filter = nullptr;
	QMap<int, QString> keys_held;   /* by key: the action its press moved */
	const QEvent *left_key = nullptr;   /* an arrow left to the list or knob it was pressed in: which press, and in what */
	quint64 left_at = 0;
	QPointer<QWidget> left_to;
	bool take_key(QObject *watched, QEvent *event);
	void key_action(const QString &control, bool off);
	void learn_key(const QString &control, const QKeySequence &key);
	bool key_reaches(const QString &control) const;
	void jog(int deck, bool touch, bool off, int step, int turn = 0);
	/* How many ticks a turn of the wheel is: the person's, or 128 where
	 * they chose none (controllers/jog_ticks). */
	static constexpr int JOG_TICKS = 128;
	int jog_ticks = JOG_TICKS;
	std::function<void(int step)> on_jog_tick;   /* while its dialog counts */
	void jog_dialog();
	void bend(int deck, int way);
	/* The master's knobs, once there are any: learned as a strip's are. */
	void name_master() {
#ifdef CONFIG_SNURRA_FOLLOWERS
		/* And the followers', wherever their rack is. */
		if (rack)
			for (const QPair<QString, QWidget *> &one : rack->controls()) control_widget(one.second, one.first);
		if (drawer)
			for (const QPair<QString, QWidget *> &one : drawer->controls()) control_widget(one.second, one.first);
#endif
		/* The sound effects' pads, their level and echo. */
		if (sounds) {
			for (int p = 0; p < SNURRA_SOUND_ALL; ++p) control_widget(sounds->pad_button(p), QStringLiteral("sound_pad_%1").arg(p + 1));
			control_widget(sounds->findChild<QWidget *>(QStringLiteral("snurra-sounds-level")), QStringLiteral("sound_level"));
			control_widget(sounds->findChild<QWidget *>(QStringLiteral("snurra-sounds-echo-mix")), QStringLiteral("sound_echo"));
		}
		if (input)
			for (const QPair<QString, QWidget *> &one : input->controls()) control_widget(one.second, one.first);
		if (!mixer || !mixer->master().box) return;
		control_widget(mixer->master().level, QStringLiteral("master_level"));
		control_widget(mixer->master().low, QStringLiteral("master_eq_low"));
#ifdef CONFIG_SNURRA_EQ_LINE
		control_widget(mixer->master().line, QStringLiteral("master_eq"));
#endif
		control_widget(mixer->master().mid, QStringLiteral("master_eq_mid"));
		control_widget(mixer->master().high, QStringLiteral("master_eq_high"));
	}
	double light_value(const QString &control) const;
	bool unfold(int deck);
	/* A player across the decks as `outer` says it stands, in place of
	 * what they hold: `holder`, where it is a deck's, is the one that
	 * sounds it now, or its first track, stopped on the frame the decks
	 * come in on. `first_on`: the deck its first track goes to. */
	bool unfold_player(const snurra_tile_state &outer, int holder, int first_on = 0);
	void mix(std::vector<snurra_tile_state> list);
	void match_cued(int64_t time);
	void go_round();
	void append(const std::vector<snurra_tile_state> &list);
	void read_lengths(const QList<snurra_part> &parts, std::shared_ptr<std::atomic<bool>> stop,
	                  std::function<void(const std::vector<snurra_tile_state> &)> done);
	std::vector<snurra_tile_state> round;   /* Auto DJ's list, to begin again */
	QAction *shuffled = nullptr, *repeated = nullptr;   /* the person's, on its button's menu */
	void step(int direction);
	QPushButton *automatic = nullptr;   /* "Auto DJ" */
	int list_asked = 0;                 /* counted: an older list read comes to nothing */
	std::shared_ptr<std::atomic<bool>> list_stop;
	bool fold();
	std::vector<snurra_tile_state> set_now() const;
	bool load_set(int deck, const QString &path);
	snurra_desk desk_now() const;
	double fader_over_level(int deck) const;
	int64_t frame_moved(int deck) const;
	bool write_ride(int track, std::vector<snurra_tile_state> &states) const;
	void to_window(int deck, const QPoint &at);
	void end_score();
	int64_t score_time(qint64 us) const;
	qint64 score_us(int64_t time) const;
	int64_t frame_of(int track, int64_t time) const;
	void place(int64_t time, qint64 at_us);
	void seek_score(int64_t time);
	void play_score(bool playing);
	void take_change(const QList<snurra_tile_state> &states);
	void load_track(int track, int64_t frame);
	void keep_moves(int deck);
	bool start_now(int deck);
	void retime();
	void start_track(int track, qint64 at_us);
	void automate(int track, int64_t time);
	void conduct();
	void hold(int deck, bool held);

	QList<dj_deck *> decks;   /* A, B and, with four, C and D */
	QGridLayout *grid = nullptr;
	snurra_deck_waves *waves = nullptr;
	snurra_mixer *mixer = nullptr;
	/* The way back to the player view (the holder, 2026-11-25): a window
	 * following these decks, asked forward by a count it is sent. */
	int raise_count = 0;
	/* The unfolded player given to a window of its own ("Into a window"):
	 * a window following it ends, that one having it now. Any other end
	 * of it -- a tune loaded by hand, Fold -- leaves a following window
	 * as a player of its own (the holder, 2026-12-12). */
	bool player_to_window = false;
	qint64 last_follow_us = 0;
	bool unfold_on_arrival = true;
	void fill_wave(int deck, snurra_deck_waves::deck &where);
	void fill_output_lights(snurra_deck_waves::lights_t &lights);
	QSlider *crossfader = nullptr;
	QLabel *left_side = nullptr, *right_side = nullptr;   /* which decks each end sends */
	QComboBox *headphones = nullptr;   /* which listener a "listen" moves, with two or more */
	/* The view's parts by slot name, the layout placing them, its name
	 * (layout.h), and the buttons' row. */
	QHash<QString, QWidget *> slot_widgets;
	/* The default layout by the screen's size (set_layout_by_screen): a
	 * phone's, upright or on its side, where the view is a phone's. */
	bool by_screen = false;
	QString default_layout() const {
		constexpr int PHONE = 600;   /* Android's own line between a phone and a tablet */
		/* No more of it than the screen shows: a layout that asks more
		 * than the screen has makes the view larger than it. */
		const QSize seen = q->size().boundedTo(q->screen() ? q->screen()->availableSize() : q->size());
		if (!by_screen || std::min(seen.width(), seen.height()) >= PHONE) return QStringLiteral("snurra");
		return seen.width() > seen.height() ? QStringLiteral("phone-wide") : QStringLiteral("phone");
	}
	bool mixer_apart = false;   /* the layout places the mixer as a slot of its own */
	snurra_layout layout;
	QString layout_now;
	/* Which of a layout's sections is shown (layout.h), the decks' and the
	 * view's as one set, and the buttons that choose it: kept as layouts
	 * change, a phone turned on its side. */
	QString section;
	QStringList all_sections() const {
		/* The view's first one -- the music -- then the decks', then what
		 * else the view has. */
		const QStringList own = layout.sections();
		QStringList found = own.mid(0, 1);
		if (!decks.isEmpty()) found << decks.first()->arranged.sections();
		for (const QString &one : own)
			if (!found.contains(one)) found << one;
#ifndef CONFIG_SNURRA_FOLLOWERS
		/* A layout's section for the followers, built without them. */
		found.removeAll(QStringLiteral("followers"));
#endif
		return found;
	}
	void show_section(const QString &name) {
		section = name;
		/* The old one gone everywhere, and laid out so from the decks
		 * outward, before the new one comes: with both reckoned in for a
		 * moment, the view grew to hold them and stayed so. */
		for (const QString &shown : { QString(), name }) {
			layout.show_section(shown);
			for (dj_deck *deck : decks) {
				deck->arranged.show_section(shown);
				for (QWidget *one = deck; one; one = one == q ? nullptr : one->parentWidget()) {
					if (!one->layout()) continue;
					one->layout()->invalidate();
					one->layout()->activate();
					one->updateGeometry();
				}
			}
		}
		for (QToolButton *one : slot_widgets.value(QStringLiteral("sections"))->findChildren<QToolButton *>()) one->setChecked(section_of(one) == name);
	}
	/* What is going in a section (snurra_show_active), by its name in the
	 * layout: something heard, or that moves by itself, and left so when
	 * the section is out of sight. */
	bool going(const QString &name) const {
		auto any = [this](const std::function<bool(const dj_deck &)> &one) {
			return std::any_of(decks.begin(), decks.end(), [&](const dj_deck *deck) { return one(*deck); });
		};
		if (name == QLatin1String("FX")) return any([](const dj_deck &deck) { return deck.effects->effect_going(); });
		if (name == QLatin1String("drums")) return any([](const dj_deck &deck) { return deck.effects->drums_going(); });
		if (name == QLatin1String("cues")) return any([](const dj_deck &deck) { return deck.tile && (deck.tile->looping() || deck.tile->slip()); });
		if (name == QLatin1String("EQ"))
			return any([](const dj_deck &deck) {
				return deck.onward->isChecked() || (deck.tile && (!(deck.tile->state().eq == snurra_eq()) || std::abs(deck.tile->filter()) >= 0.02f));
			});
		if (name == QLatin1String("pad")) return pad && (pad->touched() || pad->held());
		if (name == QLatin1String("input")) return input && input->listening();
		if (name == QLatin1String("sfx")) return sounds && sounds->going();
		if (name == QLatin1String("music")) return automatic && automatic->isChecked();
		if (name == QLatin1String("master")) {
			if (master_fx && (master_fx->effect_going() || master_fx->drums_going())) return true;
			if (!engine) return false;
			return !engine->master_shape().flat() || on_air() || (engine->recording_made() && engine->recording_made()->going());
		}
#ifdef CONFIG_SNURRA_FOLLOWERS
		if (name == QLatin1String("followers") && rack) {
			const QStringList words = rack->devices();
			return std::any_of(words.begin(), words.end(), [this](const QString &word) { return rack->panel(word)->on(); });
		}
#endif
		return false;
	}
	/* Each button that opens one, a phone's section or the view's own row,
	 * lit while it is so. */
	void show_going() {
		for (QToolButton *one : slot_widgets.value(QStringLiteral("sections"))->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly))
			snurra_show_active(one, going(section_of(one)));
		snurra_show_active(pad_button, going(QStringLiteral("pad")));
		snurra_show_active(master_button, going(QStringLiteral("master")));
		snurra_show_active(input_button, going(QStringLiteral("input")));
#ifdef CONFIG_SNURRA_FOLLOWERS
		snurra_show_active(rack_button, going(QStringLiteral("followers")));
		if (drawer) snurra_show_active(drawer->handle(), going(QStringLiteral("followers")));
#endif
	}
	/*
	 * Tab as the decks are read (project.md #accessibility): the
	 * waveforms over them, deck A -- its head, then its tile and the rest
	 * of it -- then deck B and any after, the mixer and the crossfader,
	 * what else the layout places, the row of buttons, and the music
	 * last. Qt's order is the one widgets were made in, so a tile loaded
	 * on deck A after B's went after B's, and the buttons, made before
	 * the music, came between the decks' parts. Asked again once a
	 * layout, a deck count or a tile has changed what there is, after
	 * the event loop, so one pass serves all that changed together.
	 */
	bool tabs_asked = false;
	void order_tabs_soon() {
		if (tabs_asked) return;
		tabs_asked = true;
		QTimer::singleShot(0, q, [this] {
			tabs_asked = false;
			order_tabs();
		});
	}
	void order_tabs() {
		QList<QWidget *> chain;
		for (QWidget *at = q->nextInFocusChain(); at && at != q && chain.size() < 100000; at = at->nextInFocusChain())
			if ((at->focusPolicy() & Qt::TabFocus) && !at->focusProxy() && at->window() == q->window()) chain << at;
		QList<QWidget *> groups;
		groups << waves;
		/* A deck's head is made with it and its tile on loading, so in
		 * Qt's order within the deck its head comes first. */
		for (dj_deck *deck : std::as_const(decks)) groups << deck;
		groups << mixer << slot_widgets.value(QStringLiteral("crossfader"));
		QWidget *buttons_place = slot_widgets.value(QStringLiteral("buttons"));
		QList<QWidget *> order, rest, buttons_part, music;
		QList<QList<QWidget *>> grouped(groups.size());
		for (QWidget *one : std::as_const(chain)) {
			qsizetype in = -1;
			for (qsizetype g = 0; g < groups.size() && in < 0; ++g)
				if (groups[g] && (groups[g] == one || groups[g]->isAncestorOf(one))) in = g;
			if (in >= 0) grouped[in] << one;
			else if (buttons_place && buttons_place->isAncestorOf(one)) buttons_part << one;
			else if (browser && (browser == one || browser->isAncestorOf(one))) music << one;
			else rest << one;
		}
		for (const QList<QWidget *> &group : std::as_const(grouped)) order << group;
		order << rest << buttons_part << music;
		snurra_tab_along(order);
		qCDebug(decks_log, "Tab goes round %d controls of the decks: %d decks', %d of the buttons, %d of the music, %d else",
		        int(order.size()), int(order.size() - rest.size() - buttons_part.size() - music.size()), int(buttons_part.size()),
		        int(music.size()), int(rest.size()));
	}
	void make_sections() {
		QWidget *bar = slot_widgets.value(QStringLiteral("sections"));
		const QStringList names = all_sections();
		qDeleteAll(bar->findChildren<QToolButton *>());
		for (const QString &name : names) {
			QToolButton *one = new section_button(bar);
			one->setText(section_title(name));
			one->setProperty("snurra_section", name);
			one->setAccessibleName(snurra_dj::tr("Show %1").arg(one->text()));
			one->setCheckable(true);
			one->setMinimumWidth(1);
			one->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
			QObject::connect(one, &QToolButton::clicked, q, [this, name] { show_section(name); });
			one->show();
		}
		section_rows = 0;
		section_width = -1;
		arrange_sections();
		if (!names.isEmpty()) show_section(names.contains(section) ? section : names.first());
	}
	/* The sections' buttons in as few rows as hold every name whole,
	 * each button as wide as its name asks and a row's room shared in
	 * that measure; the rows as even as they can be. Ten names in one
	 * row of equal buttons, squeezed below their names, could not be
	 * read on a folded phone (the Fold3, 2026-12-15). A button's
	 * minimum stays 1, so the bar never holds the window wide. */
	int section_rows = 0;
	int section_width = -1;
	void arrange_sections() {
		QWidget *bar = slot_widgets.value(QStringLiteral("sections"));
		QVBoxLayout *column = bar ? qobject_cast<QVBoxLayout *>(bar->layout()) : nullptr;
		if (!column) return;
		const QList<QToolButton *> buttons = bar->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly);
		if (buttons.isEmpty()) return;
		/* Not laid out yet, the window's width stands in for it. */
		const int width = std::max(bar->width() > 1 ? bar->width() : q->width(), 1);
		if (width == section_width && column->count() > 0) return;
		section_width = width;
		const int gap = column->spacing();
		const int n = int(buttons.size());
		std::vector<int> asks;
		for (QToolButton *one : buttons) asks.push_back(one->sizeHint().width());
		/* r rows of n / r names each, the first ones a name more. */
		auto split = [n](int rows) {
			std::vector<int> counts(size_t(rows), n / rows);
			for (int i = 0; i < n % rows; ++i) ++counts[size_t(i)];
			return counts;
		};
		int rows = 1;
		for (; rows < n; ++rows) {
			bool fits = true;
			int at = 0;
			for (int count : split(rows)) {
				int need = gap * (count - 1);
				for (int i = 0; i < count; ++i) need += asks[size_t(at + i)];
				at += count;
				fits = fits && need <= width;
			}
			if (fits) break;
		}
		if (rows == section_rows && column->count() == rows) return;
		section_rows = rows;
		while (QLayoutItem *item = column->takeAt(0)) {
			if (QLayout *row = item->layout())
				while (QLayoutItem *inner = row->takeAt(0)) delete inner;
			delete item;
		}
		int at = 0;
		for (int count : split(rows)) {
			QHBoxLayout *row = new QHBoxLayout;
			row->setSpacing(gap);
			for (int i = 0; i < count; ++i, ++at) row->addWidget(buttons[at], std::max(1, asks[size_t(at)]));
			column->addLayout(row);
		}
	}
	/* What a layout for a finger asks: what is pressed made for one, the
	 * mixer's strips left out, and what no phone has any use for. */
	void set_touch(bool touch) {
		const int high = touch ? snurra_tile::TOUCH : 0;
		for (dj_deck *deck : decks) touch_deck(deck, touch);
		name_sides();
		for (const char *name : { "buttons", "sections" })
			for (QToolButton *one : slot_widgets.value(QLatin1String(name))->findChildren<QToolButton *>()) one->setMinimumHeight(high);
#ifdef CONFIG_SNURRA_BROADCAST
		if (air) air->set_touch(touch);
#endif
		slot_widgets.value(QStringLiteral("crossfader"))->setMaximumHeight(touch ? snurra_tile::TOUCH : QWIDGETSIZE_MAX);
		crossfader->setMinimumHeight(touch ? 1 : 0);
		snurra_take_fingers(crossfader, touch);
		if (button_place) {
			button_place->modest = touch;
			button_place->updateGeometry();
		}
		for (const char *name : { "snurra-player-view", "snurra-master-toggle", "snurra-render" })
			if (QToolButton *one = q->findChild<QToolButton *>(QLatin1String(name))) button_row::offer(one, !touch);
		if (browser) browser->set_touch(touch);
		if (waves) waves->set_touch(touch);
		if (master_fx) master_fx->set_touch(touch, touch);
		if (pad) pad->set_touch(touch);
		if (input) input->set_touch(touch);
#ifdef CONFIG_SNURRA_FOLLOWERS
		if (rack) rack->set_touch(touch);
		if (sounds) sounds->set_touch(touch);
#endif
		if (mixer) mixer->set_wanted(!touch);
		place_decks();   /* four on a phone two at a time, or all again */
	}
	void touch_deck(dj_deck *deck, bool touch) {
		deck->touched = touch;
		/* A phone's deck shows a section at a time, and what the tools'
		 * flow asked under the EQ came out of the rest: on a phone on its
		 * side the pads were cut, "master" past the window's foot and the
		 * music's list two rows high
		 * (every_control_on_a_phone_is_whole_and_within_reach). */
		if (QWidget *tools = deck->parts.value(QStringLiteral("tools")))
			tools->setSizePolicy(QSizePolicy::Preferred, touch ? QSizePolicy::Maximum : QSizePolicy::Preferred);
		deck->head->set_touch(touch);
		for (const char *name : { "transport", "load", "layer", "tools" }) {
			QWidget *part = deck->parts.value(QLatin1String(name));
			QList<QToolButton *> buttons = part->findChildren<QToolButton *>();
			if (QToolButton *self = qobject_cast<QToolButton *>(part)) buttons << self;
			for (QToolButton *one : buttons) {
				one->setMinimumHeight(touch ? snurra_tile::TOUCH : 0);
				snurra_take_fingers(one, touch);
				if (QByteArray(name) == "transport") one->setSizePolicy(touch ? QSizePolicy::Expanding : QSizePolicy::Fixed, QSizePolicy::Fixed);
				/* Play is an icon alone, the narrowest of the three: beside
				 * the waveform on a phone on its side it was 22 px between
				 * CUE and SYNC. A finger's width at least. */
				if (one->text().isEmpty() && QByteArray(name) == "transport") one->setMinimumWidth(touch ? snurra_tile::TOUCH : 0);
				/* CUE and SYNC give up their padding before the window is too
				 * narrow, never a letter: with larger text a deck asked a
				 * pixel more than the Fold3's cover screen has. */
				else if (QByteArray(name) == "transport")
					one->setMinimumWidth(touch ? one->fontMetrics().horizontalAdvance(one->text()) + 8 : 0);
			}
		}
		deck->layer->setMinimumWidth(touch ? snurra_tile::TOUCH : 0);
		/* Elsewhere it gives way as the buttons above do, not holding the
		 * view wider than it was. */
		deck->onward->setMinimumWidth(touch ? 0 : 1);
		deck->show_tools(!listeners.empty());
		deck->evened->setMinimumWidth(1);
		deck->onward->setSizePolicy(touch ? QSizePolicy::Fixed : QSizePolicy::Preferred, QSizePolicy::Fixed);
		const bool wide = layout_now == QLatin1String("phone-wide");
		deck->effects->set_touch(touch, touch && wide);
		if (!deck->tile) return;
		deck->tile->set_transport_elsewhere(touch);
		deck->tile->set_touch(touch, wide);
		/* What the tile laid out anew -- its pads in two rows upright,
		 * one on its side -- asked again of every row up to the deck. The
		 * pads moved while their section was hidden, Qt dropped the
		 * request to lay them out, and the parts above kept their old
		 * size: on a phone turned on its side the cues asked 87 px more
		 * than the screen has (two rows of pads), turned back 358 wide
		 * of 317 (one row), until another section was chosen. */
		for (QWidget *one : deck->findChildren<QWidget *>())
			if (one->layout()) one->updateGeometry();
		deck->updateGeometry();
		qCDebug(decks_log, "%s laid out %s: its rows asked their sizes again", qUtf8Printable(deck->objectName()), touch ? (wide ? "for a finger, on its side" : "for a finger") : "for a mouse");
	}
	QByteArray deck_ui;   /* the file whose "decks" lays out one deck, empty for snurra's */
	/* A deck's parts as the layout's file has one deck, else as snurra's
	 * has it; a build without even that has them in a column. */
	void arrange_deck(dj_deck *deck) {
		QString why;
		/* Four in snurra's own layout, each folded to fit a 900-high
		 * screen: unfolded they asked 1072 px, the crossfader and the
		 * music under the screen's edge (2026-12-24). */
		if (decks.size() > 2 && (layout_now.isEmpty() || layout_now == QLatin1String("snurra"))) {
			QFile four(QStringLiteral(":/snurra/layout/snurra-four.ui"));
			if (four.open(QIODevice::ReadOnly) && deck->lay_out(four.readAll(), &why)) return;
			qCWarning(decks_log, "%s: four decks' own arrangement not read (%s): laid out as two are", qUtf8Printable(deck->objectName()), qUtf8Printable(why));
		}
		if (!deck_ui.isEmpty() && deck->lay_out(deck_ui, &why)) return;
		if (deck->lay_out(snurra_dj::layout_file(QStringLiteral("snurra")), &why) || deck->layout()) return;
		QHBoxLayout *row = new QHBoxLayout(deck);
		QVBoxLayout *column = new QVBoxLayout;
		row->addLayout(column, 1);
		deck->placed_parts = QStringList{ "title", "bpm", "key", "time", "transport", "tools", "fx", "tile" };
		for (const QString &name : deck->placed_parts) column->addWidget(deck->parts.value(name), name == QLatin1String("tile") ? 1 : 0);
		row->addWidget(deck->tempo);
		deck->placed_parts << QStringLiteral("tempo");
		for (QWidget *unplaced : deck->parts)
			if (!deck->placed_parts.contains(deck->parts.key(unplaced))) unplaced->hide();
	}
	/* A button of that row: on a phone each gives up a little of its
	 * edges, rather than the row hold the view wider than the screen. */
	static void may_narrow(QToolButton *button) {
		button->setMinimumWidth(1);
		button->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	}
	QHBoxLayout *buttons = nullptr;
	button_row *button_place = nullptr;
	snurra_record_button *record = nullptr;
#ifdef CONFIG_SNURRA_BROADCAST
	snurra_broadcast_button *air = nullptr;
#endif
	/* The main output sent to a server (broadcast.h). */
	bool on_air() const {
#ifdef CONFIG_SNURRA_BROADCAST
		return engine && engine->broadcast_made() && engine->broadcast_made()->going();
#else
		return false;
#endif
	}
	/* What plays, for somebody who cannot see it: the deck heard most. */
	QString title_heard() const;
	snurra_library *browser = nullptr;
	double position = 0;
#ifdef CONFIG_SNURRA_STEMS
	/* Tracks being separated into stems from the library (sec 3e), one
	 * after another; the first is the one Demucs has. */
	snurra_separation *separation = nullptr;
	int separated_percent = 0;
	QStringList separating;
	/* Of those, the ones a load asked for (separate on load): no progress
	 * window, and a failure said in the log, not in a box. */
	QSet<QString> separating_quietly;
	int separated = 0;   /* of this round, done */
	QPointer<QProgressDialog> separate_progress;
	void separate(const QStringList &paths, bool quietly = false);
	void separate_next();
#endif

	/*
	 * The curve, a DJ mixer's switch (a DJM's three): smooth, equal power
	 * (project.md sec 3b), cos and sin of the quarter circle, each side
	 * -3 dB in the middle; constant, each side at full to the middle and
	 * falling in a straight line over the far half, for mixing in without
	 * a dip; sharp, each at full until the last tenth, a scratch's cut.
	 * Kept as chosen (mixer/crossfader_curve) only where chosen: none
	 * follows the default, which is constant (the holder, 2026-12-31: "the
	 * crossfader is weird and raises the total volume at the ends"): under
	 * smooth a deck playing alone is 3 dB down in the middle, where the
	 * crossfader stands, and comes up as it goes to its end.
	 */
	enum curve_t { SMOOTH, CONSTANT, SHARP };
	static constexpr const char *CURVE_KEY = "mixer/crossfader_curve";
	static constexpr curve_t CURVE_DEFAULT = CONSTANT;
	QString chosen_curve;   /* empty: the default */
	curve_t curve() const {
		if (chosen_curve == QLatin1String("smooth")) return SMOOTH;
		if (chosen_curve == QLatin1String("constant")) return CONSTANT;
		if (chosen_curve == QLatin1String("sharp")) return SHARP;
		return CURVE_DEFAULT;
	}
	void read_curve() { chosen_curve = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QLatin1String(CURVE_KEY)).toString(); }
	void choose_curve(const QString &name) {
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (name.isEmpty()) settings.remove(QLatin1String(CURVE_KEY));
		else settings.setValue(QLatin1String(CURVE_KEY), name);
		read_curve();
		apply_crossfader();
	}
	/* A and C on its left, B and D on its right. */
	float crossfader_gain(int deck) const {
		const int side = side_of(deck);
		if (side == THRU) return 1.0f;
		/* How far toward this side's far end, the other's: 0 to 2. */
		const double away = side == LEFT ? position + 1 : 1 - position;
		switch (curve()) {
		case CONSTANT: return float(std::clamp(2 - away, 0.0, 1.0));
		case SHARP: return float(std::clamp((2 - away) * 10, 0.0, 1.0));
		case SMOOTH: break;
		}
		return float(std::cos(away / 2 * M_PI_2));
	}
	/* What a deck's mix lets through: its side of the crossfader, and on
	 * a deck conducted by an unfolded player the strip of the lane its
	 * track is in (sec 3b, "A strip at each lane's left") -- a gain apart
	 * from the deck's level, which the rides read against the track's. */
	void apply_crossfader() {
		std::vector<float> lanes;
		if (score) lanes = snurra_lane_gains(score->states);
		for (int i = 0; i < decks.size(); ++i) {
			if (!decks[i]->tile) continue;
			const int track = score && i < int(score->on_deck.size()) ? score->on_deck[size_t(i)] : -1;
			const float lane = track >= 0 && size_t(track) < lanes.size() ? lanes[size_t(track)] : 1.0f;
			const float mix = crossfader_gain(i) * lane;
			if (lane != 1.0f && mix != decks[i]->tile->deck()->mix())
				qCDebug(decks_log, "deck %d: its lane's strip lets %.2f through, its mix %.3f", i, double(lane), double(mix));
			decks[i]->tile->deck()->set_mix(mix);
			/* And the lane's pan, as the player's window pans it: a deck
			 * the player conducts sounds where its lane stands. */
			if (track >= 0 && size_t(track) < score->states.size()) {
				const float pan = float(lane_pan_of(size_t(track))) / 100.0f;
				if (pan != decks[i]->tile->deck()->pan()) {
					qCDebug(decks_log, "deck %d: its lane's strip pans it %.2f", i, double(pan));
					decks[i]->tile->deck()->set_pan(pan);
				}
			}
		}
	}
	/* The pan of track `track`'s lane, which its lane's first track says,
	 * the states in timeline order (as snurra_lane_gains reads them). */
	int lane_pan_of(size_t track) const {
		size_t first = track;
		while (first > 0 && score->states[first - 1].row == score->states[track].row) --first;
		return score->states[first].lane_pan;
	}
	/*
	 * Which side of the crossfader a deck is on (sec 3f: "which deck slot
	 * sits on which side of the crossfader" is the person's layout): left,
	 * right, or thru -- out of the crossfader's reach, as a mixer's assign
	 * switch. A, C left and B, D right by default; a side the person chose
	 * is kept (decks/<letter>/crossfader), and a deck that follows the
	 * default writes nothing, so a later default reaches it.
	 */
	enum { LEFT, RIGHT, THRU };
	static QString side_key(int deck) { return QStringLiteral("decks/%1/crossfader").arg(QChar(QLatin1Char(char('A' + deck)))); }
	static int side_default(int deck) { return deck % 2 == 0 ? LEFT : RIGHT; }
	/* Read from the settings when they change, not on each move of the
	 * crossfader: empty where the deck follows the default. */
	QStringList chosen_sides;
	void read_sides() {
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		chosen_sides.clear();
		for (int i = 0; i < decks.size(); ++i) chosen_sides << settings.value(side_key(i)).toString();
	}
	int side_of(int deck) const {
		const QString chosen = deck < chosen_sides.size() ? chosen_sides[deck] : QString();
		if (chosen == QLatin1String("left")) return LEFT;
		if (chosen == QLatin1String("right")) return RIGHT;
		if (chosen == QLatin1String("thru")) return THRU;
		return side_default(deck);
	}
	/* Default, then left, right, thru, and round to default again. */
	void next_side(int deck) {
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		const QString chosen = settings.value(side_key(deck)).toString();
		const QString next = chosen.isEmpty() ? QStringLiteral("left")
		                     : chosen == QLatin1String("left") ? QStringLiteral("right")
		                     : chosen == QLatin1String("right") ? QStringLiteral("thru") : QString();
		if (next.isEmpty()) settings.remove(side_key(deck));
		else settings.setValue(side_key(deck), next);
		read_sides();
		name_sides();
		apply_crossfader();
	}
	void name_sides() {
		if (!left_side) return;
		QStringList on[2];
		for (int i = 0; i < decks.size(); ++i) {
			const int side = side_of(i);
			if (side != THRU) on[side] << QString(QChar(QLatin1Char(char('A' + i))));
			const bool chosen = i < chosen_sides.size() && !chosen_sides[i].isEmpty();
			const QString word = side == LEFT ? snurra_dj::tr("left") : side == RIGHT ? snurra_dj::tr("right") : snurra_dj::tr("thru");
			/* The deck's letter first: a loaded deck shows its track, not
			 * its name, and decks can be arranged in any order. */
			const QString letter(QChar(QLatin1Char(char('A' + i))));
			/* On a phone two decks share 317, and this a row with another
			 * button: short there, which end it is said at the fader's. */
			decks[i]->side->setText(chosen ? snurra_dj::tr("%1: %2").arg(letter, word)
			                        : layout.touch() ? snurra_dj::tr("%1: auto").arg(letter)
			                                         : snurra_dj::tr("%1: %2 (default)").arg(letter, word));
		}
		left_side->setText(on[LEFT].join(QLatin1Char(' ')));
		right_side->setText(on[RIGHT].join(QLatin1Char(' ')));
	}
	/*
	 * Where the decks sit (sec 3f: the layout of the controller in front of
	 * the person): by default two to a row, A and B above C and D; or as
	 * the person arranged them -- `decks/arrangement`, letters in order, a
	 * "/" between rows: "C A B D" as many four-deck controllers lay them
	 * out. Only an arrangement chosen is written.
	 */
	/*
	 * Four decks on a phone show two at a time (project.md
	 * #decks-against-market): A or C on the left, B or D on the right, as
	 * a four-deck controller's deck buttons switch each side -- 1 and 3,
	 * 2 and 4 -- so any deck on one side mixes with any on the other.
	 * Four at once halved each deck's height, the cues' pads a few
	 * pixels high, where each was laid out for a finger. `behind[side]`
	 * is whether the side shows its second deck.
	 */
	bool behind[2] = { false, false };
	bool layered() const { return layout.touch() && decks.size() > 2; }
	bool deck_shown(int i) const {
		if (!layered() || (i ^ 2) >= decks.size()) return true;
		return (i >= 2) == behind[i & 1];
	}
	void bring_forward(int deck) {
		if (deck < 0 || deck >= decks.size() || !layered()) return;
		behind[deck & 1] = deck >= 2;
		qCInfo(decks_log, "deck %c brought forward on the %s, deck %c behind it", char('A' + deck), deck & 1 ? "right" : "left", char('A' + (deck ^ 2)));
		place_decks();
		/* Laid out while hidden, Qt dropped what it asked of its rows, as
		 * it does a section's (touch_deck): asked again now it shows. */
		for (QWidget *one : decks[deck]->findChildren<QWidget *>())
			if (one->layout()) one->updateGeometry();
		decks[deck]->updateGeometry();
		if (!section.isEmpty()) show_section(section);
	}
	void place_decks() {
		for (dj_deck *deck : decks) grid->removeWidget(deck);
		if (mixer) grid->removeWidget(mixer);
		/* On a phone with four, the two shown side by side, the others
		 * hidden behind them, each with its button to the one behind. */
		for (int i = 0; i < decks.size(); ++i) {
			dj_deck *deck = decks[i];
			const int partner = i ^ 2;
			const bool pair = layered() && partner < decks.size();
			/* Hidden behind, or shown where it was hidden: a deck of a view
			 * not yet shown is left to show with it, as before. */
			if (!deck_shown(i)) deck->hide();
			else if (deck->isHidden()) deck->show();
			deck->layer->setVisible(pair);
			if (!pair) continue;
			const QString letter(QChar(QLatin1Char(char('A' + partner))));
			deck->layer->setText(letter);
			deck->layer->setAccessibleName(snurra_dj::tr("Show deck %1 here").arg(letter));
			deck->layer->setToolTip(snurra_dj::tr("Deck %1 in this place, deck %2 behind it, as a four-deck controller's deck button")
			                                .arg(letter, QString(QChar(QLatin1Char(char('A' + i))))));
		}
		if (layered()) {
			for (int i = 0; i < decks.size(); ++i) grid->addWidget(decks[i], deck_shown(i) ? 0 : 1, i & 1);
			for (int row = 0; row < 4; ++row) grid->setRowStretch(row, row == 0 ? 1 : 0);
			for (int column = 0; column < 5; ++column) grid->setColumnStretch(column, column < 2 ? 1 : 0);
			if (mixer) grid->addWidget(mixer, 0, 2);
			return;
		}
		/* Where each goes, then the mixer between the left decks and the
		 * right, as Traktor's: the decks right of centre one over. */
		struct at_t {
			dj_deck *deck;
			int row, column;
		};
		QList<at_t> at;
		const QString chosen = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/arrangement")).toString();
		QList<QStringList> rows;
		for (const QString &row : chosen.split(QLatin1Char('/'), Qt::SkipEmptyParts)) rows << row.split(QLatin1Char(' '), Qt::SkipEmptyParts);
		QList<bool> placed(decks.size(), false);
		int row_at = 0, columns_used = 0;
		for (const QStringList &row : rows) {
			int column = 0;
			for (const QString &letter : row) {
				const int i = letter.isEmpty() ? -1 : letter.at(0).toUpper().unicode() - 'A';
				if (i < 0 || i >= decks.size() || placed[i]) continue;
				at << at_t{ decks[i], row_at, column++ };
				placed[i] = true;
			}
			columns_used = std::max(columns_used, column);
			if (column > 0) ++row_at;
		}
		/* Unnamed decks -- none arranged, or two decks of a four-deck
		 * arrangement -- two to a row after them. */
		int column = 0;
		for (int i = 0; i < decks.size(); ++i) {
			if (placed[i]) continue;
			at << at_t{ decks[i], row_at, column };
			columns_used = std::max(columns_used, column + 1);
			if (++column == 2) {
				column = 0;
				++row_at;
			}
		}
		const int rows_used = row_at + (column > 0 ? 1 : 0);
		/* Between the decks, unless the layout puts it apart (its own slot,
		 * layout.h): then the decks close up, left and right as before. */
		const bool between = mixer && !mixer_apart;
		const int middle = (columns_used + 1) / 2;
		for (const at_t &one : at) grid->addWidget(one.deck, one.row, between && one.column >= middle ? one.column + 1 : one.column);
		if (mixer) {
			if (between) grid->addWidget(mixer, 0, middle, std::max(1, rows_used), 1);
			std::vector<int> order;
			for (int row = rows_used - 1; row >= 0; --row)
				for (const at_t &one : at)
					if (one.row == row && one.column < middle) order.push_back(decks.indexOf(one.deck));
			for (int row = 0; row < rows_used; ++row)
				for (const at_t &one : at)
					if (one.row == row && one.column >= middle) order.push_back(decks.indexOf(one.deck));
			mixer->set_order(order);
		}
		for (int row = 0; row < 4; ++row) grid->setRowStretch(row, row < rows_used ? 1 : 0);
		/* And the columns alike: unstretched, a loaded deck's tile gave way
		 * to an empty deck's text, and on a phone deck A had a quarter of
		 * the width, its EQ cut off after "lo". The mixer's column takes
		 * what it needs and no more. */
		for (int column = 0; column < 5; ++column)
			grid->setColumnStretch(column, between && column == middle ? 0 : column < columns_used + (between ? 1 : 0) ? 1 : 0);
	}
	/* What a deck syncs to: another deck playing, else another loaded. */
	snurra_tile *other_than(int deck) const {
		for (int pass = 0; pass < 2; ++pass)
			for (int i = 0; i < decks.size(); ++i)
				if (i != deck && decks[i]->tile && (pass == 1 || decks[i]->tile->playing())) return decks[i]->tile;
		return nullptr;
	}
	/* The sync's lead (Traktor's and rekordbox's MASTER): the deck it is
	 * locked on, while that holds a tune; else the one heard most with a
	 * beat (mark_matches); -1 none. Shown on every head. */
	int locked_lead = -1;
	QPointer<snurra_tile> heard_lead;
	int sync_lead() const {
		if (locked_lead >= 0 && locked_lead < decks.size() && decks[locked_lead]->tile) return locked_lead;
		for (int i = 0; i < decks.size(); ++i)
			if (heard_lead && decks[i]->tile == heard_lead) return i;
		return -1;
	}
	/* What deck `deck`'s sync goes to: the lead, where that is another;
	 * the lead itself, or no lead, to the first other playing, else the
	 * first other loaded, as before there was a lead. */
	snurra_tile *sync_target(int deck) const {
		const int lead = sync_lead();
		if (lead >= 0 && lead != deck) return decks[lead]->tile;
		return other_than(deck);
	}
	void lock_lead(int deck) {
		locked_lead = deck >= 0 && deck < decks.size() ? deck : -1;
		qCInfo(decks_log, "the sync's lead %s", locked_lead < 0 ? "follows the deck heard most" : qPrintable(QStringLiteral("locked on deck %1").arg(QChar(QLatin1Char(char('A' + locked_lead))))));
		show_lead();
	}
	void show_lead() {
		const int lead = sync_lead();
		const bool locked = lead >= 0 && lead == locked_lead;
		for (dj_deck *deck : decks)
			if (deck->head) {
				deck->head->set_sync_lead(lead, locked);
				deck->head->set_leader(lead >= 0 ? decks[lead]->tile.data() : heard_lead.data());
			}
	}
	void unload(int i) {
		dj_deck *deck = decks[i];
		if (score && i < int(score->on_deck.size())) score->on_deck[size_t(i)] = -1;
		deck->unfold->hide();
		deck->out->hide();
		deck->listen->setMenu(nullptr);
		deck->drop_next();
		deck->next_none = false;
		if (!deck->tile) return;
		snurra_tile *tile = deck->tile;
		deck->tile = nullptr;
		deck->head->set_tile(nullptr);
		deck->effects->bind(nullptr);
		deck->name.clear();
		/* The window's alone: all of them would take Qt's own of a widget
		 * going, its styles' with them. */
		tile->disconnect(q);
		tile->deck()->stop_reading();
		/* An echo or a reverb over it rings on as the deck takes its next
		 * track, as a mixer's does: the deck let go of only then. */
		if (tile->deck()->ring_out()) tile->retire_deck_at(snurra_clock_us() + 10000000);
		for (const QString &name : snurra_tile::row_names()) tile->take_row_back(name);
		tile->hide();
		tile->deleteLater();
		deck->empty->show();
	}
	/* A double-click's deck: an empty one, else the one not playing, else
	 * the one the crossfader has quieter. */
	int idle_deck() const {
		for (int i = 0; i < decks.size(); ++i)
			if (!decks[i]->tile) return i;
		for (int i = 0; i < decks.size(); ++i)
			if (!decks[i]->tile->playing()) return i;
		return position > 0 ? 0 : 1;
	}
};

/* ---- the deck view on the wire --------------------------------------- */

using namespace snurra_wire::timing;

void snurra_dj_private::watch(QLocalSocket *socket) {
	auto buffer = std::make_shared<QByteArray>();
	QObject::connect(socket, &QLocalSocket::readyRead, q, [this, socket, buffer] {
		buffer->append(socket->readAll());
		for (const snurra_wire::message &m : snurra_wire::decode(*buffer)) handle(socket, m);
	});
	QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
}

void snurra_dj_private::send(QLocalSocket *socket, const snurra_wire::message &m) {
	if (socket && socket->state() == QLocalSocket::ConnectedState) socket->write(snurra_wire::encode(m));
}

void snurra_dj_private::handle(QLocalSocket *socket, const snurra_wire::message &m) {
	switch (m.type) {
	case snurra_wire::WHERE: {
		/* Where it is, and that it is a deck view: how many decks. */
		snurra_wire::message here;
		here.type = snurra_wire::HERE;
		here.frame = q->window()->isVisible() ? q->window()->frameGeometry() : QRect();
		here.path = path;
		here.index = int(decks.size());
		here.time = qint64(listeners.size());
		send(socket, here);
		break;
	}
	case snurra_wire::OFFER:
		take(socket, m);
		break;
	case snurra_wire::COMMIT:
		fade_in(m.token, m.time, m.fade);
		break;
	case snurra_wire::ABORT: {
		/* The giver plays on: what was taken goes, never having sounded. */
		const QPointer<snurra_tile> tile = taking.value(m.token).tile;
		end_take(m.token);
		for (int i = 0; i < decks.size(); ++i)
			if (tile && decks[i]->tile == tile) unload(i);
		break;
	}
	case snurra_wire::READY:
		complete_give(socket, m);
		break;
	case snurra_wire::LISTEN:
		plug_remote(chosen_listener, m.path, m.index);
		break;
	case snurra_wire::RELEASE:
		/* As a deck's title dragged out to `frame`'s corner, or its
		 * "Into a window". */
		to_window(m.index, m.frame.topLeft());
		break;
	case snurra_wire::ADOPT: {
		/* The window started to take a deck asks for it by its token. */
		const auto it = giving.find(m.token);
		if (it == giving.end()) break;
		const int deck = it->deck;
		if (it->expiry) it->expiry->deleteLater();
		giving.erase(it);
		offer(socket, m.token, deck);
		break;
	}
	case snurra_wire::PLAY:
		/* From a window following the player: its play and pause. */
		if (m.index < 0) play_score(m.time != 0);
		break;
	case snurra_wire::SEEK:
		/* And its seek, to a time on the player's timeline. */
		if (m.index < 0 && score) seek_score(snurra_us_to_frames(std::max<qint64>(0, m.time), engine->rate()));
		break;
	case snurra_wire::CHANGE:
		take_change(m.states);
		break;
	case snurra_wire::FOLLOW: {
		last_follow_us = snurra_clock_us();
		/* The player unfolded here, for a window showing it (sec 3f):
		 * its tracks as they stand -- what a hand has changed on a deck
		 * now in the track it holds, as keep_moves would write it -- and
		 * where it is. None unfolded, no tracks. */
		snurra_wire::message is;
		is.type = snurra_wire::FOLLOWING;
		is.index = 0;   /* its bits below; the wire's -1 would say all three */
		/* "player" presses: a window seeing the count rise comes forward. */
		is.deck = raise_count;
		if (score) {
			for (snurra_tile_state &one : set_now()) {
				one.playing = false;
				is.states << one;
			}
			const qint64 at = snurra_clock_us();
			is.time = snurra_frames_to_us(score_time(at), engine->rate());
			is.started = at;
			is.index = score->playing ? 1 : 0;
		}
		/* Where these decks are on screen, and whether in front: a window
		 * following them behind it draws nothing (the holder, 2026-11-25:
		 * "stop redrawing the player if it's behind the decks window or
		 * minimized"). */
		is.frame = q->window()->frameGeometry();
		if (q->window()->isActiveWindow()) is.index |= 2;
		if (!score && player_to_window) is.index |= 4;
		send(socket, is);
		break;
	}
	case snurra_wire::STATUS: {
		/* Each deck's tile, its deck as its column; an empty deck none. */
		snurra_wire::message status;
		status.type = snurra_wire::STATUS_IS;
		for (int i = 0; i < decks.size(); ++i)
			if (decks[i]->tile) {
				snurra_tile_state state = decks[i]->tile->state();
				state.row = 0;
				state.column = i;
				status.states << state;
			}
		status.path = path;
		status.index = int(decks.size());
		status.started = last_started;
		status.stopped = last_stopped;
		send(socket, status);
		break;
	}
	default:
		break;
	}
}

int snurra_dj_private::deck_at(const QPoint &global) const {
	for (int i = 0; i < decks.size(); ++i)
		if (decks[i]->isVisible() && QRect(decks[i]->mapToGlobal(QPoint(0, 0)), decks[i]->size()).contains(global)) return i;
	return -1;
}

void snurra_dj_private::take(QLocalSocket *socket, const snurra_wire::message &m) {
	if (m.states.isEmpty()) return;
	if (!engine) engine = snurra_shared_engine();
	/* Onto the deck meant, else the one let go over, else an idle one. */
	int deck = m.deck >= 0 && m.deck < decks.size() ? int(m.deck) : -1;
	if (deck < 0 && m.frame.isValid()) deck = deck_at(m.frame.topLeft());
	if (deck < 0) deck = idle_deck();
	/* One tile as it is; several -- a whole player -- as one tile holding
	 * them, standing where the group stands (snurra_player_state). */
	snurra_tile_state state;
	if (m.states.size() == 1) {
		state = m.states.first();
	} else {
		state = snurra_player_state(std::vector<snurra_tile_state>(m.states.begin(), m.states.end()), engine->rate());
	}
	state.row = 0;
	state.column = 0;
	state.controls = true;
	unload(deck);
	snurra_tile *tile = snurra_tile::embedded(*engine, state, nullptr, decks[deck], nullptr, true);
	install(deck, tile, state.player.empty() ? snurra_title_of(state.source) : state.source);

	const QString token = m.token;
	taking_t pending;
	pending.socket = socket;
	pending.tile = tile;
	pending.since = snurra_clock_us();
	pending.timer = new QTimer(q);
	pending.timer->setInterval(2);
	QObject::connect(pending.timer, &QTimer::timeout, q, [this, token] { check_ready(token); });
	pending.timer->start();
	taking.insert(token, pending);
	/* A giver gone without a word: what was taken fades in on its own. */
	if (socket)
		QObject::connect(socket, &QLocalSocket::disconnected, q,
		                 [this, token] { fade_in(token, snurra_clock_us(), CROSSFADE_US); });
	check_ready(token);
}

void snurra_dj_private::check_ready(const QString &token) {
	auto it = taking.find(token);
	if (it == taking.end() || it->ready) return;
	const bool in_step = !it->tile || it->tile->deck()->locked();
	if (!in_step && snurra_clock_us() - it->since < qint64(IN_STEP_WAIT_MS) * 1000) return;
	it->ready = true;
	it->timer->stop();
	QObject::disconnect(it->timer, nullptr, q, nullptr);
	QObject::connect(it->timer, &QTimer::timeout, q, [this, token] { fade_in(token, snurra_clock_us(), CROSSFADE_US); });
	it->timer->setSingleShot(true);
	it->timer->start(COMMIT_WAIT_MS);
	const qint64 period_us = qint64(engine->period()) * 1000000 / engine->rate();
	snurra_wire::message ready;
	ready.type = snurra_wire::READY;
	ready.token = token;
	ready.time = snurra_clock_us() + engine->latency_us() + period_us + COMMIT_MARGIN_US;
	/* Where to find these decks: a window that gave its player whole
	 * goes on showing it from here (follow). */
	ready.path = path;
	send(it->socket, ready);
}

void snurra_dj_private::fade_in(const QString &token, qint64 start_us, qint64 length_us) {
	const auto it = taking.constFind(token);
	if (it == taking.constEnd()) return;
	if (it->tile) it->tile->deck()->fade(start_us, length_us, 0, 1);
	/* A player handed over -- asked for from a window, or dropped whole
	 * on a deck: across the decks once the fade is over, the deck view
	 * being a view of it (sec 3f; with no Unfold on screen since
	 * 2026-11-24, it unfolds by itself). */
	if (it->tile && !it->tile->state().player.empty() && (token == adopted || unfold_on_arrival)) {
		if (token == adopted) adopted.clear();
		const QPointer<snurra_tile> tile = it->tile;
		const int wait_ms = int(std::max<qint64>(0, start_us + length_us - snurra_clock_us()) / 1000) + 50;
		QTimer::singleShot(wait_ms, q, [this, tile] {
			for (int deck = 0; deck < decks.size(); ++deck)
				if (tile && decks[deck]->tile == tile) unfold(deck);
		});
	}
	last_started = start_us;
	last_stopped = start_us + length_us;
	end_take(token);
}

void snurra_dj_private::end_take(const QString &token) {
	const taking_t pending = taking.take(token);
	if (pending.timer) pending.timer->deleteLater();
}

/*
 * The way back from the decks to a window (the holder, 2026-11-20: the
 * views "switched between and/or combined effortlessly"): what deck
 * `deck` holds into a window of its own; where it is one deck of a player
 * unfolded, the player gathered back first (fold), so the window gets the
 * player whole -- its tracks as tiles -- not one of its tracks torn out.
 */
void snurra_dj_private::to_window(int deck, const QPoint &at) {
	if (deck >= 0 && deck < decks.size() && decks[deck]->unfolded && fold()) {
		deck = 0;
		player_to_window = true;
	}
	release(deck, at);
}

void snurra_dj_private::release(int deck, const QPoint &at) {
	if (deck < 0 || deck >= decks.size() || !decks[deck]->tile) return;
	/* A new window takes it: it starts, connects back and asks for it by
	 * the token (ADOPT); the deck plays on here until it says READY. */
	const QString token = QUuid::createUuid().toString(QUuid::WithoutBraces);
	giving_t placeholder;
	placeholder.deck = deck;
	placeholder.expiry = new QTimer(q);
	placeholder.expiry->setSingleShot(true);
	QObject::connect(placeholder.expiry, &QTimer::timeout, q, [this, token] { abort_give(token); });
	placeholder.expiry->start(ADOPT_WAIT_MS);
	giving.insert(token, placeholder);
	QProcess::startDetached(QCoreApplication::applicationFilePath(),
	                        { QStringLiteral("--adopt"), path, QStringLiteral("--token"), token, QStringLiteral("--index"),
	                          QString::number(deck), QStringLiteral("--at"), QStringLiteral("%1,%2").arg(at.x()).arg(at.y()) });
}

void snurra_dj_private::offer(QLocalSocket *socket, const QString &token, int deck) {
	if (deck < 0 || deck >= decks.size() || !decks[deck]->tile) return;
	snurra_wire::message m;
	m.type = snurra_wire::OFFER;
	m.token = token;
	snurra_tile_state state = decks[deck]->tile->state();
	state.row = 0;
	state.column = 0;
	m.states << state;
	giving_t give;
	give.socket = socket;
	give.deck = deck;
	give.tile = decks[deck]->tile;
	give.expiry = new QTimer(q);
	give.expiry->setSingleShot(true);
	QObject::connect(give.expiry, &QTimer::timeout, q, [this, token] { abort_give(token); });
	give.expiry->start(READY_WAIT_MS);
	giving.insert(token, give);
	send(socket, m);
}

void snurra_dj_private::complete_give(QLocalSocket *socket, const snurra_wire::message &ready) {
	const auto it = giving.find(ready.token);
	if (it == giving.end()) return;
	const giving_t give = it.value();
	giving.erase(it);
	if (give.expiry) give.expiry->deleteLater();
	if (give.deck < 0 || give.deck >= decks.size() || !decks[give.deck]->tile) return;
	/* Another tune loaded on the deck since the offer: that one stays, and
	 * the window that took the old one is told it is not given -- else the
	 * new one was faded and taken away while the window played the old. */
	if (decks[give.deck]->tile != give.tile) {
		qCInfo(decks_log, "deck %d has another tune than the one offered to a window: not given", give.deck + 1);
		snurra_wire::message abort;
		abort.type = snurra_wire::ABORT;
		abort.token = ready.token;
		send(socket, abort);
		return;
	}
	/* As a window gives (snurra_node::complete_give): out over the same
	 * stretch the taker comes in, the deck sounding on through it. */
	snurra_tile *tile = decks[give.deck]->tile;
	const qint64 period_us = qint64(engine->period()) * 1000000 / engine->rate();
	const qint64 start = qMax(ready.time, snurra_clock_us() + engine->latency_us() + period_us + COMMIT_MARGIN_US);
	if (tile->playing()) {
		tile->deck()->fade(start, CROSSFADE_US, tile->deck()->fade_at(start), 0);
		tile->retire_deck_at(start + CROSSFADE_US + period_us);
	} else {
		tile->retire_deck_at(0);
	}
	detach(give.deck);
	snurra_wire::message commit;
	commit.type = snurra_wire::COMMIT;
	commit.token = ready.token;
	commit.time = start;
	commit.fade = CROSSFADE_US;
	send(socket, commit);
	if (socket) socket->flush();
}

void snurra_dj_private::abort_give(const QString &token) {
	const auto it = giving.find(token);
	if (it == giving.end()) return;
	const giving_t give = it.value();
	giving.erase(it);
	if (give.expiry) give.expiry->deleteLater();
	snurra_wire::message abort;
	abort.type = snurra_wire::ABORT;
	abort.token = token;
	send(give.socket, abort);
}

/*
 * A player unfolded across the decks (project.md sec 3f, step 4): its
 * tracks seated on channels (snurra_timeline::seat), channel c on deck c,
 * and conducted on the shared clock -- each loaded on its deck and
 * started a lead ahead of its moment, its crossfades the deck's fade, the
 * next one cued on a deck once its track there has ended. The decks'
 * play and seek are the player's (set_grouped), and a hand on a deck's
 * fader takes it out of the automation while held. The crossfader is left
 * to the hand.
 */
bool snurra_dj_private::unfold(int deck) {
	if (deck < 0 || deck >= decks.size() || !decks[deck]->tile) return false;
	return unfold_player(decks[deck]->tile->state(), deck);
}

bool snurra_dj_private::unfold_player(const snurra_tile_state &outer, int deck, int first_on) {
	snurra_tile *holder = deck >= 0 ? decks[deck]->tile.data() : nullptr;
	if (outer.player.empty()) return false;
	if (!engine) engine = snurra_shared_engine();
	const int rate = engine->rate();
	auto made = std::make_unique<score_t>();
	made->timeline = snurra_timeline_from(outer.player, rate, &made->states);
	made->ridden.resize(made->states.size());
	made->crossed.resize(made->states.size());
	const snurra_timeline::seating seated = made->timeline.seat();
	if (seated.channels > 4) return false;
	if (seated.channels > decks.size()) q->set_deck_count(4);
	end_score();
	const size_t tracks = made->states.size();
	made->channel = seated.channel;
	if (first_on > 0 && first_on < decks.size() && !made->channel.empty()) {
		const int swapped = made->channel[0];
		for (int &channel : made->channel) channel = channel == swapped ? first_on : channel == first_on ? swapped : channel;
	}
	for (size_t i = 0; i < tracks; ++i) {
		made->start.push_back(made->timeline.start(int(i)));
		made->end.push_back(made->timeline.end(int(i)));
		const int before = made->timeline.tracks[i].follows;
		const int after = made->timeline.follower(int(i));
		made->in.push_back(before >= 0 && !made->states[i].hand_faded ? made->timeline.overlap(before) : 0);
		made->out.push_back(after >= 0 && !made->states[size_t(after)].hand_faded ? made->timeline.overlap(int(i)) : 0);
	}
	made->started.assign(tracks, false);
	made->stage.assign(tracks, -1);
	made->on_deck.assign(size_t(decks.size()), -1);
	made->held.assign(size_t(decks.size()), false);
	made->rides.assign(size_t(decks.size()), score_t::ride_t{});

	/* Over in step: the decks start a lead from now where the player is
	 * then, and the deck that held it stops on that frame. */
	const qint64 now = snurra_clock_us();
	const qint64 period_us = qint64(engine->period()) * 1000000 / rate;
	/* As long as the decks' tiles take to make, and no hurry: the one that
	 * held it plays on till then. A tenth of a second was too short on a
	 * busy machine, 200 ms to make two, and the rest was silence
	 * (2026-12-17). */
	const qint64 at = now + engine->latency_us() + period_us + 500000;
	const int64_t time = snurra_us_to_frames(outer.playing ? outer.position_now(at) : outer.position_us, rate);
	if (outer.playing && holder) {
		/* On the one frame: the decks start there at their full, with the
		 * very samples it would have gone on with. Faded out over theirs,
		 * it was heard twice, 6 dB up. */
		holder->deck()->fade(at, 0, 1, 0);
		holder->retire_deck_at(at + period_us);
		detach(deck);
	} else if (deck >= 0) {
		unload(deck);
	}
	forget_drawn("another player on the decks");
	score = std::move(made);
	player_to_window = false;
	score->playing = outer.playing;
	int channels = 0;
	for (int channel : score->channel) channels = std::max(channels, channel + 1);
	set_view->set_channels(channels);
	show_set(true);
	place(time, at);
	score->timer = new QTimer(q);
	score->timer->setInterval(20);
	QObject::connect(score->timer, &QTimer::timeout, q, [this] { conduct(); });
	score->timer->start();
	return true;
}

/*
 * The other way (sec 3f): the conducted decks folded back into one deck
 * holding the player -- as edited, its rides in its envelopes -- standing
 * where the player stands, crossing over on the shared clock as unfold
 * did. From there a pull out of the window takes the player whole, and
 * an empty window unpacks it into tiles again.
 */
/* The unfolded player's tracks as they stand: what a hand has changed on
 * a deck -- its EQ, tempo, key lock and key -- in the track it holds, as
 * keep_moves would write it. None unfolded, none. */
std::vector<snurra_tile_state> snurra_dj_private::set_now() const {
	if (!score) return {};
	std::vector<snurra_tile_state> now = score->states;
	for (int deck = 0; deck < decks.size() && deck < int(score->on_deck.size()); ++deck) {
		const int track = score->on_deck[size_t(deck)];
		if (track < 0 || !decks[deck]->tile) continue;
		const snurra_tile_state held = decks[deck]->tile->state();
		snurra_tile_state &kept = now[size_t(track)];
		kept.eq = held.eq;
		kept.tempo = held.tempo;
		kept.key_lock = held.key_lock;
		kept.key_shift = held.key_shift;
	}
	for (int track : score->on_deck)
		if (track >= 0) write_ride(track, now);
	return now;
}

/* A conducted deck's fader over its track's own level: 1 untouched. */
double snurra_dj_private::fader_over_level(int deck) const {
	const int track = score->on_deck[size_t(deck)];
	return double(decks[deck]->tile->level()) / std::max(1, score->states[size_t(track)].level);
}

/* The frame a fader moved now is heard from: what is rendered next, the
 * output's latency on from what is heard. */
int64_t snurra_dj_private::frame_moved(int deck) const {
	const snurra_deck *sound = decks[deck]->tile->deck();
	return sound->position_at(snurra_clock_us() + (decks[deck]->tile->playing() ? engine->latency_us() : 0));
}

/*
 * What the hands did with `track`'s fader, into `states` (sec 3f, step
 * 5), so the set holds what was heard: a render of it, or the player
 * folded. A fader pulled to nothing while the next track sounded ends the
 * track there (the holder, 2026-12-10: "cut the silent tail"): the two
 * overlap from where the next came in to where the hand let this one fall
 * silent. Their gains over it are then both envelopes' -- the automation's
 * as it was heard, under the hand -- and the train fades them no more
 * (hand_faded). Only where the train can say it, at most half of either;
 * else the silence stays in the envelope. True where it was cut.
 */
bool snurra_dj_private::write_ride(int track, std::vector<snurra_tile_state> &states) const {
	const size_t i = size_t(track);
	const int rate = engine->rate();
	snurra_ride ride = score->ridden[i];
	const int deck = score->channel[i];
	/* From here on, the fader as it stands. */
	if (deck < decks.size() && decks[deck]->tile && score->on_deck[size_t(deck)] == track && !score->held[size_t(deck)])
		ride.at(frame_moved(deck), fader_over_level(deck));
	if (ride.empty()) return false;
	const snurra_timeline_track &one = score->timeline.tracks[i];
	const int next = score->timeline.follower(track);
	int64_t silent = 0;
	if (next >= 0 && score->started[size_t(next)] && !states[size_t(next)].hand_faded && ride.silent_from(silent)) {
		const size_t n = size_t(next);
		const double tempo = one.tempo;
		snurra_timeline_track cut = one;
		cut.length = silent - one.offset;
		const int64_t length = cut.length > 0 ? snurra_timeline::length_out(cut) : 0;
		const int64_t came_in = score->start[n] - score->start[i];
		const int64_t crossing = length - came_in;
		const int64_t room = std::min(length / 2, snurra_timeline::length_out(score->timeline.tracks[n]) / 2);
		if (came_in > 0 && crossing > 0 && crossing <= room) {
			constexpr int STEPS = 24;   /* along a quarter circle, to a two-thousandth */
			const double out = double(score->out[i]);
			const double out_from = double(score->end[i] - score->start[i]) - out;
			std::vector<int64_t> frames = ride.frames();
			for (int k = 0; k <= STEPS; ++k)
				frames.push_back(one.offset + std::llround((double(came_in) + double(crossing) * k / STEPS) * tempo));
			frames.erase(std::remove_if(frames.begin(), frames.end(), [silent](int64_t frame) { return frame > silent; }), frames.end());
			snurra_shape_level(states[i], [&](double frame) {
				const double into = (frame - double(one.offset)) / tempo - out_from;
				return ride.gain_at(frame) * (out > 0 && into > 0 ? std::cos(std::min(1.0, into / out) * M_PI_2) : 1.0);
			}, frames, rate);
			states[i].end_us = states[i].duration_us = states[i].from_us + snurra_frames_to_us(cut.length, rate);
			const snurra_timeline_track &after = score->timeline.tracks[n];
			const double in = double(score->in[n]);
			frames.clear();
			for (int k = 0; in > 0 && k <= STEPS; ++k) frames.push_back(after.offset + std::llround(in * k / STEPS * after.tempo));
			snurra_shape_level(states[n], [&](double frame) {
				return in > 0 ? std::sin(std::clamp((frame - double(after.offset)) / after.tempo / in, 0.0, 1.0) * M_PI_2) : 1.0;
			}, frames, rate);
			states[n].overlap_us = snurra_frames_to_us(crossing, rate);
			states[n].hand_faded = true;
			return true;
		}
	}
	snurra_shape_level(states[i], [&ride](double frame) { return ride.gain_at(frame); }, ride.frames(), rate);
	return false;
}

/*
 * The desk the unfolded player plays through, for a render of it: each
 * deck's side of the crossfader and its effect, which stay as its tracks
 * change, and on the track a deck holds its gain knob and its filter,
 * which the next one loaded there begins without.
 */
snurra_desk snurra_dj_private::desk_now() const {
	snurra_desk desk;
	if (engine) desk.master = engine->master_effect();
#ifdef CONFIG_SNURRA_FOLLOWERS
	if (rack) desk.followers = rack->for_render();
#endif
	desk.colour = std::max(0, snurra_tile::chosen_colour());
	if (!score) return desk;
	for (int deck = 0; deck < decks.size(); ++deck)
		desk.effects.push_back(decks[deck]->tile ? decks[deck]->tile->deck()->effect() : snurra_fx_settings{});
	for (size_t i = 0; i < score->states.size(); ++i) {
		snurra_desk::track_t on;
		on.channel = score->channel[i];
		/* The crossfader as it was while the track played, and as it
		 * stands for what has not. */
		on.gain = on.channel < decks.size() ? crossfader_gain(on.channel) : 1.0f;
		if (score->crossed[i].played()) {
			on.crossfader = score->crossed[i];
			if (score->on_deck[size_t(on.channel)] == int(i)) on.crossfader.at(frame_moved(on.channel), double(on.gain));
			on.gain = 1;
		}
		if (on.channel < int(score->on_deck.size()) && score->on_deck[size_t(on.channel)] == int(i))
			if (const snurra_tile *held = decks[on.channel]->tile) {
				on.gain *= std::pow(10.0f, held->gain_db() / 20);
				on.filter = held->filter();
			}
		/* As its deck brought its tone to another's; one not played yet on a
		 * deck that does so, as it will be. */
		if (const auto toned = score->toned.constFind(int(i)); toned != score->toned.cend()) std::copy(toned->begin(), toned->end(), on.tone);
		else on.even = !score->started[i] && on.channel < decks.size() && decks[on.channel]->evened->isChecked();
		desk.tracks.push_back(on);
	}
	return desk;
}

bool snurra_dj::render_set(const QString &to) {
	std::vector<snurra_tile_state> set = d->set_now();
	if (set.empty()) return false;
	for (snurra_tile_state &one : set) one.playing = false;
	if (!d->engine) d->engine = snurra_shared_engine();
	snurra_render_asked(this, set, d->engine->master_settings(), d->engine->rate(), QFileInfo(set.front().source).completeBaseName(),
	                    d->desk_now(), to);
	return true;
}

bool snurra_dj_private::fold() {
	if (!score || score->states.empty()) return false;
	const int rate = engine->rate();
	const qint64 now = snurra_clock_us();
	const qint64 period_us = qint64(engine->period()) * 1000000 / rate;
	const qint64 at = now + engine->latency_us() + period_us + 100000;
	const bool playing = score->playing;
	const int64_t time = score_time(at);
	snurra_tile_state holder;
	holder.player = score->states;
	holder.source = QObject::tr("%n tracks", nullptr, int(score->states.size()));
	int64_t length = 0;
	for (int64_t end : score->end) length = std::max(length, end);
	holder.duration_us = snurra_frames_to_us(length, rate);
	holder.position_us = snurra_frames_to_us(time, rate);
	holder.sampled_at_us = at;
	holder.playing = playing;
	holder.controls = true;
	for (int deck = 0; deck < decks.size(); ++deck) keep_moves(deck);
	holder.player = score->states;
	length = 0;
	for (int64_t end : score->end) length = std::max(length, end);
	holder.duration_us = snurra_frames_to_us(length, rate);
	/* Out over the moment the folded deck comes in. */
	for (int deck = 0; deck < decks.size(); ++deck) {
		if (deck >= int(score->on_deck.size()) || score->on_deck[size_t(deck)] < 0 || !decks[deck]->tile) continue;
		snurra_tile *tile = decks[deck]->tile;
		if (tile->playing()) {
			tile->deck()->fade(at, CROSSFADE_US, tile->deck()->fade_at(at), 0);
			tile->retire_deck_at(at + CROSSFADE_US + period_us);
			detach(deck);
		} else {
			unload(deck);
		}
	}
	/* Deck A may hold a tune outside the score -- paused there while the
	 * mix seated its first channel on another deck: the folded player
	 * takes its place, so it goes as the score's do, not left beneath it. */
	if (snurra_tile *left = decks[0]->tile) {
		qCInfo(decks_log, "deck 1 held a tune outside the mix: it makes way for the folded player");
		if (left->playing()) {
			left->deck()->fade(at, CROSSFADE_US, left->deck()->fade_at(at), 0);
			left->retire_deck_at(at + CROSSFADE_US + period_us);
			detach(0);
		} else {
			unload(0);
		}
	}
	end_score();
	snurra_tile *tile = snurra_tile::embedded(*engine, holder, nullptr, decks[0], nullptr, playing);
	if (playing) tile->deck()->fade(at, CROSSFADE_US, 0, 1);
	install(0, tile, holder.source);
	return true;
}

/* The tempo that puts a tune of `own` BPM in step with `heard`, at half or
 * double time too, however far that is (the holder, 2026-12-19: "eliminate
 * the limits on pitch/speed up and down when automixing"; it was as recorded
 * from 6 % off); as recorded where either is not known. */
static double matching_tempo(double heard, double own) {
	if (heard <= 0 || own <= 0) return 1;
	double tempo = heard / own;
	for (const double octave : { 2.0, 0.5 })
		if (std::abs(std::log2(tempo * octave)) < std::abs(std::log2(tempo))) tempo *= octave;
	return tempo;
}

/* A tune cued, its beats found since the list was read: in tempo with the
 * one before, and the crossing on their bars -- while there is time. */
void snurra_dj_private::match_cued(int64_t time) {
	if (!score->match) return;
	for (int deck = 0; deck < decks.size() && deck < int(score->on_deck.size()); ++deck) {
		const int track = score->on_deck[size_t(deck)];
		snurra_tile *tile = decks[deck]->tile;
		if (track < 0 || !tile || score->started[size_t(track)] || score->matched[size_t(track)] || !tile->beats().valid()) continue;
		const int before = score->timeline.tracks[size_t(track)].follows;
		if (before < 0) continue;
		const int other = score->channel[size_t(before)];
		const snurra_tile *sounding = other < decks.size() && score->on_deck[size_t(other)] == before ? decks[other]->tile.data() : nullptr;
		if (!sounding || !sounding->beats().valid()) continue;
		score->matched[size_t(track)] = true;
		if (score->start[size_t(track)] - time < snurra_us_to_frames(3000000, engine->rate())) continue;
		snurra_tile_state &state = score->states[size_t(track)];
		/* A hand's tempo on it, or one known from the list, stands. */
		if (state.tempo == 1 && tile->tempo() == 1) {
			state.tempo = float(matching_tempo(sounding->beats().bpm() * double(sounding->tempo()), tile->beats().bpm()));
			tile->set_tempo(state.tempo);
		}
		retime();
	}
}

/* The list again after its last, crossing into its first as into any
 * other: put on the end of the player as the last one sounds. */
void snurra_dj_private::go_round() {
	if (!score->match || !repeated || !repeated->isChecked() || round.empty() || !score->started.back()) return;
	std::vector<snurra_tile_state> list = round;
	if (shuffled->isChecked()) std::shuffle(list.begin(), list.end(), std::mt19937(std::random_device{}()));
	append(list);
}

/* After the score's last track, alternating its last two channels, each
 * as recorded and put in tempo once it is cued (match_cued): what a hand
 * did to it last time was for then. */
void snurra_dj_private::append(const std::vector<snurra_tile_state> &list) {
	if (!score || list.empty()) return;
	const size_t had = score->states.size();
	int channel = score->channel.back();
	const int other = had > 1 ? score->channel[had - 2] : channel == 0 ? 1 : 0;
	const int pair[2] = { channel, other == channel ? (channel == 0 ? 1 : 0) : other };
	for (size_t i = 0; i < list.size(); ++i) {
		snurra_tile_state one;
		one.source = list[i].source;
		one.sound = list[i].sound;
		one.audio_track = list[i].audio_track;
		one.duration_us = list[i].duration_us;
		one.from_us = list[i].from_us;
		one.to_us = one.end_us = list[i].to_us;
		one.row = score->states.back().row;
		one.column = score->states.back().column + 1;
		score->states.push_back(one);
		score->channel.push_back(pair[(i + 1) % 2]);
	}
	const size_t now = score->states.size();
	for (std::vector<int64_t> *times : { &score->start, &score->end, &score->in, &score->out }) times->resize(now);
	score->started.resize(now, false);
	score->matched.resize(now, false);
	score->stage.resize(now, -1);
	score->ridden.resize(now);
	score->crossed.resize(now);
	retime();
}

/*
 * The list read, as a train over the decks (mix_list). A tune playing is
 * its first, from where it is and as the hand has it, on its own deck; of
 * two playing the one heard most, the other fading out under it.
 */
void snurra_dj_private::mix(std::vector<snurra_tile_state> list) {
	int first = -1;
	if (!score)
		for (int i = 0; i < decks.size(); ++i)
			if (decks[i]->tile && decks[i]->tile->playing() && decks[i]->tile->state().player.empty()
			    && (first < 0 || decks[i]->tile->deck()->heard_gain() > decks[first]->tile->deck()->heard_gain()))
				first = i;
	if (first >= 0) {
		snurra_tile_state now = decks[first]->tile->state();
		/* The same tune, or the part of a mix it is in. */
		if (!list.empty() && list.front().source == now.source && now.position_us >= list.front().from_us
		    && (list.front().to_us < 0 || now.position_us < list.front().to_us))
			list.erase(list.begin());
		now.row = 0;
		now.lane_start_us = now.offset_us = 0;
		now.overlap_us = -1;
		list.insert(list.begin(), now);
	}
	if (list.empty()) {
		if (automatic) automatic->setChecked(false);
		return;
	}
	round = list;
	const int rate = engine->rate();
	double heard = 0;   /* the tempo the one before is heard at */
	for (size_t i = 0; i < list.size(); ++i) {
		list[i].column = int(i);
		list[i].playing = false;
		snurra_beat_grid grid;
		const double own = snurra_cached_beats(list[i].sound_source(), list[i].audio_track, rate, grid) && grid.valid() ? grid.bpm() : 0;
		if (i == 0 && first >= 0) {
			heard = own * double(list[i].tempo);
			continue;
		}
		const double tempo = matching_tempo(heard, own);
		list[i].tempo = float(tempo);
		heard = own * tempo;
	}
	snurra_tile_state outer;
	outer.player = list;
	outer.playing = true;
	outer.sampled_at_us = snurra_clock_us();
	for (const snurra_tile_state &one : list) outer.duration_us += qint64(double((one.end_us > 0 ? one.end_us : one.duration_us) - one.from_us) / std::max(0.25, double(one.tempo)));
	float gain = 0, filter = 0;
	if (first >= 0) {
		const snurra_tile *tile = decks[first]->tile;
		const snurra_tile_state now = tile->state();
		outer.sampled_at_us = now.sampled_at_us;
		outer.position_us = qint64(double(now.position_us) / std::max(0.25, double(now.tempo)));
		gain = tile->gain_db();
		filter = tile->filter();
	}
	const qint64 gone = snurra_clock_us() + 2000000;
	for (int i = 0; i < decks.size(); ++i) {
		if (i == first || !decks[i]->tile || !decks[i]->tile->playing() || score) continue;
		snurra_tile *tile = decks[i]->tile;
		tile->deck()->fade(snurra_clock_us() + engine->latency_us() + 20000, 1500000, tile->deck()->fade_at(snurra_clock_us()), 0);
		tile->retire_deck_at(gone);
		detach(i);
	}
	if (!unfold_player(outer, first, first == 1 ? 1 : 0)) return;
	score->match = true;
	score->matched.assign(score->states.size(), false);
	if (first >= 0 && decks[first]->tile) {
		decks[first]->tile->set_gain_db(gain);
		decks[first]->tile->set_filter(filter);
	}
	if (automatic) automatic->setChecked(true);
}

void snurra_dj_private::step(int direction) {
	if (!score || direction == 0) return;
	const int rate = engine->rate();
	const qint64 at = snurra_clock_us() + engine->latency_us() + 100000;
	const int64_t time = score_time(at);
	int now = -1;   /* the last come in of those that sound */
	for (size_t i = 0; i < score->states.size(); ++i)
		if (score->start[i] <= time && score->end[i] > time && (now < 0 || score->start[i] >= score->start[size_t(now)])) now = int(i);
	if (now < 0) return;
	const int deck = score->channel[size_t(now)];
	snurra_tile *tile = deck < decks.size() && score->on_deck[size_t(deck)] == now ? decks[deck]->tile.data() : nullptr;
	if (direction < 0) {
		const int before = score->timeline.tracks[size_t(now)].follows;
		const bool again = before < 0 || time - score->start[size_t(now)] > 4 * int64_t(rate);
		const int to = again ? now : before;
		/* Whole again, where stepping on had cut it. */
		const qint64 whole = score->states[size_t(to)].to_us;
		score->states[size_t(to)].end_us = whole;
		const int on = score->channel[size_t(to)];
		if (on < decks.size() && score->on_deck[size_t(on)] == to && decks[on]->tile) decks[on]->tile->set_end_us(whole);
		retime();
		seek_score(score->start[size_t(to)]);
		return;
	}
	const int next = score->timeline.follower(now);
	if (next < 0) return;
	if (!score->playing) {
		seek_score(score->start[size_t(next)]);
		return;
	}
	/* This one ends a crossing from now, and the next comes in over it, at
	 * once: a train crosses no more than half of either, so a tune left
	 * early is left quicker. */
	const qint64 played = snurra_frames_to_us(time - score->start[size_t(now)], rate);
	const qint64 next_half = snurra_frames_to_us(snurra_timeline::length_out(score->timeline.tracks[size_t(next)]) / 2, rate);
	const qint64 crossing = std::clamp<qint64>(played, 300000, std::max<qint64>(300000, std::min<qint64>(4000000, next_half)));
	const double tempo = score->timeline.tracks[size_t(now)].tempo;
	const qint64 end = snurra_frames_to_us(frame_of(now, time), rate) + qint64(double(crossing) * tempo);
	if (end < score->states[size_t(now)].duration_us) {
		score->states[size_t(now)].end_us = end;
		if (tile) tile->set_end_us(end);
	}
	score->states[size_t(next)].overlap_us = crossing;
	score->states[size_t(next)].hand_faded = false;
	retime();
}

void snurra_dj_private::end_score() {
	if (automatic) automatic->setChecked(false);
	for (dj_deck *deck : decks) deck->unfolded = false;
	if (set_view) show_set(false);
	if (!score) return;
	if (score->timer) score->timer->deleteLater();
	for (int i = 0; i < decks.size(); ++i)
		if (decks[i]->tile && i < int(score->on_deck.size()) && score->on_deck[size_t(i)] >= 0) decks[i]->tile->set_grouped(false);
	score.reset();
	forget_drawn("the player is off the decks");
	/* No lane's strip on any deck now: each its crossfader side alone. */
	apply_crossfader();
}

int64_t snurra_dj_private::score_time(qint64 us) const {
	if (!score->playing) return score->time0;
	return score->time0 + snurra_us_to_frames(us - score->t0_us, engine->rate());
}

qint64 snurra_dj_private::score_us(int64_t time) const {
	return score->t0_us + qint64(snurra_frames_to_us(time - score->time0, engine->rate()));
}

int64_t snurra_dj_private::frame_of(int track, int64_t time) const {
	const snurra_timeline_track &one = score->timeline.tracks[size_t(track)];
	return std::max<int64_t>(0, std::llround(double(time - score->start[size_t(track)]) * one.tempo) + one.offset);
}

/* Every channel's deck at the player's `time`, heard from `at_us`: the
 * track sounding there, else the next to come, cued. */
/* The player, unfolded, to its time `time`: every deck as place() puts
 * it, playing on from there or held there. */
void snurra_dj_private::seek_score(int64_t time) {
	wound_to = -1;   /* sought: the arrows go on from here (wind) */
	if (!score) return;
	const qint64 now = snurra_clock_us();
	if (!score->playing)
		for (dj_deck *other : decks)
			if (other->tile) other->tile->hold_at(other->tile->frame_now());
	place(std::max<int64_t>(0, time), score->playing ? now + engine->latency_us() + 50000 : now);
}

void snurra_dj_private::place(int64_t time, qint64 at_us) {
	score->time0 = time;
	score->t0_us = at_us;
	for (size_t i = 0; i < score->states.size(); ++i)
		if (score->end[i] > time) {
			score->started[i] = false;
			score->stage[i] = -1;
		}
	for (int deck = 0; deck < decks.size(); ++deck) {
		int sounding = -1, next = -1;
		for (size_t i = 0; i < score->states.size(); ++i) {
			if (score->channel[i] != deck || score->end[i] <= time) continue;
			if (score->start[i] <= time) sounding = int(i);
			else if (next < 0 || score->start[i] < score->start[size_t(next)]) next = int(i);
		}
		if (sounding >= 0) {
			load_track(sounding, frame_of(sounding, time));
			if (score->playing) start_track(sounding, at_us);
		} else if (next >= 0) {
			load_track(next, score->timeline.tracks[size_t(next)].offset);
		}
	}
}

/* What the hand changed on a conducted deck -- its EQ, tempo, key lock and
 * key -- written back into the player's track as it leaves the deck, so a
 * fold keeps it (sec 3f, step 5). */
void snurra_dj_private::keep_moves(int deck) {
	if (!score || deck < 0 || deck >= decks.size() || deck >= int(score->on_deck.size())) return;
	const int track = score->on_deck[size_t(deck)];
	snurra_tile *tile = decks[deck]->tile;
	if (track < 0 || !tile) return;
	snurra_tile_state &kept = score->states[size_t(track)];
	const snurra_tile_state now = tile->state();
	kept.eq = now.eq;
	kept.tempo = now.tempo;
	kept.key_lock = now.key_lock;
	kept.key_shift = now.key_shift;
	/* And its fader's moves; the set's times as they are now, where that
	 * ended it early -- every other track where it was. */
	const bool cut = write_ride(track, score->states);
	score->ridden[size_t(track)] = snurra_ride();
	if (!cut) return;
	retime();
	const int next = score->timeline.follower(track);
	const int on = score->channel[size_t(next)];
	if (on < decks.size() && decks[on]->tile && score->on_deck[size_t(on)] == next && !score->held[size_t(on)])
		decks[on]->tile->set_envelope(score->states[size_t(next)].envelope);
}

void snurra_dj_private::load_track(int track, int64_t frame) {
	const int deck = score->channel[size_t(track)];
	if (deck >= decks.size()) return;
	snurra_tile *tile = decks[deck]->tile;
	if (!tile || score->on_deck[size_t(deck)] != track) {
		keep_moves(deck);
		unload(deck);
		snurra_tile_state state = score->states[size_t(track)];
		state.row = 0;
		state.column = 0;
		state.controls = true;
		state.playing = false;
		state.position_us = snurra_frames_to_us(frame, engine->rate());
		state.sampled_at_us = snurra_clock_us();
		tile = snurra_tile::embedded(*engine, state, nullptr, decks[deck]);
		install(deck, tile, snurra_title_of(state.source));
		score->on_deck[size_t(deck)] = track;
		/* Its lane's strip in its mix, now that the deck holds it. */
		apply_crossfader();
		/* One player or its decks (sec 3f, 2026-11-24): no Fold on
		 * screen; "Into a window" is the way back. */
		decks[deck]->unfolded = true;
		/* The automation seen moving under the hand's fader. */
		tile->set_show_heard(true);
		/* Its play and seek are the player's, not its own. */
		tile->set_grouped(true);
		QObject::connect(tile, &snurra_tile::play_requested, q, [this, deck](snurra_tile *, bool playing) {
			/* Shift with a cued deck's play: that deck in now, by hand. */
			if (playing && (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) && start_now(deck)) return;
			play_score(playing);
		});
		QObject::connect(tile, &snurra_tile::seek_requested, q, [this, track](snurra_tile *, qint64 position_us) {
			if (!score) return;
			const snurra_timeline_track &one = score->timeline.tracks[size_t(track)];
			seek_score(score->start[size_t(track)]
			           + std::llround(double(snurra_us_to_frames(position_us, engine->rate()) - one.offset) / one.tempo));
		});
		QObject::connect(tile, &snurra_tile::level_held, q, [this, deck](snurra_tile *, bool held) { hold(deck, held); });
		/* The player's automation shown on its waveform, and an edit
		 * there the player's (sec 3b, "Automation"). */
		tile->show_curve(curve_shown);
		tile->set_pencil(pencil);
		tile->set_pencil_shape(pencil_shape);
		/* On the track's own beats, by the snap a window has; Shift
		 * places a point freely, as there. */
		tile->set_point_snap([held = QPointer<snurra_tile>(tile)](qint64 track_us) {
			const double beats = snurra_node::kept_snap_beats();
			if (!held || beats <= 0) return track_us;
			const int rate = held->deck()->rate();
			const snurra_beat_grid grid = held->beats_at(snurra_us_to_frames(track_us, rate));
			if (!grid.valid() || grid.rate <= 0) return track_us;
			const double at = double(track_us) / 1e6 * grid.rate, unit = grid.period * beats;
			const double snapped = grid.first + std::round((at - grid.first) / unit) * unit;
			return std::clamp<qint64>(std::llround(snapped / grid.rate * 1e6), 0, std::max<qint64>(0, held->state().duration_us));
		});
		tile->set_point_step([held = QPointer<snurra_tile>(tile)]() -> qint64 {
			const double beats = snurra_node::kept_snap_beats();
			if (!held || beats <= 0 || !held->beats().valid() || held->beats().rate <= 0) return 0;
			return std::llround(held->beats().period * beats / held->beats().rate * 1e6);
		});
		QObject::connect(tile, &snurra_tile::automation_edited, q, [this, track](snurra_tile *edited_on, int curve) {
			if (!score || track < 0 || size_t(track) >= score->states.size() || curve < 0 || curve >= SNURRA_AUTOMATIONS) return;
			QList<QPair<qint64, float>> &kept = score->states[size_t(track)].automation[curve];
			if (kept == edited_on->automation(curve)) return;
			drawn << curve_step{ track, curve, kept, edited_on->automation(curve) };
			constexpr int MOST = 100;
			while (drawn.size() > MOST) drawn.removeFirst();
			undrawn.clear();
			show_drawn();
			kept = edited_on->automation(curve);
			qCInfo(decks_log, "track %d of the player (%s): its curve %s drawn on its deck, %lld points, the player's now", track,
			       qPrintable(snurra_title_of(score->states[size_t(track)].source)), qPrintable(snurra_tile::curve_name(curve)),
			       (long long)edited_on->automation(curve).size());
		});
	} else {
		tile->hold_at(frame);
	}
}

void snurra_dj_private::show_drawn() {
	if (undo_key) undo_key->setEnabled(!drawn.isEmpty());
	if (redo_key) redo_key->setEnabled(!undrawn.isEmpty());
}

void snurra_dj_private::forget_drawn(const char *why) {
	if (drawn.isEmpty() && undrawn.isEmpty()) return;
	qCDebug(decks_log, "%s: %lld curves drawn to undo and %lld to redo forgotten", why, (long long)drawn.size(), (long long)undrawn.size());
	drawn.clear();
	undrawn.clear();
	show_drawn();
}

/* The last curve drawn on a deck taken back, or drawn again: the player's
 * track's, heard at once where a deck holds it, and shown, so that what
 * changed is seen. */
bool snurra_dj_private::step_drawn(bool back) {
	QList<curve_step> &from = back ? drawn : undrawn;
	if (!score || from.isEmpty() || size_t(from.last().track) >= score->states.size()) {
		qCDebug(decks_log, "no curve drawn to %s", back ? "undo" : "redo");
		return false;
	}
	const curve_step step = from.takeLast();
	(back ? undrawn : drawn) << step;
	const QList<QPair<qint64, float>> &points = back ? step.before : step.after;
	score->states[size_t(step.track)].automation[step.curve] = points;
	for (int deck = 0; deck < decks.size() && deck < int(score->on_deck.size()); ++deck)
		if (score->on_deck[size_t(deck)] == step.track && decks[deck]->tile) decks[deck]->tile->set_automation(step.curve, points);
	if (curve_shown != step.curve) q->show_curve(step.curve);
	show_drawn();
	qCInfo(decks_log, "track %d of the player: its curve %s %s, %lld points", step.track, qPrintable(snurra_tile::curve_name(step.curve)),
	       back ? "undone" : "redone", (long long)points.size());
	return true;
}

/* The unfolded player played or paused, as a deck's play button or a
 * window following it asks. */
void snurra_dj_private::play_score(bool playing) {
	if (!score || playing == score->playing) return;
	const qint64 now = snurra_clock_us();
	const int64_t time = score_time(now);
	score->playing = playing;
	if (!playing) {
		for (dj_deck *one : decks)
			if (one->tile) one->tile->hold_at(one->tile->frame_now());
		score->time0 = time;
		score->t0_us = now;
		return;
	}
	place(time, now + engine->latency_us() + 50000);
}

/*
 * What a window following the player changed there (CHANGE, sec 3f): each
 * track as the window has it, then as it was told it; a field differing
 * between the two is the window's change, taken into the player -- and
 * into the deck holding that track now, so it is heard -- while a field
 * the window left alone keeps what the decks have, a hand on a deck
 * meanwhile included. A crossing or a lane moved, the decks go on from
 * where the player is, on the new times.
 */
void snurra_dj_private::take_change(const QList<snurra_tile_state> &states) {
	if (!score || states.size() != 2 * qsizetype(score->states.size())) return;
	const qsizetype tracks = states.size() / 2;
	for (qsizetype i = 0; i < tracks; ++i)
		if (states.at(i).source != score->states[size_t(i)].source) return;   /* other tracks: not this player */
	bool timing = false, lanes = false;
	for (qsizetype i = 0; i < tracks; ++i) {
		const snurra_tile_state &now = states.at(i), &was = states.at(tracks + i);
		snurra_tile_state &kept = score->states[size_t(i)];
		snurra_tile *live = nullptr;
		for (int deck = 0; deck < decks.size() && deck < int(score->on_deck.size()); ++deck)
			if (score->on_deck[size_t(deck)] == int(i)) live = decks[deck]->tile;
		if (!(now.eq == was.eq)) {
			kept.eq = now.eq;
			if (live) live->set_eq(now.eq);
		}
		if (now.envelope != was.envelope || now.level != was.level) {
			/* As the window has them, the fader's moves are in them. */
			kept.envelope = now.envelope;
			kept.level = now.level;
			score->ridden[size_t(i)] = snurra_ride();
			if (live) {
				live->set_envelope(now.envelope);
				live->set_level(now.level);
			}
		}
		/* Its automation drawn in the window: heard by its deck. */
		for (int curve = 0; curve < SNURRA_AUTOMATIONS; ++curve)
			if (now.automation[curve] != was.automation[curve]) {
				kept.automation[curve] = now.automation[curve];
				forget_drawn("a curve drawn in the player's window");
				if (live) live->set_automation(curve, now.automation[curve]);
			}
		if (now.key_lock != was.key_lock) {
			kept.key_lock = now.key_lock;
			if (live) live->set_key_lock(now.key_lock);
		}
		if (now.key_shift != was.key_shift) {
			kept.key_shift = now.key_shift;
			if (live) live->set_key_shift(now.key_shift);
		}
		if (now.tempo != was.tempo) {
			kept.tempo = now.tempo;
			if (live) live->set_tempo(now.tempo);
			timing = true;
		}
		if (now.lane_start_us != was.lane_start_us) {
			kept.lane_start_us = now.lane_start_us;
			timing = true;
		}
		if (now.overlap_us != was.overlap_us) {
			kept.overlap_us = now.overlap_us;
			timing = true;
		}
		if (now.hand_faded != was.hand_faded || now.end_us != was.end_us) {
			kept.hand_faded = now.hand_faded;
			kept.end_us = now.end_us;
			kept.duration_us = now.duration_us;
			if (live) live->set_end_us(now.end_us);
			timing = true;
		}
		if (now.offset_us != was.offset_us) {
			kept.offset_us = now.offset_us;
			timing = true;
		}
		if (now.lane_level != was.lane_level || now.lane_muted != was.lane_muted || now.lane_solo != was.lane_solo || now.lane_pan != was.lane_pan) {
			kept.lane_level = now.lane_level;
			kept.lane_muted = now.lane_muted;
			kept.lane_solo = now.lane_solo;
			kept.lane_pan = now.lane_pan;
			lanes = true;
		}
	}
	if (lanes) {
		qCDebug(decks_log, "the following window moved a lane's strip: the decks' mixes again");
		apply_crossfader();
	}
	if (!timing) return;
	const int64_t time = score_time(snurra_clock_us());
	retime();
	seek_score(time);
}

/* The score's times again from its states, after one has moved; the
 * channels as they were -- decks do not change places mid-set. */
void snurra_dj_private::retime() {
	score->timeline = snurra_timeline_from(score->states, engine->rate());
	for (size_t i = 0; i < score->states.size(); ++i) {
		score->start[i] = score->timeline.start(int(i));
		score->end[i] = score->timeline.end(int(i));
		const int before = score->timeline.tracks[i].follows;
		const int after = score->timeline.follower(int(i));
		score->in[i] = before >= 0 && !score->states[i].hand_faded ? score->timeline.overlap(before) : 0;
		score->out[i] = after >= 0 && !score->states[size_t(after)].hand_faded ? score->timeline.overlap(int(i)) : 0;
		score->stage[i] = -1;
	}
}

/*
 * A deck started by hand (sec 3f, step 5: "a deck started becomes where
 * its tile comes in"): the track cued on `deck` comes in now, and where
 * it follows another, the overlap that brings it in now is written into
 * the player -- where the train can say it: inside the one before, at
 * most half of either. Elsewhere it starts all the same, unwritten.
 */
bool snurra_dj_private::start_now(int deck) {
	if (!score || !score->playing || deck < 0 || deck >= int(score->on_deck.size())) return false;
	const int track = score->on_deck[size_t(deck)];
	if (track < 0 || score->started[size_t(track)]) return false;
	const int rate = engine->rate();
	const qint64 at = snurra_clock_us() + engine->latency_us() + 50000;
	const int64_t time = score_time(at);
	const int before = score->timeline.tracks[size_t(track)].follows;
	if (before >= 0) {
		const int64_t overlap = score->end[size_t(before)] - time;
		const int64_t room = std::min(snurra_timeline::length_out(score->timeline.tracks[size_t(before)]),
		                              snurra_timeline::length_out(score->timeline.tracks[size_t(track)]))
		                     / 2;
		if (overlap > 0 && overlap <= room) {
			score->states[size_t(track)].overlap_us = snurra_frames_to_us(overlap, rate);
			retime();
		}
	}
	score->start[size_t(track)] = time;   /* now, written or not */
	score->end[size_t(track)] = time + snurra_timeline::length_out(score->timeline.tracks[size_t(track)]);
	start_track(track, at);
	return true;
}

void snurra_dj_private::start_track(int track, qint64 at_us) {
	const int deck = score->channel[size_t(track)];
	snurra_tile *tile = deck < decks.size() ? decks[deck]->tile : nullptr;
	if (!tile || score->on_deck[size_t(deck)] != track) return;
	tile->play_from(frame_of(track, score_time(at_us)), at_us);
	score->started[size_t(track)] = true;
	automate(track, score_time(at_us));
}

/* Its crossfades as its deck's fade: in over the overlap with the track
 * before, then out over the one after -- the quarter circle a train's
 * decks use. Not while a hand holds its fader. */
void snurra_dj_private::automate(int track, int64_t time) {
	const int deck = score->channel[size_t(track)];
	snurra_tile *tile = deck < decks.size() ? decks[deck]->tile : nullptr;
	if (!tile || score->held[size_t(deck)] || score->on_deck[size_t(deck)] != track) return;
	const size_t i = size_t(track);
	const int stage = score->in[i] > 0 && time < score->start[i] + score->in[i] ? 0 : 1;
	if (stage == score->stage[i]) return;
	score->stage[i] = stage;
	const int rate = engine->rate();
	if (stage == 0)
		tile->deck()->fade(score_us(score->start[i]), snurra_frames_to_us(score->in[i], rate), 0, 1, true);
	else if (score->out[i] > 0)
		tile->deck()->fade(score_us(score->end[i] - score->out[i]), snurra_frames_to_us(score->out[i], rate), 1, 0, true);
	else
		tile->deck()->fade(0, 0, 1, 1);
}

void snurra_dj_private::conduct() {
	if (!score || !score->playing) return;
	const qint64 now = snurra_clock_us();
	/* A ride, as it goes: a point each 50 ms or each move of the fader. */
	for (int deck = 0; deck < decks.size() && deck < int(score->rides.size()); ++deck) {
		score_t::ride_t &ride = score->rides[size_t(deck)];
		snurra_tile *tile = decks[deck]->tile;
		if (!score->held[size_t(deck)] || ride.track < 0 || !tile || score->on_deck[size_t(deck)] != ride.track) continue;
		const int64_t frame = tile->frame_now();
		const float gain = ride.level > 0 ? std::clamp(float(tile->level()) / float(ride.level), 0.0f, 1.0f) : 0.0f;
		if (ride.points.empty() || frame - ride.points.back().first >= snurra_us_to_frames(50000, engine->rate())
		    || gain != ride.points.back().second)
			if (ride.points.empty() || frame > ride.points.back().first) ride.points.emplace_back(frame, gain);
	}
	/* And a mixer's fader or a controller's, which is never let go of:
	 * kept as it stands, and where it was as the track went. */
	for (int deck = 0; deck < decks.size() && deck < int(score->on_deck.size()); ++deck) {
		const int track = score->on_deck[size_t(deck)];
		const snurra_tile *tile = decks[deck]->tile;
		if (track < 0 || !tile || !tile->playing() || !score->started[size_t(track)] || score->held[size_t(deck)]) continue;
		score->ridden[size_t(track)].at(frame_moved(deck), fader_over_level(deck));
		score->crossed[size_t(track)].at(frame_moved(deck), double(crossfader_gain(deck)));
	}
	const int64_t time = score_time(now);
	match_cued(time);
	go_round();
	const int64_t lead = snurra_us_to_frames(1500000, engine->rate());
	bool left = false;
	for (size_t i = 0; i < score->states.size(); ++i) {
		if (score->end[i] > time) left = true;
		const int deck = score->channel[i];
		if (deck >= decks.size()) continue;
		if (score->started[i]) {
			automate(int(i), time);
			continue;
		}
		if (score->end[i] <= time || score->start[i] > time + lead) continue;
		/* Its deck free -- what it held has ended -- it is loaded there
		 * and started at its moment; late, it starts where it is now. */
		const int holding = score->on_deck[size_t(deck)];
		if (holding >= 0 && holding != int(i) && score->end[size_t(holding)] > time) continue;
		if (holding != int(i)) load_track(int(i), score->timeline.tracks[i].offset);
		const qint64 moment = score_us(score->start[i]);
		start_track(int(i), std::max(moment, now + engine->latency_us() + 20000));
	}
	/* A deck whose track has ended shows the next one to come there. */
	for (int deck = 0; deck < decks.size(); ++deck) {
		const int holding = score->on_deck[size_t(deck)];
		if (holding < 0 || score->end[size_t(holding)] > time) continue;
		int next = -1;
		for (size_t i = 0; i < score->states.size(); ++i)
			if (score->channel[i] == deck && !score->started[i] && score->end[i] > time
			    && (next < 0 || score->start[i] < score->start[size_t(next)]))
				next = int(i);
		if (next >= 0) load_track(next, score->timeline.tracks[size_t(next)].offset);
	}
	if (!left) {
		score->playing = false;
		if (automatic) automatic->setChecked(false);   /* the list played out */
	}
}

/* A hand on a deck's fader: the automation off while held -- its fades
 * and its envelope -- and back on when let go. */
void snurra_dj_private::hold(int deck, bool held) {
	if (!score || deck >= int(score->held.size())) return;
	score->held[size_t(deck)] = held;
	snurra_tile *tile = decks[deck]->tile;
	const int track = score->on_deck[size_t(deck)];
	if (!tile || track < 0) return;
	score_t::ride_t &ride = score->rides[size_t(deck)];
	if (held) {
		tile->deck()->fade(0, 0, 1, 1);
		tile->deck()->set_envelope({});
		ride = score_t::ride_t{};
		ride.track = track;
		ride.level = tile->level();
		return;
	}
	/* Let go: the ride is the track's envelope there, the rest as it was,
	 * and the fader back where the hand found it -- so the automation
	 * plays the move from now on (sec 3f, step 5). */
	const int next = score->timeline.follower(track);
	if (ride.track == track && ride.points.size() >= 2 && ride.points.back().second <= 0.005f && next >= 0 && score->started[size_t(next)]) {
		/* Let go at the bottom, the next one sounding: the track is done
		 * with, not to come back as the fader does below (write_ride). */
		const double over = double(ride.level) / std::max(1, score->states[size_t(track)].level);
		for (const auto &point : ride.points) score->ridden[size_t(track)].at(point.first, double(point.second) * over);
		tile->set_envelope(tile->state().envelope);
	} else if (ride.track == track && ride.points.size() >= 2) {
		const int rate = engine->rate();
		const QList<QPair<qint64, float>> was = score->states[size_t(track)].envelope;
		auto gain_at = [&was](qint64 us) -> float {
			if (was.isEmpty()) return 1.0f;
			if (us <= was.first().first) return was.first().second;
			if (us >= was.last().first) return was.last().second;
			for (int i = 0; i + 1 < was.size(); ++i)
				if (us < was[i + 1].first) {
					const double t = double(us - was[i].first) / double(std::max<qint64>(1, was[i + 1].first - was[i].first));
					return float(was[i].second + (was[i + 1].second - was[i].second) * t);
				}
			return was.last().second;
		};
		const qint64 first = qint64(snurra_frames_to_us(ride.points.front().first, rate));
		const qint64 last = qint64(snurra_frames_to_us(ride.points.back().first, rate));
		QList<QPair<qint64, float>> made;
		for (const auto &point : was)
			if (point.first < first) made << point;
		if (first > 0) made << qMakePair(first - 1000, gain_at(first - 1000));
		/* Room for the ride within the deck's points: every n-th, the
		 * last always. */
		const int room = std::max(2, snurra_deck::ENVELOPE_POINTS - int(made.size()) - 2
		                                     - int(std::count_if(was.begin(), was.end(), [last](const auto &p) { return p.first > last; })));
		const size_t step = std::max<size_t>(1, (ride.points.size() + size_t(room) - 1) / size_t(room));
		for (size_t i = 0; i < ride.points.size(); i += step)
			made << qMakePair(qint64(snurra_frames_to_us(ride.points[i].first, rate)), ride.points[i].second);
		if ((ride.points.size() - 1) % step != 0)
			made << qMakePair(last, ride.points.back().second);
		made << qMakePair(last + 1000, gain_at(last + 1000));
		for (const auto &point : was)
			if (point.first > last + 1000) made << point;
		score->states[size_t(track)].envelope = made;
		tile->set_level(ride.level);
		tile->set_envelope(made);
	} else {
		tile->set_envelope(tile->state().envelope);
	}
	ride = score_t::ride_t{};
	score->stage[size_t(track)] = -1;
	automate(track, score_time(snurra_clock_us()));
}

void snurra_dj_private::detach(int deck) {
	dj_deck *place = decks[deck];
	if (!place->tile) return;
	snurra_tile *tile = place->tile;
	place->tile = nullptr;
	place->head->set_tile(nullptr);
	place->effects->bind(nullptr);
	place->name.clear();
	tile->disconnect(q);
	for (const QString &name : snurra_tile::row_names()) tile->take_row_back(name);
	tile->hide();
	tile->deleteLater();
	place->unfold->hide();
	place->out->hide();
	place->listen->setMenu(nullptr);
	place->empty->show();
}

bool snurra_dj::listen() {
	if (d->server) return true;
	d->path = snurra_wire::runtime_directory()
	          + QStringLiteral("/%1%2").arg(QCoreApplication::applicationPid()).arg(QLatin1String(snurra_wire::DECKS_SUFFIX));
	QLocalServer::removeServer(d->path);
	d->server = new QLocalServer(this);
	d->server->setSocketOptions(QLocalServer::UserAccessOption);
	if (!d->server->listen(d->path)) {
		delete d->server;
		d->server = nullptr;
		return false;
	}
	connect(d->server, &QLocalServer::newConnection, this, [this] {
		while (QLocalSocket *socket = d->server->nextPendingConnection()) d->watch(socket);
	});
	return true;
}

bool snurra_dj::unfold(int deck) {
	return d->unfold(deck);
}

bool snurra_dj::mixing() const {
	return d->score != nullptr;
}

bool snurra_dj::at_work() const {
	if (mixing()) return true;
	/* The room heard through a microphone, and rated: nothing need play. */
	if (d->input && d->input->listening()) return true;
	const snurra_recording *recording = d->engine ? d->engine->recording_made() : nullptr;
	if ((recording && recording->going()) || d->on_air()) return true;
	const QList<snurra_tile *> tiles = findChildren<snurra_tile *>();
	return std::any_of(tiles.begin(), tiles.end(), [](const snurra_tile *tile) { return tile->playing(); });
}

QStringList snurra_dj::mixed() const {
	QStringList names;
	if (d->score)
		for (const snurra_tile_state &one : d->score->states) names << one.sound_source();
	return names;
}

void snurra_dj::step(int direction) {
	d->step(direction);
}

static QList<snurra_part> whole_files(const QStringList &paths) {
	QList<snurra_part> parts;
	for (const QString &path : paths) parts << snurra_part{ path };
	return parts;
}

void snurra_dj::mix_list(const QStringList &paths) { mix_list(whole_files(paths)); }
void snurra_dj::add_to_mix(const QStringList &paths) { add_to_mix(whole_files(paths)); }

void snurra_dj::mix_list(const QList<snurra_part> &paths) {
	const int asked = ++d->list_asked;
	if (d->list_stop) d->list_stop->store(true);
	if (paths.isEmpty()) {
		d->end_score();
		return;
	}
	if (!d->engine) d->engine = snurra_shared_engine();
	const auto stop = d->list_stop = std::make_shared<std::atomic<bool>>(false);
	QPointer<snurra_dj> self = this;
	d->read_lengths(paths, stop, [self, asked](const std::vector<snurra_tile_state> &list) {
		if (self && self->d->list_asked == asked) self->d->mix(list);
	});
}

/* Each opened for its length, on no thread that is waited for; then
 * `done` on the UI thread with those that could be read. */
void snurra_dj_private::read_lengths(const QList<snurra_part> &parts, std::shared_ptr<std::atomic<bool>> stop,
                                     std::function<void(const std::vector<snurra_tile_state> &)> done) {
	const int rate = engine->rate();
	QThreadPool::globalInstance()->start([stop, rate, parts, done] {
		std::vector<snurra_tile_state> list;
		for (const auto &[path, from_us, to_us] : parts) {
			if (stop->load() || int(list.size()) >= snurra_dj::AUTO_MOST) break;
			const std::unique_ptr<snurra_source> source = snurra_open_source(path, rate, 0, [stop] { return stop->load(); });
			if (!source || source->stand_in() || source->length() <= 0) continue;
			snurra_tile_state one;
			one.source = path;
			one.duration_us = snurra_frames_to_us(source->length(), rate);
			if (from_us > 0 && from_us < one.duration_us) one.from_us = from_us;
			if (to_us > one.from_us && to_us < one.duration_us) one.to_us = one.end_us = to_us;
			list.push_back(std::move(one));
		}
		QMetaObject::invokeMethod(QCoreApplication::instance(), [done, list] { done(list); }, Qt::QueuedConnection);
	});
}

void snurra_dj::add_to_mix(const QList<snurra_part> &paths) {
	if (paths.isEmpty()) return;
	if (!d->score || !d->score->match) {
		if (d->automatic) d->automatic->setChecked(true);
		mix_list(paths);
		return;
	}
	QPointer<snurra_dj> self = this;
	const auto stop = d->list_stop ? d->list_stop : std::make_shared<std::atomic<bool>>(false);
	const int asked = d->list_asked;
	d->read_lengths(paths, stop, [self, asked](const std::vector<snurra_tile_state> &list) {
		/* Still the same Auto DJ: not ended or begun again meanwhile. */
		if (!self || self->d->list_asked != asked || !self->d->score || !self->d->score->match) return;
		self->d->append(list);
		self->d->round.insert(self->d->round.end(), list.begin(), list.end());
	});
}

void snurra_dj::show_player() {
	if (d->last_follow_us > 0 && snurra_clock_us() - d->last_follow_us < 1500000) {
		++d->raise_count;
		return;
	}
	if (!d->server) return;
#ifndef Q_OS_ANDROID
	QProcess::startDetached(QCoreApplication::applicationFilePath(), { QStringLiteral("--follow"), d->path });
#endif
}

void snurra_dj::set_unfold_on_arrival(bool on) {
	d->unfold_on_arrival = on;
}

void snurra_dj::arrange(const QString &arrangement) {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (arrangement.trimmed().isEmpty()) settings.remove(QStringLiteral("decks/arrangement"));
	else settings.setValue(QStringLiteral("decks/arrangement"), arrangement.trimmed());
	d->place_decks();
}

bool snurra_dj::start_now(int deck) {
	return d->start_now(deck);
}

bool snurra_dj::fold() {
	return d->fold();
}

void snurra_dj::adopt(const QString &from, const QString &token) {
	d->adopted = token;
	QLocalSocket *socket = new QLocalSocket(this);
	d->watch(socket);
	connect(socket, &QLocalSocket::connected, this, [this, socket, token] {
		snurra_wire::message m;
		m.type = snurra_wire::ADOPT;
		m.token = token;
		m.deck = 0;
		d->send(socket, m);
	});
	connect(socket, &QLocalSocket::errorOccurred, socket, &QObject::deleteLater);
	socket->connectToServer(from);
}

QString snurra_dj::socket_path() const {
	return d->path;
}

snurra_dj::snurra_dj(QWidget *parent) : QWidget(parent), d(std::make_unique<snurra_dj_private>()) {
#if SNURRA_GL
	/* Its decks' pictures on the card (video_gl.h): made ready before it is shown. */
	snurra_video_gl_prepare(this);
#endif
	d->q = this;
	/* Space pauses everything, and plays it again, wherever the hand was
	 * last -- typed, in a field; pressed, on a button come to by Tab, which
	 * is how a keyboard presses one. */
	QShortcut *space = new QShortcut(QKeySequence(Qt::Key_Space), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	space->setObjectName(QStringLiteral("snurra-pause-all"));
	space->setAutoRepeat(false);
	connect(space, &QShortcut::activated, this, [this] {
		QAbstractButton *button = qobject_cast<QAbstractButton *>(QApplication::focusWidget());
		if (button && button->focusPolicy() == Qt::TabFocus) button->click();
		else d->pause_all();
	});
	/* A curve drawn on a deck taken back: only while there is one, so the
	 * keys are a field's own otherwise. */
	d->undo_key = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Z), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	d->redo_key = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(d->undo_key, &QShortcut::activated, this, [this] { d->step_drawn(true); });
	connect(d->redo_key, &QShortcut::activated, this, [this] { d->step_drawn(false); });
	d->show_drawn();
	/* Decks are scratched: six seconds of each kept to scratch back
	 * through (some 2.3 MB a deck at 48 kHz). */
	snurra_tile::set_scratch_seconds(6);
	snurra_tile::set_stems_on_decks(true);
	snurra_tile::set_history_on_decks(true);
	/* The view's parts, each a slot a layout puts in its place (layout.h;
	 * sec 3f, step 6): the set, the waveforms, the decks with their
	 * mixer, the crossfader, the buttons, the browser. */
	auto slot = [this](const char *name) {
		QWidget *one = new QWidget(this);
		one->setObjectName(QStringLiteral("snurra-slot-") + QLatin1String(name));
		d->slot_widgets.insert(QLatin1String(name), one);
		return one;
	};
	d->set_view = new snurra_dj_set_view(this);
	d->set_view->fill = [this](std::vector<snurra_dj_set_view::track> &tracks, int64_t &now) {
		if (!d->score) return;
		for (size_t i = 0; i < d->score->states.size(); ++i) {
			snurra_dj_set_view::track one;
			one.channel = i < d->score->channel.size() ? d->score->channel[i] : 0;
			one.start = d->score->start[i];
			one.end = d->score->end[i];
			one.name = snurra_title_of(d->score->states[i].source);
			for (size_t deck = 0; deck < d->score->on_deck.size() && int(deck) < d->decks.size(); ++deck)
				one.sounding = one.sounding || (d->score->on_deck[deck] == int(i) && d->decks[int(deck)]->tile && d->decks[int(deck)]->tile->playing());
			tracks.push_back(one);
		}
		now = d->score_time(snurra_clock_us());
	};
	d->set_view->on_seek = [this](double share) {
		if (!d->score) return;
		int64_t length = 0;
		for (int64_t end : d->score->end) length = std::max(length, end);
		d->seek_score(int64_t(std::llround(share * double(length))));
	};
	{
		/* Rows of buttons, as many as the names need (arrange_sections). */
		QVBoxLayout *row = new QVBoxLayout(slot("sections"));
		row->setContentsMargins(0, 0, 0, 0);
		row->setSpacing(2);
	}
	d->set_window = new QToolButton(this);
	d->set_window->setObjectName(QStringLiteral("snurra-set-window"));
	d->set_window->setText(tr("In a window too"));
	d->set_window->setAccessibleName(d->set_window->text());
	d->set_window->setToolTip(tr("The player these decks play, in a window as well, following them -- what changes on either shows on both"));
	d->set_window->setAutoRaise(true);
	connect(d->set_window, &QToolButton::clicked, this, [this] {
		QProcess::startDetached(QCoreApplication::applicationFilePath(), { QStringLiteral("--follow"), d->path });
	});
	QHBoxLayout *set_row = new QHBoxLayout;
	set_row->addWidget(d->set_view, 1);
	set_row->addWidget(d->set_window, 0, Qt::AlignTop);
	d->show_set(false);
	set_row->setContentsMargins(0, 0, 0, 0);
	slot("set")->setLayout(set_row);
	/* The decks' waveforms stacked full width above them, as Traktor's
	 * (the holder's trial, 2026-11-24). */
	d->waves = new snurra_deck_waves(this);
	d->waves->fill = [this](int deck, snurra_deck_waves::deck &where) { d->fill_wave(deck, where); };
	/* A lane opened into its stems or shut: their reading begun on the next
	 * frame (fill_wave), or ended; a stem's controls to its deck. */
	d->waves->on_stems_open = [this](int deck, bool open) {
		if (open || deck < 0 || deck >= d->decks.size()) return;
		for (auto &one : d->decks[deck]->stem_fine) one.reset();
		d->waves->clear_stem_peaks(deck);
	};
	d->waves->on_stem = [this](int deck, int stem, int what) {
		snurra_tile *tile = deck >= 0 && deck < d->decks.size() ? d->decks[deck]->tile.data() : nullptr;
		if (!tile) return;
		snurra_deck *sound = tile->deck();
		if (what == 0) sound->set_stem_level(stem, sound->stem_level(stem) > 0.01f ? 0.0f : 1.0f);
		else sound->set_stem_fx(stem, !sound->stem_fx(stem));
		qCDebug(decks_log, "deck %d's stem %d %s from its lane", deck, stem, what == 0 ? "heard or not" : "sent or not");
	};
	d->waves->fill_output = [this](snurra_deck_waves::lights_t &lights) { d->fill_output_lights(lights); };
	/* Its lane's stretch boxed on the deck's stripe. */
	d->waves->on_window = [this](int deck, double from, double to) {
		if (deck >= 0 && deck < d->decks.size() && d->decks[deck]->tile) d->decks[deck]->tile->set_waveform_window(from, to);
	};
	/* Scratched by hand on its lane (sec 3f, c3): the deck held, the
	 * record where the hand has it. */
	d->waves->on_hold = [this](int deck, bool on) {
		if (deck < d->decks.size() && d->decks[deck]->tile) d->decks[deck]->tile->hold_by_hand(on);
	};
	d->waves->on_hand = [this](int deck, double seconds) {
		if (deck >= d->decks.size() || !d->decks[deck]->tile) return;
		snurra_deck *sound = d->decks[deck]->tile->deck();
		sound->set_hand(seconds * sound->rate());
	};
	/* The grid edited on its lane: the deck keeps it as set by hand. */
	d->waves->on_grid = [this](int deck, double first, double beat) {
		if (deck >= 0 && deck < d->decks.size() && d->decks[deck]->tile) d->decks[deck]->tile->set_grid_by_hand(first, beat);
	};
	d->slot_widgets.insert(QStringLiteral("waves"), d->waves);
	d->grid = new QGridLayout(slot("decks"));
	d->grid->setContentsMargins(0, 0, 0, 0);
	/* The mixer between the decks (sec 3f step 3): each strip the deck's
	 * tile's own gain, EQ and fader, its cue the chosen headphones. */
	d->mixer = new snurra_mixer(this);
	d->mixer->tile_of = [this](int deck) -> snurra_tile * { return deck < d->decks.size() ? d->decks[deck]->tile.data() : nullptr; };
	d->mixer->on_cue = [this](int deck, bool on) {
		if (d->listeners.empty()) {
			d->ask_headphones(deck);
			return;
		}
		d->plug(d->chosen_listener, on ? deck : -1);
	};
	d->mixer->cued = [this](int deck) {
		return d->chosen_listener < int(d->listeners.size()) && d->listeners[size_t(d->chosen_listener)]->deck == deck;
	};
	d->mixer->has_headphones = [this] { return !d->listeners.empty(); };
	d->mixer->on_eq = [this](int deck, bool open) {
		if (deck < d->decks.size() && d->decks[deck]->tile) d->decks[deck]->tile->set_eq_open(open);
	};
	d->mixer->eq_opened = [this](int deck) { return deck < d->decks.size() && d->decks[deck]->tile && d->decks[deck]->tile->eq_open(); };
	/* No control twice (2026-11-25): beside the mixer a deck's tile shows
	 * none of what the head and the strip hold; without room for the
	 * mixer, it shows them again. */
	d->mixer->on_shown = [this](bool shown) {
		for (dj_deck *deck : d->decks) {
			if (deck->tile) deck->tile->set_on_mixer(shown);
			deck->show_tempo(shown);
		}
	};
	set_deck_count(2);
	QHBoxLayout *fader = new QHBoxLayout(slot("crossfader"));
	fader->setContentsMargins(0, 0, 0, 0);
	{
		QWidget *place = slot("buttons");
		QHBoxLayout *whole = new QHBoxLayout(place);
		whole->setContentsMargins(0, 0, 0, 0);
		d->button_place = new button_row(place);
		whole->addWidget(d->button_place);
		d->buttons = d->button_place->row;
		d->button_place->keep = [this](QToolButton *one) { return one->isChecked() && (one == static_cast<QToolButton *>(d->record) || one->objectName() == QLatin1String("snurra-broadcast")); };
	}
	/* Its buttons' own width: a layout giving the slot a whole row spread
	 * them across it. */
	d->slot_widgets.value(QStringLiteral("buttons"))->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
	d->buttons->setContentsMargins(0, 0, 0, 0);
	/* A DJ fader, horizontal and long, its home the middle. */
	snurra_fader *crossfader = new snurra_fader(Qt::Horizontal, this);
	crossfader->set_home(0);
	d->crossfader = crossfader;
	d->crossfader->setObjectName(QStringLiteral("snurra-crossfader"));
	d->crossfader->setAccessibleName(tr("Crossfader"));
	d->crossfader->setRange(-100, 100);
	/* Said by where it stands, as a hand finds it: the middle, or how far
	 * to a side, all the way being that side alone. */
	snurra_say_value(d->crossfader, [](int at) {
		if (at == 0) return tr("middle");
		if (at <= -100) return tr("all the way left");
		if (at >= 100) return tr("all the way right");
		return at < 0 ? tr("%1 % left").arg(-at) : tr("%1 % right").arg(at);
	});
	d->crossfader->setMaximumWidth(fontMetrics().horizontalAdvance(QLatin1Char('M')) * 24);
	d->left_side = new QLabel(this);
	d->right_side = new QLabel(this);
	/* Centred in its slot however wide a layout makes it: its sides'
	 * letters beside it, not at the slot's far ends. */
	fader->addStretch(1);
	fader->addWidget(d->left_side);
	fader->addWidget(d->crossfader, 2);
	fader->addWidget(d->right_side);
	d->headphones = new snurra_choice(this);
	d->headphones->setAccessibleName(tr("Headphones"));
	d->headphones->setToolTip(tr("Whose headphones a deck's \"listen\" plugs in"));
	d->headphones->hide();
	fader->addWidget(d->headphones);
	connect(d->headphones, &QComboBox::currentIndexChanged, this, [this](int index) {
		if (index >= 0) {
			d->chosen_listener = index;
			d->show_plugs();
		}
	});
	d->name_sides();
	fader->addStretch(1);
	/* Back to the player view: the window that follows these decks
	 * brought forward, or, where none does, one started. */
	QToolButton *player = new QToolButton(this);
	player->setObjectName(QStringLiteral("snurra-player-view"));
	player->setText(tr("player"));
	player->setAccessibleName(tr("The player view"));
	player->setToolTip(tr("The player these decks play, in its window: brought forward, or opened"));
	/* Framed: flat, the bar's words read as labels (the audit,
	 * 2026-12-08). */
	connect(player, &QToolButton::clicked, this, [this] { show_player(); });
	d->buttons->addWidget(player);
	/* The master section, opened and closed by hand (the holder,
	 * 2026-11-25: "just make it contain the controls we need, and make it
	 * open/close"). Its engine made when first opened, if no deck has
	 * made it yet -- making it opens the output. */
	QToolButton *master = new QToolButton(this);
	master->setObjectName(QStringLiteral("snurra-master-toggle"));
	d->master_button = master;
	master->setText(tr("MASTER"));
	master->setCheckable(true);
	snurra_show_on(master);
	master->setAccessibleName(tr("The master section"));
	master->setToolTip(tr("The master: level, EQ and limiter of all that is sent out, with a meter, and effects over it"));
	connect(master, &QToolButton::toggled, this, [this](bool open) {
		if (!d->engine) d->engine = snurra_shared_engine();
		d->mixer->set_master(d->engine.get());
		d->name_master();
		d->mixer->set_master_open(open);
		d->master_fx_open = open;
		d->show_master_fx();
	});
	d->buttons->addWidget(master);
	/* The set these decks play, to a file (render.h): the player
	 * unfolded here, as a window's "Render the set to FLAC...". */
	QToolButton *render = new QToolButton(this);
	render->setObjectName(QStringLiteral("snurra-render"));
	render->setText(tr("render"));
	render->setAccessibleName(tr("Render the set to FLAC"));
	render->setToolTip(tr("The player unfolded on these decks, as it plays, into one FLAC file. A right-click, or a finger held: the set saved as a file, or one opened"));
	/* With nothing to render, said so that whoever mixes tunes by hand --
	 * the usual case -- knows what to press instead (seen 2026-12-13: two
	 * tunes loaded, and "no player is on the decks"). */
	connect(render, &QToolButton::clicked, this, [this] {
		if (!render_set())
			snurra_say(this, QMessageBox::Information, tr("Render the set to FLAC"),
			                         tr("Nothing here to render: render plays a set laid out in a player's window, opened on "
			                            "these decks, into one FLAC file. What is played here by hand is kept with \"record\"."));
	});
	/* And kept as a file, or one opened: by its menu, a right-click or a
	 * finger held, as the other buttons' further choices are. */
	render->setContextMenuPolicy(Qt::ActionsContextMenu);
	QAction *save_set_as = new QAction(tr("Save the set..."), render);
	save_set_as->setObjectName(QStringLiteral("snurra-save-set-as"));
	connect(save_set_as, &QAction::triggered, this, [this] {
		if (!save_set())
			snurra_say(this, QMessageBox::Information, tr("Save the set"),
			           tr("No set is on the decks: one laid out in a player's window and opened here, or Auto DJ's list, can be saved."), QStringLiteral("snurra-set-said"));
	});
	QAction *open_set = new QAction(tr("Open a set..."), render);
	open_set->setObjectName(QStringLiteral("snurra-open-set"));
	connect(open_set, &QAction::triggered, this, [this] {
		const QString path = snurra_open_file_name(this, tr("Open a set"), QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("sets/folder")).toString(), tr("snurra's sets (*.snurraset)"));
		if (!path.isEmpty()) d->load_set(0, path);
	});
	render->addActions({ save_set_as, open_set });
	snurra_menu_on_hold(render);
	d->buttons->addWidget(render);
	/* And what they play as it is played, hands and all (recording.h). */
	d->record = new snurra_record_button([this](bool make) {
		if (!d->engine && make) d->engine = snurra_shared_engine();
		return d->engine.get();
	}, this);
	d->buttons->addWidget(d->record);
	/* The keys (sec 3f "Keys"): the build's and the person's, a window
	 * of them on "keys". */
	d->keys = std::make_unique<snurra_key_map>();
	d->key_filter = new key_hook([this](QObject *watched, QEvent *event) { return d->take_key(watched, event); }, this);
	qApp->installEventFilter(d->key_filter);
	QToolButton *keys = new QToolButton(this);
	keys->setObjectName(QStringLiteral("snurra-keys-button"));
	keys->setText(tr("keys"));
	keys->setAccessibleName(tr("The decks' keys"));
	keys->setToolTip(tr("The keys that play the decks, and choosing others. While \"learn\" listens, a key pressed is bound too"));
	snurra_dj_private::may_narrow(keys);
	d->buttons->addWidget(keys);
	connect(keys, &QToolButton::clicked, this, [this] {
		snurra_key_dialog *dialog = new snurra_key_dialog(d->keys.get(), this);
		dialog->setAttribute(Qt::WA_DeleteOnClose);
		dialog->open();
	});
#ifdef Q_OS_ANDROID
	/* A phone has a keyboard seldom, and its row no room. */
	keys->hide();
#endif
	d->browser = new snurra_library(QString(), this);
	d->browser->setWindowFlags(Qt::Widget);
	d->browser->set_touch(false);   /* its margins, as a part of this */
	/* Let go over nothing, a tune is not a new player here: the decks are. */
	d->browser->on_dropped_nowhere = nullptr;
	d->slot_widgets.insert(QStringLiteral("browser"), d->browser);
	d->preview_seen = new preview_strip(d->browser);
	d->browser->add_under_list(d->preview_seen);
	d->slot_widgets.insert(QStringLiteral("folders"), new snurra_library_places(d->browser, this));
	/* Effects over the whole mix, as an RMX-1000 between the mixer and
	 * the amplifier (engine.h): a slot of the view. Its release effects
	 * end the set -- every deck stopped -- and its beat is the leading
	 * deck's. */
	{
		snurra_fx_panel *master_fx = new snurra_fx_panel(this, tr("master FX"));
		d->master_fx = master_fx;
		master_fx->setObjectName(QStringLiteral("snurra-master-fx"));
		master_fx->bind(
		        [this](int unit) -> snurra_fx & {
			        if (!d->engine) d->engine = snurra_shared_engine();
			        return d->engine->master_fx(unit);
		        },
		        [this] { return d->engine && d->engine->has_master_fx(); });
		master_fx->keep_as(QStringLiteral("effects/master"));
		/* The master's samples what the room hears most. */
		master_fx->sample = [this](snurra_fx::hit_t hit, int beats) {
			snurra_tile *loudest = nullptr;
			float gain = 0.01f;
			for (dj_deck *deck : d->decks)
				if (deck->tile && deck->tile->deck()->heard_gain() > gain) {
					gain = deck->tile->deck()->heard_gain();
					loudest = deck->tile;
				}
			snurra_sample_deck(loudest, hit, beats);
		};
		master_fx->on_stop = [this] {
			for (dj_deck *deck : d->decks)
				if (deck->tile) deck->tile->set_playing(false);
		};
		master_fx->beat_seconds = [this] {
			double seconds = 0;
			int64_t at = 0;
			d->leading_beat(at, seconds);
			return seconds > 0 ? seconds : 0.5;
		};
		d->slot_widgets.insert(QStringLiteral("master_fx"), master_fx);
		/* The touch pad: a slot where a layout has room for it, else in
		 * a window of its own by its button. */
		snurra_touch_pad *pad = d->pad = new snurra_touch_pad(this);
		pad->unit = [this](int target) -> snurra_fx * {
			if (target < d->decks.size()) {
				snurra_tile *tile = d->decks[target]->tile;
				return tile ? &tile->deck()->fx(2) : nullptr;
			}
			if (!d->engine) d->engine = snurra_shared_engine();
			return &d->engine->master_fx(2);
		};
		/* Loop roll: the deck's own loop, slip on while it rolls so the
		 * track runs on beneath, as it was when let go; a deck's alone. */
		pad->loop_roll = [this, rolling = std::make_shared<std::map<int, bool>>()](int target, int size) {
			snurra_tile *tile = target < d->decks.size() ? d->decks[target]->tile.data() : nullptr;
			if (!tile) return;
			const auto was = rolling->find(target);
			if (size == snurra_touch_pad::LOOP_ROLL_OFF) {
				if (was == rolling->end()) return;
				tile->set_loop(false);
				tile->set_slip(was->second);
				rolling->erase(was);
				return;
			}
			if (was == rolling->end()) {
				(*rolling)[target] = tile->slip();
				tile->set_slip(true);
				tile->set_loop_size(size);
				tile->set_loop(true);
			} else if (tile->loop_size() != size) {
				tile->set_loop_size(size);
			}
		};
		pad->beat_seconds = [this](int target) {
			const snurra_tile *tile = target < d->decks.size() ? d->decks[target]->tile.data() : nullptr;
			if (tile && tile->beats().valid()) return 60.0 / tile->beats().bpm() / std::max(0.25, double(tile->tempo()));
			double seconds = 0;
			int64_t at = 0;
			d->leading_beat(at, seconds);
			return seconds > 0 ? seconds : 0.5;
		};
		d->name_targets();
		pad->hide();
		d->slot_widgets.insert(QStringLiteral("pad"), pad);
		d->pad_window = new QDialog(this, SNURRA_PANEL_WINDOW);
		d->pad_window->setObjectName(QStringLiteral("snurra-pad-window"));
		d->pad_window->setWindowTitle(tr("X-Y effects"));
		new QVBoxLayout(d->pad_window);
		d->pad_window->resize(380, 340);
		d->pad_button = new QToolButton(this);
		d->pad_button->setObjectName(QStringLiteral("snurra-pad-toggle"));
		d->pad_button->setText(tr("X-Y FX"));
		d->pad_button->setAccessibleName(tr("X-Y effects window"));
		d->pad_button->setToolTip(tr("Effects played with a finger on a surface: across and up are an effect's two knobs, on a deck or on all that goes out"));
		d->pad_button->setCheckable(true);
		snurra_show_on(d->pad_button);
		snurra_dj_private::may_narrow(d->pad_button);
		d->buttons->addWidget(d->pad_button);
		d->rating_window = new QDialog(this, SNURRA_PANEL_WINDOW);
		d->rating_window->setObjectName(QStringLiteral("snurra-rating-window"));
		d->rating_window->setWindowTitle(tr("How catchy the set is"));
		d->rating_view = new snurra_rating_view(d->rating_window);
		QVBoxLayout *rating_inside = new QVBoxLayout(d->rating_window);
		rating_inside->setContentsMargins(4, 4, 4, 4);
		/* What is rated: by itself, where it is not chosen. */
		d->rates = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("rating/of")).toString();
		auto *rated = new snurra_choice(d->rating_window);
		rated->setObjectName(QStringLiteral("snurra-rating-of"));
		rated->setAccessibleName(tr("What is rated"));
		rated->setToolTip(tr("What goes out, or what comes in (INPUT); by itself, the input while it is listened to and nothing plays here"));
		rated->addItem(tr("Rates: by itself"), QString());
		rated->addItem(tr("Rates what goes out"), QStringLiteral("output"));
		rated->addItem(tr("Rates the input"), QStringLiteral("input"));
		rated->setCurrentIndex(std::max(0, rated->findData(d->rates)));
		connect(rated, &QComboBox::activated, this, [this, rated] {
			d->rates = rated->currentData().toString();
			QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
			if (d->rates.isEmpty()) kept.remove(QStringLiteral("rating/of"));
			else kept.setValue(QStringLiteral("rating/of"), d->rates);
			d->choose_rated();
		});
		rating_inside->addWidget(rated);
		rating_inside->addWidget(d->rating_view, 1);
		d->rating_button = new QToolButton(this);
		d->rating_button->setObjectName(QStringLiteral("snurra-rating-toggle"));
		d->rating_button->setText(tr("RATE"));
		d->rating_button->setAccessibleName(tr("Rate the set as it plays"));
		d->rating_button->setToolTip(tr("How catchy all that goes out is, 0 to 100, over the last minute and a half, again every few seconds; its window has the whole set, and closed it goes on"));
		d->rating_button->setCheckable(true);
		snurra_show_on(d->rating_button);
		snurra_dj_private::may_narrow(d->rating_button);
		d->buttons->addWidget(d->rating_button);
		connect(d->rating_button, &QToolButton::toggled, this, [this](bool on) { d->rate(on); });
#ifdef CONFIG_SNURRA_LYRICS
		/* The screen for the dancefloor, a window of its own to put on a
		 * projector; its button shows and hides it. */
		d->dance_screen = new snurra_screen([this] {
			QList<snurra_tile *> tiles;
			for (dj_deck *deck : d->decks)
				if (deck->tile) tiles << deck->tile;
			return tiles;
		}, this);
		d->screen_button = new QToolButton(this);
		d->screen_button->setObjectName(QStringLiteral("snurra-screen-toggle"));
		d->screen_button->setText(tr("SCREEN"));
		d->screen_button->setAccessibleName(tr("The screen for the dancefloor"));
		d->screen_button->setToolTip(tr("A window for the dancefloor's screen: the video of the deck heard most, or a picture moving with it, and its lyrics over"));
		d->screen_button->setCheckable(true);
		snurra_show_on(d->screen_button);
		snurra_dj_private::may_narrow(d->screen_button);
		d->buttons->addWidget(d->screen_button);
		connect(d->screen_button, &QToolButton::toggled, d->dance_screen, [this](bool on) {
			if (on && snurra_fills_inside()) snurra_fill_over(d->dance_screen, this);
			else d->dance_screen->setVisible(on);
		});
		/* And the line sung, over the decks (lyric_strip.h). */
		snurra_lyric_strip *strip = new snurra_lyric_strip([this] {
			QList<snurra_tile *> tiles;
			for (dj_deck *deck : d->decks)
				if (deck->tile) tiles << deck->tile;
			return tiles;
		}, this);
		d->slot_widgets.insert(QStringLiteral("lyrics"), strip);
		connect(d->dance_screen, &snurra_screen::lyrics_made, strip, [strip](const QString &track) {
			strip->set_making(track, QString());
			strip->read_again(track);
		});
		connect(d->dance_screen, &snurra_screen::lyrics_making, strip, &snurra_lyric_strip::set_making);
		/* Closed by its own window's button: the button off too. */
		connect(d->dance_screen, &snurra_screen::shown, d->screen_button, &QToolButton::setChecked);
#endif
		connect(d->pad_button, &QToolButton::toggled, this, [this](bool on) { d->show_pad(on); });
		connect(d->pad_window, &QDialog::finished, this, [this] { d->pad_button->setChecked(false); });
#ifdef CONFIG_SNURRA_FOLLOWERS
		/* The followers' rack (follower_rack.h), in a window of its own by
		 * a button on the row, or in a layout's slot. */
		d->rack = new snurra_follower_rack(
		        [this] {
			        if (!d->engine) d->engine = snurra_shared_engine();
			        return d->engine.get();
		        },
		        [this] {
			        QList<snurra_tile *> tiles;
			        for (dj_deck *deck : d->decks)
				        if (deck->tile) tiles << deck->tile;
			        return tiles;
		        },
		        this);
		d->rack->hide();
		d->slot_widgets.insert(QStringLiteral("followers"), d->rack);
		d->rack_window = new QDialog(this, SNURRA_PANEL_WINDOW);
		d->rack_window->setObjectName(QStringLiteral("snurra-followers-window"));
		d->rack_window->setWindowTitle(tr("Followers"));
		(new QVBoxLayout(d->rack_window))->setContentsMargins(4, 4, 4, 4);
		d->rack_window->resize(d->rack->sizeHint());
		d->rack_button = new QToolButton(this);
		d->rack_button->setObjectName(QStringLiteral("snurra-followers-toggle"));
		d->rack_button->setText(tr("FOLLOWERS"));
		d->rack_button->setAccessibleName(tr("Followers window"));
		d->rack_button->setToolTip(tr("Basses, drums, chords, guitars and organs that play along with the deck heard most, as many as you add"));
		d->rack_button->setCheckable(true);
		snurra_show_on(d->rack_button);
		snurra_dj_private::may_narrow(d->rack_button);
		d->buttons->addWidget(d->rack_button);
		connect(d->rack_button, &QToolButton::toggled, this, [this](bool on) { d->show_rack(on); });
		connect(d->rack_window, &QDialog::finished, this, [this] { d->rack_button->setChecked(false); });
		/* Before the line after: its strips are made anew, then named. */
		d->drawer = new snurra_follower_drawer(d->rack, d->mixer, this);
		/* A new device's knobs are a controller's to learn too. */
		connect(d->rack, &snurra_follower_rack::devices_changed, this, [this] { d->name_master(); });
#endif
		/* The sound effects: sirens, horns and their like, played by hand
		 * over the mix, on the beat of the deck heard most. */
		d->sounds_window = new QDialog(this, SNURRA_PANEL_WINDOW);
		d->sounds_window->setObjectName(QStringLiteral("snurra-sounds-window"));
		d->sounds_window->setWindowTitle(tr("Sounds"));
		(new QVBoxLayout(d->sounds_window))->setContentsMargins(4, 4, 4, 4);
		d->sounds = new snurra_sound_fx_panel(
		        [this] {
			        if (!d->engine) d->engine = snurra_shared_engine();
			        return d->engine.get();
		        },
		        [this](int64_t &at_us, double &seconds) { d->leading_beat(at_us, seconds); }, this);
		/* The sampler's slots heard first: the headphones a cue moves. */
		d->sounds->set_cue_engine([this]() -> snurra_engine * {
			const size_t at = size_t(std::max(0, d->chosen_listener));
			return at < d->listeners.size() ? d->listeners[at]->engine.get() : nullptr;
		});
		d->sounds->hide();
		d->slot_widgets.insert(QStringLiteral("sounds"), d->sounds);
		d->sounds_button = new QToolButton(this);
		d->sounds_button->setObjectName(QStringLiteral("snurra-sounds-toggle"));
		d->sounds_button->setText(tr("SOUNDS"));
		d->sounds_button->setAccessibleName(tr("Sounds window"));
		d->sounds_button->setToolTip(tr("Sirens, horns, risers and their like, played by hand over the mix: a kit for each kind of music"));
		d->sounds_button->setCheckable(true);
		snurra_show_on(d->sounds_button);
		snurra_dj_private::may_narrow(d->sounds_button);
		d->buttons->addWidget(d->sounds_button);
		connect(d->sounds_button, &QToolButton::toggled, this, [this](bool on) { d->show_sounds(on); });
		connect(d->sounds_window, &QDialog::finished, this, [this] { d->sounds_button->setChecked(false); });
		/* Sound coming in. */
		d->input_window = new QDialog(this, SNURRA_PANEL_WINDOW);
		d->input_window->setObjectName(QStringLiteral("snurra-input-window"));
		d->input_window->setWindowTitle(tr("Input"));
		(new QVBoxLayout(d->input_window))->setContentsMargins(4, 4, 4, 4);
		d->input = new snurra_input_panel(
		        [this] {
			        if (!d->engine) d->engine = snurra_shared_engine();
			        return d->engine;
		        },
		        [this]() -> snurra_engine * {
			        const size_t at = size_t(std::max(0, d->chosen_listener));
			        return at < d->listeners.size() ? d->listeners[at]->engine.get() : nullptr;
		        },
		        this);
		d->input->hide();
		d->slot_widgets.insert(QStringLiteral("input"), d->input);
		d->input_button = new QToolButton(this);
		d->input_button->setObjectName(QStringLiteral("snurra-input-toggle"));
		d->input_button->setText(tr("INPUT"));
		d->input_button->setAccessibleName(tr("Microphone or other input"));
		d->input_button->setToolTip(tr("A microphone, a line input, or what other programs here play: heard in the mix or not, rated, followed, and the decks kept on its beat"));
		d->input_button->setCheckable(true);
		snurra_show_on(d->input_button);
		snurra_dj_private::may_narrow(d->input_button);
		d->buttons->addWidget(d->input_button);
		connect(d->input_button, &QToolButton::toggled, this, [this](bool on) { d->show_input(on); });
		connect(d->input_window, &QDialog::finished, this, [this] { d->input_button->setChecked(false); });
		d->phones_button = new QToolButton(this);
		d->phones_button->setObjectName(QStringLiteral("snurra-headphones-button"));
		d->phones_button->setText(tr("PHONES"));
		d->phones_button->setAccessibleName(tr("Headphones"));
		d->phones_button->setToolTip(tr("Headphones to hear a deck in before the room does: on another output, or on one side of this one"));
		snurra_dj_private::may_narrow(d->phones_button);
		d->buttons->addWidget(d->phones_button);
		connect(d->phones_button, &QToolButton::clicked, this, [this] { d->ask_headphones(-1); });
		connect(d->input, &snurra_input_panel::changed, this, [this] { d->choose_rated(); });
		connect(d->input, &snurra_input_panel::tune_asked, this, [this](const QString &path) {
			if (d->browser) d->browser->show_tune(path);
		});
		connect(d->input, &snurra_input_panel::tune_heard, this, [this](const QString &path, const QDateTime &since) {
			/* A deck's own, come back by the microphone, is in the
			 * history already. */
			for (const dj_deck *deck : d->decks) {
				if (!deck->tile || !deck->tile->state().playing || deck->tile->state().source != path) continue;
				qCInfo(decks_log, "heard over the input and playing on a deck here, so not put in the list of what was heard: %s", qUtf8Printable(path));
				return;
			}
			const bool kept = snurra_library::add_to_heard(path, since);
			qCInfo(decks_log, "heard over the input since %s: %s, %s", qUtf8Printable(since.toString(Qt::ISODate)), qUtf8Printable(path), kept ? "in the list of what was heard that night" : "not to be put in a list");
		});
#ifdef CONFIG_SNURRA_FOLLOWERS
		d->rack->other_lead = [this](snurra_live_input::lead_t &lead) { return d->input->lead(lead); };
#endif
		QTimer *keeping = new QTimer(this);
		keeping->setInterval(250);
		connect(keeping, &QTimer::timeout, this, [this] {
			d->keep_to_input();
			d->keep_synced();
		});
		keeping->start();
		/* Only a deck playing is kept to the input: it moves (motion.h). */
		snurra_motion::shared().follow(keeping);
		d->name_master();
		/* The master's beat kept on the leading deck's, while it has any
		 * effect: a few times a second is near enough for its phase,
		 * which the engine carries on from the clock between. */
		QTimer *beat = new QTimer(this);
		beat->setInterval(250);
		connect(beat, &QTimer::timeout, this, [this] {
			if (!d->engine || !d->engine->has_master_fx()) return;
			double seconds = 0;
			int64_t at = 0;
			d->leading_beat(at, seconds);
			d->engine->set_master_beat(at, seconds);
		});
		beat->start();
		snurra_motion::shared().follow(beat);
	}
	/* The browser marks what mixes with the deck heard most (as
	 * rekordbox's and Mixxx's do): its key as it plays now, shifted or
	 * pitched, and its tempo. Twice a second. */
	QTimer *match = new QTimer(this);
	match->setInterval(500);
	connect(match, &QTimer::timeout, this, [this] { d->mark_matches(); });
	match->start();
	QTimer *going = new QTimer(this);
	going->setInterval(150);
	connect(going, &QTimer::timeout, this, [this] { d->show_going(); });
	going->start();
	/* What these show changes as something plays, or at a press: with
	 * nothing moving they look no more (motion.h). And what moves here
	 * beyond the tiles, which say so themselves: a set mixed, a tune
	 * previewed, the input listened to, stems being made. */
	snurra_motion::shared().follow(match);
	connect(&snurra_scanner::shared(), &snurra_scanner::scanned, this, [this] { d->mend_each(); });
	snurra_motion::shared().follow(going);
	snurra_motion::shared().moves_while(this, [this] {
		if (mixing() || !d->previewing.isEmpty()) return true;
		if (d->input && d->input->listening()) return true;
#ifdef CONFIG_SNURRA_STEMS
		if (!d->separating.isEmpty()) return true;
#endif
		return false;
	});
	connect(d->crossfader, &QSlider::valueChanged, this, [this](int value) {
		d->position = value / 100.0;
		d->apply_crossfader();
	});
	/* Its curve, as a mixer's switch beside it: on a right-click on the
	 * fader, or on either side's letter, where a finger held asks too --
	 * held on the fader, a finger moves it. */
	auto curve_menu = [this](QWidget *on, const QPoint &at) {
		QMenu menu(this);
		menu.setObjectName(QStringLiteral("snurra-crossfader-menu"));
		const QString names[3] = { tr("smooth"), tr("constant"), tr("sharp") };
		const char *keys[3] = { "smooth", "constant", "sharp" };
		QAction *follow = menu.addAction(tr("Curve: default (%1)").arg(names[snurra_dj_private::CURVE_DEFAULT]));
		follow->setCheckable(true);
		follow->setChecked(d->chosen_curve.isEmpty());
		connect(follow, &QAction::triggered, this, [this] { d->choose_curve(QString()); });
		/* Short enough for a phone's width: the long ones were cut there. */
		const QString tips[3] = { tr("Smooth: -3 dB each in the middle"), tr("Constant: both full in the middle"), tr("Sharp: a scratch's cut") };
		for (int i = 0; i < 3; ++i) {
			QAction *one = menu.addAction(tips[i]);
			one->setCheckable(true);
			one->setChecked(d->chosen_curve == QLatin1String(keys[i]));
			const QString key = QLatin1String(keys[i]);
			connect(one, &QAction::triggered, this, [this, key] { d->choose_curve(key); });
		}
		snurra_exec_menu(&menu, this, on->mapToGlobal(at));
	};
	for (QWidget *on : { static_cast<QWidget *>(d->crossfader), static_cast<QWidget *>(d->left_side), static_cast<QWidget *>(d->right_side) }) {
		on->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(on, &QWidget::customContextMenuRequested, this, [curve_menu, on](const QPoint &at) { curve_menu(on, at); });
	}
	snurra_menu_on_hold(d->left_side);
	snurra_menu_on_hold(d->right_side);
	/* Here a double click loads the deck free, as a DJ's library does: so
	 * the status says (the holder, 2026-12-13, on a phone: "can't play"). */
	d->browser->set_double_click_loads(true);
	connect(d->browser, &snurra_library::play_requested, this, [this](const QString &path) {
		snurra_media media;
		media.path = path;
		load(d->idle_deck(), media);
	});
	connect(d->browser, &snurra_library::track_requested, this, [this](const QString &path, qint64 from_us, qint64 to_us) {
		snurra_media media;
		media.path = path;
		media.from_us = from_us;
		media.to_us = to_us;
		load(d->idle_deck(), media);
	});
	d->automatic = d->browser->add_button(tr("Auto DJ"), tr("Plays the tunes listed, from the chosen one down, mixing each into the next over the decks; any deck is yours to take. Again, and it stops choosing. A right-click, or a finger held: shuffled, and round again"));
	d->automatic->setObjectName(QStringLiteral("snurra-auto-dj"));
	snurra_show_on(d->automatic);
	/* A right-click on chosen tunes: after the running list's last. */
	d->browser->on_menu = [this](QMenu &menu, const QStringList &paths) {
		/* Onto the deck chosen (as Mixxx's and Traktor's libraries
		 * offer): a double click takes the free one, and otherwise only a
		 * drag chose (seen 2026-12-13). Not over one playing, as Mixxx
		 * by default: a menu is easily mis-hit mid-set. */
		if (paths.size() == 1)
			for (int i = 0; i < d->decks.size(); ++i) {
				const QString letter(QChar(QLatin1Char(char('A' + i))));
				const bool playing = d->decks[i]->tile && d->decks[i]->tile->playing();
				QAction *onto = menu.addAction(playing ? tr("Load on deck %1 (playing)").arg(letter) : tr("Load on deck %1").arg(letter));
				onto->setObjectName(QStringLiteral("snurra-load-on-") + letter);
				onto->setEnabled(!playing);
				connect(onto, &QAction::triggered, this, [this, i, path = paths.first()] {
					snurra_media media;
					media.path = path;
					d->browser->current_part(media.from_us, media.to_us);
					load(i, media);
				});
			}
		QAction *add = menu.addAction(mixing() && d->score->match ? tr("Add to Auto DJ") : tr("Auto DJ these"));
		add->setObjectName(QStringLiteral("snurra-add-to-auto-dj"));
		/* The tracks of a mix chosen by themselves, where the menu is for what is chosen. */
		QList<snurra_part> parts = d->browser->chosen_parts();
		if (d->browser->chosen() != paths) parts = whole_files(paths);
		connect(add, &QAction::triggered, this, [this, parts] { add_to_mix(parts); });
		/* Heard in the headphones first (the browser's preview). */
		if (paths.size() == 1 && !d->listeners.empty()) {
			const bool now = d->previewing == paths.first();
			QAction *hear = menu.addAction(now ? tr("Stop the preview") : tr("Preview in the headphones"));
			hear->setObjectName(QStringLiteral("snurra-preview"));
			connect(hear, &QAction::triggered, this, [this, path = paths.first()] { preview(path); });
		}
#ifdef CONFIG_SNURRA_STEMS
		/* Stems for the decks (sec 3e): those not separated yet. */
		QStringList plain;
		for (const QString &path : paths)
			if (snurra_stem_names(path).isEmpty() && snurra_separation::kept(path).isEmpty() && !d->separating.contains(path))
				plain << path;
		if (plain.isEmpty()) return;
		const bool can = !snurra_separation::program().isEmpty();
		QAction *split = menu.addAction(can ? tr("Separate into stems") : tr("Separate into stems (needs Demucs)"));
		split->setObjectName(QStringLiteral("snurra-separate"));
		split->setEnabled(can);
		connect(split, &QAction::triggered, this, [this, plain] { d->separate(plain); });
#endif
	};
#ifdef CONFIG_SNURRA_LYRICS
	/* Lyrics for the screen (sec 3h): those with none yet. */
	const auto stems_menu = d->browser->on_menu;
	d->browser->on_menu = [this, stems_menu](QMenu &menu, const QStringList &paths) {
		stems_menu(menu, paths);
#ifdef CONFIG_SNURRA_LRCLIB
		QStringList fetched;
		for (const QString &path : paths)
			if (snurra_lyrics_fetched(path)) fetched << path;
		if (!fetched.isEmpty()) {
			QAction *forget = menu.addAction(tr("Take away the lyrics from LRCLIB"));
			forget->setObjectName(QStringLiteral("snurra-forget-lyrics"));
			connect(forget, &QAction::triggered, this, [fetched] {
				for (const QString &path : fetched) {
					snurra_forget_fetched(path);
					emit snurra_lrclib::shared().fetched(path);   /* read again */
				}
			});
		}
#endif
		QStringList none;
		for (const QString &path : paths)
			if (QFileInfo(path).isFile() && snurra_lyrics_file(path).isEmpty()) none << path;
		if (none.isEmpty()) return;
		const bool can = !snurra_lyrics_maker::program().isEmpty();
		QAction *make = menu.addAction(can ? tr("Make lyrics") : tr("Make lyrics (needs Whisper)"));
		make->setObjectName(QStringLiteral("snurra-make-lyrics"));
		make->setToolTip(tr("The words sung, heard by Whisper in the vocals and timed, for the screen"));
		make->setEnabled(can);
		connect(make, &QAction::triggered, this, [this, none] { d->dance_screen->make_lyrics(none); });
	};
#endif
#ifdef CONFIG_SNURRA_STEMS
	/* Separate on load, beside "Separate into stems" whatever is chosen. */
	const auto plain_menu = d->browser->on_menu;
	d->browser->on_menu = [this, plain_menu](QMenu &menu, const QStringList &paths) {
		plain_menu(menu, paths);
		/* The cache's stems, counted and cleared at a press: whether
		 * Demucs is here or not, as they take room either way. */
		snurra_stems_cache::add_menu(&menu, this, [this] { return d->browser->tunes(); });
		if (snurra_separation::program().isEmpty()) return;
		QAction *on_load = menu.addAction(tr("Separate each track loaded on a deck"));
		on_load->setObjectName(QStringLiteral("snurra-separate-on-load"));
		on_load->setToolTip(tr("Its stems made by Demucs as it is loaded, in the background, and on the deck when done"));
		on_load->setCheckable(true);
		on_load->setChecked(separate_on_load());
		connect(on_load, &QAction::toggled, this, [this](bool on) { set_separate_on_load(on); });
	};
#endif
	d->automatic->setCheckable(true);
	/* How it goes through the list, kept as the person's choice; neither
	 * writes nothing. */
	d->automatic->setContextMenuPolicy(Qt::ActionsContextMenu);
	auto choice = [this](const QString &text, const QString &key) {
		QAction *one = new QAction(text, this);
		one->setCheckable(true);
		one->setChecked(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(key, false).toBool());
		connect(one, &QAction::toggled, this, [key](bool on) {
			QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
			if (on) kept.setValue(key, true);
			else kept.remove(key);
		});
		d->automatic->addAction(one);
		return one;
	};
	d->shuffled = choice(tr("Shuffled"), QStringLiteral("decks/auto_shuffled"));
	d->repeated = choice(tr("Round again at the end"), QStringLiteral("decks/auto_repeated"));
	connect(d->automatic, &QPushButton::clicked, this, [this](bool on) {
		QStringList paths;
		if (on) {
			const QStringList shown = d->browser->shown();
			const int from = std::max(0, int(shown.indexOf(d->browser->current())));
			paths = shown.mid(from);
			if (d->shuffled->isChecked() && !paths.isEmpty()) {
				/* All that is listed, the chosen one first. */
				QStringList rest = shown;
				rest.removeAt(from);
				std::shuffle(rest.begin(), rest.end(), std::mt19937(std::random_device{}()));
				paths = QStringList{ paths.first() } + rest;
			}
		}
		if (on && paths.isEmpty()) d->automatic->setChecked(false);
		QList<snurra_part> parts = whole_files(paths);
		/* From a mix's track chosen: the mix from there on, as it was made. */
		qint64 from_us = 0, to_us = -1;
		if (!parts.isEmpty() && d->browser->current_part(from_us, to_us)) parts.first().from_us = from_us;
		mix_list(parts);
	});
	/* Its layout (layout.h): the one the person chose, kept; else, or
	 * where that one can no longer be read, snurra's own. */
	QToolButton *layout = new QToolButton(this);
	layout->setObjectName(QStringLiteral("snurra-layout"));
	layout->setText(tr("layout"));
	layout->setAccessibleName(tr("The decks' layout"));
	layout->setToolTip(tr("Where the decks, the waveforms, the mixer and the browser sit: snurra's, Traktor's, Serato's, or one made in Qt Designer"));
	layout->setPopupMode(QToolButton::InstantPopup);
	QMenu *layouts = new QMenu(layout);
	connect(layouts, &QMenu::aboutToShow, this, [this, layouts] {
		layouts->clear();
		const QString chosen = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/layout")).toString();
		auto one = [&](const QString &text, const QString &which) {
			QAction *pick = layouts->addAction(text);
			pick->setCheckable(true);
			pick->setChecked(which == chosen);
			connect(pick, &QAction::triggered, this, [this, which] { choose_layout(which); });
		};
		one(d->by_screen ? tr("Default (by the screen)") : tr("Default (snurra's)"), QString());
		one(tr("snurra's"), QStringLiteral("snurra"));
		one(tr("As Traktor"), QStringLiteral("traktor"));
		one(tr("As Serato DJ"), QStringLiteral("serato"));
		one(tr("Compact"), QStringLiteral("compact"));
		one(tr("The mixer at the side"), QStringLiteral("side"));
		one(tr("For a phone"), QStringLiteral("phone"));
		one(tr("For a phone on its side"), QStringLiteral("phone-wide"));
		/* A file's: by what it is called, which on Android is not in its
		 * address, and its "&" shown as written. */
		if (!chosen.isEmpty() && !builtin_layouts().contains(chosen)) one(qtkit_plain_caption(qtkit_picked_name(chosen)), chosen);
		layouts->addSeparator();
		connect(layouts->addAction(tr("From a file...")), &QAction::triggered, this, [this] {
			const QString path = snurra_open_file_name(this, tr("A layout made in Qt Designer"), QString(), tr("Qt Designer forms (*.ui)"));
			if (!path.isEmpty()) choose_layout(path);
		});
		connect(layouts->addAction(tr("Save this layout to edit in Qt Designer...")), &QAction::triggered, this, [this] {
			const QString path = snurra_save_file_name(this, tr("Save the layout"), d->layout_now + QStringLiteral(".ui"),
			                                           tr("Qt Designer forms (*.ui)"));
			/* As picked: Android's "layout (1).ui" opened, and a longer
			 * one written over left without its old end. */
			QFile out(path);
			if (path.isEmpty()) return;
			if (!qtkit_open_picked(out, QIODevice::WriteOnly | QIODevice::Truncate)) {
				qCWarning(decks_log, "the layout %s could not be saved to %s: %s", qUtf8Printable(d->layout_now), qUtf8Printable(path), qUtf8Printable(out.errorString()));
				snurra_say(this, QMessageBox::Warning, tr("Save the layout"), tr("%1 was not written: %2").arg(qtkit_picked_name(path), out.errorString()));
				return;
			}
			out.write(layout_file(d->layout_now));
		});
		/* How the waveforms look: here too, for a layout without the
		 * lanes, whose own menu has it. */
		layouts->addSeparator();
		snurra_wave_style::shared().add_menus(layouts);
	});
	snurra_attach_menu(layout, layouts);
	d->buttons->addWidget(layout);
#ifdef CONFIG_SNURRA_BROADCAST
	d->air = new snurra_broadcast_button([this](bool make) {
		if (!d->engine && make) d->engine = snurra_shared_engine();
		return d->engine.get();
	}, [this] { return d->title_heard(); }, this);
	d->buttons->addWidget(d->air);
	snurra_dj_private::may_narrow(d->air);
#endif
	d->buttons->addWidget(snurra_help_button(this));
	for (QToolButton *one : { player, master, render, static_cast<QToolButton *>(d->record), layout }) snurra_dj_private::may_narrow(one);
	const QString kept = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/layout")).toString();
	if ((kept.isEmpty() || !set_layout(kept)) && !set_layout(QStringLiteral("snurra"))) {
		/* Not even snurra's own file (a build without its resource): the
		 * parts in a plain column, in its order, rather than nowhere. */
		QVBoxLayout *column = new QVBoxLayout(this);
		d->slot_widgets.value(QStringLiteral("folders"))->hide();
		for (const char *name : { "set", "waves", "decks", "buttons", "crossfader", "browser" })
			column->addWidget(d->slot_widgets.value(QLatin1String(name)), QByteArray(name) == "browser" ? 3 : QByteArray(name) == "waves" ? 2 : 0);
	}
}

QStringList snurra_dj::builtin_layouts() {
	return { QStringLiteral("snurra"), QStringLiteral("traktor"), QStringLiteral("serato"), QStringLiteral("compact"), QStringLiteral("side"),
		 QStringLiteral("phone"),  QStringLiteral("phone-wide") };
}

QByteArray snurra_dj::layout_file(const QString &which) {
	QFile file(builtin_layouts().contains(which) ? QStringLiteral(":/snurra/layout/%1.ui").arg(which) : which);
	/* A layout is a few kilobytes; a file far past that is not one. Read
	 * to its end rather than by its size, which a picked file in a cloud
	 * does not say. */
	constexpr qint64 MOST = 1024 * 1024;
	if (!qtkit_open_picked(file, QIODevice::ReadOnly)) {
		qCWarning(decks_log, "the layout %s could not be opened: %s", qUtf8Printable(which), qUtf8Printable(file.errorString()));
		return QByteArray();
	}
	QByteArray read;
	while (read.size() <= MOST) {
		const QByteArray piece = file.read(MOST + 1 - read.size());
		if (piece.isEmpty()) break;
		read += piece;
	}
	if (read.size() > MOST) {
		qCWarning(decks_log, "the layout %s is over %lld bytes: not one", qUtf8Printable(which), (long long)MOST);
		return QByteArray();
	}
	return read;
}

bool snurra_dj::set_layout(const QString &which, QString *error) {
	const QByteArray ui = layout_file(which);
	QString why;
	/* The mixer is a slot where the file places it ("mixer"); where it
	 * does not, it stays between the decks, as every layout made before
	 * it was a slot has it. */
	QHash<QString, QWidget *> named = d->slot_widgets;
	named.insert(QStringLiteral("mixer"), d->mixer);
	const QStringList placed = ui.isEmpty() ? QStringList() : snurra_layout::placed(ui, named, &why);
	if (ui.isEmpty() || !why.isEmpty()) {
		/* Refused before anything moves: the view as it was. */
		if (error) *error = ui.isEmpty() ? tr("%1 could not be read").arg(which) : why;
		return false;
	}
	const bool apart = placed.contains(QStringLiteral("mixer"));
	if (!apart) named.remove(QStringLiteral("mixer"));
	/* Out of whatever the last layout made, which goes with it, and back
	 * into the decks' slot until placed -- hidden by the move, so whether
	 * it was hidden by its own choice (no room) is kept. */
	QWidget *decks = d->slot_widgets.value(QStringLiteral("decks"));
	const bool mixer_hidden = d->mixer->isHidden();
	if (!apart && d->mixer->parentWidget() != decks) d->mixer->setParent(decks);
	/* A view that is the screen: held to what the upright layout asks, a
	 * phone turned on its side was never told its own height, and the
	 * layout for that had its lower half under the edge. */
	d->layout.set_free(d->by_screen);
	if (d->layout.apply(this, ui, named, &why)) {
		/* And each deck as the file lays out one, where it does. */
		d->deck_ui = ui;
		for (dj_deck *deck : d->decks) d->arrange_deck(deck);
		d->mixer_apart = apart;
		d->place_decks();
		d->mixer->setVisible(!mixer_hidden);
		d->master_fx_placed = placed.contains(QStringLiteral("master_fx"));
		d->show_master_fx();
		d->pad_placed = placed.contains(QStringLiteral("pad"));
		button_row::offer(d->pad_button, !d->pad_placed);
		if (d->pad_placed) {
			d->pad_button->setChecked(false);
			d->pad_window->hide();
			d->pad->show();
		} else {
			d->pad->hide();
			d->show_pad(d->pad_button->isChecked());
		}
#ifdef CONFIG_SNURRA_FOLLOWERS
		d->rack_placed = placed.contains(QStringLiteral("followers"));
		button_row::offer(d->rack_button, !d->rack_placed);
		if (d->rack_placed) {
			d->rack_button->setChecked(false);
			d->rack_window->hide();
			d->rack->show();
		} else {
			d->rack->hide();
			d->show_rack(d->rack_button->isChecked());
		}
#endif
		d->sounds_placed = placed.contains(QStringLiteral("sounds"));
		button_row::offer(d->sounds_button, !d->sounds_placed);
		if (d->sounds_placed) {
			d->sounds_button->setChecked(false);
			d->sounds_window->hide();
			d->sounds->show();
		} else {
			d->sounds->hide();
			d->show_sounds(d->sounds_button->isChecked());
		}
		d->input_placed = placed.contains(QStringLiteral("input"));
		button_row::offer(d->input_button, !d->input_placed);
		if (d->input_placed) {
			d->input_button->setChecked(false);
			d->input_window->hide();
			d->input->show();
		} else {
			d->input->hide();
			d->show_input(d->input_button->isChecked());
		}
		d->layout_now = which;
		d->make_sections();
		d->set_touch(d->layout.touch());
#ifdef CONFIG_SNURRA_LYRICS
		/* The screen for the dancefloor is a laptop's, put on a projector:
		 * not on a finger's layouts, whose row it would crowd. */
		button_row::offer(d->screen_button, !d->layout.touch());
		if (d->layout.touch()) d->dance_screen->hide();
		static_cast<snurra_lyric_strip *>(d->slot_widgets.value(QStringLiteral("lyrics")))->set_placed(placed.contains(QStringLiteral("lyrics")));
#endif
		d->order_tabs_soon();
		return true;
	}
	if (error) *error = why;
	return false;
}

void snurra_dj::set_layout_by_screen(bool on) {
	d->by_screen = on;
	set_layout(d->layout_now);   /* as one by the screen is held, or not */
	follow_screen();
}

/* The default followed as the view's size changes -- a phone turned, a
 * fold opened -- unless a layout was chosen. */
void snurra_dj::follow_screen() {
	if (!d->by_screen || QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/layout"))) return;
	const QString wanted = d->default_layout();
	QString why;
	if (wanted != d->layout_now && !set_layout(wanted, &why))
		qCWarning(decks_log, "the layout for this screen, %s, could not be applied: %s; %s stays", qUtf8Printable(wanted), qUtf8Printable(why), qUtf8Printable(d->layout_now));
}

void snurra_dj::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	/* After this one is done with: the layout being resized is the one
	 * that goes. */
	if (d->by_screen) QTimer::singleShot(0, this, &snurra_dj::follow_screen);
	QTimer::singleShot(0, this, [this] { d->arrange_sections(); });
}

QString snurra_dj::layout_name() const {
	return d->layout_now;
}

void snurra_dj::choose_layout(const QString &which) {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	/* "Default" is a choice too: the key's absence, following the build. */
	const QString applied = which.isEmpty() ? d->default_layout() : which;
	QString why;
	if (!set_layout(applied, &why)) {
		snurra_say(this, QMessageBox::Warning, tr("Layout"), tr("%1 is not a layout snurra can use: %2").arg(builtin_layouts().contains(applied) ? applied : qtkit_picked_name(applied), why));
		return;
	}
	if (which.isEmpty()) settings.remove(QStringLiteral("decks/layout"));
	else settings.setValue(QStringLiteral("decks/layout"), which);
}

#ifdef CONFIG_SNURRA_LYRICS
snurra_screen *snurra_dj::dance_screen() const { return d->dance_screen; }
#endif

snurra_dj::~snurra_dj() {
	/* No key reaches what is going. */
	delete d->key_filter;
	d->key_filter = nullptr;
	d->rating.reset();   /* its thread, listening to the engine */
	d->rated_input.reset();
#ifdef CONFIG_SNURRA_FOLLOWERS
	/* First, while the engine and the decks it asks for are here: its
	 * followers leave the shared engine, which outlives these decks. */
	delete d->drawer;
	d->drawer = nullptr;
	delete d->rack;
	d->rack = nullptr;
#endif
	delete d->input;   /* out of the engines, as the followers are */
	d->input = nullptr;
	/* So too the sound effects, which hand their sounds back to it. */
	delete d->sounds;
	d->sounds = nullptr;
	if (d->list_stop) d->list_stop->store(true);
	/* The lanes' readers, joined while the lanes are still here: each hands
	 * its pieces to them from a thread of its own, and went on doing so as
	 * QWidget's destructor deleted them -- a crash on closing the decks
	 * while a long tune was being read (2026-12-11). */
	for (dj_deck *deck : d->decks)
		if (deck) deck->fine.reset();
	/* The sockets first, while `d` is still here: QWidget's destructor
	 * deletes the server after `d` has gone, a socket aborted then says
	 * it disconnected, and its handler (a handover's fade_in) ran on the
	 * freed `d` -- a crash on closing the decks mid-handover, found when
	 * a test returned early (2026-11-24). */
	for (QLocalSocket *socket : findChildren<QLocalSocket *>()) socket->disconnect();
	/* And the waveforms' hooks, which reach into `d`: QWidget's
	 * destructor hides the lanes after `d` has gone, and their hiding
	 * says so (on_window) -- a read of the freed `d`, which crashed one
	 * run of the suite (2026-12-08). */
	if (d->waves) {
		d->waves->fill = nullptr;
		d->waves->fill_output = nullptr;
		d->waves->on_window = nullptr;
		d->waves->on_hold = nullptr;
		d->waves->on_hand = nullptr;
	}
	if (d->server) {
		d->server->disconnect();
		delete d->server;
		d->server = nullptr;
	}
	for (dj_deck *deck : d->decks) {
		if (deck) deck->drop_next();   /* its deck the engine's, which `d` may be the last to hold */
		if (!deck || !deck->tile) continue;
		snurra_tile *tile = deck->tile;
		tile->disconnect(this);
		tile->deck()->stop_reading();
		delete tile;
	}
}

int snurra_dj::open(const snurra_media &media) {
	/* A file: an address ending .m3u8 is a stream in pieces, FFmpeg's. */
	if (!media.bytes && !snurra_is_url(media.path) && snurra_is_playlist(media.path)) {
		const QStringList files = snurra_playlist(media.path);
		if (files.isEmpty()) {
			qCWarning(decks_log, "%s names nothing that plays: not opened", qUtf8Printable(media.path));
			return -1;
		}
		/* Its tunes stand in the browser, for the next deck; an address is
		 * not listed there. */
		const bool listed = std::any_of(files.begin(), files.end(), [](const QString &file) { return QFileInfo(file).isFile(); });
		if (listed) set_browser_folder(media.path);
		qCInfo(decks_log, "%s opened by the first of its %d%s", qUtf8Printable(media.path), int(files.size()), listed ? ", the browser on it" : "");
		snurra_media first;
		first.path = files.first();
		return open(first);
	}
	const int deck = d->idle_deck();
	if (d->decks[deck]->tile && d->decks[deck]->tile->playing()) return -1;
	if (!load(deck, media)) return -1;
	bool others = false;
	for (const dj_deck *one : d->decks) others = others || (one->tile && one->tile->playing());
	if (!others) d->decks[deck]->tile->set_playing(true);
	return deck;
}

/*
 * A set from its file (set_file.h): a player, as one handed over from a
 * window -- across the decks where none plays, else on this one alone, a
 * channel with a prepared mix in it, so that nothing heard is cut.
 */
bool snurra_dj_private::load_set(int deck, const QString &path) {
	std::vector<snurra_tile_state> states;
	snurra_master_settings master;
	QStringList missing;
	QString why;
	if (!snurra_read_set(path, states, master, &missing, &why)) {
		snurra_say(q, QMessageBox::Warning, snurra_dj::tr("Open a set"), snurra_dj::tr("%1 was not opened: %2").arg(qtkit_picked_name(path), why), QStringLiteral("snurra-set-said"));
		return false;
	}
	if (!engine) engine = snurra_shared_engine();
	snurra_tile_state outer = snurra_player_state(states, engine->rate());
	outer.playing = false;
	outer.position_us = 0;
	outer.sampled_at_us = snurra_clock_us();
	outer.controls = true;
	const bool sounding = std::any_of(decks.begin(), decks.end(), [](const dj_deck *one) { return one->tile && one->tile->playing(); });
	bool across = false;
	if (!sounding) {
		engine->set_master_level(master.level);
		engine->set_master_eq(master.eq);
		engine->set_limiter(master.limiter);
		across = unfold_player(outer, -1, 0);
	}
	if (!across) {
		if (!sounding) end_score();
		unload(deck);
		install(deck, snurra_tile::embedded(*engine, outer, nullptr, decks[deck]), QFileInfo(qtkit_picked_name(path)).completeBaseName());
	}
	if (!missing.isEmpty())
		snurra_say(q, QMessageBox::Information, snurra_dj::tr("Open a set"),
		           snurra_dj::tr("%n of its tracks are not where they were, and are silent:", nullptr, int(missing.size())) + QLatin1Char('\n') + missing.mid(0, 12).join(QLatin1Char('\n')),
		           QStringLiteral("snurra-set-said"));
	return true;
}

bool snurra_dj::save_set(const QString &to) {
	std::vector<snurra_tile_state> set = d->set_now();
	if (set.empty()) return false;
	const QString path = !to.isEmpty() ? to : snurra_ask_set_file(this, QFileInfo(set.front().source).completeBaseName());
	if (path.isEmpty()) return true;
	if (!d->engine) d->engine = snurra_shared_engine();
	QString why;
	if (!snurra_write_set(path, set, d->engine->master_settings(), &why))
		snurra_say(this, QMessageBox::Warning, tr("Save the set"), tr("%1 was not written: %2").arg(path, why), QStringLiteral("snurra-set-said"));
	return true;
}

bool snurra_dj::load(int deck, const snurra_media &media) {
	if (deck < 0 || deck >= d->decks.size() || (!media.bytes && media.path.isEmpty())) return false;
	if (!media.bytes && snurra_is_set(media.path)) return d->load_set(deck, media.path);
	/* A tune put on a deck by hand: the decks are the hand's again. */
	d->end_score();
	/* In use: what is not known of it found at once at a glance, and in
	 * full before anything else (scanner.h), as the browser glances at
	 * what is in sight unless that is turned off (scan/quick). */
	if (!media.bytes && QFileInfo(media.path).isFile() && snurra_scanner::quick_on()) {
		snurra_scanner::shared().glance({ media.path });
		snurra_scanner::shared().first({ media.path });
	}
	if (!media.path.isEmpty() && media.path == d->previewing) d->stop_preview();
	if (!d->engine) d->engine = snurra_shared_engine();
	d->unload(deck);
	dj_deck *place = d->decks[deck];
	place->before.clear();   /* put here by hand: what played before is not this mix's */
	snurra_tile_state state;
	state.source = media.bytes ? media.name : media.path;
	/* The stand-in length until the track says its own, as everywhere:
	 * 0 clamped every seek to the start until then. */
	state.duration_us = 180000000;
	state.playing = false;
	state.controls = true;
	state.sampled_at_us = snurra_clock_us();
	/* Instant doubles (rekordbox's and Serato's): a track another deck
	 * has, loaded here, starts where that deck is, at its tempo and key,
	 * playing if it plays -- the same moment of it twice, for a
	 * beat juggle or a long blend of a tune with itself. */
	QPointer<snurra_tile> doubled;
	state.position_us = std::max<qint64>(0, media.from_us);
	if (media.to_us > media.from_us) state.end_us = media.to_us;
	const bool part = media.from_us > 0 || media.to_us > 0;   /* a mix's track: from where it starts */
	for (int other = 0; other < d->decks.size() && !part; ++other) {
		snurra_tile *twin = d->decks[other]->tile;
		if (other == deck || !twin || twin->state().source != state.source || !twin->state().player.empty()) continue;
		const qint64 now = snurra_clock_us();
		state.sampled_at_us = now;
		state.position_us = snurra_frames_to_us(twin->deck()->position_at(now), twin->deck()->rate());
		state.playing = twin->playing();
		state.tempo = twin->state().tempo;
		state.key_lock = twin->state().key_lock;
		state.key_shift = twin->state().key_shift;
		state.duration_us = twin->state().duration_us;
		doubled = twin;
		break;
	}
	snurra_tile *tile = snurra_tile::embedded(*d->engine, state, media.bytes, place, media.bytes);
	/* Playing, in step on the clock as a pre-listen's mirror is: started
	 * on a moment just ahead, not whenever its first block is read. */
	if (doubled && doubled->playing()) {
		const qint64 at = snurra_clock_us() + d->engine->latency_us() + 50000;
		tile->deck()->start_at(doubled->deck()->position_at(at), at);
	}
	QStringList subtitles = media.subtitles;
	if (media.bytes && !media.path.isEmpty())
		for (const QString &beside : snurra_srt_beside(media.path))
			if (!subtitles.contains(beside)) subtitles << beside;
	tile->set_subtitle_files(subtitles);
	d->install(deck, tile, media.name.isEmpty() ? snurra_title_of(media.path) : media.name);
	place->listed = d->browser->shown();
	if (!media.bytes) d->loaded(media.path);
	return true;
}

void snurra_dj_private::loaded(const QString &path) {
	(void)path;
	/* Separate on load: a file of this computer with no stems yet. */
#ifdef CONFIG_SNURRA_STEMS
	if (q->separate_on_load() && QFileInfo(path).isFile() && snurra_stem_names(path).isEmpty()
	    && snurra_separation::kept(path).isEmpty() && !snurra_separation::program().isEmpty())
		separate({ path }, true);
#endif
#ifdef CONFIG_SNURRA_LYRICS
	dance_screen->track_loaded(path);
#endif
}

/* What comes after is this deck's: at its fader, its EQ, and -- where the
 * two are not matched to each other -- its tempo. */
static void as_the_deck(snurra_tile &next, const snurra_tile &tile, bool tempo) {
	const snurra_tile_state state = tile.state(), then = next.state();
	if (then.level != state.level) next.set_level(state.level);
	if (next.gain_db() != tile.gain_db()) next.set_gain_db(tile.gain_db());
	if (next.filter() != tile.filter()) next.set_filter(tile.filter());
	/* A mend was the one tune's: the next has its own. */
	const bool each = snurra_tile::mends_each();
	if (tile.eq_by_itself() || (each && state.eq.flat())) {
		if (each) next.mend_itself();
	} else if (!(then.eq == state.eq)) {
		next.set_eq(state.eq);
	}
	if (tempo && then.tempo != state.tempo) next.set_tempo(state.tempo);
	if (then.key_lock != state.key_lock) next.set_key_lock(state.key_lock);
	if (tempo && then.key_shift != state.key_shift) next.set_key_shift(state.key_shift);
	next.deck()->set_mix(tile.deck()->mix());
}

void snurra_dj_private::run_onward() {
	if (!onward) {
		onward = new QTimer(q);
		onward->setInterval(50);
		QObject::connect(onward, &QTimer::timeout, q, [this] {
			bool any = false;
			for (int deck = 0; deck < decks.size(); ++deck) {
				play_on(deck);
				any = any || decks[deck]->onward->isChecked() || decks[deck]->next || !decks[deck]->cutting.isEmpty();
			}
			if (!any) onward->stop();
		});
	}
	onward->start();
}

/*
 * Each deck's tune mended (snurra_tile::mend_itself) where the person has
 * chosen that: as it is loaded, as its scan is done, and looked at now and
 * then for the rest -- never while it is heard, a change under the ear
 * being the hand's.
 */
void snurra_dj_private::mend_each() {
	if (!snurra_tile::mends_each()) return;
	for (dj_deck *place : decks) {
		snurra_tile *tile = place->tile;
		if (!tile || !tile->state().player.empty() || tile->live()) continue;
		if (tile->playing() && tile->deck()->heard_gain() > 0.02f) continue;
		tile->mend_itself();
	}
}

void snurra_dj_private::even_tones() {
	bool any = false;
	for (dj_deck *one : decks) any = any || one->evened->isChecked();
	for (int i = 0; i < decks.size(); ++i) {
		dj_deck *place = decks[i];
		snurra_tile *tile = place->tile;
		if (!any || !tile || !tile->state().player.empty() || tile->live()) continue;
		const QString source = tile->state().sound_source();
		if (place->tone_of != source) {
			place->tone_of = source;
			place->tone = {};
			place->tone_set = false;
			if (!QFileInfo(source).isFile()) continue;
			const int rate = engine->rate();
			QPointer<dj_deck> held = place;
			QThreadPool::globalInstance()->start([held, source, rate] {
				snurra_tone tone;
				if (const std::unique_ptr<snurra_source> file = snurra_open_source(source, rate, 0); file && !file->stand_in()) tone = snurra_tone_of(*file, rate);
				QMetaObject::invokeMethod(QCoreApplication::instance(), [held, source, tone] {
					if (held && held->tone_of == source) held->tone = tone;
				}, Qt::QueuedConnection);
			});
		}
		if (!place->evened->isChecked()) continue;
		/* Heard, it is left as it is: a change under the ear is the hand's. */
		const bool heard = tile->playing() && tile->deck()->heard_gain() > 0.02f;
		if (place->tone_set && heard) continue;
		const snurra_tile *lead = nullptr;
		const dj_deck *from = nullptr;
		for (const dj_deck *other : decks)
			if (other != place && other->tile && other->tile->playing() && other->tone.known
			    && (!lead || other->tile->deck()->heard_gain() > lead->deck()->heard_gain())) {
				lead = other->tile;
				from = other;
			}
		if (!lead || !place->tone.known) continue;
		/* As that one sounds, what it was itself given counted in. */
		snurra_tone theirs = from->tone;
		for (int band = 0; band < 3; ++band) theirs.db[band] += double(lead->deck()->tone(band));
		float add[3];
		snurra_tone_match(place->tone, theirs, add);
		const bool same = std::abs(add[0] - tile->deck()->tone(0)) < 0.05f && std::abs(add[1] - tile->deck()->tone(1)) < 0.05f && std::abs(add[2] - tile->deck()->tone(2)) < 0.05f;
		place->tone_set = true;
		if (same) continue;
		tile->deck()->set_tone(add);
		if (score && i < int(score->on_deck.size()) && score->on_deck[size_t(i)] >= 0) score->toned.insert(score->on_deck[size_t(i)], { add[0], add[1], add[2] });
		place->evened->setToolTip(QObject::tr("Brought to the balance of %1: bass %2 dB, middle %3 dB, treble %4 dB").arg(lead->title())
		                                  .arg(double(add[0]), 0, 'f', 1).arg(double(add[1]), 0, 'f', 1).arg(double(add[2]), 0, 'f', 1));
		qCInfo(decks_log, "deck %d's tone to %s's: bass %+.1f, middle %+.1f, treble %+.1f dB", i + 1, qUtf8Printable(lead->title()), double(add[0]), double(add[1]), double(add[2]));
	}
}

/*
 * A file dropped on a deck that plays (the holder, 2026-12-19: "it should
 * try to automix them together with a direct switch over at the most
 * opportune moment and continue playing the new track"): its beats found, at
 * a glance where they are not known; its tempo matched; and the one playing
 * ended, to the frame, where a part of it begins, or else on every fourth
 * bar's line, the new one's first beat straight after. Until then the deck
 * plays as it did and says what is coming; loaded, unloaded or dropped on
 * again, the last thing asked stands. Where no beat is known, at once.
 */
void snurra_dj_private::cut_to(int i, const snurra_media &media) {
	dj_deck *place = decks[i];
	place->drop_next();
	place->cutting = media.path;
	place->cut_end_was = place->tile->state().end_us;
	place->head->set_coming(QObject::tr("next: %1").arg(snurra_title_of(media.path)));
	const int rate = engine->rate(), asked = ++place->next_asked;
	const auto stop = place->next_stop = std::make_shared<std::atomic<bool>>(false);
	QPointer<snurra_dj> self = q;
	QPointer<dj_deck> held = place;
	run_onward();
	snurra_sound_ends::pool()->start([this, self, held, stop, asked, rate, media, i] {
		const auto stopped = [stop] { return stop->load(); };
		const snurra_sound_ends::next_t next = snurra_sound_ends::next_after(media.path, { media.path }, QString(), rate, stopped);
		snurra_beat_grid grid;
		if (!next.path.isEmpty() && !stopped() && !snurra_cached_beats(media.path, -1, rate, grid))
			if (const std::unique_ptr<snurra_source> file = snurra_open_source(media.path, rate, 0, stopped)) grid = snurra_glance_beats(*file, rate, stopped);
		if (stopped()) return;
		QMetaObject::invokeMethod(QCoreApplication::instance(), [this, self, held, asked, i, media, next, grid] {
			if (!self || !held || held->next_asked != asked) return;
			if (next.path.isEmpty()) {
				qCWarning(decks_log, "%s was dropped on deck %d and cannot be played: the deck plays on as it was", qUtf8Printable(media.path), i + 1);
				held->drop_next();
				emit self->failed(held->name, snurra_dj::tr("snurra cannot play %1: it is not sound or video it can read.").arg(snurra_title_of(media.path)));
				return;
			}
			set_cut(i, media, next.first, next.length, grid, next.begins);
		}, Qt::QueuedConnection);
	});
}

void snurra_dj_private::set_cut(int i, const snurra_media &media, int64_t first, int64_t length, const snurra_beat_grid &grid, const std::vector<float> &begins) {
	dj_deck *place = decks[i];
	snurra_tile *tile = place->tile;
	if (!tile) return;
	if (!tile->playing()) {
		/* Stopped while its beats were looked for: then simply loaded. */
		snurra_media again = media;
		place->drop_next();
		q->load(i, again);
		return;
	}
	const int rate = engine->rate();
	const snurra_beat_grid mine = tile->beats_here();
	const double tempo = std::max(0.25, double(tile->tempo()));
	if (media.from_us > 0) first = snurra_us_to_frames(media.from_us, rate);
	/* The new one from its first beat, not the half of one before it. */
	if (grid.valid()) first = std::max(first, int64_t(std::llround(grid.first + std::ceil((double(first) - grid.first) / grid.period - 0.02) * grid.period)));
	/* The moment: a second and a half off, for its reader to be there. */
	const int64_t soonest = tile->frame_now() + int64_t(1.5 * rate * tempo), end = tile->deck()->length();
	int64_t at = soonest;
	QString why = QObject::tr("no beat known");
	if (mine.valid()) {
		constexpr int BEATS = 16;
		const auto line = [&](double frame) { return mine.first + std::round((frame - mine.first) / mine.period) * mine.period; };
		at = int64_t(std::llround(mine.first + std::ceil((double(soonest) - mine.first) / (BEATS * mine.period)) * BEATS * mine.period));
		why = QObject::tr("the fourth bar's line");
		/* A part of it beginning before then, or soon after, is better. */
		for (const QJsonValue &one : snurra_known_scans(tile->state().sound_source()).value(QStringLiteral("sections")).value.value(QLatin1String("cues")).toArray()) {
			const int64_t part = int64_t(std::llround(line(double(snurra_us_to_frames(qint64(one.toObject().value(QLatin1String("at_us")).toDouble()), rate)))));
			if (part < soonest || part > soonest + int64_t(2 * BEATS * mine.period)) continue;
			at = part;
			why = one.toObject().value(QLatin1String("name")).toString();
			break;
		}
	}
	if (end > 0) at = std::min(at, end);
	snurra_tile_state state = tile->state();
	snurra_tile_state next;
	next.source = media.path;
	next.duration_us = snurra_frames_to_us(length, rate);
	next.position_us = snurra_frames_to_us(first, rate);
	next.sampled_at_us = snurra_clock_us();
	next.playing = true;
	next.level = state.level;
	next.tempo = float(matching_tempo(mine.valid() ? mine.bpm() * tempo : 0, grid.valid() ? grid.bpm() : 0));
	next.key_lock = state.key_lock;
	if (!tile->eq_by_itself()) next.eq = state.eq;   /* a mend is that tune's alone */
	if (media.to_us > media.from_us) next.end_us = media.to_us;
	place->next = snurra_tile::embedded(*engine, next, nullptr, nullptr, nullptr, false, tile->deck());
	place->next->hide();
	tile->deck()->set_beyond(begins);
	tile->set_end_us(snurra_frames_to_us(at, rate));
	qCInfo(decks_log, "deck %d cuts from %s to %s in %.1f s, at its frame %lld (%s), at %.1f %% of its own tempo", i + 1, qUtf8Printable(state.source), qUtf8Printable(media.path),
	       double(at - tile->frame_now()) / rate / tempo, qlonglong(at), qUtf8Printable(why), double(next.tempo) * 100);
	play_on(i);
}

/*
 * Continuous play on a deck (the holder, 2026-12-16: "it picks up the next
 * tune after it, if it is a mix like this, or if it's cut up into files ...
 * they play straight after each other, try to ensure there is no pause from
 * file format jitter or complete silence"). A track of a mix: its end is
 * moved to the next one's, the same reader going on, so there is no join at
 * all. Another file: opened ahead on a deck of its own, at its first frame
 * that sounds, waiting in the engine for this one's last (snurra_deck::
 * waits_for); this, every 50 ms, only prepares it and afterwards puts it in
 * the deck's place. A player on the deck, or the decks an unfolded one
 * plays over, has its own order and is left alone.
 */
void snurra_dj_private::play_on(int i) {
	dj_deck *place = decks[i];
	snurra_tile *tile = place->tile;
	if (place->next && !place->next->deck()->waits_for()) {
		take_next(i);
		return;
	}
	/* Waiting for a deck that has gone from here, it would wait for ever. */
	if (place->next && (!tile || place->next->deck()->waits_for() != tile->deck())) place->drop_next();
	/* What was dropped on it comes next, whatever else would. */
	if (!place->cutting.isEmpty()) {
		if (place->next) as_the_deck(*place->next, *tile, false);
		return;
	}
	if (!place->onward->isChecked() || !tile || score || !tile->state().player.empty() || tile->live()) {
		if (place->next || place->next_looking) place->drop_next();
		return;
	}
	const snurra_tile_state state = tile->state();
	const int rate = engine->rate();
	const int64_t length = tile->deck()->length();
	if (length <= 0 || !tile->deck()->opened()) return;
	if (place->ends_of != state.sound_source()) find_ends(i);
	const int64_t end = place->sound_end > 0 ? std::min<int64_t>(length, place->sound_end) : length;
	const double left = double(end - tile->frame_now()) / rate / std::max(0.25, double(state.tempo));
	if (state.end_us > 0) {
		const std::vector<snurra_chapter> &tracks = tile->chapters();
		for (size_t track = 1; track < tracks.size(); ++track) {
			if (std::abs(tracks[track].start_us - state.end_us) > 2000) continue;
			if (left < 5 && tile->playing() && !tile->looping()) {
				const qint64 to = track + 1 < tracks.size() ? tracks[track + 1].start_us : -1;
				qCDebug(continuous_log, "deck %d plays on into track %d of %s, its end moved from %lld to %lld us (-1 the file's)", i + 1, int(track) + 1,
				        qUtf8Printable(state.source), qlonglong(state.end_us), qlonglong(to));
				tile->set_end_us(to);
			}
			return;
		}
	}
	if (left > 60) {
		/* Gone back in it, or not near its end: what follows is asked
		 * then, as the list stands then. */
		if (place->next || place->next_looking) place->drop_next();
		place->next_none = false;
		return;
	}
	if (place->next) {
		/* As the deck is set until the very end: what comes after is this
		 * deck's, at its fader, its tempo and its EQ. */
		as_the_deck(*place->next, *tile, true);
		tile->deck()->set_sound_end(place->sound_end);
		return;
	}
	if (left < 30 && place->ends_known && tile->playing() && !tile->looping() && !place->next_looking && !place->next_none) look_next(i);
}

/* Where the sound of what is on the deck ends, read by a reader of its own
 * as soon as it is there: a track may end in minutes of nothing. */
void snurra_dj_private::find_ends(int i) {
	dj_deck *place = decks[i];
	const snurra_tile_state state = place->tile->state();
	const QString source = state.sound_source();
	place->ends_of = source;
	place->sound_end = place->sound_length = 0;
	place->ends_known = false;
	const int rate = engine->rate(), track = state.audio_track;
	QPointer<dj_deck> held = place;
	/* Where its sound ends, which continuous play cuts by: with the next's
	 * look, not behind the global pool's long work. */
	snurra_sound_ends::pool()->start([held, source, rate, track] {
		const std::unique_ptr<snurra_source> file = snurra_open_source(source, rate, 0);
		int64_t length = 0, last = 0;
		if (file && !file->stand_in() && file->length() > 0) {
			if (track >= 0) file->choose_audio_track(track);
			last = std::max<int64_t>(0, snurra_sound_ends::last(*file, rate, length, nullptr));
		}
		qCDebug(continuous_log, "%s sounds to frame %lld of %lld", qUtf8Printable(source), qlonglong(last), qlonglong(length));
		QMetaObject::invokeMethod(QCoreApplication::instance(), [held, source, last, length] {
			if (!held || held->ends_of != source) return;
			held->sound_end = last;
			held->sound_length = length;
			held->ends_known = true;
		}, Qt::QueuedConnection);
	});
}

/* The tune after the deck's: in what the browser lists now; else as it
 * listed when this one was loaded; else in its folder; and after a folder's
 * last, the next folder's (sound_ends.h). One that cannot be played, or is
 * silence all through, is passed over. */
void snurra_dj_private::look_next(int i) {
	dj_deck *place = decks[i];
	const QString now = place->tile->state().source;
	QStringList list = browser->shown();
	if (!list.contains(now)) list = place->listed;
	const bool in_list = list.contains(now);
	const QStringList after = in_list ? list.mid(list.indexOf(now) + 1) : QStringList();
	const int rate = engine->rate(), asked = ++place->next_asked;
	place->next_looking = true;
	const auto stop = place->next_stop = std::make_shared<std::atomic<bool>>(false);
	QPointer<snurra_dj> self = q;
	QPointer<dj_deck> held = place;
	const QString root = snurra_sound_ends::root_for(now, browser->folder());
	snurra_sound_ends::pool()->start([this, self, held, stop, asked, rate, now, after, list, in_list, root, i] {
		const auto stopped = [stop] { return stop->load(); };
		/* Past the last, into the next folder: where what was listed is the
		 * whole of the tune's own, or the tune was of none of it. A search, a
		 * crate and a list of many folders are what was asked for, and end
		 * where they end. */
		const QString folder = QFileInfo(now).absolutePath();
		const bool one = !in_list
		                 || (std::all_of(list.begin(), list.end(), [&folder](const QString &path) { return QFileInfo(path).absolutePath() == folder; })
		                     && list.size() == snurra_sound_ends::in_folder(folder).size());
		const snurra_sound_ends::next_t next =
		        snurra_sound_ends::next_after(now, in_list ? after : snurra_sound_ends::after_in_folder(now), one ? root : QString(), rate, stopped);
		if (stopped()) return;
		QMetaObject::invokeMethod(QCoreApplication::instance(), [this, self, held, asked, i, now, next] {
			if (!self || !held || held->next_asked != asked) return;
			held->next_looking = false;
			held->next_none = next.path.isEmpty();
			if (next.path.isEmpty()) {
				qCInfo(continuous_log, "deck %d stops after %s: nothing to play follows it", i + 1, qUtf8Printable(now));
				return;
			}
			set_next(i, next.path, next.first, next.length, next.begins);
		}, Qt::QueuedConnection);
	});
}

void snurra_dj_private::set_next(int i, const QString &path, int64_t first, int64_t length, const std::vector<float> &begins) {
	dj_deck *place = decks[i];
	snurra_tile *tile = place->tile;
	if (!tile) return;
	const int rate = engine->rate();
	snurra_tile_state state = tile->state();
	snurra_tile_state next;
	next.source = path;
	next.duration_us = snurra_frames_to_us(length, rate);
	next.position_us = snurra_frames_to_us(first, rate);
	next.sampled_at_us = snurra_clock_us();
	next.playing = true;
	next.level = state.level;
	next.tempo = state.tempo;
	next.key_lock = state.key_lock;
	next.key_shift = state.key_shift;
	if (!tile->eq_by_itself()) next.eq = state.eq;   /* a mend is that tune's alone */
	place->next = snurra_tile::embedded(*engine, next, nullptr, nullptr, nullptr, false, tile->deck());
	place->next->hide();
	tile->deck()->set_beyond(begins);
	/* One recording cut into files -- side by side, and sounding up to the
	 * cut on both sides, but for what an encoder adds -- keeps its level. */
	const int64_t little = rate / 10;
	const bool cut = QFileInfo(path).path() == QFileInfo(state.source).path() && first < little && place->sound_end > 0
	                 && place->sound_length - place->sound_end < little;
	if (cut) {
		place->next->keep_match_trim(tile->match_trim());
		place->next->keep_mend(*tile);
	}
	qCInfo(continuous_log, "deck %d goes on from %s to %s, from its frame %lld%s", i + 1, qUtf8Printable(state.source), qUtf8Printable(path),
	       qlonglong(first), cut ? ", at the same level as one recording cut in two" : "");
	play_on(i);   /* as the deck is set now, before it can be heard */
}

/* The next is sounding: into the deck's place, the one before gone -- an
 * echo over its end ringing on, as at any load (unload). */
void snurra_dj_private::take_next(int i) {
	dj_deck *place = decks[i];
	snurra_tile *next = place->next;
	place->next = nullptr;
	place->cutting.clear();   /* done: nothing to put back */
	const QString path = next->state().source;
	std::vector<dj_deck::before_t> before = std::move(place->before);
	if (place->tile && place->sound_end > 0) {
		constexpr size_t MOST = 200;
		if (before.size() >= MOST) before.erase(before.begin());
		before.push_back({ place->tile->state().source, place->sound_end, std::max<int64_t>(place->sound_length, place->sound_end) });
	}
	unload(i);
	install(i, next, snurra_title_of(path));
	place->before = std::move(before);
	loaded(path);
}

/*
 * Wound back past the start of a tune continuous play came to: into the
 * one before, `short_of` frames from the end of its sound, as this deck is
 * set and playing if it plays. False where there is none, or it is gone.
 */
bool snurra_dj_private::wind_before(int i, int64_t short_of) {
	dj_deck *place = decks[i];
	snurra_tile *tile = place->tile;
	if (!tile || place->before.empty()) return false;
	std::vector<dj_deck::before_t> before = std::move(place->before);
	place->before.clear();
	while (!before.empty()) {
		const dj_deck::before_t one = before.back();
		before.pop_back();
		if (!QFileInfo(one.path).isFile()) {
			qCInfo(decks_log, "deck %d wound back past %s, no longer there", i + 1, qUtf8Printable(one.path));
			continue;
		}
		if (short_of > one.end && !before.empty()) {
			short_of -= one.end;
			continue;
		}
		const int rate = engine->rate();
		snurra_tile_state state;
		state.source = one.path;
		state.duration_us = snurra_frames_to_us(one.length, rate);
		state.position_us = snurra_frames_to_us(std::max<int64_t>(0, one.end - short_of), rate);
		state.sampled_at_us = snurra_clock_us();
		state.playing = tile->playing();
		state.level = tile->state().level;
		state.tempo = tile->state().tempo;
		state.key_lock = tile->state().key_lock;
		state.key_shift = tile->state().key_shift;
		if (!tile->eq_by_itself()) state.eq = tile->state().eq;
		snurra_tile *back = snurra_tile::embedded(*engine, state, nullptr, place, nullptr);
		as_the_deck(*back, *tile, true);
		qCInfo(decks_log, "deck %d wound back from %s into %s, %.1f s before its end", i + 1, qUtf8Printable(tile->state().source), qUtf8Printable(one.path),
		       double(short_of) / rate);
		unload(i);
		install(i, back, snurra_title_of(one.path));
		place->before = std::move(before);
		loaded(one.path);
		return true;
	}
	return false;
}

/*
 * The arrows wind the mix and not a deck of it (the holder, 2026-12-30:
 * "They should behave as if they are controlling the entire automated mix,
 * not a single channel"). A set unfolded on the decks is sought along its
 * timeline, its fades and rides with it. Else every deck that plays goes by
 * the same time heard, so they stay in step -- back no further than the
 * first of them to come to its start; one playing alone goes back into the
 * tune continuous play came from. Paused, the decks Space paused; none so,
 * the one that leads, or the only one.
 */
void snurra_dj_private::wind(int step, bool large, qint64 far_us) {
	if (!engine) return;
	const int rate = engine->rate();
	const qint64 now_us = snurra_clock_us();
	std::vector<int> moved;
	for (int i = 0; i < decks.size(); ++i)
		if (decks[i]->tile && decks[i]->tile->playing()) moved.push_back(i);
	if (moved.empty())
		for (int i = 0; i < decks.size(); ++i)
			for (const QPointer<snurra_tile> &one : paused)
				if (one && decks[i]->tile == one) moved.push_back(i);
	if (moved.empty() && sync_lead() >= 0) moved.push_back(sync_lead());
	if (moved.empty()) {
		for (int i = 0; i < decks.size(); ++i)
			if (decks[i]->tile) moved.push_back(i);
		if (moved.size() > 1 && !score) moved.resize(1);
	}
	if (moved.empty()) return;
	/* The step of the deck that leads, in the time it is heard in. */
	int lead = moved.front();
	for (int i : moved)
		if (i == sync_lead() || (!decks[lead]->tile->beats().valid() && decks[i]->tile->beats().valid())) lead = i;
	const snurra_tile *leads = decks[lead]->tile;
	const double by = step * (far_us ? double(far_us) : double(leads->jump_us(large)) / std::max(0.05, double(leads->tempo())));
	if (score) {
		int64_t now = score_time(now_us), end = 0;
		/* Not heard yet, the last winding: on from where it goes. */
		if (score->playing && wound_to >= 0 && now_us - wound_us < 1000000) now = wound_to + snurra_us_to_frames(now_us - wound_us, rate);
		for (int64_t one : score->end) end = std::max(end, one);
		const int64_t to = std::clamp<int64_t>(now + std::llround(by * rate / 1e6), 0, end);
		qCDebug(decks_log, "the set wound from %.3f s to %.3f s", double(now) / rate, double(to) / rate);
		seek_score(to);
		wound_to = to;
		wound_us = now_us;
		return;
	}
	double heard = by;
	for (int i : moved) {
		snurra_tile *tile = decks[i]->tile;
		if (tile->live()) continue;
		const double tempo = std::max(0.05, double(tile->tempo()));
		const int64_t at = tile->deck()->aimed_at(now_us);
		const double back = double(at) / rate * 1e6 / tempo;
		if (heard < -back) {
			if (moved.size() == 1 && wind_before(i, std::llround((-heard - back) * tempo * rate / 1e6))) return;
			heard = -back;
		}
		/* Played on, the next tune comes by itself: its last seconds are
		 * left to it, to be found and joined in. */
		constexpr double JOIN_US = 4e6;
		int64_t ends = decks[i]->sound_end > 0 ? decks[i]->sound_end : tile->deck()->length();
		if (tile->state().end_us > 0) ends = std::min(ends, snurra_us_to_frames(tile->state().end_us, rate));   /* a mix's track: its own */
		if (moved.size() == 1 && decks[i]->onward->isChecked() && ends > 0)
			heard = std::min(heard, std::max(0.0, double(ends - at) / rate * 1e6 / tempo - JOIN_US));
	}
	qCDebug(decks_log, "the mix wound by %.3f s of %.3f s asked, %d decks", heard / 1e6, by / 1e6, int(moved.size()));
	for (int i : moved) decks[i]->tile->jump_by(std::llround(heard * double(decks[i]->tile->tempo())));
}

void snurra_dj_private::install(int deck, snurra_tile *tile, const QString &name) {
	dj_deck *place = decks[deck];
	tile->set_sync_available(true);
	/* A deck is its waveform and its controls, as Traktor's: a film's
	 * picture opened above them in a window of 700 squeezed the controls
	 * and cut them off at the EQ (seen in Xvfb, 2026-11-18). Its button
	 * on the title opens it. */
	tile->set_picture_closed_at_first(true);
	place->tile = tile;
	place->head->set_tile(tile);
	place->tone_of.clear();   /* a deck of its own: heard, and evened, anew */
	mend_each();
	/* Its effects onto the deck's sound; a release effect's end stops
	 * this tile, and a beat is its grid's at its tempo. */
	place->effects->bind(tile->deck());
	if (pad) pad->again(deck);   /* held or going round, on the new tune too */
	{
		QPointer<snurra_tile> held = tile;
		place->effects->sample = [held](snurra_fx::hit_t hit, int beats) { snurra_sample_deck(held, hit, beats); };
		place->effects->on_stop = [held] {
			if (held) held->set_playing(false);
		};
		place->effects->beat_seconds = [held]() -> double {
			if (!held) return 0.5;
			const snurra_beat_grid grid = held->beats();
			if (!grid.valid() || grid.rate <= 0) return 0.5;
			return grid.period / grid.rate / std::max(0.25, double(held->deck()->tempo()));
		};
	}
	tile->set_waveform_colour(snurra_deck_waves::colour_of(deck));
	tile->set_on_mixer(mixer && !mixer->isHidden());
	if (layout.touch()) touch_deck(place, true);
	place->show_tempo(mixer && !mixer->isHidden());
	place->name = name;
	place->empty->hide();
	/* One player or its decks (sec 3f, 2026-11-24): a player on a deck
	 * unfolds by itself, so no Unfold, and no menu of its tracks to
	 * listen to -- both kept underneath (snurra_dj::unfold, plug_track). */
	place->unfold->hide();
	place->listen->setMenu(nullptr);
	/* Where another window can be started: on a phone the decks are
	 * the app, one screen, and there is no process to start. */
#ifdef Q_OS_ANDROID
	place->out->setVisible(false);
#else
	place->out->setVisible(server != nullptr);
#endif
	/* The deck's spare height to its tile -- its waveform -- not to gaps
	 * between the head's rows. */
	place->column->insertWidget(place->column->count() - 1, tile, 1);
	tile->show();
	place->seat_rows();
	snurra_dj *dj = q;
	QObject::connect(tile, &snurra_tile::failed, dj, [dj, name] {
		emit dj->failed(name, snurra_dj::tr("snurra cannot play %1: it is not sound or video it can read.").arg(name));
	});
	QObject::connect(tile, &snurra_tile::close_requested, dj, [this, deck] { unload(deck); });
	/* A range chosen on one deck's tempo is every deck's, as kept. */
	QObject::connect(tile, &snurra_tile::tempo_range_chosen, dj, [this](int tenths) {
		for (dj_deck *one : decks)
			if (one->tile) one->tile->set_tempo_range(tenths);
	});
	/* Sync: this deck's beat onto the other's, the phase bent out. */
	QObject::connect(tile, &snurra_tile::sync_requested, dj, [this, deck](snurra_tile *asking) {
		if (decks[deck]->sync_held) {
			hold_sync(deck, false);
			return;
		}
		const auto held = qScopeGuard([this, deck] {
			if (snurra_tile::sync_holds()) hold_sync(deck, true);
		});
		snurra_tile *other = sync_target(deck);
		qCDebug(decks_log, "deck %d syncs to %s, the lead %d%s", deck + 1, other ? qUtf8Printable(other->title()) : "nothing", sync_lead() + 1, locked_lead >= 0 ? ", locked" : "");
		/* No other playing: to what comes in, where that has a beat. */
		int64_t at_us = 0;
		double seconds = 0;
		const bool to_input = !(other && other->playing()) && input && input->beat(at_us, seconds);
		const snurra_tile::sync_t kind = snurra_tile::chosen_sync();
		const bool tempo = kind != snurra_tile::sync_place;
		const qint64 delta_us = to_input ? asking->match_beat(at_us, seconds, tempo) : asking->match_beat_of(other, tempo);
		if (asking->playing()) {
			/* The input's way to its beat is real time; a bend is the
			 * track's own frames, a tempo's more of them (keep_to_input). */
			if (delta_us != 0 && kind != snurra_tile::sync_tempo)
				asking->deck()->bend(to_input ? std::llround(double(delta_us) / 1e6 * asking->deck()->rate() * double(asking->tempo()))
				                              : snurra_us_to_frames(delta_us, asking->deck()->rate()));
			return;
		}
		/* And played (the holder, 2026-12-19: "sync button starts playing"):
		 * on the beat, unless the tempo alone was asked for. */
		qCInfo(decks_log, "deck %d synced and played, %s", deck + 1, qUtf8Printable(snurra_tile::sync_said(kind, false)));
		if (kind == snurra_tile::sync_tempo) asking->set_playing(true);
		else if (to_input) asking->start_on_beat(at_us, seconds, engine->latency_us() + 100000);
		else asking->start_on_beat_of(other && other->playing() ? other : nullptr, engine->latency_us() + 100000);
	});
	QObject::connect(tile, &snurra_tile::key_sync_requested, dj,
	                 [this, deck](snurra_tile *asking) {
		                 snurra_tile *other = sync_target(deck);
		                 if (!(other && other->playing()) && input && input->key() >= 0) asking->match_key(input->key());
		                 else asking->match_key_of(other);
	                 });
#ifdef CONFIG_SNURRA_STEMS
	/* "Make stems" on the deck: its stems when Demucs has made them, or
	 * at once where they were kept. */
	QObject::connect(tile, &snurra_tile::stems_requested, dj, [this](snurra_tile *asking) {
		const QString path = asking->state().sound_source();
		const QString kept = snurra_separation::kept(path);
		if (!kept.isEmpty()) asking->deck()->attach_stems(kept);
		else separate({ path });
	});
#endif
	/* Pulled out of the window by its title: a window of its own takes it
	 * there (project.md sec 3f), where this deck view is on the wire. */
	QObject::connect(tile, &snurra_tile::handle_released, dj, [this, deck](snurra_tile *, const QPoint &global) {
		if (server && !q->window()->frameGeometry().contains(global)) release(deck, global);
	});
	apply_crossfader();
	name_controls(deck);
	order_tabs_soon();
}

/*
 * Controllers (project.md sec 3f, step 6). The deck view's controls are
 * named by their slot -- ch_1_play ... ch_4_eq_high, crossfader -- and a
 * binding moves one from a hardware control. Alt held with the pointer
 * pressed on a control listens; the one hardware control moved clearly
 * binds to it (snurra_midi_learn), and nothing binds while unsure.
 */
/*
 * Controllers (project.md sec 3f, step 6): the deck view's controls named
 * by slot -- ch_1_play ... ch_4_eq_high, crossfader -- and moved by what
 * the person bound to them (snurra_controller, midi.h).
 */
/* An effect panel's controls (fx_panel.h), named for a controller after
 * `slot`, a deck's or the master's: the unit's on and knobs, each pad. */
void snurra_dj_private::name_effects(snurra_fx_panel *panel, const QString &slot) {
	/* The drums too, wherever a layout has them. */
	for (QWidget *widget : panel->findChildren<QWidget *>() + panel->drums()->findChildren<QWidget *>()) {
		const QString what = effect_control(widget->accessibleName());
		if (!what.isEmpty()) control_widget(widget, slot + what);
	}
}

void snurra_dj_private::name_controls(int deck) {
	if (deck >= decks.size()) return;
	const QString slot = QStringLiteral("ch_%1_").arg(deck + 1);
	/* The deck's own, there before any tune is: its load, and the large
	 * cue, play and sync, which on a phone are the only ones shown. */
	control_widget(decks[deck]->load, slot + QStringLiteral("load"));
	for (QToolButton *widget : decks[deck]->findChildren<QToolButton *>()) {
		const QString said = widget->accessibleName();
		if (said == QLatin1String("Play or pause")) control_widget(widget, slot + QStringLiteral("play"));
		else if (said.startsWith(QLatin1String("Cue: "))) control_widget(widget, slot + QStringLiteral("cue"));
		else if (said.startsWith(QLatin1String("Sync: "))) control_widget(widget, slot + QStringLiteral("sync"));
	}
	snurra_tile *tile = decks[deck]->tile;
	if (!tile) return;
	/* By what each says it is, which names stay put however a deck looks. */
	/* The deck's, not only the tile's: its layout may hold rows apart. */
	for (QWidget *widget : decks[deck]->findChildren<QWidget *>()) {
		const QString said = widget->accessibleName();
		if (said == QLatin1String("Level")) control_widget(widget, slot + QStringLiteral("level"));
		else if (said == QLatin1String("Tempo")) control_widget(widget, slot + QStringLiteral("tempo"));
		else if (said == QLatin1String("Cue")) control_widget(widget, slot + QStringLiteral("cue"));
		else if (said == QLatin1String("Sync")) control_widget(widget, slot + QStringLiteral("sync"));
		else if (said == QLatin1String("EQ")) control_widget(widget, slot + QStringLiteral("eq"));
		else if (said == QLatin1String("Loop")) control_widget(widget, slot + QStringLiteral("loop"));
		else if (said.startsWith(QLatin1String("Back "))) control_widget(widget, slot + QStringLiteral("jump_back"));
		else if (said.startsWith(QLatin1String("Forward "))) control_widget(widget, slot + QStringLiteral("jump_forward"));
		else if (said == QLatin1String("Key lock")) control_widget(widget, slot + QStringLiteral("key_lock"));
		/* The tile's own filter, where no mixer strip has one. */
		else if (said == QLatin1String("Filter")) control_widget(widget, slot + QStringLiteral("filter"));
		/* And its EQ's knobs, shown where no strip has them (eq_knobs.h). */
		else if (said == QLatin1String("EQ high")) control_widget(widget, slot + QStringLiteral("eq_high"));
		else if (said == QLatin1String("EQ mid")) control_widget(widget, slot + QStringLiteral("eq_mid"));
		else if (said == QLatin1String("EQ low")) control_widget(widget, slot + QStringLiteral("eq_low"));
		else if (said.endsWith(QLatin1String("kill the lows"))) control_widget(widget, slot + QStringLiteral("eq_low_kill"));
		else if (said.endsWith(QLatin1String("kill the mids"))) control_widget(widget, slot + QStringLiteral("eq_mid_kill"));
		else if (said.endsWith(QLatin1String("kill the highs"))) control_widget(widget, slot + QStringLiteral("eq_high_kill"));
		else if (said == QLatin1String("Play") || said == QLatin1String("Pause")) control_widget(widget, slot + QStringLiteral("play"));
		/* The record itself: a jog wheel, its turn and, learned the same
		 * way, its touch (snurra_controller names a button learned here
		 * the jog's touch). */
		else if (said == QLatin1String("Waveform")) control_widget(widget, slot + QStringLiteral("jog"));
	}
	name_effects(decks[deck]->effects, slot);
	/* The deck's own socket: a cue button on a controller is a plug with
	 * a fixed place (sec 3f). */
	control_widget(decks[deck]->listen, slot + QStringLiteral("listen"));
	control_widget(decks[deck]->onward, slot + QStringLiteral("continuous"));
	/* Its hot cues' pads, a deck's, each learned as a controller's pad. */
	tile->set_hot_cue_pads(true);
	/* The deck's, not only the tile's: its layout may hold them apart. */
	for (QToolButton *pad : decks[deck]->findChildren<QToolButton *>())
		if (pad->accessibleName().startsWith(QLatin1String("Hot cue ")))
			control_widget(pad, slot + QStringLiteral("hotcue_") + pad->accessibleName().section(QLatin1Char(' '), 2));
	/* Its stems' buttons (sec 3e), learned as a controller's stem pads. */
	for (QToolButton *stem : decks[deck]->findChildren<QToolButton *>()) {
		if (stem->accessibleName().startsWith(QLatin1String("Stem ")))
			control_widget(stem, slot + QStringLiteral("stem_") + stem->accessibleName().section(QLatin1Char(' '), 1));
		else if (stem->accessibleName().startsWith(QLatin1String("Effects on stem ")))
			control_widget(stem, slot + QStringLiteral("stem_") + stem->accessibleName().section(QLatin1Char(' '), 3) + QStringLiteral("_fx"));
	}
	if (QToolButton *make = decks[deck]->findChild<QToolButton *>(QStringLiteral("snurra-make-stems"))) control_widget(make, slot + QStringLiteral("make_stems"));
	/* Its strip on the mixer, learned there as a DJ mixer's knobs. */
	if (mixer && deck < mixer->deck_count()) {
		const snurra_mixer::strip &strip = mixer->strip_of(deck);
		control_widget(strip.high, slot + QStringLiteral("eq_high"));
		control_widget(strip.mid, slot + QStringLiteral("eq_mid"));
		control_widget(strip.low, slot + QStringLiteral("eq_low"));
#ifdef CONFIG_SNURRA_EQ_LINE
		control_widget(strip.line, slot + QStringLiteral("eq"));   /* its third held: low, mid or high */
#endif
		if (strip.knobs)
			for (int part = 0; part < 3; ++part) control_widget(strip.knobs->kill[part], slot + QLatin1String(part == 0 ? "eq_low_kill" : part == 1 ? "eq_mid_kill" : "eq_high_kill"));
		control_widget(strip.gain, slot + QStringLiteral("gain"));
		control_widget(strip.filter, slot + QStringLiteral("filter"));
		control_widget(strip.fader, slot + QStringLiteral("level"));
	}
	/* The deck itself, where its tile leaves room: its load. */
	control_widget(decks[deck], slot + QStringLiteral("load"));
}

/*
 * A drum pad's sound sampled from a deck (the KP3's sampler, project.md
 * sec 3f): the last `beats` beats of the track up to the last beat gone
 * by -- by its grid, or half seconds with none -- from the deck's own
 * history, so as heard before the effects and the EQ. Kept as a file
 * among the program's own (snurra_drum_sounds::take).
 */
void snurra_sample_deck(snurra_tile *tile, snurra_fx::hit_t hit, int beats) {
	if (!tile) return;
	snurra_deck *deck = tile->deck();
	const double rate = deck->rate();
	const snurra_beat_grid grid = tile->beats_here();
	const double now = double(deck->position_at(snurra_clock_us()));
	double period = rate / 2;
	double end = now;
	if (grid.valid() && grid.rate > 0) {
		const double to_deck = rate / grid.rate;
		period = grid.period * to_deck;
		const double first = grid.first * to_deck;
		end = first + std::floor((now - first) / period) * period;
	}
	const int64_t frames = std::llround(period * std::max(1, beats));
	const int64_t from = std::llround(end) - frames;
	if (from < 0 || !deck->ask_sample(from, frames)) return;
	/* The next period copies it; a second at most. */
	QTimer *wait = new QTimer(tile);
	wait->setInterval(20);
	auto tries = std::make_shared<int>(50);
	QObject::connect(wait, &QTimer::timeout, tile, [tile, wait, tries, hit, rate] {
		std::vector<float> got;
		if (tile->deck()->take_sample(got)) {
			if (!got.empty()) snurra_drum_sounds::all().take(hit, got, int(rate));
			wait->deleteLater();
		} else if (--*tries <= 0) {
			tile->deck()->cancel_sample();
			wait->deleteLater();
		}
	});
	wait->start();
}

void snurra_dj_private::rate(bool on) {
	if (on == bool(rating)) return;
	if (on) {
		if (!engine) engine = snurra_shared_engine();
		rating = std::make_unique<snurra_rating>(&engine->tap(), engine->rate());
		voice_of.clear();
		rated_input.reset();   /* what goes out, which it was made on */
		QObject::connect(rating.get(), &snurra_rating::changed, q, [this] { show_rating(); }, Qt::QueuedConnection);
		choose_rated();
	} else {
		rating.reset();
	}
	snurra_show_over(rating_window, on);
	show_rating();
}

void snurra_dj_private::choose_rated() {
	if (!rating) return;
	const std::shared_ptr<snurra_live_input> live = input ? input->input() : nullptr;
	std::shared_ptr<snurra_live_input> wanted;
	if (rates == QLatin1String("input")) wanted = live;
	/* Two seconds of nothing from here before it turns to the input: a
	 * break in a tune is not the end of the set. One heard here is in
	 * what goes out already. */
	else if (rates.isEmpty() && live && !input->heard() && snurra_clock_us() - engine->heard_last_us() > 2000000) wanted = live;
	if (wanted == rated_input) return;
	rated_input = wanted;
	qCInfo(rated_log, "rated now: %s", wanted ? qUtf8Printable(wanted->name()) : "what goes out");
	if (wanted) {
		/* The tap held by what it is in. */
		rating->listen_to(std::shared_ptr<snurra_tap>(wanted, &wanted->tap()), wanted->rate());
		rating->set_voice(-1);
		voice_of.clear();
	} else {
		rating->listen_to(std::shared_ptr<snurra_tap>(engine, &engine->tap()), engine->rate());
	}
	show_rating();
}

/*
 * The decks on the input's beat (the holder, 2026-12-19: "synchronize to
 * the input music (and optionally not play it)"): four times a second each
 * that plays has the input's tempo, and the way left to its beat taken a
 * little at a time by a bend, which is a tenth faster at most and has no
 * gap; what is left under 4 ms is left, as the input's beat is known no
 * nearer. Not while an automatic mix moves the decks: its tempos are its.
 */
static qint64 a_little_of(qint64 off_us) { return std::abs(off_us) > 12000 ? std::clamp<qint64>(off_us, -22000, 22000) : off_us / 2; }

void snurra_dj_private::keep_to_input() {
	if (!input || !input->leads_decks() || (score && score->playing)) return;
	int64_t at_us = 0;
	double seconds = 0;
	if (!input->beat(at_us, seconds)) return;
	for (dj_deck *deck : decks) {
		snurra_tile *tile = deck->tile;
		if (!tile || !tile->playing() || !tile->beats().valid()) continue;
		const qint64 off = tile->match_beat(at_us, seconds);
		if (std::abs(off) < 4000) continue;
		tile->deck()->bend(std::llround(double(a_little_of(off)) / 1e6 * tile->deck()->rate() * double(tile->tempo())));
	}
}

/*
 * The decks whose sync holds (snurra_tile::sync_holds): on the lead's tempo
 * and beat for as long as both play, four times a second, however the
 * lead's tempo is turned or its band drifts, as the other programs' SYNC
 * does. The lead itself follows nobody, held or not, so two decks held never
 * chase each other, and as the lead passes over by the faders the one that
 * led follows. Let go of by a hand on its own tempo, that being what the
 * hand is for -- the lead's turns them all. Another tune on the deck is held as the one before it was. Not
 * while an automatic mix moves the decks, nor while the input leads them.
 */
void snurra_dj_private::keep_synced() {
	if ((score && score->playing) || (input && input->leads_decks())) return;
	const snurra_tile::sync_t kind = snurra_tile::chosen_sync();
	const bool tempo = kind != snurra_tile::sync_place;
	for (int i = 0; i < decks.size(); ++i) {
		dj_deck *deck = decks[i];
		snurra_tile *tile = deck->tile;
		if (!tile) continue;
		tile->set_sync_held(deck->sync_held);   /* one come since shows it too */
		if (!deck->sync_held) continue;
		const QString source = tile->state().sound_source();
		if (tempo && i != sync_lead() && source == deck->held_source && std::abs(tile->tempo() - deck->held_tempo) > 0.0005f) {
			qCInfo(decks_log, "deck %d's sync let go of: its tempo was turned, %.4f from %.4f", i + 1, double(tile->tempo()), double(deck->held_tempo));
			hold_sync(i, false);
			continue;
		}
		snurra_tile *other = sync_target(i);
		if (tile->playing() && i != sync_lead() && tile->beats().valid()) {
			int64_t at_us = 0;
			double seconds = 0;
			qint64 off = 0;   /* of the track, not of the clock */
			if (other && other->playing()) off = tile->match_beat_of(other, tempo);
			else if (input && input->beat(at_us, seconds)) off = qint64(std::llround(double(tile->match_beat(at_us, seconds, tempo)) * double(tile->tempo())));
			if (kind != snurra_tile::sync_tempo && std::abs(off) >= 3000 && !tile->deck()->held_by_hand())
				tile->deck()->bend(snurra_us_to_frames(a_little_of(off), tile->deck()->rate()));
		}
		deck->held_source = source;
		deck->held_tempo = tile->tempo();
	}
}

/* Held from now, as it was just synced; or let go. */
void snurra_dj_private::hold_sync(int i, bool held) {
	dj_deck *deck = decks[i];
	if (!deck->tile) return;
	deck->sync_held = held;
	deck->tile->set_sync_held(held);
	deck->held_source = deck->tile->state().sound_source();
	deck->held_tempo = deck->tile->tempo();
	qCInfo(decks_log, "deck %d's sync %s", i + 1, held ? "held until pressed again" : "let go of");
}

void snurra_dj_private::show_rating() {
	rating_view->show_rating(rating.get());
	const int now = rating ? rating->now() : -1;
	rating_button->setText(now >= 0 ? snurra_dj::tr("RATE %1").arg(now) : snurra_dj::tr("RATE"));
}

/* The voice of what is heard is the leading deck's, as far as it is known
 * (beats.h): looked up as the tune changes. */
void snurra_dj_private::rate_voice_of(snurra_tile *leader) {
	const QString source = leader ? leader->state().sound_source() : QString();
	if (!rating || rated_input || source == voice_of) return;
	voice_of = source;
	rating->set_voice(source.isEmpty() ? -1 : snurra_cached_voice(source), source.isEmpty() ? -1 : snurra_cached_sung(source));
}

void snurra_dj_private::mark_matches() {
	if (mend_count++ % 4 == 0) mend_each();
	int key = -1;
	double bpm = 0;
	QString name;
	float loudest = 0;
	snurra_tile *leader = nullptr;
	for (int i = 0; i < decks.size(); ++i) {
		snurra_tile *tile = decks[i]->tile;
		if (!tile || !tile->playing() || tile->deck()->heard_gain() <= loudest) continue;
		const snurra_beat_grid grid = tile->beats();
		if (!grid.valid() && grid.key < 0) continue;
		loudest = tile->deck()->heard_gain();
		if (grid.valid()) leader = tile;
		/* The key heard, pitched or shifted, not the file's. */
		key = tile->key_heard();
		bpm = grid.valid() ? grid.bpm() * std::max(0.25, double(tile->deck()->tempo())) : 0;
		name = QObject::tr("deck %1").arg(QChar(QLatin1Char('A').unicode() + i));
	}
	/* No deck playing: what comes in, if its beat or key is known. */
	if (key < 0 && bpm <= 0 && input && input->listening()) {
		int64_t at_us = 0;
		double seconds = 0;
		key = input->key();
		if (input->beat(at_us, seconds)) bpm = 60 / seconds;
		name = QObject::tr("the input");
	}
	if (browser) browser->set_match(key, bpm, name);
	choose_rated();
	rate_voice_of(leader);
	/* Another deck heard with it, by their own beats: in time, or apart
	 * -- 15 ms is as near as hands get, half a beat as far as it goes. */
	if (rating && leader && loudest > 0) {
		const qint64 now = snurra_clock_us();
		for (dj_deck *deck : decks) {
			snurra_tile *tile = deck->tile;
			if (!tile || tile == leader || !tile->playing() || !tile->beats().valid()) continue;
			const double weight = tile->deck()->heard_gain() / loudest;
			if (weight < 0.1) continue;
			double apart = tile->beats_apart(leader, now);
			if (std::isnan(apart)) continue;
			apart = std::abs(apart);
			const double slack = 0.015 / std::max(0.2, 60 / std::max(1.0, tile->beats().bpm()));
			rating->note_in_time(1 - std::clamp((apart - slack) / (0.5 - slack), 0.0, 1.0), weight);
		}
	}
	/* Each deck's phase meter against the same deck: the sync's lead,
	 * where one is locked, else the one heard most. */
	heard_lead = leader;
	show_lead();
	if (even_count++ % 8 == 0) even_tones();
#ifdef CONFIG_SNURRA_STEMS
	/* Looked at rather than told: however the making of them ended -- done,
	 * failed, stopped -- a deck no longer waiting says so. */
	for (dj_deck *deck : decks)
		if (deck->tile) {
			const QString source = deck->tile->state().sound_source();
			deck->tile->set_separating(!separating.contains(source) ? -1 : separating.first() == source ? separated_percent : 0);
		}
#endif
}

void snurra_dj_private::leading_beat(int64_t &at_us, double &seconds) const {
	QList<snurra_tile *> tiles;
	for (dj_deck *deck : decks)
		if (deck->tile) tiles << deck->tile;
	snurra_tile::leading_beat(tiles, at_us, seconds);
	if (seconds <= 0 && input && !input->beat(at_us, seconds)) seconds = 0;
}

namespace {
/* Which part "eq_low", "eq_mid_kill" and the rest are of. */
int eq_part(const QString &what) {
	return what.contains(QLatin1String("eq_low")) ? 0 : what.contains(QLatin1String("eq_mid")) ? 1 : 2;
}

/* An EQ knob's dB, a DJ mixer's: all the way down kills, the middle is
 * flat, all the way up +6 dB; an encoder half a dB a step. */
float eq_knob(float now, bool relative, double at, int step) {
	if (relative) return std::clamp((now <= SNURRA_EQ_KILL ? -24.0f : now) + 0.5f * float(step), -24.0f, 6.0f);
	return at <= 0.0 ? SNURRA_EQ_KILL : at <= 0.5 ? float(-24.0 * (1 - 2 * at)) : float(12.0 * (at - 0.5));
}
}

/* A deck's state for a light on the controller: playing, a listener's
 * plug in it, its key lock -- 1 or 0. */
double snurra_dj_private::light_value(const QString &control) const {
	if (control == QLatin1String("record")) return engine && engine->recording_made() && engine->recording_made()->going() ? 1 : 0;
	if (control.startsWith(QLatin1String("sound_pad_"))) {
		const int pad = control.mid(10).toInt() - 1;
		return sounds && sounds->maker() && sounds->maker()->sounding(pad) ? 1 : 0;
	}
	if (control == QLatin1String("input_on")) return input && input->heard() ? 1 : 0;
	if (control == QLatin1String("phones_master"))
		return chosen_listener >= 0 && size_t(chosen_listener) < listeners.size() && listeners[size_t(chosen_listener)]->room_cued ? 1 : 0;
	if (!control.startsWith(QLatin1String("ch_"))) return 0;
	const int deck = control.section(QLatin1Char('_'), 1, 1).toInt() - 1;
	const QString what = control.section(QLatin1Char('_'), 2);
	snurra_tile *tile = deck >= 0 && deck < decks.size() ? decks[deck]->tile.data() : nullptr;
	if (what == QLatin1String("listen")) {
		for (const auto &one : listeners)
			if (one->deck == deck) return 1;
		return 0;
	}
	if (what == QLatin1String("continuous")) return deck >= 0 && deck < decks.size() && decks[deck]->onward->isChecked() ? 1 : 0;
	if (what == QLatin1String("crossfader_assign")) return deck >= 0 && deck < decks.size() && side_of(deck) != THRU ? 1 : 0;
	/* The effect on, as its button shows. */
	if (what == QLatin1String("fx_on")) {
		const snurra_fx_panel *panel = deck >= 0 && deck < decks.size() ? decks[deck]->effects : nullptr;
		if (panel)
			for (const QAbstractButton *one : panel->findChildren<QAbstractButton *>())
				if (effect_control(one->accessibleName()) == what) return one->isChecked() ? 1 : 0;
		return 0;
	}
	if (!tile) return 0;
	/* The cue lit where the deck stands paused on it (a CDJ's). */
	if (what == QLatin1String("cue"))
		return !tile->playing() && tile->cue_us() >= 0 && std::abs(tile->state().position_us - tile->cue_us()) < 20000 ? 1 : 0;
	/* Sync lit while the deck's beat goes as the one it would sync to,
	 * or twice or half as fast, within a twentieth of a per cent: in
	 * step, as a synced deck's is until the tempo is touched. */
	if (what == QLatin1String("sync")) {
		if (decks[deck]->sync_held) return 1;
		const snurra_tile *other = sync_target(deck);
		const snurra_beat_grid mine = tile->beats_here(), theirs = other ? other->beats_here() : snurra_beat_grid{};
		if (!other || mine.period <= 0 || theirs.period <= 0 || mine.rate <= 0 || theirs.rate <= 0) return 0;
		const double ratio = (mine.rate / mine.period * tile->tempo()) / (theirs.rate / theirs.period * other->tempo());
		for (double times : { 1.0, 2.0, 0.5 })
			if (std::abs(ratio / times - 1) < 0.0005) return 1;
		return 0;
	}
	if (what == QLatin1String("play")) return tile->playing() ? 1 : 0;
	if (what == QLatin1String("key_lock")) return tile->key_lock() ? 1 : 0;
	if (what == QLatin1String("slip")) return tile->slip() ? 1 : 0;
	if (what == QLatin1String("loop")) return tile->looping() ? 1 : 0;
	if (what.startsWith(QLatin1String("loop_size_"))) return tile->looping() && tile->loop_size() == what.mid(10).toInt() ? 1 : 0;
	if (what.endsWith(QLatin1String("_kill"))) return tile->state().eq.killed(eq_part(what)) || tile->state().eq.part_db(eq_part(what)) <= SNURRA_EQ_KILL ? 1 : 0;
	/* A stem's pad lit while it is heard. */
	if (what.startsWith(QLatin1String("stem_")) && what.endsWith(QLatin1String("_fx")))
		return tile->stem_fx(what.section(QLatin1Char('_'), 1, 1).toInt() - 1) ? 1 : 0;
	if (what.startsWith(QLatin1String("stem_"))) return tile->stem_level(what.mid(5).toInt() - 1) > 0 ? 1 : 0;
	/* A pad lit while its hot cue is set. */
	if (what.startsWith(QLatin1String("hotcue_")) && !what.endsWith(QLatin1String("_clear")))
		return tile->hot_cue_us(what.section(QLatin1Char('_'), 1, 1).toInt() - 1) >= 0 ? 1 : 0;
	return 0;
}

/*
 * `what`, an effect panel's control by its name, through that control
 * itself, so the screen shows what the controller did: the on button
 * toggled, a knob put at its place, stepped, or by a key taken out and in, a pad held for as long as
 * its key is, a release effect or a drum on the press. False for another
 * name.
 */
bool snurra_dj_private::apply_effect(snurra_fx_panel *panel, const QString &what, bool off, bool relative, double at, int step, bool key) {
	QWidget *found = nullptr;
	for (QWidget *one : panel->findChildren<QWidget *>() + panel->drums()->findChildren<QWidget *>())
		if (!what.isEmpty() && effect_control(one->accessibleName()) == what) found = one;
	if (!found) return false;
	/* The effect chosen: a step each way, a press the next, a knob's
	 * place its place down the list. */
	if (QComboBox *choice = qobject_cast<QComboBox *>(found)) {
		const int count = choice->count();
		if (count == 0 || (off && (key || !relative))) return true;
		int to = relative ? choice->currentIndex() + step : key ? choice->currentIndex() + 1 : int(std::lround(at * (count - 1)));
		to = ((to % count) + count) % count;
		if (to != choice->currentIndex()) choice->setCurrentIndex(to);
		return true;
	}
	if (snurra_knob *knob = qobject_cast<snurra_knob *>(found)) {
		/* A key learned on a knob: none of it, and back to where it rests. */
		if (key) {
			if (!off) knob->setValue(knob->value() > knob->minimum() ? knob->minimum() : knob->home());
			return true;
		}
		knob->setValue(relative ? knob->value() + step : knob->minimum() + int(std::lround(at * (knob->maximum() - knob->minimum()))));
		return true;
	}
	QAbstractButton *pad = qobject_cast<QAbstractButton *>(found);
	if (!pad) return true;
	if (pad->isCheckable()) {
		if (!off) pad->toggle();
	} else {
		/* As a hand's press and release: a click comes with them. */
		pad->setDown(!off);
		if (off) emit pad->released();
		else {
			emit pad->pressed();
			emit pad->clicked();
		}
	}
	return true;
}

void snurra_dj_private::apply(const QString &control, snurra_control_kind kind, const snurra_midi_event &event) {
	/* A press, a position 0 to 1, or a step, by what the control is. */
	const bool off = event.kind == snurra_midi_event::note_off || (event.kind == snurra_midi_event::cc && event.value < 64);
	double at = event.kind == snurra_midi_event::bend ? event.value / 16383.0 : event.value / 127.0;
	int step = 0;
	if (kind == snurra_control_kind::relative) step = snurra_relative_step(event.value);
	const bool relative = kind == snurra_control_kind::relative;
	at = std::clamp(at, 0.0, 1.0);
	/* The browser: a knob steps the choice, or puts it at its place down
	 * the list; a deck's load puts the chosen tune on that deck. */
	if (control == QLatin1String("browse")) {
		if (relative) browser->step_choice(step);
		else if (event.kind == snurra_midi_event::note_on || (event.kind == snurra_midi_event::cc && kind == snurra_control_kind::button))
			return;
		else browser->choose_row(int(std::lround(at * double(std::max(0, int(browser->shown().size()) - 1)))));
		return;
	}
	/* A sound effect's pad: sounding while held, as its trigger says. */
	if (control.startsWith(QLatin1String("sound_pad_"))) {
		const int pad = control.mid(10).toInt() - 1;
		if (!sounds || pad < 0 || pad >= SNURRA_SOUND_ALL) return;
		if (off) sounds->release(pad);
		else sounds->press(pad);
		return;
	}
	if (control == QLatin1String("sound_level") || control == QLatin1String("sound_echo")) {
		auto *knob = sounds ? sounds->findChild<QDial *>(control == QLatin1String("sound_level") ? QStringLiteral("snurra-sounds-level")
		                                                                                         : QStringLiteral("snurra-sounds-echo-mix"))
		                    : nullptr;
		if (knob) knob->setValue(relative ? knob->value() + step : int(std::lround(at * 100)));
		return;
	}
	/* The chosen tune previewed, or the preview stopped (Mixxx's
	 * [PreviewDeck1],LoadSelectedTrackAndPlay). */
	if (control == QLatin1String("preview")) {
		if (!off) q->preview(browser->current() == previewing ? QString() : browser->current());
		return;
	}
	/* Its buttons, a step each (a mapping's SelectNextTrack). */
	if (control == QLatin1String("browse_next") || control == QLatin1String("browse_prev")) {
		if (!off) browser->step_choice(control == QLatin1String("browse_next") ? 1 : -1);
		return;
	}
	/* Its knob's push, as Enter on the list: a folder entered, a tune
	 * asked to play (on the deck that takes it); and back out, as a
	 * phone's Back. */
	if (control == QLatin1String("browse_open") || control == QLatin1String("browse_back")) {
		if (off) return;
		if (control == QLatin1String("browse_back")) {
			if (!browser->go_back()) qCDebug(decks_log, "the browser's back pressed with nothing to go back out of");
			return;
		}
		QWidget *list = browser->list();
		QKeyEvent down(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier), up(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier);
		qCDebug(decks_log, "the browser's push: Enter on %s", qPrintable(browser->current()));
		QCoreApplication::sendEvent(list, &down);
		QCoreApplication::sendEvent(list, &up);
		return;
	}
	/* The headphones: the chosen listener's level, the room beside its
	 * plug, and the room whole (a DJ mixer's cue level, cue mix and
	 * master cue). */
	if (control == QLatin1String("phones_level") || control == QLatin1String("phones_mix") || control == QLatin1String("phones_master")) {
		listener_t *one = chosen_listener >= 0 && size_t(chosen_listener) < listeners.size() ? listeners[size_t(chosen_listener)].get() : nullptr;
		if (!one) {
			qCDebug(decks_log, "%s moved with no listener", qPrintable(control));
			return;
		}
		if (control == QLatin1String("phones_level")) {
			one->engine->set_master_level(float(std::clamp(relative ? double(one->engine->master_level()) + step * 0.01 : at, 0.0, 1.0)));
			return;
		}
		if (control == QLatin1String("phones_master")) {
			if (off) return;
			one->room_cued = !one->room_cued;
		} else {
			/* Its middle caught, as a filter's: both whole there. */
			const double mix = relative ? double(one->room_mix) + step * 0.01 : std::abs(at - 0.5) < 1.0 / 127 ? 0.5 : at;
			one->room_mix = float(std::clamp(mix, 0.0, 1.0));
		}
		hear_room(*one);
		return;
	}
	/* Sound coming in (input_panel.h): heard in the mix or not -- opened
	 * first where it is not yet -- its level there, and its gain. */
	if (control == QLatin1String("input_on") || control == QLatin1String("input_level") || control == QLatin1String("input_gain")) {
		if (!input) return;
		if (control == QLatin1String("input_on")) {
			auto *hear = input->findChild<QToolButton *>(QStringLiteral("snurra-input-hear"));
			if (off || !hear) return;
			if (!hear->isChecked() && !input->listening()) input->set_listening(true);
			if (!hear->isChecked() && !input->listening()) {
				qCInfo(decks_log, "the input not heard by a controller: it does not open");
				return;
			}
			hear->setChecked(!hear->isChecked());
			qCInfo(decks_log, "the input %s by a controller", hear->isChecked() ? "heard" : "no longer heard");
			return;
		}
		auto *knob = input->findChild<QDial *>(control == QLatin1String("input_level") ? QStringLiteral("snurra-input-level") : QStringLiteral("snurra-input-gain-db"));
		if (knob) knob->setValue(relative ? knob->value() + step : knob->minimum() + int(std::lround(at * (knob->maximum() - knob->minimum()))));
		return;
	}
	/* The view's next section, where its layout has them (a phone's, a
	 * small screen's): the music, a deck, the mixer, round again. */
	if (control == QLatin1String("view")) {
		if (off) return;
		const QStringList names = all_sections();
		if (names.isEmpty()) {
			qCDebug(decks_log, "the view's button pressed in a layout of no sections");
			return;
		}
		show_section(names.at((int(names.indexOf(section)) + 1) % int(names.size())));
		return;
	}
	if (control.startsWith(QLatin1String("ch_")) && control.endsWith(QLatin1String("_load"))) {
		if (off) return;
		const int deck = control.section(QLatin1Char('_'), 1, 1).toInt() - 1;
		const QStringList chosen = browser->chosen();
		if (deck < 0 || deck >= decks.size() || chosen.isEmpty()) return;
		snurra_media media;
		media.path = chosen.first();
		browser->current_part(media.from_us, media.to_us);
		q->load(deck, media);
		return;
	}
#ifdef CONFIG_SNURRA_FOLLOWERS
	/* The followers' switches and knobs, each by its device's word. */
	if (rack && rack->take(control, at, step, relative, off)) return;
#endif
	if (control == QLatin1String("master_level") || control.startsWith(QLatin1String("master_eq_"))) {
		if (!engine) engine = snurra_shared_engine();
		if (control == QLatin1String("master_level")) {
			engine->set_master_level(float(std::clamp(relative ? double(engine->master_level()) + step * 0.01 : at, 0.0, 1.0)));
		} else {
			const int part = eq_part(control);
			engine->set_master_eq(part, eq_knob(engine->master_eq(part), relative, at, step));
		}
		return;
	}
	if (control.startsWith(QLatin1String("master_"))) {
		if (master_fx) apply_effect(master_fx, control.mid(7), off, relative, at, step, kind == snurra_control_kind::button);
		return;
	}
	if (control == QLatin1String("record")) {
		if (!off) record->toggle_recording();
		return;
	}
	/* The touch pad: its two ways and its touch, whichever deck it is on. */
	if (control == QLatin1String("pad_touch")) {
		if (pad) pad->controller_touch(!off);
		return;
	}
	if (control == QLatin1String("pad_across") || control == QLatin1String("pad_up")) {
		if (!pad) return;
		const bool across = control == QLatin1String("pad_across");
		const double was = across ? pad->place().x() : pad->place().y();
		pad->controller_way(across, relative ? was + step / 128.0 : at);
		return;
	}
	if (control == QLatin1String("crossfader")) {
		q->set_crossfader(relative ? position + step / 64.0 : at * 2 - 1);
		return;
	}
	if (!control.startsWith(QLatin1String("ch_"))) return;
	const int deck = control.section(QLatin1Char('_'), 1, 1).toInt() - 1;
	const QString what = control.section(QLatin1Char('_'), 2);
	snurra_tile *tile = deck >= 0 && deck < decks.size() ? decks[deck]->tile : nullptr;
	if (!tile) return;
	if (what == QLatin1String("jog") || what == QLatin1String("jog_touch")) {
		jog(deck, what == QLatin1String("jog_touch"), off, relative ? step : 0, event.turn);
		return;
	}
	/* On the crossfader, or out of its reach (a mixer's assign switch as
	 * a button): a deck on it goes thru, one thru back to its default. */
	if (what == QLatin1String("crossfader_assign")) {
		if (off) return;
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (side_of(deck) == THRU) settings.remove(side_key(deck));
		else settings.setValue(side_key(deck), QStringLiteral("thru"));
		qCInfo(decks_log, "deck %d %s by a controller", deck + 1, side_of(deck) == THRU ? "back on the crossfader" : "out of the crossfader's reach");
		read_sides();
		name_sides();
		apply_crossfader();
		return;
	}
	/* The tempo's reach, a CDJ's range button: the next of its four on
	 * this deck, round again -- a move, not a setting kept. */
	if (what == QLatin1String("tempo_range")) {
		if (off) return;
		const int now = int(std::lround(tile->tempo_range() * 1000));
		int next = snurra_tile::TEMPO_RANGES[0];
		for (int tenths : snurra_tile::TEMPO_RANGES)
			if (tenths > now) {
				next = tenths;
				break;
			}
		qCInfo(decks_log, "deck %d's tempo range +-%.1f %% by a controller", deck + 1, next / 10.0);
		tile->set_tempo_range(next);
		return;
	}
	if (what == QLatin1String("continuous")) {
		if (!off) decks[deck]->onward->toggle();
		return;
	}
	if (what == QLatin1String("listen")) {
		if (off || listeners.empty()) return;
		const int chosen = std::min(chosen_listener, int(listeners.size()) - 1);
		plug(chosen, listeners[size_t(chosen)]->deck == deck ? -1 : deck);
		return;
	}
	if (what == QLatin1String("play") || what == QLatin1String("cue") || what == QLatin1String("sync") || what == QLatin1String("key_lock") || what == QLatin1String("slip")) {
		if (off) return;   /* on the press, not the release */
		if (what == QLatin1String("play")) tile->request_playing(!tile->playing());
		else if (what == QLatin1String("key_lock")) tile->set_key_lock(!tile->key_lock());
		else if (what == QLatin1String("slip")) tile->set_slip(!tile->slip());
		else if (what == QLatin1String("cue")) tile->cue();
		else emit tile->sync_requested(tile);
		return;
	}
	if (what == QLatin1String("make_stems")) {
		if (!off) emit tile->stems_requested(tile);
		return;
	}
	/* A stem through the effects: a button sends it or takes it back. */
	if (what.startsWith(QLatin1String("stem_")) && what.endsWith(QLatin1String("_fx"))) {
		const int index = what.section(QLatin1Char('_'), 1, 1).toInt() - 1;
		if (!off) tile->set_stem_fx(index, !tile->stem_fx(index));
		return;
	}
	/* A stem: a button turns it off or back on, a knob is its level. */
	if (what.startsWith(QLatin1String("stem_"))) {
		const int index = what.mid(5).toInt() - 1;
		if (kind == snurra_control_kind::button) {
			if (!off) tile->set_stem_level(index, tile->stem_level(index) > 0 ? 0 : 1);
		} else if (relative) {
			tile->set_stem_level(index, tile->stem_level(index) + float(step) / 32);
		} else {
			tile->set_stem_level(index, float(at));
		}
		return;
	}
	if (what.startsWith(QLatin1String("hotcue_"))) {
		const int index = what.section(QLatin1Char('_'), 1, 1).toInt() - 1;
		/* The release: a cue held in slip goes back. */
		if (off) {
			if (!what.endsWith(QLatin1String("_clear"))) tile->hot_cue_released();
			return;
		}
		if (what.endsWith(QLatin1String("_clear"))) tile->clear_hot_cue(index);
		else tile->hot_cue_pressed(index);
		return;
	}
	if (apply_effect(decks[deck]->effects, what, off, relative, at, step, kind == snurra_control_kind::button)) return;
	if (what == QLatin1String("filter")) {
		/* Its middle caught: a knob a step either side of centre is none. */
		const double from = relative ? double(tile->filter()) + step * 0.02 : std::abs(at - 0.5) < 1.0 / 127 ? 0.0 : at * 2 - 1;
		tile->set_filter(float(std::clamp(from, -1.0, 1.0)));
		return;
	}
	if (what == QLatin1String("gain")) {
		/* Its middle caught, as the filter's. */
		const double db = relative ? double(tile->gain_db()) + step * 0.5 : std::abs(at - 0.5) < 1.0 / 127 ? 0.0 : (at * 2 - 1) * 12;
		tile->set_gain_db(float(db));
		return;
	}
	/* The grid moved by hand: a beat here, earlier, later, twice or half. */
	if (what == QLatin1String("beat_here") || what.startsWith(QLatin1String("grid_")) || what.startsWith(QLatin1String("bpm_"))) {
		if (off) return;   /* on the press */
		if (what == QLatin1String("beat_here")) tile->beat_here();
		else if (what == QLatin1String("grid_earlier")) tile->move_beats(-10);
		else if (what == QLatin1String("grid_later")) tile->move_beats(10);
		else if (what == QLatin1String("bpm_double")) tile->scale_beats(2);
		else if (what == QLatin1String("bpm_halve")) tile->scale_beats(0.5);
		return;
	}
	/* The loop's length on a knob (a knob learned on the loop, midi.cpp):
	 * an encoder's turn halving or doubling it, a knob's place the size --
	 * while it plays too, a DJ controller's loop encoder, a roll's
	 * build-up. A press of it is the loop's own button's business. */
	if (what == QLatin1String("loop_size")) {
		if (relative) {
			if (step != 0) tile->change_loop(step > 0 ? 1 : -1);
		} else {
			tile->set_loop_size(int(std::lround(snurra_tile::LOOP_SMALLEST + at * (snurra_tile::LOOP_LARGEST - snurra_tile::LOOP_SMALLEST))));
		}
		return;
	}
	if (what.startsWith(QLatin1String("loop")) || what.startsWith(QLatin1String("jump_")) || what.endsWith(QLatin1String("_kill"))) {
		if (off) return;   /* on the press */
		if (what == QLatin1String("loop")) {
			tile->set_loop(!tile->looping());
		} else if (what == QLatin1String("loop_halve") || what == QLatin1String("loop_double")) {
			tile->change_loop(what == QLatin1String("loop_double") ? 1 : -1);
		} else if (what == QLatin1String("loop_in")) {
			tile->loop_in();
		} else if (what == QLatin1String("loop_out")) {
			tile->loop_out();
		} else if (what.startsWith(QLatin1String("loop_size_"))) {
			/* A pad of one size: on at that size, again off -- or, on
			 * at another size, that size. */
			const int size = what.mid(10).toInt();
			if (tile->looping() && tile->loop_size() == size) {
				tile->set_loop(false);
			} else {
				tile->set_loop_size(size);
				if (!tile->looping()) tile->set_loop(true);
			}
		} else if (what == QLatin1String("jump_halve") || what == QLatin1String("jump_double")) {
			tile->set_jump_size(tile->jump_size() + (what == QLatin1String("jump_double") ? 1 : -1));
		} else if (what.startsWith(QLatin1String("jump_"))) {
			/* jump_back, jump_forward: the size chosen; with _K after,
			 * 2 to K beats. */
			const int direction = what.startsWith(QLatin1String("jump_back")) ? -1 : 1;
			const QString size = what.section(QLatin1Char('_'), 2, 2);
			if (size.isEmpty()) tile->jump(direction, false);
			else tile->jump_beats(direction, size.toInt());
		} else {
			/* The switch, its knob kept; a knob turned all the way
			 * down is a kill too, and the press brings it up. */
			const int part = eq_part(what);
			if (tile->state().eq.part_db(part) <= SNURRA_EQ_KILL && !tile->state().eq.killed(part)) {
				float db[3] = { tile->state().eq.part_db(0), tile->state().eq.part_db(1), tile->state().eq.part_db(2) };
				db[part] = 0;
				tile->set_eq(db[0], db[1], db[2]);
			} else {
				tile->set_kill(part, !tile->state().eq.killed(part));
			}
		}
		return;
	}
	if (what == QLatin1String("bend_up") || what == QLatin1String("bend_down")) {
		bend(deck, off ? 0 : what == QLatin1String("bend_up") ? 1 : -1);
		return;
	}
	if (what == QLatin1String("level")) {
		tile->set_level(relative ? tile->level() + step : int(std::lround(at * 100)));
	} else if (what == QLatin1String("tempo")) {
		/* The deck's own range (+-16 % by default), the middle 1. */
		const double range = tile->tempo_range();
		/* A 7-bit control's middle, 64 of 127, is no exact half: caught,
		 * as the filter's and the gain's are, else "zero" on the hardware
		 * was +0.13 % at +-16 % and drifted against a deck at 1. */
		const double centred = std::abs(at - 0.5) < 1.0 / 127 ? 0.5 : at;
		tile->set_tempo(float(relative ? tile->tempo() + step * 0.001 : 1 + (centred * 2 - 1) * range));
	} else if (what.startsWith(QLatin1String("eq_"))) {
		const int band = eq_part(what);
		float db[3] = { tile->state().eq.part_db(0), tile->state().eq.part_db(1), tile->state().eq.part_db(2) };
		db[band] = eq_knob(db[band], relative, at, step);
		tile->set_eq(db[0], db[1], db[2]);
	}
}

/*
 * The keys (project.md sec 3f, "Keys"): a key pressed anywhere in the
 * view moves the action the person or the build gave it -- before the
 * control with the focus, so a list that types into its search field
 * plays the deck on D as Mixxx's does -- but a key typed into a text
 * field is the field's. Held, a key does it again only where that is
 * what holding means (a step, a jump); a nudge is held as a controller's
 * bend button is, and a hot cue let go goes back in slip. While a
 * control listens for its hardware (learn, Alt held), the key pressed is
 * bound to it instead.
 */
bool snurra_dj_private::take_key(QObject *watched, QEvent *event) {
	const QEvent::Type type = event->type();
	if (type != QEvent::KeyPress && type != QEvent::KeyRelease && type != QEvent::ShortcutOverride) return false;
	QWidget *widget = qobject_cast<QWidget *>(watched);
	if (!keys || !widget || (widget != q && !q->isAncestorOf(widget))) return false;
	QKeyEvent *key = static_cast<QKeyEvent *>(event);
	if (type == QEvent::KeyRelease) {
		if (key->isAutoRepeat()) return keys_held.contains(key->key());
		const QString control = keys_held.take(key->key());
		if (control.isEmpty()) return false;
		key_action(control, true);
		return true;
	}
	const int pressed = key->key();
	const bool modifier_only = pressed == Qt::Key_Shift || pressed == Qt::Key_Control || pressed == Qt::Key_Alt || pressed == Qt::Key_Meta
	                           || pressed == Qt::Key_AltGr || pressed == Qt::Key_unknown;
	/* Learning: whichever key comes, a text field's too. Alt, held to
	 * learn, is no part of it. */
	if (controller && !controller->learning_control().isEmpty() && !modifier_only) {
		if (type == QEvent::ShortcutOverride) {
			event->accept();
			return true;
		}
		const QString control = controller->learning_control();
		controller->stop_learning();
		learn_key(control, QKeySequence(QKeyCombination(key->modifiers() & ~(Qt::AltModifier | Qt::KeypadModifier), Qt::Key(pressed))));
		return true;
	}
	/* The grid edit's keys, its lanes in focus, are its own. */
	if (modifier_only || typed_into(widget) || (widget == waves && waves->takes_key(*key))) return false;
	const QString control = keys->control_for(key->keyCombination());
	if (control.isEmpty() || !key_reaches(control)) return false;
	/* The arrows' own use, of what a keyboard came to: a list is gone up
	 * and down in, a knob turned. */
	if (control.startsWith(QLatin1String("mix_"))) {
		/* Not taken there, at a list's end, the same press comes to each
		 * widget round it in turn, and is not the mix's then either. */
		const bool same = left_key == event && left_at == key->timestamp() && left_to && widget->isAncestorOf(left_to);
		if (same || moves_by_arrows(widget, *key)) {
			if (!same) {
				left_key = event;
				left_at = key->timestamp();
				left_to = widget;
			}
			return false;
		}
	}
	left_key = nullptr;
	/* Before any shortcut of the view's or the browser's. */
	if (type == QEvent::ShortcutOverride) {
		event->accept();
		return true;
	}
	if (key->isAutoRepeat()) {
		if (keys->repeats(control)) key_action(control, false);
		return true;
	}
	keys_held.insert(pressed, control);
	qCDebug(decks_log, "the key %s pressed: %s", qPrintable(QKeySequence(key->keyCombination()).toString(QKeySequence::PortableText)), qPrintable(control));
	key_action(control, false);
	return true;
}

/* Whether the action has something to move here: a deck the view has. */
bool snurra_dj_private::key_reaches(const QString &control) const {
	if (!control.startsWith(QLatin1String("ch_"))) return true;
	const int deck = control.section(QLatin1Char('_'), 1, 1).toInt() - 1;
	return deck >= 0 && deck < decks.size();
}

void snurra_dj_private::key_action(const QString &control, bool off) {
	/* The crossfader stepped, as Mixxx's G and H: a tenth of the way, or
	 * a hundredth. */
	if (control.startsWith(QLatin1String("crossfader_"))) {
		if (off) return;
		const QString way = control.mid(11);
		if (way == QLatin1String("centre")) q->set_crossfader(0);
		else q->set_crossfader(position + (way.startsWith(QLatin1String("left")) ? -1 : 1) * (way.endsWith(QLatin1String("_small")) ? 0.02 : 0.2));
		return;
	}
	if (control.startsWith(QLatin1String("mix_"))) {
		if (off) return;
		const int step = control.startsWith(QLatin1String("mix_back")) ? -1 : 1;
		wind(step, control.endsWith(QLatin1String("_large")), control.endsWith(QLatin1String("_far")) ? qint64(600) * 1000000 : 0);
		return;
	}
	const QString what = control.section(QLatin1Char('_'), 2);
	if (what.startsWith(QLatin1String("tempo_"))) {
		const int deck = control.section(QLatin1Char('_'), 1, 1).toInt() - 1;
		snurra_tile *tile = deck >= 0 && deck < decks.size() ? decks[deck]->tile.data() : nullptr;
		if (off || !tile) return;
		/* A per cent, or a tenth of one (the slider's own step), within
		 * the deck's range -- or no further out than it stands, synced
		 * past it. */
		const double step = (what.endsWith(QLatin1String("_small")) ? 0.001 : 0.01) * (what.startsWith(QLatin1String("tempo_up")) ? 1 : -1);
		const double range = tile->tempo_range();
		const double was = tile->tempo();
		tile->set_tempo(float(std::clamp(was + step, std::min(was, 1 - range), std::max(was, 1 + range))));
		return;
	}
	/* The rest as a controller's button: pressed, and let go. */
	snurra_midi_event press;
	press.port = QStringLiteral("keyboard");
	press.kind = off ? snurra_midi_event::note_off : snurra_midi_event::note_on;
	press.value = off ? 0 : 127;
	press.at_us = snurra_clock_us();
	apply(control, snurra_control_kind::button, press);
}

/* A key bound by learning: on a control a press moves, that control's
 * key; on one that stands somewhere along a way (a fader, a knob, the
 * crossfader) none, since a key goes one way -- the keys' window has
 * those, a step each way. */
void snurra_dj_private::learn_key(const QString &control, const QKeySequence &key) {
	const QString what = control.startsWith(QLatin1String("ch_")) ? control.section(QLatin1Char('_'), 2) : control;
	static const QStringList ALONG{ QStringLiteral("tempo"),        QStringLiteral("level"),      QStringLiteral("gain"),        QStringLiteral("filter"),
		                        QStringLiteral("eq_high"),      QStringLiteral("eq_mid"),     QStringLiteral("eq_low"),      QStringLiteral("jog"),
		                        QStringLiteral("loop_size"),    QStringLiteral("crossfader"), QStringLiteral("browse"),      QStringLiteral("master_level"),
		                        QStringLiteral("sound_level"),  QStringLiteral("sound_echo"), QStringLiteral("pad_across"),  QStringLiteral("pad_up"),
		                        QStringLiteral("master_eq_high"), QStringLiteral("master_eq_mid"), QStringLiteral("master_eq_low") };
	if (ALONG.contains(what)) {
		qCInfo(decks_log, "the key %s pressed to learn on %s, which stands along a way: not bound", qPrintable(key.toString(QKeySequence::PortableText)), qPrintable(control));
		snurra_hint(QCursor::pos(), snurra_dj::tr("A key moves %1 one way only: choose its keys under \"keys\"").arg(snurra_key_map::words_for(control)));
		return;
	}
	const QString took = keys->choose(control, key);
	qCInfo(decks_log, "the key %s learned on %s%s", qPrintable(key.toString(QKeySequence::PortableText)), qPrintable(control),
	       took.isEmpty() ? "" : qPrintable(QStringLiteral(", taken from ") + took));
	snurra_hint(QCursor::pos(), took.isEmpty() ? QStringLiteral("%1 -> %2").arg(key.toString(QKeySequence::NativeText), control)
	                                           : snurra_dj::tr("%1 -> %2 (no longer %3)").arg(key.toString(QKeySequence::NativeText), control, took));
}

/*
 * A bend button held (Mixxx's rate_temp): the deck four per cent faster
 * or slower until it is let go, its tempo as it was -- a hand on the
 * platter's edge, drawing one beat onto another. Asked of the deck a
 * fiftieth of a second at a time.
 */
void snurra_dj_private::bend(int i, int way) {
	dj_deck *deck = i >= 0 && i < decks.size() ? decks[i] : nullptr;
	if (!deck) return;
	if (!deck->bending) {
		deck->bending = new QTimer(deck);
		deck->bending->setInterval(20);
		deck->bending->setTimerType(Qt::PreciseTimer);
		QObject::connect(deck->bending, &QTimer::timeout, deck, [deck] {
			if (!deck->tile || !deck->tile->playing()) return;
			const double since = double(deck->bent.restart()) / 1000;
			deck->tile->deck()->bend(int64_t(std::lround(deck->bend_way * 0.04 * std::min(since, 0.2) * deck->tile->deck()->rate())));
		});
	}
	deck->bend_way = way;
	if (way == 0) {
		deck->bending->stop();
		return;
	}
	deck->bent.start();
	deck->bending->start();
}

/*
 * A controller's jog wheel (project.md sec 3f, c3 step 4), as Mixxx's and
 * Traktor's: touched, the hand is on the platter and a turn scratches --
 * the deck held, the record moved with the wheel; untouched, a turn
 * nudges a deck that plays (a bend, as a turntable's platter edge) and
 * moves one that does not, held while it turns and let go a moment after
 * the last tick. A turn is 1.8 s of the record, a 33 1/3 record's, and
 * as many ticks as the wheel makes: 128, Mixxx's default, unless the
 * person said (jog_dialog).
 */
void snurra_dj_private::jog(int i, bool touch, bool off, int step, int turn) {
	if (on_jog_tick && !(touch && off)) {
		/* Being counted: nothing moves, but a deck held is let go. */
		if (!touch) on_jog_tick(step);
		return;
	}
	dj_deck *deck = i >= 0 && i < decks.size() ? decks[i] : nullptr;
	snurra_tile *tile = deck ? deck->tile.data() : nullptr;
	if (!tile) return;
	snurra_deck *sound = tile->deck();
	const double rate = std::max(1, sound->rate());
	auto take_hold = [&] {
		if (sound->held_by_hand()) return;
		deck->jog_hand = double(sound->position_at(snurra_clock_us()));
		sound->set_hand(deck->jog_hand);
		tile->hold_by_hand(true);
	};
	if (touch) {
		deck->jog_touched = !off;
		if (deck->jog_release) deck->jog_release->stop();
		if (!off) take_hold();
		else tile->hold_by_hand(false);
		return;
	}
	if (step == 0) return;
	/* Its own binding's steps a turn where it says (a platter's 4096),
	 * else the count for every wheel. */
	const double frames = step * 1.8 / (turn > 0 ? turn : jog_ticks) * rate;
	if (!deck->jog_touched && tile->playing()) {
		/* A tenth of the record's move, played over the next moments:
		 * a wheel given a push draws the beat ahead, not jumps it. */
		sound->bend(int64_t(std::lround(frames / 10)));
		return;
	}
	take_hold();
	deck->jog_hand = std::max(0.0, deck->jog_hand + frames);
	sound->set_hand(deck->jog_hand);
	if (deck->jog_touched) return;
	if (!deck->jog_release) {
		deck->jog_release = new QTimer(deck);
		deck->jog_release->setSingleShot(true);
		deck->jog_release->setInterval(120);
		QObject::connect(deck->jog_release, &QTimer::timeout, deck, [deck] {
			if (!deck->tile || deck->jog_touched) return;
			snurra_tile *tile = deck->tile.data();
			snurra_deck *sound = tile->deck();
			deck->tile->hold_by_hand(false);
			/* Paused, where the hand put it, whether or not the sound's
			 * own thread came by while it held: one that did not -- a
			 * loaded machine, a long buffer -- left the record where it
			 * was (the S4's test on the NAS, 2026-12-22). */
			if (!tile->playing()) {
				const double rate = std::max(1, sound->rate());
				const double now = double(sound->position_at(snurra_clock_us()));
				const qint64 off_us = qint64(std::llround((deck->jog_hand - now) / rate * 1e6));
				qCDebug(decks_log, "a paused deck let go by its wheel at %.3f s", deck->jog_hand / rate);
				if (std::abs(off_us) > 1000) tile->seek_by(off_us);
			}
		});
	}
	deck->jog_release->start();
}

/*
 * How many ticks a wheel makes a turn, so that a record scratched goes as
 * far as the platter did: turned once round it is counted, or it is
 * typed, from the controller's papers. One count for all the wheels.
 */
void snurra_dj_private::jog_dialog() {
	QDialog *asked = new QDialog(q);
	asked->setObjectName(QStringLiteral("snurra-jog-dialog"));
	asked->setAttribute(Qt::WA_DeleteOnClose);
	asked->setWindowTitle(snurra_dj::tr("Jog wheel"));
	QVBoxLayout *rows = new QVBoxLayout(asked);
	QLabel *said = new QLabel(snurra_dj::tr("Turn the wheel once round, one way, and the ticks are counted; or type them. "
	                                        "The wheel is learned first, on a deck's waveform."), asked);
	said->setWordWrap(true);
	rows->addWidget(said);
	QSpinBox *ticks = new QSpinBox(asked);
	ticks->setAccessibleName(snurra_dj::tr("Ticks a turn"));
	ticks->setRange(8, 20000);
	ticks->setValue(jog_ticks);
	ticks->setSuffix(snurra_dj::tr(" ticks a turn"));
	rows->addWidget(ticks);
	QDialogButtonBox *answers = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, asked);
	rows->addWidget(answers);
	auto turned = std::make_shared<int>(0);
	on_jog_tick = [turned, ticks](int step) {
		*turned += step;
		if (std::abs(*turned) >= ticks->minimum()) ticks->setValue(std::abs(*turned));
	};
	QObject::connect(asked, &QDialog::finished, asked, [this] { on_jog_tick = nullptr; });
	auto keep = [this](int chosen) {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (chosen > 0) kept.setValue(QStringLiteral("controllers/jog_ticks"), chosen);
		else kept.remove(QStringLiteral("controllers/jog_ticks"));
		jog_ticks = chosen > 0 ? chosen : JOG_TICKS;
	};
	/* As it was found and left is no choice. */
	QObject::connect(answers, &QDialogButtonBox::accepted, asked, [this, asked, ticks, keep] {
		if (ticks->value() != jog_ticks) keep(ticks->value());
		asked->accept();
	});
	QObject::connect(answers, &QDialogButtonBox::rejected, asked, &QDialog::reject);
	QObject::connect(answers->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, asked, [asked, keep] {
		keep(0);
		asked->accept();
	});
	snurra_open(asked);
}

#ifdef CONFIG_SNURRA_STEMS
/*
 * The library's "Separate into stems": each track through Demucs in
 * turn, kept, and a deck it is loaded on from then on has its stems
 * (snurra_tile::stems_for). One progress for the round, Stop ending it.
 */
void snurra_dj_private::separate(const QStringList &paths, bool quietly) {
	const bool idle = separating.isEmpty();
	for (const QString &path : paths) {
		if (separating.contains(path)) continue;
		separating << path;
		if (quietly) separating_quietly.insert(path);
	}
	if (!separation) {
		separation = new snurra_separation(q);
		QObject::connect(separation, &snurra_separation::progress, q, [this](int percent) {
			if (separate_progress) separate_progress->setValue(percent);
			separated_percent = percent;
		});
		QObject::connect(separation, &snurra_separation::finished, q, [this](const QString &stems) {
			const QString path = separating.takeFirst();
			/* The catchiness meter's voice, now there are stems to hear it in:
			 * off the GUI's thread, a second or two. */
			QThreadPool::globalInstance()->start([path, stems] { snurra_hear_voice_of(path, stems); });
			separating_quietly.remove(path);
			/* A deck playing it has its stems from its next block on, and
			 * so has a pre-listen's mirror of that deck. */
			for (dj_deck *place : decks) {
				snurra_tile *tile = place->tile.data();
				if (!tile || tile->state().sound_source() != path || !tile->state().player.empty()) continue;
				tile->deck()->attach_stems(stems);
				for (const auto &one : listeners)
					if (one->tapped == tile && one->track < 0 && one->mirror) one->mirror->attach_stems(stems);
			}
			++separated;
			separate_next();
		});
		QObject::connect(separation, &snurra_separation::failed, q, [this](const QString &why) {
			const QString path = separating.takeFirst();
			const QString which = QFileInfo(path).fileName();
			/* One a load asked for: said in the log, and on with the rest. */
			if (separating_quietly.remove(path)) {
				qWarning("snurra: separating %s on its load: %s", qPrintable(which), qPrintable(why));
				separate_next();
				return;
			}
			if (separate_progress) separate_progress->deleteLater();
			separating.clear();
			separating_quietly.clear();
			snurra_say(q, QMessageBox::Warning, QObject::tr("Separate into stems"), QStringLiteral("%1: %2").arg(which, why));
		});
	}
	if (idle) {
		separated = 0;
		separate_next();
	}
}

void snurra_dj_private::separate_next() {
	if (separating.isEmpty()) {
		if (separate_progress) separate_progress->deleteLater();
		return;
	}
	const QString path = separating.first();
	separated_percent = 0;
	/* Asked by a load: no window; the deck has its stems when done. */
	if (separating_quietly.contains(path)) {
		if (separate_progress) separate_progress->deleteLater();
		if (!separation->start(path)) {
			qWarning("snurra: separating %s on its load: %s", qPrintable(QFileInfo(path).fileName()), qPrintable(separation->error()));
			separating.removeFirst();
			separating_quietly.remove(path);
			separate_next();
		}
		return;
	}
	if (!separate_progress) {
		separate_progress = new QProgressDialog(QString(), QObject::tr("Stop"), 0, 100, q);
		separate_progress->setObjectName(QStringLiteral("snurra-separate-progress"));
		separate_progress->setWindowTitle(QObject::tr("Separate into stems"));
		separate_progress->setMinimumDuration(0);
		separate_progress->setAutoClose(false);
		separate_progress->setAutoReset(false);
		QObject::connect(separate_progress, &QProgressDialog::canceled, q, [this] {
			separation->cancel();
			separating.clear();
			separating_quietly.clear();
			if (separate_progress) separate_progress->deleteLater();
		});
	}
	separate_progress->setLabelText(QObject::tr("Separating %1 of %2: %3 -- a deck playing it has its stems when this is done")
	                                        .arg(separated + 1)
	                                        .arg(separated + separating.size())
	                                        .arg(QFileInfo(path).fileName()));
	separate_progress->setValue(0);
	if (!separation->start(path)) {
		const QString why = separation->error();
		separating.clear();
		if (separate_progress) separate_progress->deleteLater();
		snurra_say(q, QMessageBox::Warning, QObject::tr("Separate into stems"), why);
	}
}
#endif

/*
 * Pre-listen as a plug (project.md sec 3f, the holder: "running around with
 * a plug and plugging yourself into different points"): a listener's
 * output plays a mirror of the deck it is plugged into -- the same track,
 * in step on the shared clock, its tempo, key and EQ followed -- at full
 * level, so it hears the deck before the room's fader and crossfader.
 * Moving the plug is retiring one mirror and making another.
 */
void snurra_dj_private::mirror(listener_t &one) {
	snurra_tile *tile = one.deck >= 0 && one.deck < decks.size() ? decks[one.deck]->tile.data() : nullptr;
	one.tapped = tile;
	if (!tile) return;
	/* A track gone with the player that held it: the deck itself. */
	if (one.track >= tile->player_tracks()) one.track = -1;
	snurra_deck::start_t start = snurra_tile::start_for(one.track >= 0 ? tile->player_track(one.track) : tile->state(), one.engine->rate());
	start.level = 1;
	start.playing = false;
	one.mirror = one.engine->add(start);
	one.playing = false;
	if (one.track >= 0) {
		/* As the player hears it: its own level match, before the
		 * player's envelope and the deck's fader. */
		const snurra_tile_state &state = tile->player_track(one.track);
		snurra_beat_grid grid;
		one.trim = snurra_loudness_matched()
		                   && snurra_cached_beats(state.sound_source(), state.audio_track, one.engine->rate(), grid)
		           ? snurra_loudness_trim(grid)
		           : 1.0f;
	}
	anchor(one);
}

bool snurra_dj_private::track_frame(const listener_t &one, qint64 us, double &frame, double &tempo) const {
	snurra_tile *tile = one.tapped;
	if (!tile || one.track < 0) return false;
	return tile->player_track_at(one.track, tile->deck()->position_at(us), frame, tempo);
}

void snurra_dj_private::unmirror(listener_t &one) {
	if (one.mirror) one.engine->retire(one.mirror);
	one.mirror = nullptr;
	one.tapped = nullptr;
	if (one.socket) one.socket->deleteLater();
	one.socket = nullptr;
	one.remote.clear();
	one.remote_index = -1;
}

/*
 * A plug in a window's tile (sec 3f: "plugging yourself into different
 * points"): states travel, not sound -- the window is asked for its
 * status as the plug follows, and the mirror is that tile's track,
 * anchored where its state says it is heard, at its tempo, key and EQ,
 * at the level match its analysis gives.
 */
/* The room's share and the plug's, from the cue mix and the master cue:
 * the room made heard there the first time it is asked for. */
void snurra_dj_private::hear_room(listener_t &one) {
	const float room = one.room_cued ? 1.0f : std::min(1.0f, 2 * one.room_mix);
	const float plug = std::min(1.0f, 2 * (1 - one.room_mix));
	if (!one.room && (room > 0 || plug < 1)) {
		if (!engine) engine = snurra_shared_engine();
		one.room = static_cast<room_in_phones *>(one.engine->add_generator(std::make_unique<room_in_phones>(engine, one.split_of == engine)));
		if (!one.room) {
			qCWarning(decks_log, "the room not heard in the headphones: their engine has no room for another sound");
			return;
		}
	}
	if (!one.room) return;
	qCDebug(decks_log, "the headphones hear the room at %.2f, their plug at %.2f", double(room), double(plug));
	one.room->room_share.store(room, std::memory_order_relaxed);
	one.room->plug_share.store(plug, std::memory_order_relaxed);
}

void snurra_dj_private::plug_remote(int listener, const QString &path, int index) {
	if (listener < 0 || listener >= int(listeners.size())) return;
	listener_t &one = *listeners[size_t(listener)];
	unmirror(one);
	one.deck = -1;
	one.track = -1;
	show_plugs();
	if (index < 0 || path.isEmpty()) return;
	one.remote = path;
	one.remote_index = index;
	one.buffer = std::make_shared<QByteArray>();
	QLocalSocket *socket = new QLocalSocket(q);
	one.socket = socket;
	listener_t *self = &one;
	QObject::connect(socket, &QLocalSocket::readyRead, q, [this, self, socket] {
		self->buffer->append(socket->readAll());
		for (const snurra_wire::message &m : snurra_wire::decode(*self->buffer))
			if (m.type == snurra_wire::STATUS_IS && self->socket == socket && self->remote_index < m.states.size())
				follow_remote(*self, m.states.at(self->remote_index));
	});
	QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
	socket->connectToServer(path);
}

void snurra_dj_private::follow_remote(listener_t &one, const snurra_tile_state &state) {
	const int rate = one.engine->rate();
	const qint64 now = snurra_clock_us();
	if (!one.mirror) {
		snurra_deck::start_t start = snurra_tile::start_for(state, rate);
		start.level = 1;
		start.playing = false;
		one.mirror = one.engine->add(start);
		one.playing = false;
		one.tempo = -1;
		one.trim = 1;
		snurra_beat_grid grid;
		if (snurra_loudness_matched()
		    && snurra_cached_beats(state.sound_source(), state.audio_track, rate, grid))
			one.trim = snurra_loudness_trim(grid);
	}
	one.mirror->set_trim(one.trim);
	one.mirror->set_eq(state.eq);
	one.mirror->set_key_lock(state.key_lock);
	one.mirror->set_key_shift(state.key_shift);
	const int64_t there = snurra_us_to_frames(state.position_now(now), rate);
	const bool drifted = one.playing && std::abs(one.mirror->position_at(now) - there) > rate / 100;
	if (state.playing != one.playing || state.tempo != one.tempo || drifted) {
		one.playing = state.playing;
		one.tempo = state.tempo;
		one.mirror->set_tempo(state.tempo);
		if (!state.playing) {
			one.mirror->set_playing(false);
			one.mirror->seek(there);
		} else {
			const qint64 at = now + one.engine->latency_us() + 50000;
			one.mirror->start_at(snurra_us_to_frames(state.position_now(at), rate), at);
			one.mirror->set_playing(true);
		}
	}
}

/* In step with the deck tapped: where it will be heard a moment from now,
 * heard then here, playing as it plays, at its tempo, key and EQ. */
void snurra_dj_private::anchor(listener_t &one) {
	snurra_tile *tile = one.tapped;
	if (!tile || !one.mirror) return;
	snurra_deck *deck = tile->deck();
	one.tempo = deck->tempo();
	if (one.track >= 0) {
		/* A track of the deck's player: its own file, where the player
		 * will sound it -- silent until it comes in -- at its tempo there
		 * times the deck's, its own key and EQ. */
		const snurra_tile_state &state = tile->player_track(one.track);
		one.mirror->set_key_lock(state.key_lock);
		one.mirror->set_key_shift(state.key_shift);
		one.mirror->set_eq(state.eq);
		one.mirror->set_trim(one.trim);
		one.playing = tile->playing();
		const qint64 at = snurra_clock_us() + std::max(one.engine->latency_us(), engine->latency_us()) + 50000;
		double frame = 0, tempo = 1;
		if (!track_frame(one, at, frame, tempo)) return;
		one.mirror->set_tempo(float(tempo * deck->tempo()));
		const double begin = 0;   /* a track's own first frame */
		if (!one.playing) {
			one.mirror->set_playing(false);
			one.mirror->seek(std::max<int64_t>(0, std::llround(frame)));
			return;
		}
		if (frame >= begin) {
			one.mirror->start_at(std::llround(frame), at);
		} else {
			/* Not in yet: its first frame where the deck reaches it. */
			const double real_frames = (begin - frame) / tempo / std::max(0.01, double(deck->tempo()));
			one.mirror->start_at(std::llround(begin), at + snurra_frames_to_us(std::llround(real_frames), one.engine->rate()));
		}
		one.mirror->set_playing(true);
		return;
	}
	one.mirror->set_tempo(deck->tempo());
	one.mirror->set_key_lock(tile->state().key_lock);
	one.mirror->set_key_shift(tile->state().key_shift);
	one.mirror->set_eq(tile->state().eq);
	one.mirror->set_trim(deck->trim());
	for (int k = 0; k < snurra_deck::STEMS; ++k) one.mirror->set_stem_level(k, deck->stem_level(k));
	one.playing = tile->playing();
	if (!one.playing) {
		one.mirror->set_playing(false);
		one.mirror->seek(deck->position_at(snurra_clock_us()));
		return;
	}
	const qint64 at = snurra_clock_us() + std::max(one.engine->latency_us(), engine->latency_us()) + 50000;
	one.mirror->start_at(deck->position_at(at), at);
	one.mirror->set_playing(true);
}

void snurra_dj_private::follow_taps() {
	const qint64 now = snurra_clock_us();
	for (const std::unique_ptr<listener_t> &one : listeners) {
		/* Plugged into a window's tile: its status asked each tick. */
		if (!one->remote.isEmpty()) {
			if (one->socket && one->socket->state() == QLocalSocket::ConnectedState) {
				snurra_wire::message status;
				status.type = snurra_wire::STATUS;
				one->socket->write(snurra_wire::encode(status));
			}
			continue;
		}
		if (one->deck < 0) continue;
		snurra_tile *tile = one->deck < decks.size() ? decks[one->deck]->tile.data() : nullptr;
		/* Another tile on the deck -- a tune loaded, a player's next track:
		 * the plug is in the deck, so it hears that. */
		if (tile != one->tapped || !one->mirror) {
			unmirror(*one);
			mirror(*one);
			continue;
		}
		double frame = 0, tempo = 1;
		const bool in_track = one->track >= 0 && track_frame(*one, now, frame, tempo);
		if (in_track) {
			/* Its track's own key and EQ, set at the anchor; drifted only
			 * once it is in. */
			const bool drifted = one->playing && frame >= 0 && std::abs(double(one->mirror->position_at(now)) - frame) > one->engine->rate() / 100;
			if (tile->playing() != one->playing || tile->deck()->tempo() != one->tempo || drifted) anchor(*one);
			continue;
		}
		const int64_t apart = one->mirror->position_at(now) - tile->deck()->position_at(now);
		const bool drifted = one->playing && std::abs(apart) > one->engine->rate() / 100;
		if (tile->playing() != one->playing || tile->deck()->tempo() != one->tempo || drifted) anchor(*one);
		one->mirror->set_eq(tile->state().eq);
		one->mirror->set_key_lock(tile->state().key_lock);
		one->mirror->set_key_shift(tile->state().key_shift);
		/* The level match too: a cue hears the deck after its gain, as the
		 * room does, and before its fader. */
		one->mirror->set_trim(tile->deck()->trim());
		for (int k = 0; k < snurra_deck::STEMS; ++k) one->mirror->set_stem_level(k, tile->deck()->stem_level(k));
	}
}

void snurra_dj_private::plug(int listener, int deck, int track) {
	if (listener < 0 || listener >= int(listeners.size())) return;
	listener_t &one = *listeners[size_t(listener)];
	unmirror(one);
	one.deck = deck >= 0 && deck < decks.size() ? deck : -1;
	one.track = one.deck >= 0 ? track : -1;
	if (one.deck >= 0) mirror(one);
	show_plugs();
}

void snurra_dj_private::show_plugs() {
	/* With two listeners or more, which one a "listen" moves is chosen
	 * by the crossfader: several people preparing on one mix (sec 3f). */
	if (headphones) {
		headphones->blockSignals(true);
		while (headphones->count() > int(listeners.size())) headphones->removeItem(headphones->count() - 1);
		while (headphones->count() < int(listeners.size()))
			headphones->addItem(snurra_dj::tr("headphones %1").arg(headphones->count() + 1));
		headphones->setCurrentIndex(std::min(chosen_listener, std::max(0, headphones->count() - 1)));
		headphones->setVisible(listeners.size() > 1);
		headphones->blockSignals(false);
	}
	if (phones_button) snurra_show_active(phones_button, !listeners.empty());
	for (int i = 0; i < decks.size(); ++i) {
		decks[i]->show_tools(!listeners.empty());
		const bool here = chosen_listener < int(listeners.size()) && listeners[size_t(chosen_listener)]->deck == i;
		decks[i]->listen->blockSignals(true);
		decks[i]->listen->setChecked(here);
		decks[i]->listen->blockSignals(false);
	}
}

/*
 * The space bar (the holder, 2026-12-19: "space button should pause all
 * playback, metering etc. and restart all playback and the rest on a second
 * press"). What started meanwhile by hand is paused by the next press as
 * well, and what was put on a deck instead is not started by it.
 */
void snurra_dj_private::pause_all() {
	if (!engine) return;
	std::vector<QPointer<snurra_tile>> playing;
	for (dj_deck *one : decks)
		if (one->tile && one->tile->playing()) playing.push_back(one->tile);
	const bool on = score && score->playing;
	const bool heard = preview != nullptr;
	if (playing.empty() && !on) {
		if (heard) {
			stop_preview();
			return;
		}
		/* Together, each from its own frame at one moment: in step as they were. */
		const qint64 at = snurra_clock_us() + engine->latency_us() + 100000;
		int again = 0;
		if (paused_score && score) {
			play_score(true);
			++again;
		} else {
			for (const QPointer<snurra_tile> &tile : paused) {
				bool here = false;
				for (dj_deck *one : decks) here = here || one->tile == tile;
				if (!tile || !here) continue;
				tile->play_from(tile->frame_now(), at);
				++again;
			}
		}
		qCInfo(decks_log, "space: %d played again of %d paused", again, int(paused.size()) + int(paused_score));
		paused.clear();
		paused_score = false;
		return;
	}
	if (engine->recording_made() && engine->recording_made()->going()) engine->recording().hold();
	if (heard) stop_preview();
	paused = playing;
	paused_score = on;
	if (on) {
		play_score(false);
	} else {
		/* At one moment too, not each as its turn comes. */
		std::vector<int64_t> frames;
		for (const QPointer<snurra_tile> &tile : playing) frames.push_back(tile->frame_now());
		for (size_t i = 0; i < playing.size(); ++i) playing[i]->hold_at(frames[i]);
	}
	qCInfo(decks_log, "space: paused, %d decks%s", int(playing.size()), on ? " of the mix" : "");
}

void snurra_dj_private::stop_preview() {
	if (preview && preview_engine) preview_engine->retire(preview);
	preview = nullptr;
	preview_engine = nullptr;
	previewing.clear();
	if (preview_seen) preview_seen->show_for(nullptr, QString());
}

#ifdef CONFIG_SNURRA_FOLLOWERS
snurra_follower_rack *snurra_dj::followers() const { return d->rack; }
#endif

bool snurra_dj::preview(const QString &path) {
	if (path.isEmpty() || d->previewing == path) {
		d->stop_preview();
		return true;
	}
	if (d->listeners.empty()) return false;
	d->stop_preview();
	const size_t which = size_t(std::clamp(d->chosen_listener, 0, int(d->listeners.size()) - 1));
	snurra_engine *engine = d->listeners[which]->engine.get();
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 180000000;
	state.sampled_at_us = snurra_clock_us();
	snurra_deck::start_t start = snurra_tile::start_for(state, engine->rate());
	start.playing = false;
	start.stems.clear();
	start.stems_room = false;
	/* At the room's loudness, as a deck's level match would bring it. */
	snurra_beat_grid grid;
	const bool matched = snurra_cached_beats(path, -1, engine->rate(), grid);
	d->preview = engine->add(start);
	d->preview_engine = engine;
	d->previewing = path;
	if (matched) d->preview->set_trim(snurra_loudness_trim(grid));
	if (d->preview_seen) d->preview_seen->show_for(d->preview, path);
	/* A third in once its length is known: asked every 20 ms, a second at
	 * most, then from where it is. */
	QPointer<snurra_dj> self(this);
	snurra_deck *deck = d->preview;
	auto begin = std::make_shared<std::function<void(int)>>();
	*begin = [self, deck, begin](int tries) {
		if (!self || self->d->preview != deck) return;
		if (!deck->opened() && tries < 50) {
			QTimer::singleShot(20, self, [begin, tries] { (*begin)(tries + 1); });
			return;
		}
		if (deck->length() > 0) deck->seek(deck->length() / 3);
		deck->set_playing(true);
	};
	(*begin)(0);
	return true;
}

namespace {
/* Kept only while on: off is the setting's absence. */
const QString SEPARATE_ON_LOAD = QStringLiteral("stems/separate_on_load");
}

#ifdef CONFIG_SNURRA_STEMS
bool snurra_dj::separate_on_load() const {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(SEPARATE_ON_LOAD, false).toBool();
}

void snurra_dj::set_separate_on_load(bool on) {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (on) kept.setValue(SEPARATE_ON_LOAD, true);
	else kept.remove(SEPARATE_ON_LOAD);
}

void snurra_dj::separate(const QStringList &paths) {
	d->separate(paths);
}
#endif

QString snurra_dj::previewing() const {
	return d->previewing;
}

/* Out of everything that plays in it, then gone, its engine with it. */
void snurra_dj_private::drop_listener(size_t which) {
	listener_t &one = *listeners[which];
	unmirror(one);
	if (preview_engine == one.engine.get()) stop_preview();
	if (input) input->leave_phones();
	listeners.erase(listeners.begin() + std::ptrdiff_t(which));
	if (chosen_listener > int(which) || chosen_listener >= int(listeners.size())) chosen_listener = std::max(0, chosen_listener - 1);
}

void snurra_dj_private::ask_headphones(int deck) {
	phones_for = deck;
	auto *dialog = new snurra_headphones_dialog(q, layout.touch(), q);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	QObject::connect(dialog, &QDialog::finished, q, [this] { phones_for = -1; });
	snurra_show_over(dialog, true);
}

QString snurra_dj::headphones() const {
	for (const auto &one : d->listeners)
		if (!one->spec.isEmpty()) return one->spec;
	return QString();
}

bool snurra_dj::set_headphones(const QString &spec, QString *why) {
	static const QString KEPT = QStringLiteral("decks/headphones");
	if (spec == headphones()) return true;
	int plugged_in = -1;
	for (size_t i = 0; i < d->listeners.size(); ++i)
		if (!d->listeners[i]->spec.isEmpty()) {
			plugged_in = d->listeners[i]->deck;
			qCInfo(decks_log, "the headphones on %s taken off", qUtf8Printable(d->listeners[i]->spec));
			d->drop_listener(i);
			break;
		}
	const bool split = spec.startsWith(QLatin1String("split:"));
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.remove(KEPT);
	bool taken = true;
	if (!spec.isEmpty()) {
		auto one = std::make_unique<snurra_dj_private::listener_t>();
		std::unique_ptr<snurra_output> output;
		if (split) {
			if (!d->engine) d->engine = snurra_shared_engine();
			one->split_of = d->engine;
			output = d->engine->split(spec.endsWith(QLatin1String("left")));
		} else {
			output = snurra_open_output(spec);
		}
		taken = output != nullptr;
		if (taken) {
			one->engine = std::make_unique<snurra_engine>(std::move(output), nullptr);
			one->spec = spec;
			d->listeners.push_back(std::move(one));
			d->chosen_listener = int(d->listeners.size()) - 1;
			/* Android's ids are another's once it is unplugged. */
			if (!split && !spec.startsWith(QLatin1String("aaudio:"))) settings.setValue(KEPT, spec);
			qCInfo(decks_log, "headphones on %s", qUtf8Printable(spec));
			d->begin_following();
		} else {
			qCWarning(decks_log, "no headphones on %s: the output does not open", qUtf8Printable(spec));
			if (why) *why = tr("That output does not open: another program may have it, or it is the one the mix goes to.");
		}
	}
	d->show_plugs();
	const int deck = d->phones_for >= 0 ? d->phones_for : plugged_in;
	if (taken && !spec.isEmpty() && deck >= 0) d->plug(d->chosen_listener, deck);
	return taken;
}

void snurra_dj::take_headphones() {
	const QString kept = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/headphones")).toString();
	if (kept.isEmpty() || set_headphones(kept)) return;
	/* Unplugged for now: still the one chosen. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("decks/headphones"), kept);
}

float snurra_dj::headphones_level() const {
	const snurra_dj_private::listener_t *one = d->phones();
	return one ? one->engine->master_level() : -1;
}

void snurra_dj::set_headphones_level(float level) {
	if (snurra_dj_private::listener_t *one = d->phones()) one->engine->set_master_level(std::clamp(level, 0.0f, 1.0f));
}

float snurra_dj::headphones_mix() const {
	const snurra_dj_private::listener_t *one = d->phones();
	return one ? one->room_mix : -1;
}

void snurra_dj::set_headphones_mix(float mix) {
	snurra_dj_private::listener_t *one = d->phones();
	if (!one) return;
	one->room_mix = std::clamp(mix, 0.0f, 1.0f);
	d->hear_room(*one);
}

int snurra_dj::add_listener(const QString &output) {
	auto one = std::make_unique<snurra_dj_private::listener_t>();
	one->engine = std::make_unique<snurra_engine>(output, nullptr);
	d->listeners.push_back(std::move(one));
	d->begin_following();
	d->show_plugs();
	return int(d->listeners.size()) - 1;
}

void snurra_dj_private::begin_following() {
	if (follow) return;
	follow = new QTimer(q);
	follow->setInterval(50);
	QObject::connect(follow, &QTimer::timeout, q, [this] { follow_taps(); });
	follow->start();
}

void snurra_dj::plug(int listener, int deck) {
	d->plug(listener, deck);
}

void snurra_dj::choose_listener(int listener) {
	if (listener < 0 || listener >= int(d->listeners.size())) return;
	d->chosen_listener = listener;
	d->show_plugs();
}

int snurra_dj::plugged(int listener) const {
	return listener >= 0 && listener < int(d->listeners.size()) ? d->listeners[size_t(listener)]->deck : -1;
}

void snurra_dj::plug_track(int listener, int deck, int track) {
	d->plug(listener, deck, track);
}

int snurra_dj::plugged_track(int listener) const {
	return listener >= 0 && listener < int(d->listeners.size()) ? d->listeners[size_t(listener)]->track : -1;
}

bool snurra_dj::take_traktor_s4(int fd) {
	if (!d->controller) {
		if (fd < 0) return false;
		if (!take_controllers()) {
			/* No MIDI here: the controller for the S4 alone. */
			d->controller = new snurra_controller(
			        QString(), [this](const QString &control, snurra_control_kind kind, const snurra_midi_event &event) { d->apply(control, kind, event); },
			        this);
		}
	}
	if (!d->s4)
		d->s4 = new snurra_traktor_s4(
		        d->controller, [this](const QString &control, snurra_control_kind kind, const snurra_midi_event &event) { d->apply(control, kind, event); },
		        this);
	return fd >= 0 ? d->s4->open_fd(fd) : d->s4->open();
}

bool snurra_dj::take_controllers() {
	if (d->controller) return true;
	d->controller = new snurra_controller(
	        QString(), [this](const QString &control, snurra_control_kind kind, const snurra_midi_event &event) { d->apply(control, kind, event); },
	        this);
	/* A Traktor Kontrol S4 is read beside MIDI (traktor_s4.h): either is
	 * enough. */
	const bool midi = d->controller->open();
	take_traktor_s4();
	if (!midi && !(d->s4 && d->s4->is_open())) {
		delete d->s4;
		d->s4 = nullptr;
		delete d->controller;
		d->controller = nullptr;
		return false;
	}
	d->controller->show_lights([this](const QString &control) { return d->light_value(control); });
	/* Learning without Alt, for where the window manager takes it: on,
	 * the next control pressed listens for the hardware moved. */
	QToolButton *learn = new QToolButton(this);
	learn->setText(tr("learn"));
	learn->setAccessibleName(tr("Learn controller bindings"));
	learn->setToolTip(tr("On: press a control, then move the hardware control meant for it. A right-click: a jog wheel's ticks, a Mixxx mapping, or a file of bindings"));
	learn->setCheckable(true);
	snurra_show_on(learn);
	d->buttons->addWidget(learn);
	learn->setContextMenuPolicy(Qt::ActionsContextMenu);
	connect(learn->addAction(tr("Jog wheel...")), &QAction::triggered, this, [this] { d->jog_dialog(); });
	/* As --import-mapping, for whoever has no command line -- a phone --
	 * and the only way a controller's lights are told of. */
	connect(learn->addAction(tr("Mixxx mapping...")), &QAction::triggered, this, [this] {
		const QString path = snurra_open_file_name(this, tr("A controller's mapping for Mixxx"), QString(), tr("Mixxx mappings (*.midi.xml);;All files (*)"));
		if (!path.isEmpty()) import_mapping(path);
	});
	/* As --import-bindings: snurra's own lines, which say what a Mixxx
	 * mapping cannot. */
	connect(learn->addAction(tr("Bindings file...")), &QAction::triggered, this, [this] {
		const QString path = snurra_open_file_name(this, tr("A file of controller bindings"), QString(), tr("Bindings (*.txt *.bindings);;All files (*)"));
		if (!path.isEmpty()) import_bindings(path);
	});
	d->jog_ticks = std::clamp(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("controllers/jog_ticks"), d->JOG_TICKS).toInt(), 8, 20000);
	snurra_dj_private::may_narrow(learn);
	connect(learn, &QToolButton::toggled, this, [this](bool on) {
		if (d->controller) d->controller->set_learning(on);
	});
#ifdef Q_OS_ANDROID
	/* A phone's row has no room for what most never need: there once a
	 * controller is. */
	learn->hide();
	connect(d->controller->findChild<snurra_midi_in *>(), &snurra_midi_in::controller_seen, learn, [learn] { learn->show(); });
#endif
	d->control_widget(d->crossfader, QStringLiteral("crossfader"));
	d->control_widget(d->record, QStringLiteral("record"));
	if (d->pad) d->control_widget(d->pad->surface_widget(), QStringLiteral("pad"));
	d->name_master();
	d->name_effects(d->master_fx, QStringLiteral("master_"));
	d->control_widget(d->browser->list(), QStringLiteral("browse"));
	for (int i = 0; i < d->decks.size(); ++i) d->name_controls(i);
	return true;
}

int snurra_dj::import_mapping(const QString &path) {
	/* As picked: Android's dialog names a second download "x (1).midi.xml",
	 * which Qt's own open did not find. */
	QFile file(path);
	QStringList skipped;
	const int bound = d->controller && qtkit_open_picked(file, QIODevice::ReadOnly) ? d->controller->import_mapping(file.readAll(), &skipped) : -1;
	QMessageBox *said = new QMessageBox(bound < 0 ? QMessageBox::Warning : QMessageBox::Information, tr("Mixxx mapping"),
	                                    bound < 0 ? tr("%1 is not a controller mapping of Mixxx's.").arg(qtkit_picked_name(path))
	                                              : tr("Controls bound: %n.", nullptr, bound),
	                                    QMessageBox::Ok, this);
	said->setObjectName(QStringLiteral("snurra-mapping-said"));
	said->setAttribute(Qt::WA_DeleteOnClose);
	if (!skipped.isEmpty()) {
		said->setInformativeText(tr("Not bound: %n. snurra has no such control, or a script moves it, which snurra does not run. \"learn\" binds any by hand.", nullptr, int(skipped.size())));
		said->setDetailedText(skipped.join(QLatin1Char('\n')));
	}
	snurra_open(said);
	return bound;
}

int snurra_dj::import_bindings(const QString &path) {
	QFile file(path);
	QStringList skipped;
	const int taken = d->controller && qtkit_open_picked(file, QIODevice::ReadOnly) ? d->controller->import_bindings(file.readAll(), &skipped) : -1;
	qCInfo(decks_log, "bindings from %s: %d taken, %d not", qPrintable(path), taken, int(skipped.size()));
	QMessageBox *said = new QMessageBox(taken < 0 ? QMessageBox::Warning : QMessageBox::Information, tr("Bindings"),
	                                    taken < 0 ? tr("%1 holds no binding.").arg(qtkit_picked_name(path))
	                                              : tr("Bindings and lights taken: %n.", nullptr, taken),
	                                    QMessageBox::Ok, this);
	said->setObjectName(QStringLiteral("snurra-bindings-said"));
	said->setAttribute(Qt::WA_DeleteOnClose);
	if (!skipped.isEmpty()) {
		said->setInformativeText(tr("Not taken: %n.", nullptr, int(skipped.size())));
		said->setDetailedText(skipped.join(QLatin1Char('\n')));
	}
	snurra_open(said);
	return taken;
}

QString snurra_dj::loaded(int deck) const {
	return deck >= 0 && deck < d->decks.size() ? d->decks[deck]->name : QString();
}

void snurra_dj_private::fill_wave(int i, snurra_deck_waves::deck &where) {
	if (i < 0 || i >= decks.size()) return;
	dj_deck *deck = decks[i];
	snurra_tile *tile = deck->tile;
	/* A tune: its own file read finely; a player's mix has no one file,
	 * and is left to its deck's overview for now. */
	const QString source = tile && tile->state().player.empty() ? tile->state().sound_source() : QString();
	if (source != deck->fine_of) {
		deck->fine.reset();
		deck->fine_of = source;
		waves->clear_peaks(i);
		/* The last track's stems with it: its readers, and what they read. */
		for (auto &one : deck->stem_fine) one.reset();
		deck->stems_of.clear();
		deck->stem_names.clear();
		waves->clear_stem_peaks(i);
		if (!source.isEmpty() && !snurra_is_url(source)) {
			QPointer<snurra_deck_waves> to = waves;
			/* Its values queued to the lanes are of this track only: one
			 * loaded after it has the lane cleared, and them dropped. */
			const int of = waves->peaks_of(i);
			deck->fine = std::make_unique<snurra_peaks>(
			        source, tile->deck()->rate(), snurra_peaks::per_second(snurra_deck_waves::COLUMNS_A_SECOND),
			        [to, i, of](int first, const std::vector<snurra_peak> &values) {
				        QMetaObject::invokeMethod(
				                to, [to, i, of, first, values] {
					                if (to) to->set_peaks(i, first, values, of);
				                },
				                Qt::QueuedConnection);
			        },
			        tile->state().audio_track);
		}
	}
	if (!tile || source.isEmpty()) return;
	snurra_deck *sound = tile->deck();
	const int rate = std::max(1, sound->rate());
	/* Its stems: the file's own, or Demucs's kept; read once its lane is
	 * opened into them. */
	where.stems = sound->stem_count();
	if (where.stems > 0) {
		if (source != deck->stems_looked_for || where.stems != deck->stems_looked_count) {
			deck->stems_looked_for = source;
			deck->stems_looked_count = where.stems;
#ifdef CONFIG_SNURRA_STEMS
			deck->stems_found = !snurra_stem_names(source).isEmpty() ? source : snurra_separation::kept(source);
#else
			deck->stems_found = snurra_stem_names(source).isEmpty() ? QString() : source;
#endif
			qCDebug(decks_log, "deck %d: its %d stems looked for, %s", i, where.stems,
			        deck->stems_found.isEmpty() ? "none found" : qUtf8Printable(deck->stems_found));
		}
		const QString stems = deck->stems_found;
		if (stems != deck->stems_of) {
			for (auto &one : deck->stem_fine) one.reset();
			deck->stems_of = stems;
			deck->stem_names = stems.isEmpty() ? QStringList() : snurra_stem_names(stems);
			waves->clear_stem_peaks(i);
		}
		if (waves->stems_open(i) && !stems.isEmpty() && !deck->stem_fine[0]) {
			QPointer<snurra_deck_waves> to = waves;
			const int of = waves->stem_peaks_of(i);
			for (int s = 0; s < 4; ++s) {
				auto told = [to, i, s, of](int first, const std::vector<snurra_peak> &values) {
					QMetaObject::invokeMethod(
					        to, [to, i, s, of, first, values] {
						        if (to) to->set_stem_peaks(i, s, first, values, of);
					        },
					        Qt::QueuedConnection);
				};
				deck->stem_fine[s] = std::make_unique<snurra_peaks>(stems, rate, snurra_peaks::per_second(snurra_deck_waves::COLUMNS_A_SECOND), told, s + 1);
			}
			qCDebug(decks_log, "deck %d's stems read for its lane, from %s", i, qUtf8Printable(stems));
		}
		for (int s = 0; s < 4; ++s) {
			where.stem_name[s] = s < deck->stem_names.size() ? deck->stem_names[s] : QString();
			where.stem_on[s] = sound->stem_level(s) > 0.01f;
			where.stem_fx[s] = sound->stem_fx(s);
		}
	}
	where.loaded = true;
	where.playing = tile->playing();
	{
		/* The deck's own, and its lane's finer waveform with them. */
		const snurra_tile::loading_t now = tile->loading();
		bool fine = deck->fine && !deck->fine->done();
		/* And its stems' lanes, while they are open and being read. */
		for (const auto &one : deck->stem_fine) fine = fine || (one && !one->done());
		where.loading = fine || !now.doing.isEmpty();
		where.loading_share = now.share;
	}
	where.seconds = double(sound->position_at(snurra_clock_us())) / rate;
	const snurra_beat_grid grid = tile->beats_here();
	if (grid.valid() && grid.rate > 0) {
		where.beat = grid.period / grid.rate;
		where.first = grid.first / grid.rate;
	}
	if (tile->chapter_count() > 0) where.chapters = &tile->chapters();
	where.length = double(tile->state().duration_us) / 1e6;
	/* Its parts for the lane's band, looked for once it is on one. */
	tile->want_parts();
	if (!tile->parts().empty()) where.parts = &tile->parts();
	where.tempo = tile->tempo();   /* a tap on its lane is heard at it */
	/* Its lights: where it is in its beats, and the kicks heard of it. */
	sound->set_hits_heard(true);
	if (where.playing) {
		const int64_t now = snurra_clock_us(), hit = sound->hits().last(now);
		const double tempo = std::max(0.25, double(sound->tempo()));
		where.lights.set(where.beat > 0 ? (where.seconds - where.first) / where.beat : 0, where.beat > 0 ? tempo / where.beat : 0, hit == INT64_MIN ? -1 : double(now - hit) / 1000);
	}
	where.cue = tile->cue_us() >= 0 ? double(tile->cue_us()) / 1e6 : -1;
	for (int h = 0; h < 8 && h < snurra_tile::HOT_CUES; ++h) where.hot[h] = tile->hot_cue_us(h) >= 0 ? double(tile->hot_cue_us(h)) / 1e6 : -1;
	for (int h = 0; h < 8 && h < snurra_tile::HOT_CUES; ++h) {
		where.hot_name[h] = tile->hot_cue_name(h);
		where.hot_colour[h] = tile->hot_cue_colour(h);
	}
	if (tile->looping()) {
		where.loop_from = double(tile->loop_from()) / rate;
		where.loop_to = double(tile->loop_to()) / rate;
	}
}

QString snurra_dj_private::title_heard() const {
	const snurra_tile *most = nullptr;
	for (const dj_deck *deck : decks)
		if (deck->tile && deck->tile->playing() && (!most || deck->tile->deck()->heard_gain() > most->deck()->heard_gain())) most = deck->tile;
	return most ? most->title() : QString();
}

/* All that goes out: its kicks as they are heard, against the beat of the
 * deck heard most. */
void snurra_dj_private::fill_output_lights(snurra_deck_waves::lights_t &lights) {
	if (!engine) return;
	snurra_tile *leader = nullptr;
	float loudest = 1e-3f;
	bool playing = false;
	for (dj_deck *deck : decks) {
		snurra_tile *tile = deck->tile;
		if (!tile || !tile->playing()) continue;
		playing = true;
		if (tile->deck()->heard_gain() <= loudest || !tile->beats_here().valid()) continue;
		loudest = tile->deck()->heard_gain();
		leader = tile;
	}
	const int64_t now = snurra_clock_us(), hit = engine->hits().last(now);
	if (!playing) return;
	double beats = 0, a_second = 0;
	if (leader) {
		const snurra_beat_grid grid = leader->beats_here();
		const double rate = std::max(1, leader->deck()->rate());
		a_second = std::max(0.25, double(leader->deck()->tempo())) * grid.rate / grid.period;
		beats = (double(leader->deck()->position_at(now)) / rate * grid.rate - grid.first) / grid.period;
	}
	lights.set(beats, a_second, hit == INT64_MIN ? -1 : double(now - hit) / 1000);
}

void snurra_dj::set_deck_count(int count) {
	count = count >= 4 ? 4 : 2;
	const qsizetype before = d->decks.size();
	while (d->decks.size() > count) {
		d->unload(int(d->decks.size()) - 1);
		delete d->decks.takeLast();
	}
	/* Two again: four's next on a phone starts from A and B. */
	if (count <= 2) d->behind[0] = d->behind[1] = false;
	if (d->locked_lead >= count) {
		qCInfo(decks_log, "deck %d, the sync's locked lead, taken away: the lead follows the deck heard most", d->locked_lead + 1);
		d->locked_lead = -1;
	}
	while (d->decks.size() < count) {
		const int i = int(d->decks.size());
		const QChar letter(QLatin1Char(char('A' + i)));
		dj_deck *deck = new dj_deck(QString(letter), this);
		deck->setObjectName(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))));
		deck->on_drop = [this, i](const QString &path, qint64 from_us, qint64 to_us) {
			snurra_media media;
			media.path = path;
			media.from_us = from_us;
			media.to_us = to_us;
			const snurra_tile *now = d->decks[i]->tile;
			/* A set is no tune to cut to: it is opened as "load" opens it. */
			if (now && now->playing() && !d->score && now->state().player.empty() && !now->live() && QFileInfo(path).isFile() && !snurra_is_set(path)) {
				d->cut_to(i, media);
			} else {
				if (now && now->playing() && snurra_is_set(path)) qCInfo(decks_log, "the set %s dropped on deck %d, which plays: opened at once, as loaded", qUtf8Printable(path), i + 1);
				load(i, media);
			}
		};
		connect(deck->load, &QToolButton::clicked, this, [this, i] {
			snurra_media media;
			media.path = d->browser->current();
			d->browser->current_part(media.from_us, media.to_us);
			if (!media.path.isEmpty()) load(i, media);
		});
		connect(deck->unfold, &QToolButton::clicked, this, [this, i] { unfold(i); });
		connect(deck->side, &QToolButton::clicked, this, [this, i] { d->next_side(i); });
		connect(deck->fold, &QToolButton::clicked, this, [this] { fold(); });
		connect(deck->out, &QToolButton::clicked, this, [this, i] { d->to_window(i, d->decks[i]->mapToGlobal(QPoint())); });
		{
			const QString key = QStringLiteral("decks/tone_%1").arg(i + 1);
			deck->evened->setChecked(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(key, false).toBool());
			connect(deck->evened, &QToolButton::toggled, this, [this, i, key](bool on) {
				QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
				if (on) settings.setValue(key, true);
				else settings.remove(key);
				dj_deck *place = d->decks[i];
				place->tone_set = false;
				if (!on && place->tile) {
					const float none[3] = {};
					place->tile->deck()->set_tone(none);
					if (d->score && i < int(d->score->on_deck.size())) d->score->toned.remove(d->score->on_deck[size_t(i)]);
				}
				d->even_tones();
			});
		}
		connect(deck->onward, &QToolButton::toggled, this, [this, i](bool on) {
			qCDebug(continuous_log, "continuous play on deck %d %s", i + 1, on ? "on" : "off");
			if (!on && d->decks[i]->cutting.isEmpty() && d->decks[i]->next && d->decks[i]->next->deck()->waits_for()) d->decks[i]->drop_next();
			if (on) d->run_onward();
		});
		connect(deck->listen, &QToolButton::toggled, this, [this, i](bool on) { d->plug(d->chosen_listener, on ? i : -1); });
		/* A deck playing a player: each of its tracks a socket of its own,
		 * on the button's menu -- the deck itself on the button. */
		deck->listen_menu = new QMenu(deck->listen);
		connect(deck->listen_menu, &QMenu::aboutToShow, this, [this, i] {
			QMenu *menu = d->decks[i]->listen_menu;
			menu->clear();
			snurra_tile *tile = d->decks[i]->tile;
			const int listener = d->chosen_listener;
			const bool ours = listener < int(d->listeners.size()) && d->listeners[size_t(listener)]->deck == i;
			const int track = ours ? d->listeners[size_t(listener)]->track : -2;
			QAction *whole = menu->addAction(tr("The whole deck"), this, [this, i] { d->plug(d->chosen_listener, i); });
			whole->setCheckable(true);
			whole->setChecked(track == -1);
			for (int t = 0; tile && t < tile->player_tracks(); ++t) {
				const snurra_tile_state &state = tile->player_track(t);
				/* A track's name is its maker's: "Rock & Roll" as written. */
				const QString name = QFileInfo(state.source).fileName();
				QAction *one = menu->addAction(qtkit_plain_caption(name.isEmpty() ? state.source : name), this, [this, i, t] { d->plug(d->chosen_listener, i, t); });
				one->setCheckable(true);
				one->setChecked(track == t);
			}
		});
		/* The giver is asked, as a window asks it (snurra_node::dropEvent):
		 * the handover is its to make -- the tile, or with Shift the whole
		 * player -- onto this deck. */
		deck->on_wire = [this] { return d->server != nullptr; };
		deck->on_tile_drop = [this, i](const QString &giver, int index) {
			if (giver.isEmpty()) {
				qCWarning(decks_log, "a tile dropped on deck %d says no window it is from: nothing asked", i + 1);
				return;
			}
			snurra_wire::message merge;
			merge.type = snurra_wire::MERGE_INTO;
			merge.path = d->path;
			merge.index = (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) ? -1 : index;
			merge.deck = i;
			QLocalSocket *socket = new QLocalSocket(this);
			connect(socket, &QLocalSocket::connected, this, [socket, merge] {
				socket->write(snurra_wire::encode(merge));
				socket->disconnectFromServer();
			});
			connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
			connect(socket, &QLocalSocket::errorOccurred, socket, &QObject::deleteLater);
			socket->connectToServer(giver);
		};
		d->decks << deck;
		/* Its head's "LEAD": locked here, or on the locked one let go. */
		connect(deck->head, &snurra_deck_head::lead_clicked, this, [this, i] { lock_sync_lead(d->locked_lead == i ? -1 : i); });
		connect(deck->layer, &QToolButton::clicked, this, [this, i] { d->bring_forward(i ^ 2); });
		d->arrange_deck(deck);
		/* The arrangements, from any deck's menu. */
		deck->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(deck, &QWidget::customContextMenuRequested, this, [this, deck](const QPoint &at) {
			QMenu menu;
			const QString now = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/arrangement")).toString();
			const QList<QPair<QString, QString>> choices{ { tr("Default (A B above C D)"), QString() },
				                                      { tr("A B C D in a row"), QStringLiteral("A B C D") },
				                                      { tr("C A B D in a row"), QStringLiteral("C A B D") } };
			for (const auto &choice : choices) {
				QAction *action = menu.addAction(choice.first);
				action->setCheckable(true);
				action->setChecked(now == choice.second);
				connect(action, &QAction::triggered, this, [this, arrangement = choice.second] { arrange(arrangement); });
			}
			/* An unfolded player's automation, shown and edited on the
			 * decks' waveforms as on its window's lanes. */
			if (d->score) {
				QMenu *curves = menu.addMenu(tr("Show and edit", "the player's curve on the decks"));
				curves->setObjectName(QStringLiteral("snurra-decks-curve-menu"));
				for (int which = snurra_tile::CURVE_NONE; which < SNURRA_AUTOMATIONS; ++which) {
					if (which == snurra_tile::CURVE_LEVEL) continue;
					QAction *one = curves->addAction(snurra_tile::curve_name(which));
					one->setObjectName(QStringLiteral("snurra-decks-curve-%1").arg(which + 2));
					one->setCheckable(true);
					one->setChecked(d->curve_shown == which);
					connect(one, &QAction::triggered, this, [this, which] { show_curve(which); });
				}
				/* The window's tools for them: no key for the pencil here,
				 * where a letter finds a tune in the browser. */
				curves->addSeparator();
				QAction *pencil = curves->addAction(tr("Pencil: a drag draws through many points"));
				pencil->setObjectName(QStringLiteral("snurra-decks-pencil"));
				pencil->setCheckable(true);
				pencil->setChecked(d->pencil);
				connect(pencil, &QAction::triggered, this, [this](bool on) { set_pencil(on, d->pencil_shape); });
				snurra_tile::add_pencil_shapes(curves, [this] { return d->pencil_shape; }, [this](int shape) { set_pencil(true, shape); });
				curves->addSeparator();
				QAction *undo = curves->addAction(tr("Undo the curve drawn"));
				undo->setObjectName(QStringLiteral("snurra-decks-curve-undo"));
				undo->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Z));
				undo->setShortcutContext(Qt::WidgetShortcut);   /* the view's key; shown here */
				undo->setEnabled(!d->drawn.isEmpty());
				connect(undo, &QAction::triggered, this, [this] { d->step_drawn(true); });
				QAction *redo = curves->addAction(tr("Redo it"));
				redo->setObjectName(QStringLiteral("snurra-decks-curve-redo"));
				redo->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z));
				redo->setShortcutContext(Qt::WidgetShortcut);
				redo->setEnabled(!d->undrawn.isEmpty());
				connect(redo, &QAction::triggered, this, [this] { d->step_drawn(false); });
			}
			snurra_exec_menu(&menu, deck, deck->mapToGlobal(at));
		});
	}
	/* Two to four or back, in snurra's layout: each deck arranged anew,
	 * folded for four (arrange_deck). */
	if (d->decks.size() != before) {
		qCDebug(decks_log, "%d decks, from %d: each arranged again", count, int(before));
		for (dj_deck *deck : d->decks) d->arrange_deck(deck);
	}
	d->place_decks();
	d->read_sides();
	d->read_curve();
	d->name_sides();
	d->show_plugs();
	d->apply_crossfader();
	if (d->waves) d->waves->set_deck_count(count);
	if (d->mixer) {
		d->mixer->set_deck_count(count);
		d->place_decks();
	}
	/* A deck added under a layout already applied, told what the others
	 * were: the section shown, and whether it is laid out for a finger.
	 * Decks C and D on a phone had every section at once, and buttons a
	 * finger could miss (2026-12-24). */
	if (!d->layout_now.isEmpty()) {
		qCDebug(decks_log, "%d decks under the layout %s: the section %s shown on each, for a finger %s", count, qUtf8Printable(d->layout_now),
		        qUtf8Printable(d->section), d->layout.touch() ? "yes" : "no");
		d->set_touch(d->layout.touch());
		if (!d->section.isEmpty()) d->show_section(d->section);
	}
	d->name_targets();
	d->order_tabs_soon();
}

int snurra_dj::deck_count() const {
	return int(d->decks.size());
}

/* Every deck holding a track of the player shows it; the level's envelope
 * is the fader's automation here, written by a hand's rides (sec 3f, step
 * 5), and is not offered. */
void snurra_dj::show_curve(int which) {
	if (which < snurra_tile::CURVE_NONE || which >= SNURRA_AUTOMATIONS || which == snurra_tile::CURVE_LEVEL) which = snurra_tile::CURVE_NONE;
	d->curve_shown = which;
	int shown = 0;
	for (int deck = 0; deck < d->decks.size(); ++deck)
		if (d->score && deck < int(d->score->on_deck.size()) && d->score->on_deck[size_t(deck)] >= 0 && d->decks[deck]->tile) {
			d->decks[deck]->tile->show_curve(which);
			++shown;
		}
	qCInfo(decks_log, "the decks show %s, on %d of them", which == snurra_tile::CURVE_NONE ? "no curve" : qPrintable(snurra_tile::curve_name(which)), shown);
}

int snurra_dj::curve_shown() const {
	return d->curve_shown;
}

void snurra_dj::set_pencil(bool on, int shape) {
	d->pencil = on;
	d->pencil_shape = shape;
	for (dj_deck *deck : d->decks)
		if (deck->unfolded && deck->tile) {
			deck->tile->set_pencil(on);
			deck->tile->set_pencil_shape(shape);
		}
	qCInfo(decks_log, "the decks' pencil %s, shape %d", on ? "taken" : "put down", shape);
}

bool snurra_dj::undo_curve(bool back) {
	return d->step_drawn(back);
}

void snurra_dj::lock_sync_lead(int deck) {
	d->lock_lead(deck);
}

int snurra_dj::sync_lead() const {
	return d->sync_lead();
}

bool snurra_dj::sync_lead_locked() const {
	return d->locked_lead >= 0 && d->sync_lead() == d->locked_lead;
}

void snurra_dj::set_crossfader_curve(const QString &curve) {
	d->choose_curve(curve);
}

QString snurra_dj::crossfader_curve() const {
	return d->chosen_curve;
}

void snurra_dj::set_crossfader(double position) {
	d->crossfader->setValue(int(std::lround(qBound(-1.0, position, 1.0) * 100)));
	d->position = qBound(-1.0, position, 1.0);
	d->apply_crossfader();
}

double snurra_dj::crossfader() const {
	return d->position;
}

void snurra_dj::set_browser_visible(bool visible) {
	d->browser->setVisible(visible);
}

void snurra_dj::set_browser_folder(const QString &folder) {
	d->browser->set_folder(folder);
}

QString snurra_dj::browser_folder() const {
	return d->browser->folder();
}
