#include "snurra/lyric_strip.h"

#include <QDialog>
#include <QLoggingCategory>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

#include "snurra/clock.h"
#include "snurra/controls.h"
#include "snurra/deck.h"
#include "snurra/in_window.h"
#ifdef CONFIG_SNURRA_LRCLIB
#include "snurra/lrclib.h"
#endif
#include "snurra/source.h"
#include "snurra/tile.h"
#include "snurra/motion.h"

Q_LOGGING_CATEGORY(lyric_strip_log, "snurra.lyrics.strip", QtInfoMsg)

snurra_lyric_strip::snurra_lyric_strip(std::function<QList<snurra_tile *>()> tiles, QWidget *parent)
        : QWidget(parent), m_tiles(std::move(tiles)), m_timer(new QTimer(this)) {
	setObjectName(QStringLiteral("snurra-lyric-strip"));
	setAccessibleName(tr("The words sung"));
#ifdef CONFIG_SNURRA_LRCLIB
	setToolTip(tr("The lyrics of the deck heard most, as they are sung: from a file beside the track (song.lrc), from LRCLIB or its own tags, or made by Whisper from its vocals. With \"~\", words that came without times, about where they are sung. A click shows them all"));
#else
	setToolTip(tr("The lyrics of the deck heard most, as they are sung: from a file beside the track (song.lrc), from its own tags, or made by Whisper from its vocals. With \"~\", words that came without times, about where they are sung. A click shows them all"));
#endif
	QFont large = font();
	snurra_scale_font(large, 1.25);
	large.setBold(true);
	setFont(large);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	m_timer->setInterval(50);
	connect(m_timer, &QTimer::timeout, this, &snurra_lyric_strip::look);
	m_timer->start();
	/* The words move with the deck heard (motion.h). */
	snurra_motion::shared().follow(m_timer);
#ifdef CONFIG_SNURRA_LRCLIB
	/* Whoever asked for them, of the track shown here. */
	snurra_lrclib *online = &snurra_lrclib::shared();
	connect(online, &snurra_lrclib::asking, this, &snurra_lyric_strip::set_making);
	connect(online, &snurra_lrclib::fetched, this, &snurra_lyric_strip::read_again);
#endif
}

QSize snurra_lyric_strip::sizeHint() const { return { 200, m_open ? fontMetrics().height() + 4 : 0 }; }

void snurra_lyric_strip::set_placed(bool placed) {
	m_placed = placed;
	setVisible(m_placed && m_open);
}

void snurra_lyric_strip::read_again(const QString &track) {
	if (track == m_track) m_track.clear();   /* read at the next look */
}

void snurra_lyric_strip::set_making(const QString &track, const QString &said) {
	m_making_of = said.isEmpty() ? QString() : track;
	m_making = said;
}

/* The deck heard most that plays, else one standing with a track on it: a
 * tune cued up shows what its first words will be. */
void snurra_lyric_strip::look() {
	QString track;
	int64_t at_us = 0, lasts_us = 0;
	float loudest = -1;
	for (snurra_tile *tile : m_tiles ? m_tiles() : QList<snurra_tile *>()) {
		if (!tile) continue;
		const float heard = tile->playing() ? tile->deck()->heard_gain() : -0.5f;
		if (heard <= loudest) continue;
		snurra_tile_state played = tile->state();
		double frame = double(tile->deck()->position_at(snurra_clock_us()));
		if (!played.player.empty()) {
			double track_frame = 0, tempo = 1;
			const int in = tile->player_sounding();
			if (in < 0 || !tile->player_track_at(in, int64_t(frame), track_frame, tempo)) continue;
			played = tile->player_track(in);
			frame = track_frame;
		}
		loudest = heard;
		track = played.sound_source();
		at_us = int64_t(frame * 1e6 / std::max(1, tile->deck()->rate()));
		lasts_us = played.duration_us;
	}
	if (track != m_track) {
		m_track = track;
		m_lyrics = track.isEmpty() ? snurra_lyrics() : snurra_lyrics_of(track);
		if (!track.isEmpty()) qCDebug(lyric_strip_log, "%zu lines of lyrics for %s", m_lyrics.lines.size(), qUtf8Printable(track));
		m_untimed = m_lyrics.empty() && !track.isEmpty() ? snurra_words_of(track) : QStringList();
		if (!m_untimed.isEmpty()) qCDebug(lyric_strip_log, "%d rows of words without times in %s: shown at a guess", int(m_untimed.size()), qUtf8Printable(track));
		m_to_read = m_untimed;
		for (const snurra_lyric_line &one : m_lyrics.lines) m_to_read << one.text;
		setCursor(m_to_read.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
	}
	QString line, next;
	QStringList words;
	int lit = 0;
	if (!m_lyrics.empty()) {
		const int now = m_lyrics.line_at(at_us), after = m_lyrics.line_after(at_us);
		if (now >= 0) {
			const snurra_lyric_line &sung = m_lyrics.lines[size_t(now)];
			line = sung.text;
			for (const snurra_lyric_word &word : sung.words) {
				words << word.text.trimmed();
				if (word.start_us <= at_us) ++lit;
			}
		}
		if (after >= 0) next = m_lyrics.lines[size_t(after)].text;
	} else if (!track.isEmpty() && track == m_making_of) {
		next = m_making;
	} else if (!m_untimed.isEmpty() && lasts_us > 0) {
		/* Their rows spread over the tune, less an intro and an end:
		 * about where it is, said so by "~", and in the next line's grey. */
		const double through = (double(at_us) / double(lasts_us) - 0.06) / 0.88;
		next = QStringLiteral("~ ") + m_untimed.at(std::clamp(int(through * double(m_untimed.size())), 0, int(m_untimed.size()) - 1));
	}
	const bool open = !m_lyrics.empty() || !next.isEmpty();
	const bool changed = line != m_line || next != m_next || lit != m_lit || words != m_words;
	m_line = line;
	m_next = next;
	m_words = words;
	m_lit = lit;
	if (open != m_open) {
		m_open = open;
		updateGeometry();
		setVisible(m_placed && m_open);
	}
	if (changed) update();
}

/* All the words, to read beside what plays: it waits for nothing. */
void snurra_lyric_strip::mouseReleaseEvent(QMouseEvent *event) {
	if (event->button() != Qt::LeftButton || !rect().contains(event->position().toPoint()) || m_to_read.isEmpty()) return;
	if (m_sheet) delete m_sheet;
	m_sheet = new QDialog(this);
	m_sheet->setObjectName(QStringLiteral("snurra-words"));
	m_sheet->setAttribute(Qt::WA_DeleteOnClose);
	m_sheet->setWindowTitle(tr("The words: %1").arg(snurra_title_of(m_track)));
	QPlainTextEdit *words = new QPlainTextEdit(m_to_read.join(QLatin1Char('\n')), m_sheet);
	words->setReadOnly(true);
	words->setAccessibleName(tr("The words"));
	QVBoxLayout *inside = new QVBoxLayout(m_sheet);
	inside->setContentsMargins(4, 4, 4, 4);
	inside->addWidget(words);
	m_sheet->resize(420, 520);
	snurra_show_over(m_sheet, true);
}

void snurra_lyric_strip::paintEvent(QPaintEvent *) {
	if (height() < 4) return;
	QPainter painter(this);
	const QFontMetrics metrics = fontMetrics();
	const QColor lit = palette().color(QPalette::WindowText), dim = palette().color(QPalette::Disabled, QPalette::WindowText);
	const int gap = metrics.averageCharWidth() * 3, base = (height() + metrics.ascent() - metrics.descent()) / 2;
	const QString whole = m_words.isEmpty() ? m_line : m_words.join(QLatin1Char(' '));
	const int wide = metrics.horizontalAdvance(whole);
	/* A line longer than the view slid along with what is sung, the last
	 * word lit kept a third from the right. */
	int x = 2;
	if (wide > width() - 4 && !m_words.isEmpty()) {
		const int sung = metrics.horizontalAdvance(m_words.mid(0, m_lit).join(QLatin1Char(' ')));
		x -= std::clamp(sung - width() * 2 / 3, 0, wide - width() + 4);
	}
	if (m_words.isEmpty()) {
		painter.setPen(lit);
		painter.drawText(x, base, whole.isEmpty() ? QString() : metrics.elidedText(whole, Qt::ElideRight, width() - 4));
	} else {
		const QString sung = m_words.mid(0, m_lit).join(QLatin1Char(' ')) + (m_lit > 0 && m_lit < m_words.size() ? QStringLiteral(" ") : QString());
		painter.setPen(lit);
		painter.drawText(x, base, sung);
		painter.setPen(dim);
		painter.drawText(x + metrics.horizontalAdvance(sung), base, m_words.mid(m_lit).join(QLatin1Char(' ')));
	}
	const int from = whole.isEmpty() ? 2 : x + wide + gap;
	if (m_next.isEmpty() || width() - from < gap) return;
	painter.setPen(dim);
	painter.drawText(from, base, metrics.elidedText(m_next, Qt::ElideRight, width() - from - 2));
}
