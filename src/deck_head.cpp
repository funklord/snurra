#include "snurra/deck_head.h"
#include "snurra/names.h"
#include "snurra/fingerprint.h"
#include "snurra/controls.h"

#include "snurra/beats.h"
#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/deck_waves.h"
#include "snurra/source.h"
#include "snurra/tile.h"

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

#include <cmath>

Q_LOGGING_CATEGORY(deck_head_log, "snurra.deck_head", QtInfoMsg)

namespace {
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
	m_artist->setTextFormat(Qt::PlainText);
	m_artist->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	m_artist->setForegroundRole(QPalette::PlaceholderText);
	QGridLayout *named = new QGridLayout(title_part);
	named->setContentsMargins(0, 0, 0, 0);
	named->setHorizontalSpacing(8);
	named->setVerticalSpacing(0);
	named->addWidget(m_letter, 0, 0, 2, 1, Qt::AlignVCenter);
	named->addWidget(m_title, 0, 1);
	named->addWidget(m_artist, 1, 1);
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
	alone(key_part, m_key)->addWidget(m_tempo);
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
	m_sync = button(snurra_tile::sync_said(snurra_tile::chosen_sync(), true).toUpper(), tr("Sync: this deck's beat to the other's, and play it; a right-click chooses the tempo or the beat alone"));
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
	for (QLabel *label : { m_letter, m_bpm, m_key, m_tempo, m_left }) label->setMinimumWidth(1);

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
	/* Names shown another way (names.h): the deck's again, once its tile
	 * has its own. */
	connect(&snurra_names::changes(), &snurra_names::changed, this, [this] {
		QTimer::singleShot(0, this, [this] { set_tile(m_tile); });
	});
	refresh();
}

void snurra_deck_head::set_leader(snurra_tile *leader) {
	m_leader = leader;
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
	/* Against the leader, both playing, each with a grid. */
	{
		double apart = std::nan("");
		snurra_tile *leader = m_leader;
		if (tile && leader && leader != tile && tile->playing() && leader->playing()) {
			const qint64 now = snurra_clock_us();
			apart = tile->beat_phase(now) - leader->beat_phase(now);
			if (!std::isnan(apart)) apart -= std::floor(apart + 0.5);   /* the nearer way round */
		}
		m_apart = apart;
		static_cast<phase_meter *>(m_phase)->show_apart(apart);
	}
	if (!tile) {
		show_ending(false);
		show_key_match(-1);
		m_bpm->clear();
		m_key->clear();
		m_tempo->clear();
		m_left->clear();
		m_play->setIcon(m_play->style()->standardIcon(QStyle::SP_MediaPlay));
		relay_out_if_wider();
		return;
	}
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
		m_left->clear();
		show_ending(false);
	}
	m_play->setIcon(m_play->style()->standardIcon(tile->playing() ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
	relay_out_if_wider();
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
	QLabel *const numbers[4] = { m_bpm, m_key, m_tempo, m_left };
	for (int i = 0; i < 4; ++i) {
		const int wide = numbers[i]->sizeHint().width();
		if (wide == m_wide[i]) continue;
		m_wide[i] = wide;
		QWidget *part = numbers[i]->parentWidget();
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

bool snurra_deck_head::eventFilter(QObject *watched, QEvent *event) {
	if (watched == m_left && event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
		choose_elapsed(!elapsed_shown());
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
