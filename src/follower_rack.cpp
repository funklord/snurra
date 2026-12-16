#include "snurra/follower_rack.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLoggingCategory>
#include <QMenu>
#include <QPointer>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QStyle>
#include <QTimer>
#include <QToolButton>

#include <algorithm>

#include "snurra/bass_panel.h"
#include "snurra/chord_panel.h"
#include "snurra/clock.h"
#include "snurra/drum_panel.h"
#include "snurra/engine.h"
#include "snurra/guitar_panel.h"
#include "snurra/organ_panel.h"
#include "snurra/tile.h"

Q_LOGGING_CATEGORY(follower_rack_log, "snurra.follower.rack", QtInfoMsg)

namespace {
/* What a follower turned off is given to die away before it leaves the
 * mix: longer than the chord pad's longest release. */
constexpr int64_t DYING_US = 4000000;

using get_t = std::function<snurra_follower *()>;

struct kind_t {
	const char *word;
	const char *caption;
	const char *brief;
	const char *says;
	snurra_follower_panel *(*panel)(get_t get, QWidget *parent, int number);
	std::unique_ptr<snurra_follower> (*follower)(uint32_t seed);
};

template <typename PANEL, typename FOLLOWER>
snurra_follower_panel *made_panel(get_t get, QWidget *parent, int number) {
	return new PANEL([get] { return static_cast<FOLLOWER *>(get()); }, parent, number);
}

template <typename FOLLOWER>
std::unique_ptr<snurra_follower> made_follower(uint32_t seed) {
	return std::make_unique<FOLLOWER>(seed);
}

const kind_t KINDS[] = {
	{ "bass", QT_TRANSLATE_NOOP("snurra_follower_rack", "Bass"), QT_TRANSLATE_NOOP("snurra_follower_rack", "bass"),
	  QT_TRANSLATE_NOOP("snurra_follower_rack", "A bass line that follows the deck heard most: its tempo, its chords, its kick"),
	  made_panel<snurra_bass_panel, snurra_bass_follower>, made_follower<snurra_bass_follower> },
	{ "drum", QT_TRANSLATE_NOOP("snurra_follower_rack", "Drums"), QT_TRANSLATE_NOOP("snurra_follower_rack", "drums"),
	  QT_TRANSLATE_NOOP("snurra_follower_rack", "Drums that follow the deck heard most: its tempo, its groove, doubling or answering its own"),
	  made_panel<snurra_drum_panel, snurra_drum_follower>, made_follower<snurra_drum_follower> },
	{ "chord", QT_TRANSLATE_NOOP("snurra_follower_rack", "Synth pad"), QT_TRANSLATE_NOOP("snurra_follower_rack", "pad"),
	  QT_TRANSLATE_NOOP("snurra_follower_rack", "A synth pad playing the chords of the deck heard most, in its tempo, held or in stabs"),
	  made_panel<snurra_chord_panel, snurra_chord_follower>, made_follower<snurra_chord_follower> },
	{ "guitar", QT_TRANSLATE_NOOP("snurra_follower_rack", "Guitar"), QT_TRANSLATE_NOOP("snurra_follower_rack", "guitar"),
	  QT_TRANSLATE_NOOP("snurra_follower_rack", "A guitar playing the chords of the deck heard most, in its tempo: disco's scratch, chops, stabs or arpeggios"),
	  made_panel<snurra_guitar_panel, snurra_guitar_follower>, made_follower<snurra_guitar_follower> },
	{ "organ", QT_TRANSLATE_NOOP("snurra_follower_rack", "Organ"), QT_TRANSLATE_NOOP("snurra_follower_rack", "organ"),
	  QT_TRANSLATE_NOOP("snurra_follower_rack", "An organ playing the chords of the deck heard most, in its tempo: held, or house's stabs"),
	  made_panel<snurra_organ_panel, snurra_organ_follower>, made_follower<snurra_organ_follower> },
};

int kind_of(const QString &word) {
	for (int i = 0; i < int(std::size(KINDS)); ++i)
		if (word == QLatin1String(KINDS[i].word)) return i;
	return -1;
}

QString word_of(int kind, int number) {
	const QString word = QString::fromLatin1(KINDS[kind].word);
	return number > 1 ? word + QString::number(number) : word;
}

QSettings settings() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")); }
const QString DEVICES = QStringLiteral("followers/devices");
QString fold_key(const QString &word) { return word + QStringLiteral("/folded"); }
}

snurra_follower_rack::snurra_follower_rack(std::function<snurra_engine *()> engine, std::function<QList<snurra_tile *>()> tiles, QWidget *parent)
        : QWidget(parent), m_engine_of(std::move(engine)), m_tiles(std::move(tiles)) {
	setObjectName(QStringLiteral("snurra-follower-rack"));
	m_outer = new QBoxLayout(QBoxLayout::LeftToRight, this);
	m_outer->setContentsMargins(0, 0, 0, 0);
	m_scroll = new QScrollArea(this);
	m_scroll->setObjectName(QStringLiteral("snurra-follower-devices"));
	m_scroll->setFrameShape(QFrame::NoFrame);
	m_scroll->setWidgetResizable(true);
	QWidget *body = new QWidget;
	m_line = new QBoxLayout(QBoxLayout::LeftToRight, body);
	m_line->setContentsMargins(0, 0, 0, 0);
	m_line->addStretch(1);
	m_scroll->setWidget(body);
	m_outer->addWidget(m_scroll, 1);
	m_add = new QToolButton(this);
	m_add->setObjectName(QStringLiteral("snurra-followers-add"));
	m_add->setText(QStringLiteral("+"));
	m_add->setAccessibleName(tr("Add a follower"));
	m_add->setToolTip(tr("One more follower: another kind, or another of one there is, with knobs and a line of its own"));
	m_add->setPopupMode(QToolButton::InstantPopup);
	QMenu *menu = new QMenu(m_add);
	menu->setToolTipsVisible(true);
	for (const kind_t &kind : KINDS) {
		QAction *action = menu->addAction(tr(kind.caption));
		action->setObjectName(QStringLiteral("snurra-add-%1").arg(QLatin1String(kind.word)));
		action->setToolTip(tr(kind.says));
		connect(action, &QAction::triggered, this, [this, word = QString::fromLatin1(kind.word)] { add(word); });
	}
	m_add->setMenu(menu);
	m_outer->addWidget(m_add, 0, Qt::AlignTop | Qt::AlignLeft);

	/* Over the devices rather than beside them: it comes and goes, and
	 * would move them. */
	m_waiting = new QLabel(this);
	m_waiting->setObjectName(QStringLiteral("snurra-followers-waiting"));
	m_waiting->setAutoFillBackground(true);
	m_waiting->setFrameShape(QFrame::StyledPanel);
	m_waiting->setMargin(3);
	m_waiting->setAttribute(Qt::WA_TransparentForMouseEvents);
	m_waiting->hide();

	/* Those kept, or one of each until the person has chosen. */
	const QSettings kept = settings();
	const QStringList words = kept.contains(DEVICES) ? kept.value(DEVICES).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts) : kinds();
	static const QRegularExpression shape(QStringLiteral("^([a-z]+)([0-9]{0,3})$"));
	for (const QString &word : words) {
		const QRegularExpressionMatch match = shape.match(word);
		const int kind = match.hasMatch() ? kind_of(match.captured(1)) : -1;
		const int number = match.captured(2).isEmpty() ? 1 : match.captured(2).toInt();
		if (kind < 0 || number < 1 || device(word_of(kind, number)) || int(m_devices.size()) >= MOST) {
			qCWarning(follower_rack_log, "device \"%s\" in the settings is left out: no such kind, there already, or past %d", qPrintable(word), MOST);
			continue;
		}
		make(kind, number);
	}
	arrange();
}

snurra_follower_rack::~snurra_follower_rack() {
	for (const std::unique_ptr<device_t> &one : m_devices) let_go(*one);
}

QStringList snurra_follower_rack::kinds() {
	QStringList all;
	for (const kind_t &kind : KINDS) all << QString::fromLatin1(kind.word);
	return all;
}

QStringList snurra_follower_rack::devices() const {
	QStringList all;
	for (const std::unique_ptr<device_t> &one : m_devices) all << one->word;
	return all;
}

snurra_follower_rack::device_t *snurra_follower_rack::device(const QString &word) const {
	for (const std::unique_ptr<device_t> &one : m_devices)
		if (one->word == word) return one.get();
	return nullptr;
}

void snurra_follower_rack::keep() const { settings().setValue(DEVICES, devices().join(QLatin1Char(' '))); }

snurra_follower_rack::device_t *snurra_follower_rack::make(int kind, int number) {
	std::unique_ptr<device_t> made = std::make_unique<device_t>();
	const QString word = word_of(kind, number);
	made->word = word;
	made->kind = kind;
	made->number = number;
	made->held = std::make_unique<QObject>();
	made->frame = new QFrame(m_scroll->widget());
	made->frame->setObjectName(QStringLiteral("snurra-%1-device").arg(word));
	made->frame->setFrameShape(QFrame::StyledPanel);
	QVBoxLayout *inside = new QVBoxLayout(made->frame);
	inside->setContentsMargins(0, 0, 0, 0);
	made->panel = KINDS[kind].panel([this, word] { return follower(word); }, made->frame, number);
	inside->addWidget(made->panel);

	/* On the panel's own head: folded at its start, moved and taken out
	 * at its end. */
	auto button = [&](const QString &name, const QString &says) {
		QToolButton *one = new QToolButton(made->panel);
		one->setObjectName(QStringLiteral("snurra-%1-%2").arg(word, name));
		one->setAutoRaise(true);
		one->setAccessibleName(says);
		one->setToolTip(says);
		return one;
	};
	QHBoxLayout *head = made->panel->head();
	made->fold = button(QStringLiteral("fold"), tr("Fold its knobs away, or out"));
	made->fold->setCheckable(true);
	head->insertWidget(0, made->fold);
	made->before = button(QStringLiteral("before"), tr("One place earlier in the rack; nothing heard changes"));
	made->after = button(QStringLiteral("after"), tr("One place later in the rack; nothing heard changes"));
	QToolButton *out = button(QStringLiteral("remove"), tr("Take it out of the rack; its knobs are kept for when one is added again"));
	out->setText(QStringLiteral("x"));
	for (QToolButton *one : { made->before, made->after, out }) head->addWidget(one);
	snurra_follower_panel *panel = made->panel;
	QToolButton *fold = made->fold;
	auto folded = [panel, fold](bool on) {
		fold->setArrowType(on ? Qt::RightArrow : Qt::DownArrow);
		panel->set_folded(on);
	};
	made->fold->setChecked(settings().value(fold_key(word), false).toBool());
	folded(made->fold->isChecked());
	connect(made->fold, &QToolButton::toggled, this, [this, word, folded](bool on) {
		if (on) settings().setValue(fold_key(word), true);
		else settings().remove(fold_key(word));
		folded(on);
		arrange();
	});
	connect(made->before, &QToolButton::clicked, this, [this, word] { move(word, -1); });
	connect(made->after, &QToolButton::clicked, this, [this, word] { move(word, 1); });
	/* From the event loop: the button is the device's own. */
	connect(out, &QToolButton::clicked, this, [this, word] { remove(word); }, Qt::QueuedConnection);

	m_line->insertWidget(int(m_devices.size()), made->frame);
	made->frame->show();
	m_devices.push_back(std::move(made));
	return m_devices.back().get();
}

QString snurra_follower_rack::add(const QString &kind) {
	const int which = kind_of(kind);
	if (which < 0 || int(m_devices.size()) >= MOST) {
		qCWarning(follower_rack_log, "no %s added: %s", qPrintable(kind), which < 0 ? "there is no such kind" : "the rack is full");
		return QString();
	}
	int number = 1;
	while (device(word_of(which, number))) ++number;
	const QString word = make(which, number)->word;
	qCDebug(follower_rack_log, "%s added, %d devices", qPrintable(word), int(m_devices.size()));
	keep();
	arrange();
	/* In sight, once it is laid out. */
	QPointer<QFrame> frame = m_devices.back()->frame;
	QTimer::singleShot(0, this, [this, frame] {
		if (frame) m_scroll->ensureWidgetVisible(frame, 0, 0);
	});
	emit devices_changed();
	return word;
}

/* Its follower quietened, and out of the engine once its last notes have
 * died away. */
void snurra_follower_rack::let_go(device_t &device) {
	device.held.reset();
	if (!device.follower || !m_engine) return;
	device.follower->set_on(false);
	device.follower->follow(snurra_follower::lead_t());
	m_engine->remove_generator(device.follower, snurra_clock_us() + DYING_US);
	device.follower = nullptr;
}

bool snurra_follower_rack::remove(const QString &word) {
	for (size_t i = 0; i < m_devices.size(); ++i) {
		if (m_devices[i]->word != word) continue;
		let_go(*m_devices[i]);
		QFrame *frame = m_devices[i]->frame;
		m_devices.erase(m_devices.begin() + std::ptrdiff_t(i));
		m_line->removeWidget(frame);
		frame->hide();
		frame->setParent(nullptr);
		frame->deleteLater();
		qCDebug(follower_rack_log, "%s taken out, %d devices", qPrintable(word), int(m_devices.size()));
		keep();
		arrange();
		emit devices_changed();
		return true;
	}
	return false;
}

bool snurra_follower_rack::move(const QString &word, int by) {
	const int count = int(m_devices.size());
	int from = 0;
	while (from < count && m_devices[size_t(from)]->word != word) ++from;
	if (from == count) return false;
	const int to = std::clamp(from + by, 0, count - 1);
	if (to == from) return false;
	std::unique_ptr<device_t> one = std::move(m_devices[size_t(from)]);
	m_devices.erase(m_devices.begin() + from);
	m_line->removeWidget(one->frame);
	m_line->insertWidget(to, one->frame);
	m_devices.insert(m_devices.begin() + to, std::move(one));
	keep();
	arrange();
	emit devices_changed();
	return true;
}

snurra_follower_panel *snurra_follower_rack::panel(const QString &word) const {
	const device_t *one = device(word);
	return one ? one->panel : nullptr;
}

QString snurra_follower_rack::short_name(const QString &word) const {
	const device_t *one = device(word);
	if (!one) return QString();
	const QString said = tr(KINDS[one->kind].brief);
	return one->number > 1 ? QStringLiteral("%1 %2").arg(said).arg(one->number) : said;
}

snurra_follower *snurra_follower_rack::follower(const QString &word) {
	device_t *one = device(word);
	if (!one) return nullptr;
	if (one->follower) return one->follower;
	if (!m_engine) m_engine = m_engine_of ? m_engine_of() : nullptr;
	if (!m_engine) return nullptr;
	/* Each number draws its own lines: two basses from one seed, set
	 * alike, would be one bass twice as loud. */
	one->follower = static_cast<snurra_follower *>(m_engine->add_generator(KINDS[one->kind].follower(uint32_t(one->number))));
	if (!one->follower) {
		qCWarning(follower_rack_log, "%s cannot play: the engine holds %d generators already", qPrintable(word), m_engine->generators());
		return nullptr;
	}
	if (snurra_drum_follower *drums = dynamic_cast<snurra_drum_follower *>(one->follower)) snurra_drum_take_pad_sounds(drums, one->held.get());
	if (!m_timer) {
		m_timer = new QTimer(this);
		m_timer->setInterval(50);
		connect(m_timer, &QTimer::timeout, this, &snurra_follower_rack::tell);
		m_timer->start();
	}
	tell();
	return one->follower;
}

std::vector<std::shared_ptr<snurra_follower>> snurra_follower_rack::for_render() const {
	std::vector<std::shared_ptr<snurra_follower>> all;
	for (const std::unique_ptr<device_t> &one : m_devices) {
		if (!one->follower || !one->follower->on()) continue;
		std::shared_ptr<snurra_follower> made = KINDS[one->kind].follower(uint32_t(one->number));
		one->panel->set_up(made.get());
		/* The pads' sounds as they are now, and no word of later ones. */
		QObject now;
		if (snurra_drum_follower *drums = dynamic_cast<snurra_drum_follower *>(made.get())) snurra_drum_take_pad_sounds(drums, &now);
		all.push_back(std::move(made));
	}
	qCDebug(follower_rack_log, "%d of %d devices go into a render", int(all.size()), int(m_devices.size()));
	return all;
}

/* The deck heard most that has beats leads them, as it leads the phase
 * meters; told where it is twenty times a second, so a tempo moved is
 * followed within a beat's fraction. */
void snurra_follower_rack::tell() {
	if (!m_tiles) return;
	const snurra_follower::lead_t lead = snurra_follower_lead(m_tiles());
	for (const std::unique_ptr<device_t> &one : m_devices)
		if (one->follower) one->follower->follow(lead);
	say_waiting();
}

QString snurra_follower_rack::waiting() const {
	const bool any = std::any_of(m_devices.begin(), m_devices.end(), [](const std::unique_ptr<device_t> &one) { return one->follower && one->follower->on(); });
	if (!any || !m_tiles) return QString();
	bool playing = false, heard = false;
	for (snurra_tile *tile : m_tiles()) {
		if (!tile || !tile->playing()) continue;
		playing = true;
		if (tile->deck()->heard_gain() <= SNURRA_FOLLOW_LEAST) continue;
		heard = true;
		if (tile->beats().valid()) return QString();
	}
	return !playing ? tr("The followers wait: nothing is playing")
	       : !heard ? tr("The followers wait: what plays is not heard, its level or its side of the crossfader down")
	                : tr("The followers wait: no beats are known in what is heard");
}

/* Once it has been so for half a second: a jump and a tune's change are
 * silent for a moment, and said so each time. */
void snurra_follower_rack::say_waiting() {
	const QString why = waiting();
	m_waited = why.isEmpty() ? 0 : m_waited + 1;
	const bool shown = m_waited > 10;
	if (shown && (m_waiting->isHidden() || m_waiting->text() != why)) {
		qCDebug(follower_rack_log, "on and silent: %s", qPrintable(why));
		m_waiting->setText(why);
		m_waiting->setWordWrap(m_waiting->sizeHint().width() > width());
		place_waiting();
		m_waiting->show();
		m_waiting->raise();
	} else if (!shown) m_waiting->hide();
}

void snurra_follower_rack::place_waiting() {
	const int wide = std::min(width(), m_waiting->wordWrap() ? width() : m_waiting->sizeHint().width());
	const int high = m_waiting->wordWrap() ? m_waiting->heightForWidth(wide) : m_waiting->sizeHint().height();
	m_waiting->setGeometry(0, std::max(0, height() - high), wide, high);
}

QList<QPair<QString, QWidget *>> snurra_follower_rack::controls() const {
	QList<QPair<QString, QWidget *>> all;
	for (const std::unique_ptr<device_t> &one : m_devices) all += one->panel->controls();
	return all;
}

bool snurra_follower_rack::take(const QString &control, double at, int step, bool relative, bool off) {
	const device_t *one = device(control.section(QLatin1Char('_'), 0, 0));
	return one && one->panel->take(control, at, step, relative, off);
}

/* A row where it is wider than tall, else a stack. */
void snurra_follower_rack::arrange() {
	const bool row = width() >= height();
	const QBoxLayout::Direction way = row ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
	m_outer->setDirection(way);
	m_line->setDirection(way);
	const int bar = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	const QSize add = m_add->sizeHint();
	for (size_t i = 0; i < m_devices.size(); ++i) {
		const device_t &one = *m_devices[i];
		const int edge = 2 * one.frame->frameWidth();
		if (row) {
			one.frame->setMinimumHeight(0);
			one.frame->setMaximumHeight(QWIDGETSIZE_MAX);
			one.frame->setFixedWidth(one.panel->width_in(height() - bar - edge) + edge);
		} else {
			one.frame->setMinimumWidth(0);
			one.frame->setMaximumWidth(QWIDGETSIZE_MAX);
			one.frame->setFixedHeight(one.panel->height_at(width() - bar - edge) + edge);
		}
		one.before->setArrowType(row ? Qt::LeftArrow : Qt::UpArrow);
		one.after->setArrowType(row ? Qt::RightArrow : Qt::DownArrow);
		one.before->setEnabled(i > 0);
		one.after->setEnabled(i + 1 < m_devices.size());
	}
	m_add->setMinimumSize(std::max(add.width(), add.height()), add.height());
	m_add->setEnabled(int(m_devices.size()) < MOST);
}

void snurra_follower_rack::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	arrange();
	m_waiting->setWordWrap(false);
	m_waiting->setWordWrap(m_waiting->sizeHint().width() > width());
	place_waiting();
}

QSize snurra_follower_rack::minimumSizeHint() const {
	/* One device's least, folded or not: the rest is reached by
	 * scrolling. */
	const int bar = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	int wide = 0, high = 0;
	for (const std::unique_ptr<device_t> &one : m_devices) {
		wide = std::max(wide, one->panel->minimumSizeHint().width());
		high = std::max(high, one->panel->minimumSizeHint().height());
	}
	const QSize add = m_add->sizeHint();
	return { std::max(wide + bar, add.width()), std::max(high + bar, add.height()) };
}

QSize snurra_follower_rack::sizeHint() const {
	/* Two or three devices beside each other, their knobs in sight. */
	const int text = fontMetrics().height();
	return { 56 * text, 24 * text };
}
