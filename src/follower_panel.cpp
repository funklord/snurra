#include "snurra/follower_panel.h"
#include "snurra/in_window.h"

#include <QEvent>
#include <QGridLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLoggingCategory>
#include <QLabel>
#include <QMenu>
#include <QSettings>
#include <QStyle>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <climits>

#include "snurra/controls.h"
#include "snurra/follower.h"
#include "snurra/follower_view.h"

Q_LOGGING_CATEGORY(follower_panel_log, "snurra.follower.panel", QtInfoMsg)

namespace {
QSettings settings() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")); }
const char *const NOTES[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
}

snurra_follower_panel::snurra_follower_panel(const char *word, int number, const words_t &words, const std::vector<knob_spec> &knobs,
                                             std::function<snurra_follower *()> follower, QWidget *parent, const choice_spec &choice,
                                             const std::vector<style_spec> &styles, const choice_spec &patterns)
        : QWidget(parent), m_word(number > 1 ? QString::fromLatin1(word) + QString::number(number) : QString::fromLatin1(word)), m_follower(std::move(follower)) {
	setObjectName(QStringLiteral("snurra-%1-panel").arg(m_word));
	QVBoxLayout *column = new QVBoxLayout(this);
	/* Little above and below: a phone turned has 364 pixels for all. */
	column->setContentsMargins(6, 3, 6, 3);
	m_on = new QToolButton(this);
	m_on->setObjectName(QStringLiteral("snurra-%1-on").arg(m_word));
	m_on->setText(number > 1 ? QStringLiteral("%1 %2").arg(words.on).arg(number) : words.on);
	m_on->setCheckable(true);
	m_on->setAccessibleName(number > 1 ? QStringLiteral("%1 %2").arg(words.on_name).arg(number) : words.on_name);
	m_on->setToolTip(words.on_tip);
	snurra_show_on(m_on);
	/* The beat heard now as a bar's first, where the grid's is not. */
	m_one = new QToolButton(this);
	m_one->setObjectName(QStringLiteral("snurra-%1-one").arg(m_word));
	m_one->setText(tr("one"));
	m_one->setAccessibleName(tr("This beat is a bar's first"));
	m_one->setToolTip(words.one_tip);
	connect(m_one, &QToolButton::clicked, this, [this] {
		if (snurra_follower *follower = m_follower ? m_follower() : nullptr) follower->set_one();
	});
	m_head = new QHBoxLayout;
	m_head->addWidget(m_on);
	m_head->addStretch(1);
	column->addLayout(m_head);
	/* Under it the tools and the knobs, and down their side the level. */
	m_inside = new QWidget(this);
	QHBoxLayout *inside = new QHBoxLayout(m_inside);
	inside->setContentsMargins(0, 0, 0, 0);
	QVBoxLayout *main = new QVBoxLayout;
	inside->addLayout(main, 1);
	column->addWidget(m_inside, 1);
	m_tools = new QWidget(m_inside);
	/* Two rows: "one", the rack's buttons, the instrument and reset; then
	 * the pattern and the presets -- the guitar's long pattern names with
	 * both buttons beside them made 227 of a phone's 214 (measured
	 * 2026-12-24). In the head beside the rack's
	 * buttons the pattern list made it 370 wide, in one row the tools
	 * were as wide, and a phone's rack is 317 (2026-12-24, when the
	 * patterns and the reset button met). Close-set, as a landscape
	 * phone's knobs had no pixel to spare. */
	QVBoxLayout *rows = new QVBoxLayout(m_tools);
	rows->setContentsMargins(0, 0, 0, 0);
	rows->setSpacing(0);   /* a landscape phone has 364: at 1, the followers asked 365 */
	QHBoxLayout *top = new QHBoxLayout;
	QHBoxLayout *under = new QHBoxLayout;
	m_tools_top = top;
	rows->addLayout(top);
	rows->addLayout(under);
	top->addWidget(m_one);
	main->addWidget(m_tools);
	/* What it plays to, and what it will play. */
	m_view = new snurra_follower_view(m_follower, qstrcmp(word, "drum") == 0 ? 3 : 1, m_inside);
	m_view->setObjectName(QStringLiteral("snurra-%1-view").arg(m_word));
	main->addWidget(m_view);
	QSettings kept = settings();
	/* The two groups, and the line between them. */
	m_plays = new QWidget(this);
	m_plays->setObjectName(QStringLiteral("snurra-%1-plays").arg(m_word));
	m_plays->setAccessibleName(words.plays);
	m_sounds = new QWidget(this);
	m_sounds->setObjectName(QStringLiteral("snurra-%1-sounds").arg(m_word));
	m_sounds->setAccessibleName(words.sounds);
	m_rule = new QFrame(this);
	m_rule->setFrameShadow(QFrame::Sunken);
	m_plays_grid = new QGridLayout(m_plays);
	m_sounds_grid = new QGridLayout(m_sounds);
	for (QGridLayout *grid : { m_plays_grid, m_sounds_grid }) grid->setContentsMargins(0, 0, 0, 0);
	m_list = make_list(choice, kept);
	if (m_list.box) {
		top->addWidget(m_list.box, 1);
	}
	m_patterns = make_list(patterns, kept);
	if (m_patterns.box) {
		under->addWidget(m_patterns.box);
	}
	if (!styles.empty()) {
		QToolButton *style = new QToolButton(this);
		style->setObjectName(QStringLiteral("snurra-%1-style").arg(m_word));
		style->setText(tr("preset"));
		style->setAccessibleName(tr("Preset"));
		style->setToolTip(tr("Knobs and pattern set together for a style, each then yours to move"));
		style->setPopupMode(QToolButton::InstantPopup);
		QMenu *menu = new QMenu(style);
		for (const style_spec &one : styles) {
			QAction *action = menu->addAction(one.caption);
			connect(action, &QAction::triggered, this, [this, one] { use_style(one); });
		}
		snurra_attach_menu(style, menu);
		under->addWidget(style);
	}
	/* Back as made: every knob and the instrument, the mix's level and
	 * dynamics left as they are. */
	m_reset = new QToolButton(this);
	m_reset->setObjectName(QStringLiteral("snurra-%1-reset").arg(m_word));
	m_reset->setText(tr("reset"));
	m_reset->setAccessibleName(tr("Reset its knobs"));
	m_reset->setToolTip(tr("Every knob and the instrument back as they were made, keeping no choice of yours; its level and dynamics are left. The words lit are those turned from where they were made"));
	connect(m_reset, &QToolButton::clicked, this, [this] { reset(); });
	top->addWidget(m_reset);
	under->addStretch(1);
	top->addStretch(1);
	/* The level as a mixer's fader, long, and how far it goes with the
	 * music under it (the holder, 2026-12-16: "long faders on the side of
	 * each follower too, and with that follow amplitude knob on top or
	 * below"). */
	m_side = new QWidget(m_inside);
	m_side->setObjectName(QStringLiteral("snurra-%1-side").arg(m_word));
	QVBoxLayout *side = new QVBoxLayout(m_side);
	side->setContentsMargins(0, 0, 0, 0);
	side->setSpacing(1);
	auto side_word = [this, side](const QString &said) {
		QLabel *word = new QLabel(said.toUpper(), m_side);
		QFont small = word->font();
		snurra_scale_font(small, 0.8);
		word->setFont(small);
		word->setAlignment(Qt::AlignHCenter);
		side->addWidget(word);
	};
	for (const knob_spec &about : knobs) {
		if (qstrcmp(about.name, "level") != 0) continue;
		side_word(about.caption);
		snurra_fader *fader = new snurra_fader(Qt::Vertical, m_side);
		fader->setObjectName(QStringLiteral("snurra-%1-level").arg(m_word));
		fader->setAccessibleName(tr("%1 level").arg(m_on->text()));
		fader->setToolTip(tr("Level: how loud it is; a double-click puts it back"));
		fader->setRange(about.least, about.most);
		fader->set_home(about.home);
		snurra_say_percent(fader);
		fader->setValue(kept.value(QStringLiteral("%1/level").arg(m_word), about.home).toInt());
		/* Two lines at least: a phone turned has no more to give. */
		fader->setMinimumHeight(fontMetrics().height() * 2);
		side->addWidget(fader, 1, Qt::AlignHCenter);
		m_knobs.append({ about.name, fader, about.least, about.most, about.home, nullptr, QString(), QString() });
		keep_changes(about.name, fader, about.home);
	}
	side_word(tr("dynamics"));
	snurra_knob *dynamics = new snurra_knob(m_side);
	dynamics->setObjectName(QStringLiteral("snurra-%1-dynamics").arg(m_word));
	dynamics->setAccessibleName(tr("%1 dynamics").arg(m_on->text()));
	dynamics->setToolTip(tr("Dynamics: left, always as loud as its level; right, as loud as the music is, quiet in its breaks and under the decks' faders"));
	dynamics->setRange(0, 100);
	snurra_say_percent(dynamics);
	dynamics->setNotchesVisible(true);
	dynamics->setFixedSize(fontMetrics().height() * 5 / 2, fontMetrics().height() * 5 / 2);
	dynamics->setValue(kept.value(QStringLiteral("%1/dynamics").arg(m_word), 0).toInt());
	side->addWidget(dynamics, 0, Qt::AlignHCenter);
	m_knobs.append({ "dynamics", dynamics, 0, 100, 0, nullptr, QString(), QString() });
	keep_changes("dynamics", dynamics, 0);
	for (const knob_spec &about : knobs) {
		if (qstrcmp(about.name, "level") == 0) continue;
		/* A cell: the knob and its word above it. */
		QWidget *cell = new QWidget(about.sound ? m_sounds : m_plays);
		QVBoxLayout *stack = new QVBoxLayout(cell);
		stack->setContentsMargins(0, 0, 0, 0);
		snurra_knob *knob = new snurra_knob(cell);
		knob->setObjectName(QStringLiteral("snurra-%1-%2").arg(m_word, QLatin1String(about.name)));
		knob->setAccessibleName(about.caption);
		knob->setToolTip(about.says);
		knob->setRange(about.least, about.most);
		knob->setNotchesVisible(true);
		/* Said to a screen reader as its word shows it, a share in
		 * hundredths as a per cent. */
		snurra_say_value(knob, [name = about.name, least = about.least](int value) {
			if (qstrcmp(name, "lowest") == 0) return QLatin1String(NOTES[((value % 12) + 12) % 12]) + QString::number(value / 12 - 1);
			if (qstrcmp(name, "phrase") == 0) return tr("%n bar(s)", nullptr, 1 << std::clamp(value, 0, 4));
			return tr("%1 %").arg(least < 0 && value > 0 ? QStringLiteral("+%1").arg(value) : QString::number(value));
		});
		const int home = about.home;
		knob->set_home(home);
		knob->setValue(kept.value(QStringLiteral("%1/%2").arg(m_word, QLatin1String(about.name)), home).toInt());
		knob->setFixedSize(fontMetrics().height() * 5 / 2, fontMetrics().height() * 5 / 2);
		/* Its word above it, as the mixer's: a face's caption is read
		 * poorly on the knob's light grey. */
		QLabel *said = new QLabel(about.caption.toUpper(), cell);
		QFont small = said->font();
		snurra_scale_font(small, 0.8);
		said->setFont(small);
		said->setAlignment(Qt::AlignHCenter);
		said->setObjectName(QStringLiteral("snurra-%1-%2-said").arg(m_word, QLatin1String(about.name)));
		stack->addWidget(said);
		stack->addWidget(knob, 0, Qt::AlignHCenter);
		(about.sound ? m_sound_cells : m_line_cells).append(cell);
		m_knobs.append({ about.name, knob, about.least, about.most, home, said, about.caption.toUpper(), about.says });
		keep_changes(about.name, knob, home);
		/* Its value where its word is while it is pointed at or turned. */
		knob->installEventFilter(this);
	}
	m_shown_for = new QTimer(this);
	m_shown_for->setSingleShot(true);
	m_shown_for->setInterval(1500);
	connect(m_shown_for, &QTimer::timeout, this, [this] {
		for (const knob_t &one : m_knobs)
			if (one.said && qstrcmp(one.name, m_shown_name) == 0 && !one.knob->underMouse()) mark(one, false);
	});
	/* The groups in a pane that scrolls where the panel has less height
	 * than they ask: a phone turned on its side has 364 pixels for the
	 * whole view, and the bass's twenty knobs take two rows there. By its
	 * bar only -- a finger dragging turns a knob. */
	m_body = new QWidget;
	m_groups = new QBoxLayout(QBoxLayout::LeftToRight, m_body);
	m_groups->setContentsMargins(0, 0, 0, 0);
	m_groups->addWidget(m_plays, 0, Qt::AlignTop | Qt::AlignLeft);
	m_groups->addWidget(m_rule);
	m_groups->addWidget(m_sounds, 0, Qt::AlignTop | Qt::AlignLeft);
	m_groups->addStretch(1);
	m_scroll = new QScrollArea(this);
	m_scroll->setObjectName(QStringLiteral("snurra-%1-knobs").arg(m_word));
	/* No stop of its own for Tab, which goes to the knobs in it and
	 * brings each into sight; named for a screen reader. */
	m_scroll->setFocusPolicy(Qt::NoFocus);
	m_scroll->setAccessibleName(tr("%1's knobs").arg(m_on->text()));
	m_scroll->setFrameShape(QFrame::NoFrame);
	m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_scroll->setWidgetResizable(true);
	m_scroll->setWidget(m_body);
	main->addWidget(m_scroll, 1);
	inside->addWidget(m_side);
	marks_again();
	/* Its own width is the knobs' to fill, as many to a row as fit. */
	column->setSizeConstraint(QLayout::SetNoConstraint);
	reflow(INT_MAX);
	connect(m_on, &QToolButton::toggled, this, [this](bool on) {
		if (snurra_follower *follower = m_follower ? m_follower() : nullptr) {
			set_up(follower);
			follower->set_on(on);
		} else if (on) {
			/* None could be made: it is not on, and does not say so. */
			qCWarning(follower_panel_log, "%s: turned on, and there is no follower to play it", qPrintable(m_word));
			m_on->setChecked(false);
		}
	});
}

void snurra_follower_panel::add_row(QWidget *row, const QList<QPair<QByteArray, QToolButton *>> &buttons) {
	m_row_buttons = buttons;
	m_head->insertWidget(1, row, 100);   /* beside its switch, the gap after it given up */
	for (const auto &one : buttons) m_tools_top->insertWidget(1, one.second);
	updateGeometry();
}

void snurra_follower_panel::add_controls(const QList<QPair<QByteArray, QToolButton *>> &buttons) {
	m_row_buttons += buttons;
}

/* The person's choice kept; back at the default, nothing. */
void snurra_follower_panel::keep_changes(const char *name, QAbstractSlider *slider, int home) {
	connect(slider, &QAbstractSlider::valueChanged, this, [this, name, slider, home](int value) {
		QSettings kept = settings();
		const QString key = QStringLiteral("%1/%2").arg(m_word, QLatin1String(name));
		if (value == home) kept.remove(key);
		else kept.setValue(key, value);
		for (const knob_t &one : m_knobs)
			if (one.knob == slider && one.said && m_shown_for) {
				m_shown_name = name;
				m_shown_for->start();
			}
		marks_again();
		changed();
	});
}

void snurra_follower_panel::set_up(snurra_follower *follower) {
	apply(follower);
	follower->set_dynamics(float(value("dynamics")) / 100.0f);
}

QAbstractSlider *snurra_follower_panel::slider(const char *name) const {
	for (const knob_t &one : m_knobs)
		if (qstrcmp(one.name, name) == 0) return one.knob;
	return nullptr;
}

void snurra_follower_panel::set_folded(bool folded) {
	m_folded = folded;
	m_inside->setVisible(!folded);
	updateGeometry();
}

/* The largest cell: the knob, or its word where that is wider. */
QSize snurra_follower_panel::widest() const {
	QSize most;
	for (QWidget *one : m_line_cells + m_sound_cells) most = most.expandedTo(one->sizeHint());
	return most;
}

namespace {
void place(QGridLayout *grid, const QList<QWidget *> &cells, int columns) {
	for (QWidget *one : cells) grid->removeWidget(one);
	for (int i = 0; i < cells.size(); ++i) grid->addWidget(cells[i], i / columns, i % columns);
}

int rows_of(int count, int columns) { return (count + std::max(1, columns) - 1) / std::max(1, columns); }
}

snurra_follower_panel::shape_t snurra_follower_panel::shape_at(int wide) const {
	const int cell = widest().width() + m_plays_grid->horizontalSpacing();
	const int line = int(m_line_cells.size()), sound = int(m_sound_cells.size());
	const int rule = m_rule->sizeHint().width() + 2 * m_groups->spacing();
	/* Less a scroll bar's width, which may come. */
	const int room = wide - side_wide() - layout()->contentsMargins().left() - layout()->contentsMargins().right() - style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	if (room >= (line + sound) * cell + rule) return { true, line, std::max(1, sound) };
	const int across = std::max(1, room / std::max(1, cell));
	return { false, std::clamp(across, 1, std::max(1, line)), std::clamp(across, 1, std::max(1, sound)) };
}

int snurra_follower_panel::knobs_high(const shape_t &shape) const {
	const int step = widest().height() + m_plays_grid->verticalSpacing();
	const int plays = rows_of(int(m_line_cells.size()), shape.plays) * step, sounds = rows_of(int(m_sound_cells.size()), shape.sounds) * step;
	return shape.side ? std::max(plays, sounds) : plays + m_rule->sizeHint().height() + 2 * m_groups->spacing() + sounds;
}

/* The side's column, and the gap before it. */
int snurra_follower_panel::side_wide() const { return m_side->sizeHint().width() + m_inside->layout()->spacing(); }

int snurra_follower_panel::view_high() const { return m_view->isHidden() ? 0 : m_view->sizeHint().height() + layout()->spacing(); }

void snurra_follower_panel::set_view_shown(bool shown) {
	if (shown == !m_view->isHidden()) return;
	m_view->setVisible(shown);
	updateGeometry();
}

/* Its margins, its head and its tools: all but the knobs. */
int snurra_follower_panel::above_knobs() const {
	const int gap = layout()->spacing();
	const int margins = layout()->contentsMargins().top() + layout()->contentsMargins().bottom();
	return margins + m_head->sizeHint().height() + (m_folded ? 0 : gap + m_tools->sizeHint().height() + gap + view_high());
}

int snurra_follower_panel::least_wide() const {
	const int knob = m_folded ? 0 : widest().width() + style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	return layout()->contentsMargins().left() + layout()->contentsMargins().right()
	       + std::max(m_head->minimumSize().width(), m_folded ? 0 : std::max(knob, m_tools->sizeHint().width()) + side_wide());
}

int snurra_follower_panel::height_at(int wide) const {
	if (m_folded) return above_knobs();
	const int margins = layout()->contentsMargins().top() + layout()->contentsMargins().bottom();
	const int side = margins + m_head->sizeHint().height() + layout()->spacing() + m_side->minimumSizeHint().height();
	return std::max(side, above_knobs() + knobs_high(shape_at(wide)));
}

int snurra_follower_panel::width_in(int high) const {
	const int least = least_wide();
	if (m_folded) return least;
	const int cell = widest().width() + m_plays_grid->horizontalSpacing();
	const int beside = side_wide() + layout()->contentsMargins().left() + layout()->contentsMargins().right() + style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	const int most = int(std::max(m_line_cells.size(), m_sound_cells.size()));
	for (int columns = 1; columns < most; ++columns) {
		const int wide = std::max(least, columns * cell + beside);
		if (height_at(wide) <= high) return wide;
	}
	return std::max(least, most * cell + beside);
}

/* The groups side by side where both fit across `wide` with their knobs
 * in a row each; else one above the other, each in rows of as many as
 * fit. */
void snurra_follower_panel::reflow(int wide) {
	if (m_line_cells.isEmpty()) return;
	const auto [side, plays, sounds] = shape_at(wide);
	if (side == m_beside && plays == m_plays_columns && sounds == m_sounds_columns) return;
	m_beside = side;
	m_plays_columns = plays;
	m_sounds_columns = sounds;
	/* Columns as wide as the widest word, so none is cut. */
	for (QWidget *one : m_line_cells + m_sound_cells) one->setMinimumWidth(widest().width());
	m_groups->setDirection(side ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
	m_rule->setFrameShape(side ? QFrame::VLine : QFrame::HLine);
	place(m_plays_grid, m_line_cells, plays);
	place(m_sounds_grid, m_sound_cells, sounds);
	qCDebug(follower_panel_log, "%s: %s, %d and %d knobs a row in %d pixels, a knob %d x %d", qPrintable(m_word), side ? "side by side" : "one above the other",
	        plays, sounds, wide, widest().width(), widest().height());
	updateGeometry();
}

QSize snurra_follower_panel::minimumSizeHint() const {
	/* A row of knobs at least, the rest reached by scrolling; narrower
	 * than now, it is arranged again. */
	const int row = m_folded ? 0 : widest().height() + m_plays_grid->verticalSpacing();
	const int margins = layout()->contentsMargins().top() + layout()->contentsMargins().bottom();
	const int side = m_folded ? 0 : margins + m_head->sizeHint().height() + layout()->spacing() + m_side->minimumSizeHint().height();
	/* Without the view, which goes where there is no height for it. */
	return { least_wide(), std::max(side, above_knobs() - (m_folded ? 0 : view_high()) + row) };
}

QSize snurra_follower_panel::sizeHint() const {
	/* Each group's knobs on a row, one above the other. */
	const int wide = width_in(0);
	return { wide, height_at(wide) };
}

void snurra_follower_panel::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	reflow(width());
}

bool snurra_follower_panel::on() const { return m_on->isChecked(); }

void snurra_follower_panel::set_on(bool on) { m_on->setChecked(on); }

void snurra_follower_panel::changed() {
	/* Not on yet: told when it is. */
	if (!m_on->isChecked() || !m_follower) return;
	if (snurra_follower *follower = m_follower()) set_up(follower);
}

snurra_follower_panel::list_t snurra_follower_panel::make_list(const choice_spec &spec, QSettings &kept) {
	list_t list;
	if (spec.items.empty()) return list;
	list.name = spec.name;
	list.box = new snurra_choice(this);
	list.box->setObjectName(QStringLiteral("snurra-%1-%2").arg(m_word, QLatin1String(spec.name)));
	list.box->setAccessibleName(spec.says.section(QLatin1Char(':'), 0, 0));
	list.box->setToolTip(spec.says);
	for (const auto &item : spec.items) {
		list.box->addItem(item.second);
		list.words.push_back(item.first);
	}
	const QString key = QStringLiteral("%1/%2").arg(m_word, QLatin1String(spec.name));
	const QByteArray chosen = kept.value(key).toString().toLatin1();
	for (size_t i = 0; i < list.words.size(); ++i)
		if (chosen == list.words[i]) list.box->setCurrentIndex(int(i));
	if (!chosen.isEmpty() && list.box->currentIndex() <= 0 && chosen != list.words[0])
		qCInfo(follower_panel_log, "%s: %s \"%s\" kept is none of this build's; the default taken", qPrintable(m_word), spec.name, chosen.constData());
	const std::vector<const char *> words = list.words;
	const QByteArray name = list.name;
	connect(list.box, &QComboBox::currentIndexChanged, this, [this, key, words, name](int index) {
		/* The first is the default, and kept as nothing. */
		QSettings kept = settings();
		if (index <= 0) kept.remove(key);
		else kept.setValue(key, QLatin1String(words[size_t(index)]));
		qCDebug(follower_panel_log, "%s: %s %s", qPrintable(m_word), name.constData(), index >= 0 ? words[size_t(index)] : "none");
		marks_again();
		changed();
	});
	return list;
}

bool snurra_follower_panel::take_list(const list_t &list, const QString &control, double at, int step, bool relative) {
	if (!list.box || control != QStringLiteral("%1_%2").arg(m_word, QLatin1String(list.name))) return false;
	/* A knob's place along the list, or a step to the next. */
	const int count = list.box->count();
	const int index = relative ? list.box->currentIndex() + (step > 0 ? 1 : step < 0 ? -1 : 0) : int(at * count);
	list.box->setCurrentIndex(std::clamp(index, 0, count - 1));
	return true;
}

void snurra_follower_panel::use_style(const style_spec &style) {
	qCDebug(follower_panel_log, "%s: style %s", qPrintable(m_word), qPrintable(style.caption));
	/* A style is a pattern too: the default one where it names none. */
	if (m_patterns.box) m_patterns.box->setCurrentIndex(0);
	for (const auto &[name, value] : style.values) {
		bool listed = false;
		for (const list_t *list : { &m_list, &m_patterns })
			if (list->box && list->name == name) {
				list->box->setCurrentIndex(std::clamp(value, 0, list->box->count() - 1));
				listed = true;
			}
		if (listed) continue;
		for (const knob_t &one : m_knobs)
			if (qstrcmp(one.name, name) == 0) one.knob->setValue(std::clamp(value, one.least, one.most));
	}
}

int snurra_follower_panel::choice() const { return m_list.box ? std::max(0, m_list.box->currentIndex()) : 0; }

int snurra_follower_panel::pattern() const { return m_patterns.box ? std::max(0, m_patterns.box->currentIndex()) : 0; }

QString snurra_follower_panel::shown(const knob_t &one, int value) const {
	/* Those not in hundredths, by name: the same in every follower. */
	if (qstrcmp(one.name, "lowest") == 0) return QLatin1String(NOTES[((value % 12) + 12) % 12]) + QString::number(value / 12 - 1);
	if (qstrcmp(one.name, "phrase") == 0) return QString::number(1 << std::clamp(value, 0, 4));   /* bars */
	if (one.least < 0) return value > 0 ? QStringLiteral("+%1").arg(value) : QString::number(value);
	return QString::number(value);
}

QString snurra_follower_panel::value_text(const char *name) const {
	for (const knob_t &one : m_knobs)
		if (qstrcmp(one.name, name) == 0) return shown(one, one.knob->value());
	return QString();
}

/* The highlight, lighter on a dark window and darker on a light one: on
 * the light one Qt's highlight made lighter was a pale blue on pale grey,
 * the word all but gone (seen 2026-12-24). */
QColor snurra_follower_panel::lit_colour() const {
	return snurra_lit_colour(palette(), palette().color(QPalette::Window));
}

void snurra_follower_panel::mark(const knob_t &one, bool value_shown) {
	if (!one.said) return;
	const int value = one.knob->value();
	const bool turned = value != one.home;
	one.said->setText(value_shown ? shown(one, value) : one.caption);
	/* Lit where it is turned from its default: which knobs are a choice
	 * of the person's, at a glance. */
	QPalette lit = palette();
	if (turned) lit.setColor(QPalette::WindowText, lit_colour());
	one.said->setPalette(lit);
	one.knob->setToolTip(turned ? tr("%1 -- now %2, made at %3").arg(one.says, shown(one, value), shown(one, one.home))
	                            : tr("%1 -- now %2, as made").arg(one.says, shown(one, value)));
}

void snurra_follower_panel::marks_again() {
	bool any = (m_list.box && m_list.box->currentIndex() > 0) || (m_patterns.box && m_patterns.box->currentIndex() > 0);
	for (const knob_t &one : m_knobs) {
		if (!one.said) continue;
		any = any || one.knob->value() != one.home;
		mark(one, m_shown_for && m_shown_for->isActive() && qstrcmp(m_shown_name, one.name) == 0);
	}
	if (m_reset) m_reset->setEnabled(any);
}

bool snurra_follower_panel::reset() {
	if (!m_reset || !m_reset->isEnabled()) return false;
	qCDebug(follower_panel_log, "%s: every knob, the instrument and the pattern reset", qPrintable(m_word));
	for (const knob_t &one : m_knobs)
		if (one.said) one.knob->setValue(one.home);
	if (m_list.box) m_list.box->setCurrentIndex(0);
	if (m_patterns.box) m_patterns.box->setCurrentIndex(0);
	m_shown_for->stop();
	marks_again();
	return true;
}

bool snurra_follower_panel::eventFilter(QObject *watched, QEvent *event) {
	if (event->type() == QEvent::Enter || event->type() == QEvent::Leave)
		for (const knob_t &one : m_knobs)
			if (one.knob == watched && one.said) mark(one, event->type() == QEvent::Enter);
	return QWidget::eventFilter(watched, event);
}


int snurra_follower_panel::value(const char *name) const {
	for (const knob_t &one : m_knobs)
		if (qstrcmp(one.name, name) == 0) return one.knob->value();
	return 0;
}

QList<QPair<QString, QWidget *>> snurra_follower_panel::controls() const {
	QList<QPair<QString, QWidget *>> all;
	all.append({ m_word + QStringLiteral("_on"), m_on });
	all.append({ m_word + QStringLiteral("_one"), m_one });
	for (const list_t *list : { &m_list, &m_patterns })
		if (list->box) all.append({ QStringLiteral("%1_%2").arg(m_word, QLatin1String(list->name)), list->box });
	for (const auto &one : m_row_buttons) all.append({ QStringLiteral("%1_%2").arg(m_word, QLatin1String(one.first)), one.second });
	for (const knob_t &one : m_knobs) all.append({ QStringLiteral("%1_%2").arg(m_word, QLatin1String(one.name)), one.knob });
	return all;
}

bool snurra_follower_panel::take(const QString &control, double at, int step, bool relative, bool off) {
	if (control == m_word + QStringLiteral("_on")) {
		if (!off) m_on->toggle();
		return true;
	}
	if (control == m_word + QStringLiteral("_one")) {
		if (!off) m_one->click();
		return true;
	}
	for (const auto &one : m_row_buttons) {
		if (control != QStringLiteral("%1_%2").arg(m_word, QLatin1String(one.first))) continue;
		if (off) return true;
		/* One that stays in is turned; the others struck, as a finger does. */
		if (one.second->isCheckable()) {
			one.second->toggle();
		} else {
			emit one.second->pressed();
			emit one.second->released();
		}
		return true;
	}
	if (take_list(m_list, control, at, step, relative) || take_list(m_patterns, control, at, step, relative)) return true;
	for (const knob_t &one : m_knobs) {
		if (control != QStringLiteral("%1_%2").arg(m_word, QLatin1String(one.name))) continue;
		const int span = one.most - one.least;
		const int value = relative ? one.knob->value() + step * std::max(1, span / 100)
		                           : one.least + int(std::lround(std::clamp(at, 0.0, 1.0) * span));
		one.knob->setValue(std::clamp(value, one.least, one.most));
		return true;
	}
	return false;
}

