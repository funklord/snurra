#include "snurra/deck_head.h"
#include "snurra/names.h"
#include "snurra/fingerprint.h"
#include "snurra/controls.h"

#include "snurra/beats.h"
#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/deck_waves.h"
#include "snurra/sections.h"
#include "snurra/source.h"
#include "snurra/tile.h"
#include "snurra/motion.h"

#include "qtkit/qtkit_fit.h"

#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLoggingCategory>
#include <QMouseEvent>
#include <QSettings>
#include <QPainter>
#include <QVBoxLayout>
#include <QStyle>
#include <QTimer>
#include <QToolButton>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(deck_head_log, "snurra.deck_head", QtInfoMsg)

namespace {
/* Emptied where it is not: QLabel::clear() draws again whatever it held,
 * and the head of an empty deck, cleared ten times a second, had the whole
 * window drawn and sent to the screen as often -- most of what the GUI
 * thread did on Android with the decks idle (the emulator, 2026-12-28). */
void empty(QLabel *label) {
	if (!label->text().isEmpty()) label->clear();
}

/*
 * A number shown whole or not at all: narrowed below its text a label
 * shows the part that fits, and on a phone's deck, 155 wide, the tempo
 * moved read ").0%" between the BPM and the time (the emulator,
 * 2026-12-13) -- and a BPM cut so would read 24.0 for 124.0.
 */
class whole_label : public QLabel {
public:
	using QLabel::QLabel;

protected:
	void paintEvent(QPaintEvent *event) override {
		if (fontMetrics().horizontalAdvance(text()) > contentsRect().width()) return;
		QLabel::paintEvent(event);
	}
};

/*
 * The key and the tempo moved, the key first: where there is no room for
 * both the key has all of it. Shared, each was short of its text and
 * neither was drawn: on a phone "10A Bm" went the moment the tempo moved
 * three per cent, which the fader under it says as well.
 */
class key_first : public QHBoxLayout {
public:
	void setGeometry(const QRect &room) override {
		QHBoxLayout::setGeometry(room);
		if (count() != 2) return;
		QLayoutItem *key = itemAt(0), *moved = itemAt(1);
		if (key->geometry().width() >= key->sizeHint().width() && moved->geometry().width() >= moved->sizeHint().width()) return;
		key->setGeometry(room);
		moved->setGeometry(QRect(room.right() + 1, room.top(), 0, room.height()));
	}
};

/*
 * A row that never holds its part wider, and for a finger asks no width
 * at all: it has what the part's other rows make room for, and what does
 * not fit there is not drawn (whole_label). Elsewhere it asks what its
 * words need, which a deck on a desktop has.
 */
class asks_no_width : public QWidget {
public:
	using QWidget::QWidget;
	bool modest = false;
	QSize sizeHint() const override {
		const QSize wish = QWidget::sizeHint();
		return { modest ? 0 : wish.width(), wish.height() };
	}
	QSize minimumSizeHint() const override { return { 0, QWidget::minimumSizeHint().height() }; }
	/* Its words their own widths, where they are given them. */
	void ask_words(bool shares) {
		for (QLabel *one : findChildren<QLabel *>()) one->setSizePolicy(shares ? QSizePolicy::Ignored : QSizePolicy::Preferred, QSizePolicy::Preferred);
	}
};

/*
 * A padlock, drawn, where key lock holds the key: no font here need have
 * one, and the head's row keeps its room whether it is shown or not.
 */
class lock_mark : public QWidget {
public:
	explicit lock_mark(QWidget *parent) : QWidget(parent) {
		setObjectName(QStringLiteral("snurra-deck-key-lock"));
		setAccessibleName(QObject::tr("Key lock shown"));
		const int side = std::max(7, fontMetrics().height() * 2 / 3);
		setFixedSize(side, side);
	}
	void show_locked(bool on) {
		if (on == m_on) return;
		m_on = on;
		setToolTip(on ? QObject::tr("Key lock: the tempo moves, the key stays") : QString());
		setAccessibleDescription(on ? QObject::tr("on") : QObject::tr("off"));
		update();
	}
	bool locked() const { return m_on; }

protected:
	void paintEvent(QPaintEvent *) override {
		if (!m_on) return;
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		const QColor ink = palette().color(QPalette::WindowText);
		const qreal w = width(), h = height();
		/* The shackle over the body's upper half, the body below. */
		QPen pen(ink, std::max(1.0, w / 7));
		painter.setPen(pen);
		painter.setBrush(Qt::NoBrush);
		painter.drawArc(QRectF(w * 0.25, h * 0.08, w * 0.5, h * 0.6), 0, 180 * 16);
		painter.drawLine(QPointF(w * 0.25, h * 0.38), QPointF(w * 0.25, h * 0.5));
		painter.drawLine(QPointF(w * 0.75, h * 0.38), QPointF(w * 0.75, h * 0.5));
		painter.setPen(Qt::NoPen);
		painter.setBrush(ink);
		painter.drawRoundedRect(QRectF(w * 0.12, h * 0.48, w * 0.76, h * 0.5), w * 0.08, w * 0.08);
	}

private:
	bool m_on = false;
};

/*
 * A phase meter, Traktor's: a line at the middle, and a bar from it as
 * far as the deck's beat is from the leader's -- a whole beat the width,
 * ahead to the right -- green within 2 % of a beat, where it is in step.
 */
class phase_meter : public QWidget {
public:
	explicit phase_meter(QWidget *parent) : QWidget(parent) {
		setObjectName(QStringLiteral("snurra-phase"));
		setAccessibleName(QObject::tr("Phase against the deck heard"));
		setFixedHeight(std::max(4, fontMetrics().height() / 4));
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	}
	void show_apart(double apart) {
		if (apart == m_apart || (std::isnan(apart) && std::isnan(m_apart))) return;
		m_apart = apart;
		setToolTip(std::isnan(apart) ? QString()
		                             : QObject::tr("%1 % of a beat %2 the deck heard")
		                                       .arg(std::lround(std::abs(apart) * 100))
		                                       .arg(apart >= 0 ? QObject::tr("ahead of") : QObject::tr("behind")));
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override {
		if (std::isnan(m_apart)) return;
		QPainter painter(this);
		const int middle = width() / 2;
		const int reach = int(std::lround(m_apart * width()));
		const bool in_step = std::abs(m_apart) < 0.02;
		painter.fillRect(QRect(std::min(middle, middle + reach), 0, std::max(1, std::abs(reach)), height()),
		                 in_step ? QColor(60, 190, 90) : QColor(230, 150, 40));
		painter.fillRect(QRect(middle, 0, 1, height()), palette().color(QPalette::WindowText));
	}

private:
	double m_apart = std::nan("");
};
}

snurra_deck_head::snurra_deck_head(int deck, QWidget *parent) : QObject(parent), m_deck(deck), m_apart(std::nan("")) {
	setObjectName(QStringLiteral("snurra-deck-head"));
	auto part = [this, parent](const char *name) {
		QWidget *one = new QWidget(parent);
		one->setObjectName(QStringLiteral("snurra-deck-") + QLatin1String(name));
		/* Its own height and no more: a deck given more spreads it into
		 * its tile, not into gaps between the head's rows. */
		one->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
		m_parts.insert(QLatin1String(name), one);
		return one;
	};
	QWidget *title_part = part("title");
	QWidget *bpm_part = part("bpm");
	QWidget *key_part = part("key");
	QWidget *time_part = part("time");
	QWidget *transport_part = part("transport");
	/* Where a layout gives the title room, it takes it; the numbers keep
	 * what they show. */
	title_part->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);

	m_letter = new QLabel(QString(QChar(QLatin1Char(char('A' + deck)))), title_part);
	QFont big = title_part->font();
	big.setBold(true);
	snurra_scale_font(big, 1.6);
	m_letter->setFont(big);
	const QColor colour = snurra_deck_waves::colour_of(deck);
	m_letter->setStyleSheet(QStringLiteral("color: %1;").arg(colour.name()));
	m_letter->setAccessibleName(tr("Deck %1").arg(m_letter->text()));

	/* Cut with an ellipsis, the whole in its tooltip: a plain label cut
	 * a long title at a letter's edge, "An Extremely Long Ti" at 1600 px
	 * (Xvfb, 2026-12-24), with nothing to say there was more. */
	m_title = new qtkit_elided_label(title_part);
	QFont bold = title_part->font();
	bold.setBold(true);
	m_title->setFont(bold);
	m_title->setTextFormat(Qt::PlainText);
	m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	m_artist = new qtkit_elided_label(title_part);
	m_artist->setObjectName(QStringLiteral("snurra-deck-artist"));
	m_artist->setTextFormat(Qt::PlainText);
	m_artist->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	mute(m_artist);
	m_artist->installEventFilter(this);
	/* Which deck the sync goes to, on every head (Traktor's and
	 * rekordbox's MASTER): "LEAD" on that deck, framed while it is
	 * locked there, and on the others the letter they follow. A click
	 * locks the lead on this deck, and on the locked one lets it go. */
	m_lead = new whole_label(title_part);
	m_lead->setObjectName(QStringLiteral("snurra-deck-lead"));
	m_lead->setAccessibleName(tr("Sync lead"));
	m_lead->setAlignment(Qt::AlignCenter);
	m_lead->setCursor(Qt::PointingHandCursor);
	m_lead->installEventFilter(this);
	{
		QFont small = title_part->font();
		small.setBold(true);
		snurra_scale_font(small, 0.85);
		m_lead->setFont(small);
	}
	QGridLayout *named = new QGridLayout(title_part);
	named->setContentsMargins(0, 0, 0, 0);
	named->setHorizontalSpacing(8);
	named->setVerticalSpacing(0);
	named->addWidget(m_letter, 0, 0, 2, 1, Qt::AlignVCenter);
	named->addWidget(m_title, 0, 1);
	named->addWidget(m_artist, 1, 1);
	named->addWidget(m_lead, 0, 2, 2, 1, Qt::AlignVCenter);
	named->setColumnStretch(1, 1);

	m_bpm = new whole_label(bpm_part);
	m_bpm->setFont(big);
	m_bpm->setAccessibleName(tr("Tempo, beats a minute"));
	m_bpm->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	m_key = new whole_label(key_part);
	m_key->setAccessibleName(tr("Key as heard"));
	m_key->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	m_tempo = new whole_label(key_part);
	m_tempo->setAccessibleName(tr("Tempo moved"));
	m_tempo->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	m_left = new whole_label(time_part);
	QFont time = big;
	time.setBold(false);
	m_left->setFont(time);
	m_left->setAccessibleName(tr("Time left"));
	/* A click shows the time played instead, and again the time left,
	 * as rekordbox's, Serato's and Traktor's do: one choice for every
	 * deck, kept. */
	m_left->setCursor(Qt::PointingHandCursor);
	m_left->installEventFilter(this);
	m_left->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	auto alone = [](QWidget *in, QWidget *one) {
		QHBoxLayout *row = new QHBoxLayout(in);
		row->setContentsMargins(0, 0, 0, 0);
		row->addWidget(one);
		return row;
	};
	{
		/* The tempo, and under it the phase meter. */
		QVBoxLayout *column = new QVBoxLayout(bpm_part);
		column->setContentsMargins(0, 0, 0, 0);
		column->setSpacing(1);
		column->addWidget(m_bpm);
		m_phase = new phase_meter(bpm_part);
		column->addWidget(m_phase);
	}
	/* Under the key, where the beat is in its phrase -- bar.beat, as
	 * rekordbox's, Traktor's and Engine's beat counters say it -- and how
	 * many beats to the next hot cue, or to the loop's end while it
	 * loops. A click counts phrases of four bars or of eight. */
	m_count = new whole_label(key_part);
	m_count->setObjectName(QStringLiteral("snurra-deck-count"));
	m_count->setAccessibleName(tr("Bar and beat in the phrase"));
	m_count->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	m_count->setCursor(Qt::PointingHandCursor);
	m_count->installEventFilter(this);
	m_ahead = new whole_label(key_part);
	m_ahead->setObjectName(QStringLiteral("snurra-deck-ahead"));
	m_ahead->setAccessibleName(tr("Beats to the next cue"));
	m_ahead->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	mute(m_ahead);
	m_ahead->installEventFilter(this);
	{
		QFont small = key_part->font();
		snurra_scale_font(small, 0.85);
		m_count->setFont(small);
		m_ahead->setFont(small);
		/* And how far the tempo fader can go, "+-8%", and a padlock
		 * while key lock holds the key, as Traktor's and rekordbox's heads
		 * say both: whether the fader can reach the other deck's tempo,
		 * and whether moving it moves the key. */
		m_range = new whole_label(key_part);
		m_range->setObjectName(QStringLiteral("snurra-deck-range"));
		m_range->setAccessibleName(tr("Tempo range"));
		m_range->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		mute(m_range);
		m_range->installEventFilter(this);
		m_range->setFont(small);
		m_lock = new lock_mark(key_part);
		/* The key and the tempo moved on the row, as they were; the rest
		 * small under them, in what width they leave: on a phone's deck,
		 * 155 wide, the row with all of them cut the tempo moved to 9 px
		 * (every_control_on_a_phone_is_whole_and_within_reach). */
		QVBoxLayout *rows = new QVBoxLayout(key_part);
		rows->setContentsMargins(0, 0, 0, 0);
		rows->setSpacing(0);
		QHBoxLayout *top = new key_first;
		/* Its own gap: in a column of none it had none, "6B Bb0.0%". */
		top->setSpacing(6);
		top->addWidget(m_key);
		top->addWidget(m_tempo);
		rows->addLayout(top);
		asks_no_width *under = new asks_no_width(key_part);
		m_under = under;
		under->setObjectName(QStringLiteral("snurra-deck-under-key"));
		QHBoxLayout *small_row = new QHBoxLayout(under);
		small_row->setContentsMargins(0, 0, 0, 0);
		small_row->setSpacing(4);
		for (QWidget *one : std::initializer_list<QWidget *>{ m_lock, m_count, m_ahead, m_range }) one->setParent(under);
		small_row->addWidget(m_lock);
		small_row->addWidget(m_count);
		small_row->addWidget(m_ahead);
		small_row->addWidget(m_range);
		rows->addWidget(under);
	}
	alone(time_part, m_left);

	auto button = [transport_part](const QString &text, const QString &name) {
		QToolButton *one = new QToolButton(transport_part);
		one->setText(text);
		one->setAccessibleName(name);
		one->setToolTip(name);
		one->setEnabled(false);
		return one;
	};
	m_play = button(QString(), tr("Play or pause"));
	m_play->setIcon(transport_part->style()->standardIcon(QStyle::SP_MediaPlay));
	m_cue = button(tr("CUE"), tr("Cue: set it paused, back to it playing"));
	const QFontMetrics big_letters(big);
	m_play->setIconSize(QSize(big_letters.height() * 5 / 4, big_letters.height() * 5 / 4));   /* the one most pressed (2026-12-19) */
	m_sync = button(snurra_tile::sync_said(snurra_tile::chosen_sync(), true).toUpper(), tr("Sync: this deck's beat to the other's, and play it; a right-click, or a finger held, chooses the tempo or the beat alone, and whether it holds"));
	m_sync->setContextMenuPolicy(Qt::CustomContextMenu);
	snurra_menu_on_hold(m_sync);
	connect(m_sync, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
		if (m_tile) m_tile->sync_menu(m_sync, m_sync->mapToGlobal(at));
		refresh();
	});
	connect(m_play, &QToolButton::clicked, this, [this] {
		if (m_tile) m_tile->set_playing(!m_tile->playing());
		refresh();
	});
	connect(m_cue, &QToolButton::clicked, this, [this] {
		if (m_tile) m_tile->cue();
		refresh();
	});
	connect(m_sync, &QToolButton::clicked, this, [this] {
		if (m_tile) m_tile->request_sync();
	});
	QHBoxLayout *press = alone(transport_part, m_cue);
	press->addWidget(m_play);
	press->addWidget(m_sync);

	/* Its text is what a label prefers, never what it needs: on a phone's
	 * width (412 upright) two heads share the row, and a loaded deck's
	 * longer text made it wider than an empty one beside it. */
	for (QLabel *label : { m_letter, m_bpm, m_key, m_tempo, m_left, m_lead }) label->setMinimumWidth(1);
	reserve_words(true);

	QTimer *tick = new QTimer(this);
	tick->setInterval(100);
	connect(tick, &QTimer::timeout, this, [this] {
		for (QWidget *one : std::as_const(m_parts))
			if (one->isVisible()) {
				refresh();
				return;
			}
	});
	tick->start();
	/* Its deck's time and tempo move only while something does
	 * (motion.h). */
	snurra_motion::shared().follow(tick);
	/* Names shown another way (names.h): the deck's again, once its tile
	 * has its own. */
	connect(&snurra_names::changes(), &snurra_names::changed, this, [this] {
		QTimer::singleShot(0, this, [this] { set_tile(m_tile); });
	});
	set_sync_lead(-1, false);
	refresh();
}

/* For a finger, the words under the key a share each of what room the
 * key and the tempo leave, not their own widths: what does not fit its
 * share is not drawn. On a phone's deck, 155 wide, they had cut the
 * tempo moved to 9 px. */
/* The small words under the key their widest's room each, held: a
 * row's width that followed its words was laid out before they came and
 * not again, and the count had 12 px of its 15 (2026-12-24). For a
 * finger, none held. */
void snurra_deck_head::reserve_words(bool held) {
	const QFontMetrics small(m_count->font());
	m_count->setMinimumWidth(held ? small.horizontalAdvance(QStringLiteral("8.8")) : 1);
	m_ahead->setMinimumWidth(held ? small.horizontalAdvance(tr("loop %1").arg(88)) : 1);
	m_range->setMinimumWidth(held ? small.horizontalAdvance(QStringLiteral("\u00b116%")) : 1);
}

void snurra_deck_head::set_touch(bool touch) {
	asks_no_width *under = static_cast<asks_no_width *>(m_under);
	if (under->modest == touch) return;
	under->modest = touch;
	under->ask_words(touch);
	reserve_words(!touch);
	under->updateGeometry();
	qCDebug(deck_head_log, "deck %c laid out %s", char('A' + m_deck), touch ? "for a finger: the words under its key in what room is left" : "for a mouse: the words under its key as wide as they ask");
}

void snurra_deck_head::set_leader(snurra_tile *leader) {
	m_leader = leader;
}

void snurra_deck_head::set_sync_lead(int deck, bool locked) {
	if (deck == m_lead_deck && locked == m_lead_locked) return;
	m_lead_deck = deck;
	m_lead_locked = locked;
	const QString letter = deck >= 0 ? QString(QChar(QLatin1Char(char('A' + deck)))) : QString();
	const bool mine = deck == m_deck;
	m_lead->setText(deck < 0 ? QString() : mine ? tr("LEAD") : tr("to %1").arg(letter));
	QString tip;
	if (deck < 0) tip = tr("No deck leads the sync: a click makes this one lead it");
	else if (mine) tip = locked ? tr("This deck leads the sync, locked: a click lets it go") : tr("This deck leads the sync, as the one heard most: a click locks it here");
	else tip = locked ? tr("Sync goes to deck %1, locked there: a click makes this one lead it").arg(letter) : tr("Sync goes to deck %1, the one heard most: a click locks the lead on this deck").arg(letter);
	m_lead->setToolTip(tip);
	m_lead->setAccessibleDescription(tip);
	QPalette colours = m_lead->parentWidget()->palette();
	if (mine) colours.setColor(QPalette::WindowText, snurra_deck_waves::colour_of(m_deck));
	else colours.setColor(QPalette::WindowText, colours.color(QPalette::PlaceholderText));
	m_lead->setPalette(colours);
	/* Locked, framed: the one setting that holds whatever is heard. */
	m_lead->setFrameShape(mine && locked ? QFrame::Box : QFrame::NoFrame);
	relay_out_if_wider();
}

void snurra_deck_head::set_tile(snurra_tile *tile) {
	m_tile = tile;
	m_title->setText(tile ? QString() : m_empty_text);
	m_artist->clear();
	if (tile) {
		const QString source = tile->state().sound_source();
		snurra_tags tags;
		/* The file's own tags, once: a local file, never a stream. */
		if (QFileInfo(source).isFile()) tags = snurra_read_tags(source);
		/* Its tag's title, else its name as the browser lists it. */
		const QString title = tags.title.isEmpty() ? tile->title() : snurra_shown_title(source, tags.title);
		m_title->setText(title);
		m_artist->setText(tags.artist);
	}
	for (QToolButton *one : { m_play, m_cue, m_sync }) one->setEnabled(tile != nullptr);
	refresh();
}

void snurra_deck_head::set_coming(const QString &said) { m_artist->setText(said); }

void snurra_deck_head::set_empty_text(const QString &said) {
	m_empty_text = said;
	if (!m_tile) m_title->setText(said);
}

void snurra_deck_head::refresh() {
	snurra_tile *tile = m_tile;
	if (const QString said = snurra_tile::sync_said(snurra_tile::chosen_sync(), true).toUpper(); said != m_sync->text()) m_sync->setText(said);
	if (const bool held = tile && tile->sync_held(); held != m_sync_lit) snurra_show_active(m_sync, m_sync_lit = held);
	/* Against the leader, both playing, each with a grid. */
	{
		double apart = std::nan("");
		snurra_tile *leader = m_leader;
		if (tile && leader && leader != tile && tile->playing() && leader->playing()) {
			const qint64 now = snurra_clock_us();
			apart = tile->beats_apart(leader, now);
		}
		m_apart = apart;
		static_cast<phase_meter *>(m_phase)->show_apart(apart);
	}
	if (!tile) {
		show_ending(false);
		show_key_match(-1);
		empty(m_bpm);
		empty(m_key);
		empty(m_tempo);
		empty(m_left);
		empty(m_count);
		empty(m_ahead);
		empty(m_range);
		static_cast<lock_mark *>(m_lock)->show_locked(false);
		show_play(false);
		relay_out_if_wider();
		return;
	}
	count_beats(tile);
	const snurra_beat_grid grid = tile->beats_here();
	m_bpm->setText(grid.valid() ? QString::number(grid.bpm() * tile->tempo(), 'f', 1) : QStringLiteral("--"));
	m_key->setText(snurra_key_name(tile->key_heard()));
	/* Against the deck heard: the key a deck being readied would mix
	 * into it with, as Traktor's and rekordbox's say it -- green where
	 * the Camelot wheel has them mix, red where not; nothing on the
	 * leader itself or where either key is unknown. */
	{
		snurra_tile *leader = m_leader;
		const int mine = tile->key_heard(), theirs = leader && leader != tile ? leader->key_heard() : -1;
		show_key_match(mine < 0 || theirs < 0 ? -1 : snurra_keys_mix(mine, theirs) ? 1 : 0);
	}
	const double moved = (double(tile->tempo()) - 1) * 100;
	m_tempo->setText(std::abs(moved) < 0.05 ? QStringLiteral("0.0%") : QStringLiteral("%1%2%").arg(moved > 0 ? QStringLiteral("+") : QString()).arg(moved, 0, 'f', 1));
	{
		const double range = tile->tempo_range() * 100;
		const QString said = QStringLiteral("\u00b1%1%").arg(range, 0, 'f', range < 10 && std::abs(range - std::round(range)) > 0.05 ? 1 : 0);
		if (said != m_range->text()) {
			m_range->setText(said);
			m_range->setToolTip(tr("The tempo fader reaches %1 % either way; its menu chooses another range").arg(range, 0, 'f', 0));
		}
		static_cast<lock_mark *>(m_lock)->show_locked(tile->key_lock());
	}
	const int rate = std::max(1, tile->deck()->rate());
	const int64_t length = tile->length_frames();
	if (length > 0) {
		/* Time left as it will be heard, at the deck's tempo. */
		const double seconds = std::max(0.0, double(length - tile->frame_now()) / rate / std::max(0.01f, tile->tempo()));
		const bool played = elapsed_shown();
		if (const QString named = played ? tr("Time played") : tr("Time left"); named != m_left->accessibleName()) m_left->setAccessibleName(named);
		/* Played as the track's own time, as its position says it. */
		const int whole = played ? int(std::floor(double(tile->frame_now()) / rate)) : int(std::ceil(seconds));
		m_left->setText(QStringLiteral("%1%2:%3").arg(played ? QString() : QStringLiteral("-")).arg(whole / 60).arg(whole % 60, 2, 10, QLatin1Char('0')));
		/* The end coming, as every DJ program warns of it: the time
		 * left red for its last ENDING_S seconds while it plays,
		 * blinking, so a glance from across the booth sees it. */
		show_ending(tile->playing() && seconds <= ENDING_S);
	} else {
		empty(m_left);
		show_ending(false);
	}
	show_play(tile->playing());
	relay_out_if_wider();
}

/* Asked of the style ten times a second, the icon was read from its
 * resource each time: a fifth of what the GUI thread did with the decks
 * idle (simpleperf, the emulator, 2026-12-28). */
void snurra_deck_head::show_play(bool playing) {
	if (m_play_shown == int(playing) && m_play_style == m_play->style()) return;
	m_play_shown = int(playing);
	m_play_style = m_play->style();
	m_play->setIcon(m_play->style()->standardIcon(playing ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
}

namespace {
/* The layouts from `in` down to the one holding `part`, each made to
 * reckon its items again; true where `part` is in `in`. */
bool invalidate_down_to(QLayout *in, QWidget *part) {
	if (!in) return false;
	bool found = in->indexOf(part) >= 0;
	for (int i = 0; !found && i < in->count(); ++i) found = invalidate_down_to(in->itemAt(i)->layout(), part);
	if (found) in->invalidate();
	return found;
}
}

/*
 * A number's text grown or shrunk: its part, and every row down to it,
 * laid out again now. The tunes main() is given are loaded before the
 * window is shown, and a part asked to lay itself out while hidden is
 * dropped by Qt and not told again: in Traktor's deck -- title, BPM, key
 * and time in a row of a column -- the row kept the widths of the empty
 * labels, the BPM 10 px of its 45 and the key 34 of 61, so neither was
 * drawn (Xvfb, 2026-12-24).
 */
void snurra_deck_head::relay_out_if_wider() {
	/* The small words under the key laid out again within their row. */
	QLabel *const numbers[WIDE] = { m_bpm, m_key, m_tempo, m_left, m_lead, m_count, m_ahead, m_range };
	for (int i = 0; i < WIDE; ++i) {
		const int wide = numbers[i]->sizeHint().width();
		if (wide == m_wide[i]) continue;
		m_wide[i] = wide;
		/* The deck's part it is in, a row or two down maybe. */
		QWidget *part = numbers[i]->parentWidget();
		while (part && std::find(m_parts.cbegin(), m_parts.cend(), part) == m_parts.cend()) {
			if (part->layout()) part->layout()->invalidate();
			part->updateGeometry();
			part = part->parentWidget();
		}
		QWidget *deck = part ? part->parentWidget() : nullptr;
		if (!deck || !deck->layout()) continue;
		/* The part's own wish first, then every row down to it. */
		if (part->layout()) part->layout()->invalidate();
		part->updateGeometry();
		if (!invalidate_down_to(deck->layout(), part)) continue;
		/* And laid out again now: told only, the row kept its widths. */
		deck->layout()->setGeometry(deck->rect());
		qCDebug(deck_head_log, "deck %c: a number %d px wide, its row laid out again", char('A' + m_deck), wide);
	}
}

namespace {
const QString TIME_KEY = QStringLiteral("decks/time");
const QString PHRASE_KEY = QStringLiteral("decks/phrase");
}

/*
 * The beat counter: where the track's parts are known (the lanes' band,
 * tile.h's parts), the bar in the part playing and the beat in its bar,
 * counted from the part's start, as rekordbox's phrases count; else by
 * the track's own grid, its first beat a bar's first, four beats a bar
 * -- the bar in a phrase of eight or four, both from 1; before the
 * first beat it counts back the same way, so the count runs on through
 * it. And what comes: the beats to the loop's end while it loops, else
 * the bars to the next part, "drop in 4", where the parts are known and
 * one comes, else the beats to the next hot cue after here, nothing with
 * none. A grid is the track's whole one, not the one laid along its
 * beats here (beats_here), which would number its bars from wherever it
 * was laid.
 */
void snurra_deck_head::count_beats(snurra_tile *tile) {
	snurra_beat_grid grid = tile->beats();
	if (!grid.valid()) grid = tile->beats_here();
	if (!grid.valid() || grid.period <= 0) {
		empty(m_count);
		empty(m_ahead);
		m_beat = 0;
		return;
	}
	const int64_t frame = tile->frame_now();
	const double beats = (double(frame) - grid.first) / grid.period;
	/* A hair under a beat counts as it: a frame's rounding is no beat. */
	const int64_t beat = int64_t(std::floor(beats + 1e-6));
	m_beat = beat;
	const int phrase = phrase_bars();
	auto floor_mod = [](int64_t a, int64_t b) { return ((a % b) + b) % b; };
	const int rate = std::max(1, tile->deck()->rate());
	/* The part playing and the next, by the beat each begins on. */
	const std::vector<snurra_section> &parts = tile->parts();
	auto beat_of = [&](qint64 us) { return int64_t(std::llround((double(us) * rate / 1e6 - grid.first) / grid.period)); };
	int part = -1;
	for (size_t p = 0; p < parts.size() && beat_of(parts[p].at_us) <= beat; ++p) part = int(p);
	const int next = part >= 0 && size_t(part) + 1 < parts.size() ? part + 1 : -1;
	QString count, tip;
	if (part >= 0) {
		const int64_t in = beat - beat_of(parts[size_t(part)].at_us);
		count = QStringLiteral("%1.%2").arg(in / 4 + 1).arg(in % 4 + 1);
		tip = tr("Bar %1 of the %2, beat %3").arg(in / 4 + 1).arg(parts[size_t(part)].name()).arg(in % 4 + 1);
	} else {
		const int64_t bar = beat >= 0 ? beat / 4 : -((-beat + 3) / 4);
		count = QStringLiteral("%1.%2").arg(floor_mod(bar, phrase) + 1).arg(floor_mod(beat, 4) + 1);
		tip = tr("Bar %1 of a phrase of %2, beat %3; a click counts phrases of %4 bars")
		              .arg(floor_mod(bar, phrase) + 1)
		              .arg(phrase)
		              .arg(floor_mod(beat, 4) + 1)
		              .arg(phrase == 8 ? 4 : 8);
	}
	if (count != m_count->text() || tip != m_count->toolTip()) {
		if ((part >= 0) != m_by_parts)
			qCDebug(deck_head_log, "deck %c: its beat counted %s", char('A' + m_deck),
			        part >= 0 ? qPrintable(QStringLiteral("in its parts, %1 known").arg(parts.size())) : "in phrases of the grid, its parts unknown or not begun");
		m_by_parts = part >= 0;
		m_count->setText(count);
		m_count->setToolTip(tip);
		m_count->setAccessibleDescription(tip);
	}
	/* What comes next, in the track's frames. */
	int64_t to = -1;
	bool loop = false;
	if (tile->looping() && tile->loop_to() > frame) {
		to = tile->loop_to();
		loop = true;
	} else if (next >= 0) {
		/* The bars to the next part, a bar begun counted whole: at its
		 * last bar's first beat, 1. */
		const int64_t beats = beat_of(parts[size_t(next)].at_us) - beat;
		m_ahead_beats = int(beats);
		const int bars = int((beats + 3) / 4);
		const QString name = parts[size_t(next)].name();
		const QString ahead = tr("%1 in %2").arg(name).arg(bars);
		if (ahead != m_ahead->text()) {
			m_ahead->setText(ahead);
			m_ahead->setToolTip(tr("%n bar(s) to the %1", nullptr, bars).arg(name));
			m_ahead->setAccessibleDescription(m_ahead->toolTip());
		}
		return;
	} else {
		for (int i = 0; i < snurra_tile::HOT_CUES; ++i) {
			const qint64 us = tile->hot_cue_us(i);
			if (us < 0) continue;
			const int64_t at = int64_t(std::llround(double(us) * rate / 1e6));
			/* The cue just struck, played from, is behind: a beat's tenth. */
			if (at > frame + int64_t(grid.period / 10) && (to < 0 || at < to)) to = at;
		}
	}
	m_ahead_beats = to < 0 ? -1 : int(std::ceil((double(to - frame)) / grid.period - 1e-6));
	const QString ahead = to < 0 ? QString() : loop ? tr("loop %1").arg(m_ahead_beats) : tr("cue %1").arg(m_ahead_beats);
	if (ahead != m_ahead->text()) {
		m_ahead->setText(ahead);
		m_ahead->setToolTip(to < 0 ? QString() : loop ? tr("%n beat(s) to the loop's end", nullptr, m_ahead_beats) : tr("%n beat(s) to the next hot cue", nullptr, m_ahead_beats));
		m_ahead->setAccessibleDescription(m_ahead->toolTip());
	}
}

/* Four bars or eight, every deck's, kept as `decks/phrase` where four
 * was chosen: eight, the default, as no key. */
int &snurra_deck_head::phrase_bars() {
	static int bars = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(PHRASE_KEY).toInt() == 4 ? 4 : 8;
	return bars;
}

void snurra_deck_head::choose_phrase_bars(int bars) {
	phrase_bars() = bars == 4 ? 4 : 8;
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (phrase_bars() == 4) kept.setValue(PHRASE_KEY, 4);
	else kept.remove(PHRASE_KEY);
	qCInfo(deck_head_log, "the decks count phrases of %d bars", phrase_bars());
}

/* Read once, then as chosen: "elapsed", else the time left, the default,
 * which is kept as no key at all (a config file records choices). */
bool &snurra_deck_head::elapsed_shown() {
	static bool shown = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(TIME_KEY).toString() == QLatin1String("elapsed");
	return shown;
}

void snurra_deck_head::choose_elapsed(bool shown) {
	elapsed_shown() = shown;
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (shown) kept.setValue(TIME_KEY, QStringLiteral("elapsed"));
	else kept.remove(TIME_KEY);
	qCInfo(deck_head_log, "the decks show the time %s", shown ? "played" : "left");
}

/*
 * A word said quieter -- the artist, the beats to the next cue, the
 * tempo's range -- in the placeholder's colour as far as it reads on the
 * ground it is on, else as much stronger as it takes to reach WCAG's 4.5
 * to 1 (project.md #accessibility): Fusion's placeholder is the text at
 * half strength, short of that on a light desktop. Again whenever its
 * palette is another (eventFilter), as the desktop's may be.
 */
void snurra_deck_head::mute(QLabel *label) {
	if (!label || !label->parentWidget()) return;
	const QPalette ground = label->parentWidget()->palette();
	const QColor quiet = snurra_mark_on(ground.color(QPalette::PlaceholderText), ground.color(QPalette::Window), 4.5);
	QPalette own = label->palette();
	if (own.color(QPalette::WindowText) == quiet) return;
	own.setColor(QPalette::WindowText, quiet);
	label->setPalette(own);
}

bool snurra_deck_head::eventFilter(QObject *watched, QEvent *event) {
	if (event->type() == QEvent::PaletteChange && (watched == m_artist || watched == m_ahead || watched == m_range)) mute(static_cast<QLabel *>(watched));
	if (watched == m_left && event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
		choose_elapsed(!elapsed_shown());
		refresh();
		return true;
	}
	if (watched == m_lead && event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
		emit lead_clicked(m_deck);
		return true;
	}
	if (watched == m_count && event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
		choose_phrase_bars(phrase_bars() == 8 ? 4 : 8);
		refresh();
		return true;
	}
	return QObject::eventFilter(watched, event);
}

/* A colour for the head's words that reads on this palette's ground:
 * a darker one on a light window, a lighter one on a dark. */
static QColor said_in(const QPalette &palette, const QColor &on_dark, const QColor &on_light) {
	return palette.color(QPalette::Window).lightness() > 128 ? on_light : on_dark;
}

void snurra_deck_head::show_ending(bool ending) {
	const bool lit = ending && (snurra_clock_us() / 500000) % 2 == 0;
	if (ending == m_ending && lit == m_ending_lit) return;
	if (ending != m_ending) qCDebug(deck_head_log, "deck %c %s", char('A' + m_deck), ending ? "near its end: the time left warns" : "no longer near its end");
	m_ending = ending;
	m_ending_lit = lit;
	QPalette colours = m_left->parentWidget()->palette();
	if (ending) colours.setColor(QPalette::WindowText, lit ? said_in(colours, QColor(0xf0, 0x50, 0x48), QColor(0xc8, 0x1e, 0x1e)) : colours.color(QPalette::PlaceholderText));
	m_left->setPalette(colours);
	m_left->setToolTip(ending ? tr("The track ends in under %n second(s)", nullptr, int(ENDING_S)) : QString());
}

void snurra_deck_head::show_key_match(int mixes) {
	if (mixes == m_key_match) return;
	m_key_match = mixes;
	QPalette colours = m_key->parentWidget()->palette();
	if (mixes >= 0)
		colours.setColor(QPalette::WindowText, mixes ? said_in(colours, QColor(60, 190, 90), QColor(20, 120, 50))
		                                             : said_in(colours, QColor(0xf0, 0x50, 0x48), QColor(0xc8, 0x1e, 0x1e)));
	m_key->setPalette(colours);
	m_key->setToolTip(mixes < 0 ? tr("Key as heard") : mixes ? tr("Key as heard: it mixes with the deck heard") : tr("Key as heard: it clashes with the deck heard"));
}

QString snurra_deck_head::bpm_text() const { return m_bpm->text(); }
QString snurra_deck_head::key_text() const { return m_key->text(); }
QString snurra_deck_head::left_text() const { return m_left->text(); }
QString snurra_deck_head::artist_text() const { return m_artist->text(); }
QString snurra_deck_head::count_text() const { return m_count->text(); }
QString snurra_deck_head::range_text() const { return m_range->text(); }
QString snurra_deck_head::lead_text() const { return m_lead->text(); }
bool snurra_deck_head::lock_shown() const { return static_cast<lock_mark *>(m_lock)->locked(); }
QString snurra_deck_head::ahead_text() const { return m_ahead->text(); }
