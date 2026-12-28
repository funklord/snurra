#include "snurra/follower_rack.h"
#include "snurra/follower_overview.h"
#include "snurra/in_window.h"

#include <QAbstractSlider>
#include <QActionGroup>
#include <QComboBox>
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

#include "snurra/controls.h"
#include "snurra/fill.h"
#include "snurra/bass_panel.h"
#include "snurra/chord_panel.h"
#include "snurra/clock.h"
#include "snurra/drum_panel.h"
#include "snurra/engine.h"
#include "snurra/guitar_panel.h"
#include "snurra/organ_panel.h"
#include "snurra/voice_panel.h"
#include "snurra/tile.h"
#include "snurra/motion.h"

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
	{ "voice", QT_TRANSLATE_NOOP("snurra_follower_rack", "Voice"), QT_TRANSLATE_NOOP("snurra_follower_rack", "voice"),
	  QT_TRANSLATE_NOOP("snurra_follower_rack", "A voice saying or singing what you write, in the tempo of the deck heard most and to its chords: robots, people, a choir"),
	  made_panel<snurra_voice_panel, snurra_voice_follower>, made_follower<snurra_voice_follower> },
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
const QString FILL_EVERY = QStringLiteral("followers/fill_every");
const QString BY_PARTS = QStringLiteral("followers/by_parts");
const QString FILL_AT_ONCE = QStringLiteral("followers/fill_at_once");
/* How wide a scroll bar is for a finger. */
constexpr int SCROLLED_BY = 26;
QString fold_key(const QString &word) { return word + QStringLiteral("/folded"); }
}

snurra_follower_rack::snurra_follower_rack(std::function<snurra_engine *()> engine, std::function<QList<snurra_tile *>()> tiles, QWidget *parent)
        : QWidget(parent), m_engine_of(std::move(engine)), m_tiles(std::move(tiles)) {
	setObjectName(QStringLiteral("snurra-follower-rack"));
	m_outer = new QBoxLayout(QBoxLayout::LeftToRight, this);
	m_outer->setContentsMargins(0, 0, 0, 0);
	m_scroll = new QScrollArea(this);
	m_scroll->setObjectName(QStringLiteral("snurra-follower-devices"));
	/* Tab goes to the followers' controls, each brought into sight, and
	 * not to the pane first; named for a screen reader. */
	m_scroll->setFocusPolicy(Qt::NoFocus);
	m_scroll->setAccessibleName(tr("Followers"));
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
	snurra_attach_menu(m_add, menu);
	m_tools = new QWidget(this);
	m_tools_line = new QBoxLayout(QBoxLayout::LeftToRight, m_tools);
	m_tools_line->setContentsMargins(0, 0, 0, 0);
	m_fill = new QToolButton(m_tools);
	m_fill->setObjectName(QStringLiteral("snurra-followers-fill"));
	m_fill->setText(tr("FILL"));
	m_fill->setAccessibleName(tr("Fill"));
	m_fill->setToolTip(tr("A fill by every follower that is on, together: from the next beat, or at once, worked up to the bar's end, and all of them in on the next bar's one. Another each time: a rising roll, hits together, a break, kick and snare in turn. Its menu: when it starts"));
	connect(m_fill, &QToolButton::pressed, this, [this] { fill(); });
	/* When a fill pressed starts, in its menu: the next beat, as chosen
	 * where nothing is kept, or at once (followers/fill_at_once). */
	m_fill_at_once = settings().value(FILL_AT_ONCE, false).toBool();
	m_fill->setContextMenuPolicy(Qt::CustomContextMenu);
	snurra_menu_on_hold(m_fill);
	connect(m_fill, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
		auto *menu = new QMenu(m_fill);
		menu->setAttribute(Qt::WA_DeleteOnClose);
		auto *group = new QActionGroup(menu);
		for (const bool now : { false, true }) {
			QAction *one = menu->addAction(now ? tr("Fill at once, from the next sixteenth") : tr("Fill from the next beat"));
			one->setObjectName(now ? QStringLiteral("snurra-fill-at-once") : QStringLiteral("snurra-fill-on-the-beat"));
			one->setCheckable(true);
			one->setChecked(m_fill_at_once == now);
			group->addAction(one);
			connect(one, &QAction::triggered, this, [this, now] { set_fill_at_once(now); });
		}
		snurra_popup_menu(menu, m_fill, m_fill->mapToGlobal(at));
	});
	m_every = new snurra_choice(m_tools);
	m_every->setObjectName(QStringLiteral("snurra-followers-fill-every"));
	m_every->setAccessibleName(tr("Fills by themselves"));
	m_every->setToolTip(tr("A fill by itself at the end of every so many bars, or only when FILL is pressed"));
	m_every->addItem(tr("by hand"), 0);
	for (int bars : { 4, 8, 16 }) m_every->addItem(tr("each %1 bars").arg(bars), bars);
	m_every->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	m_every->setMinimumWidth(1);
	m_fill_every = settings().value(FILL_EVERY, 0).toInt();
	m_every->setCurrentIndex(std::max(0, m_every->findData(m_fill_every)));
	m_fill_every = m_every->currentData().toInt();
	connect(m_every, &QComboBox::currentIndexChanged, this, [this](int at) { set_fill_every(m_every->itemData(at).toInt()); });
	m_tools_line->addWidget(m_fill);
	m_tools_line->addWidget(m_every);
	m_parts = new QToolButton(m_tools);
	m_parts->setObjectName(QStringLiteral("snurra-followers-parts"));
	m_parts->setText(tr("PARTS"));
	m_parts->setAccessibleName(tr("Play by the track's parts"));
	m_parts->setToolTip(tr("Play by what part of the track it is: in full in a chorus or a drop, held back in a verse, thin in a breakdown or an intro, with a fill into each new part. Let up, the same all through"));
	m_parts->setCheckable(true);
	m_by_parts = settings().value(BY_PARTS, true).toBool();
	m_parts->setChecked(m_by_parts);
	connect(m_parts, &QToolButton::toggled, this, [this](bool by) { set_by_parts(by); });
	m_tools_line->addWidget(m_parts);
	m_tools_line->addWidget(m_add, 0, Qt::AlignTop | Qt::AlignLeft);
	m_tools_line->addStretch(1);
	m_outer->insertWidget(0, m_tools);
	m_overview = new snurra_follower_overview(this, this);
	m_outer->insertWidget(1, m_overview);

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
	made->out = out;
	size_head(*made);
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

	/* The overview's names lit while on, a line under each its level:
	 * drawn again when either moves, not only while a deck plays -- a
	 * device turned on by its own switch with nothing playing was shown
	 * off (seen 2026-12-24). */
	connect(panel->on_button(), &QToolButton::toggled, this, [this] { m_overview->update(); });
	if (QAbstractSlider *level = panel->slider("level")) connect(level, &QAbstractSlider::valueChanged, this, [this] { m_overview->update(); });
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
	one->follower->set_fill_every(m_fill_every);
	one->follower->set_by_parts(m_by_parts);
	if (!m_timer) {
		m_timer = new QTimer(this);
		m_timer->setInterval(50);
		connect(m_timer, &QTimer::timeout, this, &snurra_follower_rack::tell);
		m_timer->start();
		/* What it tells them is the decks' beat and parts: nothing moves
		 * while nothing plays (motion.h). */
		snurra_motion::shared().follow(m_timer);
	}
	tell();
	return one->follower;
}

snurra_follower *snurra_follower_rack::made(const QString &word) const {
	const device_t *one = device(word);
	return one ? one->follower : nullptr;
}

void snurra_follower_rack::show_device(const QString &word) {
	if (const device_t *one = device(word)) m_scroll->ensureWidgetVisible(one->frame, 0, 0);
}

std::vector<std::shared_ptr<snurra_follower>> snurra_follower_rack::for_render() const {
	std::vector<std::shared_ptr<snurra_follower>> all;
	for (const std::unique_ptr<device_t> &one : m_devices) {
		if (!one->follower || !one->follower->on()) continue;
		std::shared_ptr<snurra_follower> made = KINDS[one->kind].follower(uint32_t(one->number));
		one->panel->set_up(made.get());
		made->set_fill_every(m_fill_every);
		made->set_by_parts(m_by_parts);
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
	snurra_tile *chosen = nullptr;
	snurra_follower::lead_t lead = snurra_follower_lead(m_tiles(), m_led.data(), &chosen);
	if (chosen != m_led.data() && chosen && m_led)
		qCDebug(follower_rack_log, "the followers follow another deck now, heard %.3f against %.3f", double(chosen->deck()->heard_gain()), double(m_led->deck()->heard_gain()));
	m_led = chosen;
	snurra_live_input::lead_t live;
	m_live = !lead.playing && other_lead && other_lead(live);
	if (m_live) {
		lead = snurra_follower::lead_t();
		lead.source = live.source;
		lead.grid = live.grid;
		lead.at_us = live.at_us;
		lead.frame = live.frame;
		lead.rate = live.grid.rate;
		lead.tempo = live.tempo;
		lead.playing = true;
	}
	for (const std::unique_ptr<device_t> &one : m_devices)
		if (one->follower) one->follower->follow(lead);
	/* Lit from the press until it has been played. */
	snurra_show_active(m_fill, std::any_of(m_devices.begin(), m_devices.end(), [](const std::unique_ptr<device_t> &one) { return one->follower && one->follower->filling(); }));
	say_waiting();
}

QString snurra_follower_rack::waiting() const {
	const bool any = std::any_of(m_devices.begin(), m_devices.end(), [](const std::unique_ptr<device_t> &one) { return one->follower && one->follower->on(); });
	if (!any || !m_tiles || m_live) return QString();
	bool playing = false, heard = false;
	for (snurra_tile *tile : m_tiles()) {
		if (!tile || !tile->playing()) continue;
		playing = true;
		if (tile->deck()->heard_gain() <= SNURRA_FOLLOW_LEAST) continue;
		heard = true;
		if (tile->beats().valid() || snurra_follower_lead({ tile }).has_beats()) return QString();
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

bool snurra_follower_rack::fill() {
	/* What is heard now was made the output's latency ago, and a follower
	 * takes some 30 ms more to be told: the beat that can still be played
	 * otherwise is that far on. */
	const int64_t ahead = (m_engine ? m_engine->latency_us() : 0) + 60000;
	double beat = 0;
	const bool any = std::any_of(m_devices.begin(), m_devices.end(), [&](const std::unique_ptr<device_t> &one) {
		return one->follower && one->follower->fill_beat(ahead, beat);
	});
	if (!any) {
		qCDebug(follower_rack_log, "no fill: no follower is on with a beat to follow");
		return false;
	}
	snurra_fill fill;
	fill.kind = m_fills++ % SNURRA_FILLS;
	const int64_t bar = snurra_fill_at(beat, fill, m_fill_at_once);
	int told = 0;
	for (const std::unique_ptr<device_t> &one : m_devices)
		if (one->follower && one->follower->on()) {
			one->follower->fill(bar, fill);
			++told;
		}
	qCDebug(follower_rack_log, "fill %d in bar %lld from its sixteenth %d, asked at beat %.2f, told to %d followers", fill.kind, qlonglong(bar), fill.from, beat, told);
	return true;
}

void snurra_follower_rack::set_fill_every(int bars) {
	const int at = m_every->findData(bars);
	if (at < 0) return;
	m_fill_every = bars;
	if (m_every->currentIndex() != at) m_every->setCurrentIndex(at);
	if (bars) settings().setValue(FILL_EVERY, bars);
	else settings().remove(FILL_EVERY);
	for (const std::unique_ptr<device_t> &one : m_devices)
		if (one->follower) one->follower->set_fill_every(bars);
}

void snurra_follower_rack::set_fill_at_once(bool now) {
	m_fill_at_once = now;
	if (now) settings().setValue(FILL_AT_ONCE, true);
	else settings().remove(FILL_AT_ONCE);
	qCDebug(follower_rack_log, "a fill pressed starts %s", now ? "at the next sixteenth" : "on the next beat");
}

void snurra_follower_rack::set_by_parts(bool by) {
	m_by_parts = by;
	if (m_parts->isChecked() != by) m_parts->setChecked(by);
	if (by) settings().remove(BY_PARTS);
	else settings().setValue(BY_PARTS, false);
	for (const std::unique_ptr<device_t> &one : m_devices)
		if (one->follower) one->follower->set_by_parts(by);
}

QList<QPair<QString, QWidget *>> snurra_follower_rack::controls() const {
	QList<QPair<QString, QWidget *>> all{ { QStringLiteral("fill"), m_fill }, { QStringLiteral("parts"), m_parts } };
	for (const std::unique_ptr<device_t> &one : m_devices) all += one->panel->controls();
	return all;
}

bool snurra_follower_rack::take(const QString &control, double at, int step, bool relative, bool off) {
	if (control == QLatin1String("fill")) {
		if (!off) fill();
		return true;
	}
	const device_t *one = device(control.section(QLatin1Char('_'), 0, 0));
	return one && one->panel->take(control, at, step, relative, off);
}

/* A row where it is wider than tall, else a stack. */
/* A row of devices this high has room for their views over the knobs. */
static constexpr int VIEW_FROM = 300;

void snurra_follower_rack::arrange() {
	const bool row = width() >= height();
	const QBoxLayout::Direction way = row ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
	/* Over the devices, a line of its own, but where there is no height
	 * for one -- a phone on its side -- beside them: beside, it took a
	 * quarter of an upright phone's width. */
	const bool beside = width() > 3 * height();
	m_outer->setDirection(beside ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
	m_line->setDirection(way);
	m_tools_line->setDirection(beside ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
	const int bar = m_touch ? SCROLLED_BY : style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	const int under_tools = height() - (beside ? 0 : m_tools->sizeHint().height() + m_outer->spacing());
	/* The overview over them where a device's least still fits under it,
	 * and in a row where the devices' own views do too, if they would have
	 * been there without it: they have what each heard, and the beat
	 * pressed as a bar's first. On a phone on its side, or a rack pulled
	 * low, the knobs come first. */
	int least = 0, edge = 0;
	for (const std::unique_ptr<device_t> &one : m_devices) {
		least = std::max(least, one->panel->minimumSizeHint().height() + 2 * one->frame->frameWidth());
		edge = std::max(edge, 2 * one->frame->frameWidth());
	}
	const int over = m_overview->sizeHint().height() + m_outer->spacing();
	const bool views = row && under_tools - bar - edge >= VIEW_FROM;
	const bool overview = !beside && !m_devices.empty() && under_tools - over - bar >= least && (!views || under_tools - over - bar - edge >= VIEW_FROM);
	if (overview == m_overview->isHidden())
		qCDebug(follower_rack_log, "the overview %s: %d pixels under the tools, %d for it and %d for a device's least", overview ? "shown" : "hidden", under_tools, over, least);
	m_overview->setVisible(overview);
	const int tall = under_tools - (overview ? over : 0);
	const QSize add = m_add->sizeHint();
	for (size_t i = 0; i < m_devices.size(); ++i) {
		const device_t &one = *m_devices[i];
		const int edge = 2 * one.frame->frameWidth();
		one.panel->set_view_shown(!row || tall - bar - edge >= VIEW_FROM);
		if (row) {
			one.frame->setMinimumHeight(0);
			one.frame->setMaximumHeight(QWIDGETSIZE_MAX);
			one.frame->setFixedWidth(one.panel->width_in(tall - bar - edge) + edge);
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
	const int finger = m_touch ? snurra_tile::TOUCH : 0;
	m_add->setMinimumSize(std::max({ add.width(), add.height(), finger }), std::max(add.height(), finger));
	m_add->setEnabled(int(m_devices.size()) < MOST);
}

void snurra_follower_rack::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	arrange();
	m_waiting->setWordWrap(false);
	m_waiting->setWordWrap(m_waiting->sizeHint().width() > width());
	place_waiting();
}

void snurra_follower_rack::set_touch(bool touch) {
	if (touch == m_touch) return;
	m_touch = touch;
	/* A bar a finger can pull: a swipe over the knobs turns them. */
	m_scroll->setStyleSheet(touch ? QStringLiteral("QScrollBar:horizontal { height: %1px; } QScrollBar:vertical { width: %1px; }").arg(SCROLLED_BY) : QString());
	for (const std::unique_ptr<device_t> &one : m_devices) size_head(*one);
	m_parts->setMinimumHeight(touch ? snurra_tile::TOUCH : 0);
	m_fill->setMinimumSize(touch ? QSize(2 * snurra_tile::TOUCH, snurra_tile::TOUCH) : QSize(0, 0));
	m_every->setMinimumHeight(touch ? snurra_tile::TOUCH : 0);
	snurra_take_fingers(m_fill, touch);
	arrange();
	updateGeometry();
}

/* A device's small buttons, for a finger or a mouse. */
void snurra_follower_rack::size_head(device_t &one) {
	const QSize least = m_touch ? QSize(snurra_tile::TOUCH * 3 / 4, snurra_tile::TOUCH) : QSize(0, 0);
	for (QToolButton *button : { one.fold, one.before, one.after, one.out }) button->setMinimumSize(least);
}

QSize snurra_follower_rack::minimumSizeHint() const {
	/* One device's least, folded or not: the rest is reached by
	 * scrolling. */
	const int bar = m_touch ? SCROLLED_BY : style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	int wide = 0, high = 0;
	for (const std::unique_ptr<device_t> &one : m_devices) {
		wide = std::max(wide, one->panel->minimumSizeHint().width());
		high = std::max(high, one->panel->minimumSizeHint().height());
	}
	const QSize tools = m_tools->minimumSizeHint();
	/* The line of tools over a device's least; scrolled to where there
	 * is less. */
	return { std::max(wide + bar, tools.width()), std::max(high + bar, tools.height()) };
}

QSize snurra_follower_rack::sizeHint() const {
	/* Two or three devices beside each other, their knobs in sight. */
	const int text = fontMetrics().height();
	/* With the overview over them, and their own views. */
	return { 56 * text, 24 * text + m_overview->sizeHint().height() + m_outer->spacing() };
}
