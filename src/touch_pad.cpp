#include "snurra/touch_pad.h"

#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include "snurra/controls.h"
#include "snurra/tile.h"

namespace {
enum axis_t { PARAM, EXTRA, AMOUNT, BEATS };

/* A program: its effect, what the pad's two ways are of it, and what they
 * do not move. The ways' words are drawn on the surface, so marked for
 * translation as the names are. */
struct program_t {
	const char *name;
	snurra_fx::kind_t kind;
	axis_t across, up;
	const char *across_word, *up_word;
	float amount, param, beats;
	/* The deck's own loop rather than an effect (loop_roll): across, its
	 * length; let go, it ends and plays on where the track has got to. */
	bool deck_loop = false;
};

const program_t PROGRAMS[] = {
	{ QT_TRANSLATE_NOOP("QObject", "Low pass"), snurra_fx::low_pass, PARAM, EXTRA, QT_TRANSLATE_NOOP("QObject", "cutoff"), QT_TRANSLATE_NOOP("QObject", "peak"), 1, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "High pass"), snurra_fx::high_pass, PARAM, EXTRA, QT_TRANSLATE_NOOP("QObject", "cutoff"), QT_TRANSLATE_NOOP("QObject", "peak"), 1, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "Band pass"), snurra_fx::band_pass, PARAM, EXTRA, QT_TRANSLATE_NOOP("QObject", "centre"), QT_TRANSLATE_NOOP("QObject", "peak"), 1, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "Delay"), snurra_fx::echo, BEATS, PARAM, QT_TRANSLATE_NOOP("QObject", "time"), QT_TRANSLATE_NOOP("QObject", "feedback"), 0.6f, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "Ping-pong delay"), snurra_fx::ping_pong, BEATS, PARAM, QT_TRANSLATE_NOOP("QObject", "time"), QT_TRANSLATE_NOOP("QObject", "feedback"), 0.6f, 0.5f, 1 },
	/* Up says nothing: a roll takes the sound's place whole (fx.h,
	 * replaces), as on the decks, so there is no mix to move. */
	{ QT_TRANSLATE_NOOP("QObject", "Looper"), snurra_fx::roll, BEATS, AMOUNT, QT_TRANSLATE_NOOP("QObject", "length"), "", 1, 0.5f, 0.25f },
	{ QT_TRANSLATE_NOOP("QObject", "Loop roll"), snurra_fx::none, PARAM, PARAM, QT_TRANSLATE_NOOP("QObject", "1/32 to 4 beats"), "", 1, 0.5f, 1, true },
	{ QT_TRANSLATE_NOOP("QObject", "Gate"), snurra_fx::gate, BEATS, PARAM, QT_TRANSLATE_NOOP("QObject", "step"), QT_TRANSLATE_NOOP("QObject", "open"), 1, 0.5f, 0.25f },
	{ QT_TRANSLATE_NOOP("QObject", "Slicer"), snurra_fx::slicer, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "order"), QT_TRANSLATE_NOOP("QObject", "mix"), 1, 0.5f, 0.25f },
	{ QT_TRANSLATE_NOOP("QObject", "Reverb"), snurra_fx::reverb, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "size"), QT_TRANSLATE_NOOP("QObject", "mix"), 0.5f, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "Shimmer"), snurra_fx::shimmer, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "size"), QT_TRANSLATE_NOOP("QObject", "mix"), 0.5f, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "Flanger"), snurra_fx::flanger, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "feedback"), QT_TRANSLATE_NOOP("QObject", "mix"), 0.5f, 0.5f, 4 },
	{ QT_TRANSLATE_NOOP("QObject", "Phaser"), snurra_fx::phaser, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "feedback"), QT_TRANSLATE_NOOP("QObject", "mix"), 0.5f, 0.5f, 4 },
	{ QT_TRANSLATE_NOOP("QObject", "Crush"), snurra_fx::crush, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "how few"), QT_TRANSLATE_NOOP("QObject", "mix"), 1, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "Distortion"), snurra_fx::drive, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "drive"), QT_TRANSLATE_NOOP("QObject", "mix"), 1, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "Ring modulator"), snurra_fx::ring, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "pitch"), QT_TRANSLATE_NOOP("QObject", "mix"), 1, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "Pitch"), snurra_fx::pitch, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "pitch"), QT_TRANSLATE_NOOP("QObject", "mix"), 1, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "Siren"), snurra_fx::siren, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "pitch"), QT_TRANSLATE_NOOP("QObject", "level"), 0.5f, 0.5f, 1 },
	{ QT_TRANSLATE_NOOP("QObject", "Noise"), snurra_fx::noise, PARAM, AMOUNT, QT_TRANSLATE_NOOP("QObject", "pitch"), QT_TRANSLATE_NOOP("QObject", "level"), 0.5f, 0.5f, 1 },
};
constexpr float STEPS[] = { 2, 1, 0.75f, 0.5f, 0.25f, 0.125f, 0.0625f };
}

QColor snurra_touch_pad::grid_colour(const QPalette &colours) {
	QColor line = colours.color(QPalette::Text);
	line.setAlphaF(0.18f);
	return line;
}

class snurra_touch_pad::surface : public snurra_drawn {
public:
	explicit surface(snurra_touch_pad *pad) : snurra_drawn(pad), m_pad(pad) {
		setAccessibleName(tr("X-Y effects"));
		/* Where the finger is, for a screen reader, in the program's own
		 * words for its two ways. */
		snurra_say_state(this, QAccessible::Graphic, [this] {
			const program_t &one = PROGRAMS[m_pad->m_program];
			const int x = int(std::lround(m_pad->m_at.x() * 100)), y = int(std::lround(m_pad->m_at.y() * 100));
			const QString across = QObject::tr(one.across_word), up = QObject::tr(one.up_word);
			if (!*one.up_word) return (m_pad->m_on ? tr("Touched: %1 %2 %") : tr("Let go: %1 %2 %")).arg(across).arg(x);
			return (m_pad->m_on ? tr("Touched: %1 %2 %, %3 %4 %") : tr("Let go: %1 %2 %, %3 %4 %")).arg(across).arg(x).arg(up).arg(y);
		});
		setMinimumSize(96, 96);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		setCursor(Qt::CrossCursor);
	}
	QSize sizeHint() const override { return QSize(320, 260); }

protected:
	void paintEvent(QPaintEvent *) override {
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		const QPalette &colours = palette();
		const QColor lit = colours.color(QPalette::Highlight);
		painter.setPen(QPen(colours.color(QPalette::Mid), 1));
		painter.setBrush(colours.color(QPalette::Base));
		painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
		/* The eighths in the text's colour, faint: in the mid colour they
		 * were not there at all on a dark desktop, Mid as dark as Base
		 * (seen 2026-12-24). */
		painter.setPen(QPen(grid_colour(colours), 1));
		for (int i = 1; i < 8; ++i) {
			/* On a pixel's middle, so antialiasing does not halve it over two. */
			const double x = std::floor(width() * i / 8.0) + 0.5, y = std::floor(height() * i / 8.0) + 0.5;
			painter.drawLine(QPointF(x, 1), QPointF(x, height() - 1));
			painter.drawLine(QPointF(1, y), QPointF(width() - 1, y));
		}
		const program_t &one = PROGRAMS[m_pad->m_program];
		painter.setPen(colours.color(QPalette::Text));
		painter.drawText(rect().adjusted(6, 4, -6, -4), Qt::AlignRight | Qt::AlignBottom, QObject::tr(one.across_word) + QStringLiteral(" →"));
		if (*one.up_word) painter.drawText(rect().adjusted(6, 4, -6, -4), Qt::AlignLeft | Qt::AlignTop, QStringLiteral("↑ ") + QObject::tr(one.up_word));
		const QPointF at(m_pad->m_at.x() * width(), (1 - m_pad->m_at.y()) * height());
		QColor line = lit;
		line.setAlpha(m_pad->m_on ? 200 : 70);
		painter.setPen(QPen(line, 2));
		painter.drawLine(QPointF(at.x(), 1), QPointF(at.x(), height() - 1));
		painter.drawLine(QPointF(1, at.y()), QPointF(width() - 1, at.y()));
		painter.setPen(Qt::NoPen);
		painter.setBrush(line);
		painter.drawEllipse(at, m_pad->m_on ? 14 : 8, m_pad->m_on ? 14 : 8);
	}
	void mousePressEvent(QMouseEvent *event) override {
		if (event->button() == Qt::LeftButton) m_pad->touch(place(event));
	}
	void mouseDoubleClickEvent(QMouseEvent *event) override { mousePressEvent(event); }
	void mouseMoveEvent(QMouseEvent *event) override {
		if (event->buttons() & Qt::LeftButton) m_pad->touch(place(event));
	}
	void mouseReleaseEvent(QMouseEvent *event) override {
		if (event->button() == Qt::LeftButton) m_pad->lift();
	}

private:
	QPointF place(const QMouseEvent *event) const {
		return QPointF(std::clamp(event->position().x() / std::max(1, width()), 0.0, 1.0),
		               std::clamp(1 - event->position().y() / std::max(1, height()), 0.0, 1.0));
	}
	snurra_touch_pad *m_pad;
};

snurra_touch_pad::snurra_touch_pad(QWidget *parent) : QWidget(parent) {
	setObjectName(QStringLiteral("snurra-touch-pad"));
	setMinimumWidth(1);
	m_surface = new surface(this);
	m_surface->setObjectName(QStringLiteral("snurra-pad-surface"));
	m_let_go = new QTimer(this);
	m_let_go->setSingleShot(true);
	m_let_go->setInterval(LET_GO_MS);
	connect(m_let_go, &QTimer::timeout, this, [this] {
		if (!m_controller_down) lift();
	});
	m_choice = new snurra_choice(this);
	m_choice->setAccessibleName(tr("X-Y program"));
	m_choice->setToolTip(tr("What the surface does while it is touched"));
	m_choice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_choice->setMinimumContentsLength(6);
	for (int i = 0; i < programs(); ++i) m_choice->addItem(program_name(i));
	connect(m_choice, &QComboBox::currentIndexChanged, this, &snurra_touch_pad::set_program);
	auto button = [this](const QString &text, const QString &name, const QString &tip) {
		QToolButton *one = new QToolButton(this);
		one->setText(text);
		one->setAccessibleName(name);
		one->setToolTip(tip);
		one->setCheckable(true);
		return one;
	};
	m_hold = button(tr("hold"), tr("X-Y hold"), tr("On, the effect stays as the finger leaves it"));
	m_loop = button(tr("loop"), tr("X-Y loop"), tr("On, what the finger draws next goes round again once it is lifted, in whole beats, until the surface is touched or this is off"));
	connect(m_hold, &QToolButton::toggled, this, [this](bool on) {
		if (!on && !m_finger && m_round_ms == 0) put(m_at, false);
	});
	connect(m_loop, &QToolButton::toggled, this, [this](bool on) {
		if (on) return;
		m_round_ms = 0;
		m_timer->stop();
		if (!m_finger && !m_hold->isChecked()) put(m_at, false);
	});
	m_timer = new QTimer(this);
	m_timer->setInterval(12);
	connect(m_timer, &QTimer::timeout, this, &snurra_touch_pad::play_motion);
	QVBoxLayout *rows = new QVBoxLayout(this);
	rows->setContentsMargins(0, 0, 0, 0);
	rows->setSpacing(4);
	QHBoxLayout *top = new QHBoxLayout;
	top->setSpacing(4);
	top->addWidget(m_choice, 1);
	m_targets = new QHBoxLayout;
	m_targets->setSpacing(2);
	top->addLayout(m_targets);
	top->addWidget(m_hold);
	top->addWidget(m_loop);
	rows->addLayout(top);
	rows->addWidget(m_surface, 1);
}

int snurra_touch_pad::programs() {
	return int(std::size(PROGRAMS));
}

QString snurra_touch_pad::program_name(int program) {
	return program >= 0 && program < programs() ? QObject::tr(PROGRAMS[program].name) : QString();
}

void snurra_touch_pad::set_targets(const QStringList &names) {
	if (names.size() == m_target_buttons.size()) return;
	if (m_target >= names.size()) set_target(0);
	qDeleteAll(m_target_buttons);
	m_target_buttons.clear();
	for (int i = 0; i < names.size(); ++i) {
		QToolButton *one = new QToolButton(this);
		one->setText(names[i]);
		one->setAccessibleName(tr("X-Y on %1").arg(names[i]));
		one->setToolTip(tr("The X-Y effects on %1").arg(names[i]));
		one->setCheckable(true);
		one->setChecked(i == m_target);
		one->setMinimumHeight(m_hold->minimumHeight());
		connect(one, &QToolButton::clicked, this, [this, i] { set_target(i); });
		m_targets->addWidget(one);
		m_target_buttons << one;
	}
}

/* To another: the one left is let go, a hand's loop going on there. */
void snurra_touch_pad::set_target(int target) {
	const bool on = m_on;
	if (target != m_target && on) put(m_at, false);
	m_target = target;
	for (int i = 0; i < m_target_buttons.size(); ++i) m_target_buttons[i]->setChecked(i == m_target);
	if (on) put(m_at, true);
}

void snurra_touch_pad::set_program(int program) {
	if (program < 0 || program >= programs()) return;
	if (m_on && PROGRAMS[m_program].deck_loop && program != m_program && loop_roll) loop_roll(m_target, LOOP_ROLL_OFF);
	m_program = program;
	if (m_choice->currentIndex() != program) m_choice->setCurrentIndex(program);
	if (m_on) put(m_at, true);
	m_surface->update();
}

bool snurra_touch_pad::held() const {
	return m_hold->isChecked();
}

void snurra_touch_pad::put(const QPointF &at, bool on) {
	m_at = at;
	m_on = on;
	m_surface->update();
	const program_t &one = PROGRAMS[m_program];
	if (one.deck_loop) {
		/* 1/32, 1/16 ... 4 beats in eight even steps across. */
		if (loop_roll) loop_roll(m_target, on ? -5 + std::min(7, int(at.x() * 8)) : LOOP_ROLL_OFF);
		return;
	}
	snurra_fx *fx = unit ? unit(m_target) : nullptr;
	if (!fx) return;
	float amount = one.amount, param = one.param, extra = 0.5f, beats = one.beats;
	auto way = [&](axis_t axis, double value) {
		switch (axis) {
		case PARAM: param = float(value); break;
		case EXTRA: extra = float(value); break;
		case AMOUNT: amount = float(value); break;
		case BEATS: beats = STEPS[std::min(int(value * std::size(STEPS)), int(std::size(STEPS)) - 1)]; break;
		}
	};
	way(one.across, at.x());
	way(one.up, at.y());
	if (on) {
		fx->set_kind(one.kind);
		fx->set_amount(amount);
		fx->set_param(param);
		fx->set_extra(extra);
		fx->set_beats(beats);
	}
	fx->set_on(on);
}

void snurra_touch_pad::touch(const QPointF &at) {
	if (!m_finger) {
		m_finger = true;
		m_round_ms = 0;
		m_timer->stop();
		m_motion.clear();
		m_drawn.start();
	}
	if (m_loop->isChecked() && m_motion.size() < 60000) m_motion.append({ m_drawn.elapsed(), at });
	put(at, true);
}

void snurra_touch_pad::lift() {
	if (!m_finger) return;
	m_finger = false;
	if (m_loop->isChecked() && !m_motion.isEmpty()) {
		/* To the nearest whole beat, a beat at least. */
		const double beat = std::max(0.1, beat_seconds ? beat_seconds(m_target) : 0.5) * 1000;
		m_round_ms = qint64(std::max(1.0, std::round(double(m_drawn.elapsed()) / beat)) * beat);
		m_timer->start();
		return;
	}
	if (!m_hold->isChecked()) put(m_at, false);
}

QWidget *snurra_touch_pad::surface_widget() const {
	return m_surface;
}

void snurra_touch_pad::controller_way(bool across, double value) {
	QPointF at = m_at;
	if (across) at.setX(std::clamp(value, 0.0, 1.0));
	else at.setY(std::clamp(value, 0.0, 1.0));
	touch(at);
	if (!m_controller_down) m_let_go->start();
}

void snurra_touch_pad::controller_touch(bool down) {
	m_controller_down = down;
	m_let_go->stop();
	if (down) touch(m_at);
	else lift();
}

/* What was drawn, again: where the finger was this far into the round. */
void snurra_touch_pad::play_motion() {
	if (m_round_ms <= 0 || m_motion.isEmpty()) return;
	const qint64 into = m_drawn.elapsed() % m_round_ms;
	auto next = std::upper_bound(m_motion.begin(), m_motion.end(), into, [](qint64 ms, const point &one) { return ms < one.ms; });
	put(next == m_motion.begin() ? m_motion.first().at : std::prev(next)->at, true);
}

void snurra_touch_pad::set_touch(bool touch) {
	const int high = touch ? snurra_tile::TOUCH : 0;
	m_choice->set_touch(touch);
	m_choice->setMinimumHeight(high);
	for (QToolButton *one : m_target_buttons + QVector<QToolButton *>{ m_hold, m_loop }) one->setMinimumHeight(high);
	snurra_take_fingers(m_surface, touch);
}
