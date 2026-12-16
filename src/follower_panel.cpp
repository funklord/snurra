#include "snurra/follower_panel.h"

#include <QGridLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLoggingCategory>
#include <QLabel>
#include <QMenu>
#include <QSettings>
#include <QStyle>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <climits>

#include "snurra/controls.h"
#include "snurra/follower.h"

Q_LOGGING_CATEGORY(follower_panel_log, "snurra.follower.panel", QtInfoMsg)

namespace {
QSettings settings() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")); }
}

snurra_follower_panel::snurra_follower_panel(const char *word, int number, const words_t &words, const std::vector<knob_spec> &knobs,
                                             std::function<snurra_follower *()> follower, QWidget *parent, const choice_spec &choice,
                                             const std::vector<style_spec> &styles)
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
	m_tools = new QWidget(this);
	QHBoxLayout *top = new QHBoxLayout(m_tools);
	top->setContentsMargins(0, 0, 0, 0);
	top->addWidget(m_one);
	column->addWidget(m_tools);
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
	if (!choice.items.empty()) {
		m_choice_name = choice.name;
		m_choice = new snurra_choice(this);
		m_choice->setObjectName(QStringLiteral("snurra-%1-%2").arg(m_word, QLatin1String(choice.name)));
		m_choice->setAccessibleName(choice.says.section(QLatin1Char(':'), 0, 0));
		m_choice->setToolTip(choice.says);
		for (const auto &item : choice.items) {
			m_choice->addItem(item.second);
			m_choice_words.push_back(item.first);
		}
		const QString key = QStringLiteral("%1/%2").arg(m_word, QLatin1String(choice.name));
		const QByteArray chosen = kept.value(key).toString().toLatin1();
		for (size_t i = 0; i < m_choice_words.size(); ++i)
			if (chosen == m_choice_words[i]) m_choice->setCurrentIndex(int(i));
		connect(m_choice, &QComboBox::currentIndexChanged, this, [this, key](int index) {
			/* The first is the default, and kept as nothing. */
			QSettings kept = settings();
			if (index <= 0) kept.remove(key);
			else kept.setValue(key, QLatin1String(m_choice_words[size_t(index)]));
			qCDebug(follower_panel_log, "%s: instrument %s", qPrintable(m_word), index >= 0 ? m_choice_words[size_t(index)] : "none");
			changed();
		});
		top->addWidget(m_choice);
	}
	if (!styles.empty()) {
		QToolButton *style = new QToolButton(this);
		style->setObjectName(QStringLiteral("snurra-%1-style").arg(m_word));
		style->setText(tr("style"));
		style->setAccessibleName(tr("Style"));
		style->setToolTip(tr("Knobs set together for a style, each then yours to move"));
		style->setPopupMode(QToolButton::InstantPopup);
		QMenu *menu = new QMenu(style);
		for (const style_spec &one : styles) {
			QAction *action = menu->addAction(one.caption);
			connect(action, &QAction::triggered, this, [this, one] { use_style(one); });
		}
		style->setMenu(menu);
		top->addWidget(style);
	}
	top->addStretch(1);
	for (const knob_spec &about : knobs) {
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
		stack->addWidget(said);
		stack->addWidget(knob, 0, Qt::AlignHCenter);
		(about.sound ? m_sound_cells : m_line_cells).append(cell);
		m_knobs.append({ about.name, knob, about.least, about.most, home });
		connect(knob, &QDial::valueChanged, this, [this, name = about.name, home](int value) {
			/* The person's choice kept; back at the default, nothing. */
			QSettings kept = settings();
			const QString key = QStringLiteral("%1/%2").arg(m_word, QLatin1String(name));
			if (value == home) kept.remove(key);
			else kept.setValue(key, value);
			changed();
		});
	}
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
	m_scroll->setFrameShape(QFrame::NoFrame);
	m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_scroll->setWidgetResizable(true);
	m_scroll->setWidget(m_body);
	column->addWidget(m_scroll, 1);
	/* Its own width is the knobs' to fill, as many to a row as fit. */
	column->setSizeConstraint(QLayout::SetNoConstraint);
	reflow(INT_MAX);
	connect(m_on, &QToolButton::toggled, this, [this](bool on) {
		if (snurra_follower *follower = m_follower ? m_follower() : nullptr) {
			apply(follower);
			follower->set_on(on);
		} else if (on) {
			/* None could be made: it is not on, and does not say so. */
			qCWarning(follower_panel_log, "%s: turned on, and there is no follower to play it", qPrintable(m_word));
			m_on->setChecked(false);
		}
	});
}

void snurra_follower_panel::set_folded(bool folded) {
	m_folded = folded;
	m_tools->setVisible(!folded);
	m_scroll->setVisible(!folded);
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
	const int room = wide - layout()->contentsMargins().left() - layout()->contentsMargins().right() - style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	if (room >= (line + sound) * cell + rule) return { true, line, std::max(1, sound) };
	const int across = std::max(1, room / std::max(1, cell));
	return { false, std::clamp(across, 1, std::max(1, line)), std::clamp(across, 1, std::max(1, sound)) };
}

int snurra_follower_panel::knobs_high(const shape_t &shape) const {
	const int step = widest().height() + m_plays_grid->verticalSpacing();
	const int plays = rows_of(int(m_line_cells.size()), shape.plays) * step, sounds = rows_of(int(m_sound_cells.size()), shape.sounds) * step;
	return shape.side ? std::max(plays, sounds) : plays + m_rule->sizeHint().height() + 2 * m_groups->spacing() + sounds;
}

/* Its margins, its head and its tools: all but the knobs. */
int snurra_follower_panel::above_knobs() const {
	const int gap = layout()->spacing();
	const int margins = layout()->contentsMargins().top() + layout()->contentsMargins().bottom();
	return margins + m_head->sizeHint().height() + (m_folded ? 0 : gap + m_tools->sizeHint().height() + gap);
}

int snurra_follower_panel::least_wide() const {
	const int knob = m_folded ? 0 : widest().width() + style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	return layout()->contentsMargins().left() + layout()->contentsMargins().right()
	       + std::max({ knob, m_head->sizeHint().width(), m_folded ? 0 : m_tools->sizeHint().width() });
}

int snurra_follower_panel::height_at(int wide) const { return above_knobs() + (m_folded ? 0 : knobs_high(shape_at(wide))); }

int snurra_follower_panel::width_in(int high) const {
	const int least = least_wide();
	if (m_folded) return least;
	const int cell = widest().width() + m_plays_grid->horizontalSpacing();
	const int beside = layout()->contentsMargins().left() + layout()->contentsMargins().right() + style()->pixelMetric(QStyle::PM_ScrollBarExtent);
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
	if (side == m_side && plays == m_plays_columns && sounds == m_sounds_columns) return;
	m_side = side;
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
	return { least_wide(), above_knobs() + row };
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
	if (snurra_follower *follower = m_follower()) apply(follower);
}

void snurra_follower_panel::use_style(const style_spec &style) {
	qCDebug(follower_panel_log, "%s: style %s", qPrintable(m_word), qPrintable(style.caption));
	for (const auto &[name, value] : style.values) {
		if (m_choice && m_choice_name == name) {
			m_choice->setCurrentIndex(std::clamp(value, 0, m_choice->count() - 1));
			continue;
		}
		for (const knob_t &one : m_knobs)
			if (qstrcmp(one.name, name) == 0) one.knob->setValue(std::clamp(value, one.least, one.most));
	}
}

int snurra_follower_panel::choice() const { return m_choice ? std::max(0, m_choice->currentIndex()) : 0; }

int snurra_follower_panel::value(const char *name) const {
	for (const knob_t &one : m_knobs)
		if (qstrcmp(one.name, name) == 0) return one.knob->value();
	return 0;
}

QList<QPair<QString, QWidget *>> snurra_follower_panel::controls() const {
	QList<QPair<QString, QWidget *>> all;
	all.append({ m_word + QStringLiteral("_on"), m_on });
	all.append({ m_word + QStringLiteral("_one"), m_one });
	if (m_choice) all.append({ QStringLiteral("%1_%2").arg(m_word, QLatin1String(m_choice_name)), m_choice });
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
	if (m_choice && control == QStringLiteral("%1_%2").arg(m_word, QLatin1String(m_choice_name))) {
		/* A knob's place along the list, or a step to the next. */
		const int count = m_choice->count();
		const int index = relative ? m_choice->currentIndex() + (step > 0 ? 1 : step < 0 ? -1 : 0) : int(at * count);
		m_choice->setCurrentIndex(std::clamp(index, 0, count - 1));
		return true;
	}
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

