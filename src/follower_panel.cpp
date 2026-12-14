#include "snurra/follower_panel.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <climits>

#include "snurra/controls.h"
#include "snurra/follower.h"

namespace {
QSettings settings() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")); }
}

snurra_follower_panel::snurra_follower_panel(const char *word, const words_t &words, const std::vector<knob_spec> &knobs,
                                             std::function<snurra_follower *()> follower, QWidget *parent)
        : QWidget(parent), m_word(QString::fromLatin1(word)), m_follower(std::move(follower)) {
	setObjectName(QStringLiteral("snurra-%1-panel").arg(m_word));
	QVBoxLayout *column = new QVBoxLayout(this);
	m_on = new QToolButton(this);
	m_on->setObjectName(QStringLiteral("snurra-%1-on").arg(m_word));
	m_on->setText(words.on);
	m_on->setCheckable(true);
	m_on->setAccessibleName(words.on_name);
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
	QHBoxLayout *top = new QHBoxLayout;
	top->addWidget(m_on);
	top->addWidget(m_one);
	top->addStretch(1);
	column->addLayout(top);
	QSettings kept = settings();
	m_grid = new QGridLayout;
	for (const knob_spec &about : knobs) {
		/* A cell: the knob and its word above it. */
		QWidget *cell = new QWidget(this);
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
	column->addLayout(m_grid);
	column->addStretch(1);
	/* Its own width is the knobs' to fill, as many to a row as fit. */
	column->setSizeConstraint(QLayout::SetNoConstraint);
	reflow(INT_MAX);
	connect(m_on, &QToolButton::toggled, this, [this](bool on) {
		if (snurra_follower *follower = m_follower ? m_follower() : nullptr) {
			apply(follower);
			follower->set_on(on);
		}
	});
}

/* The largest cell: the knob, or its word where that is wider. */
QSize snurra_follower_panel::widest() const {
	QSize most;
	for (QWidget *one : m_line_cells + m_sound_cells) most = most.expandedTo(one->sizeHint());
	return most;
}

/* The cells in rows of as many as fit across `wide`, the line's first,
 * then the sound's. */
void snurra_follower_panel::reflow(int wide) {
	if (m_line_cells.isEmpty()) return;
	const int cell = widest().width() + m_grid->horizontalSpacing();
	const int columns = std::clamp((wide - contentsMargins().left() - contentsMargins().right()) / std::max(1, cell), 1, int(m_line_cells.size() + m_sound_cells.size()));
	if (columns == m_columns) return;
	m_columns = columns;
	/* Columns as wide as the widest word, so none is cut. */
	for (QWidget *one : m_line_cells + m_sound_cells) one->setMinimumWidth(widest().width());
	for (QWidget *one : m_line_cells + m_sound_cells) m_grid->removeWidget(one);
	/* All on one row where they fit; else the sound's on a row of their
	 * own where the line has one; narrower, flowing on from it. */
	const int line = int(m_line_cells.size()), sound = int(m_sound_cells.size());
	const int from = columns >= line + sound ? line : columns >= line ? columns : line;
	const QList<QWidget *> all = m_line_cells + m_sound_cells;
	for (int i = 0; i < all.size(); ++i) {
		const int at = i < line ? i : from + (i - line);
		m_grid->addWidget(all[i], at / columns, at % columns);
	}
	updateGeometry();
}

QSize snurra_follower_panel::minimumSizeHint() const {
	const QSize cell = widest();
	const int columns = std::max(1, m_columns);
	const int line = int(m_line_cells.size()), sound = int(m_sound_cells.size());
	const int rows = columns >= line + sound ? 1 : columns >= line ? 1 + (sound + columns - 1) / columns : (line + sound + columns - 1) / columns;
	const QMargins margins = contentsMargins();
	const int top = m_on->sizeHint().height() + layout()->spacing();
	return { cell.width() + margins.left() + margins.right(), top + rows * (cell.height() + m_grid->verticalSpacing()) + margins.top() + margins.bottom() };
}

QSize snurra_follower_panel::sizeHint() const {
	/* All of a kind on a row. */
	const QSize cell = widest();
	const QMargins margins = contentsMargins();
	return { int(m_line_cells.size()) * (cell.width() + m_grid->horizontalSpacing()) + margins.left() + margins.right(),
		     m_on->sizeHint().height() + 2 * (cell.height() + m_grid->verticalSpacing()) + margins.top() + margins.bottom() };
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

int snurra_follower_panel::value(const char *name) const {
	for (const knob_t &one : m_knobs)
		if (qstrcmp(one.name, name) == 0) return one.knob->value();
	return 0;
}

QList<QPair<QString, QWidget *>> snurra_follower_panel::controls() const {
	QList<QPair<QString, QWidget *>> all;
	all.append({ m_word + QStringLiteral("_on"), m_on });
	all.append({ m_word + QStringLiteral("_one"), m_one });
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

