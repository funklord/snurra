#include "snurra/lyric_strip.h"

#include <QLoggingCategory>
#include <QPainter>
#include <QTimer>

#include <algorithm>

#include "snurra/clock.h"
#include "snurra/controls.h"
#include "snurra/deck.h"
#include "snurra/tile.h"

Q_LOGGING_CATEGORY(lyric_strip_log, "snurra.lyrics.strip", QtInfoMsg)

snurra_lyric_strip::snurra_lyric_strip(std::function<QList<snurra_tile *>()> tiles, QWidget *parent)
        : QWidget(parent), m_tiles(std::move(tiles)), m_timer(new QTimer(this)) {
	setObjectName(QStringLiteral("snurra-lyric-strip"));
	setAccessibleName(tr("The words sung"));
	setToolTip(tr("The lyrics of the deck heard most, as they are sung: from a file beside the track (song.lrc), or made by Whisper from its vocals"));
	QFont large = font();
	snurra_scale_font(large, 1.25);
	large.setBold(true);
	setFont(large);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	m_timer->setInterval(50);
	connect(m_timer, &QTimer::timeout, this, &snurra_lyric_strip::look);
	m_timer->start();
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
	int64_t at_us = 0;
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
	}
	if (track != m_track) {
		m_track = track;
		m_lyrics = track.isEmpty() ? snurra_lyrics() : snurra_lyrics_of(track);
		if (!track.isEmpty()) qCDebug(lyric_strip_log, "%zu lines of lyrics for %s", m_lyrics.lines.size(), qUtf8Printable(track));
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
