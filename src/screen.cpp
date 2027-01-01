#include "snurra/screen.h"

#include "snurra/scanner.h"
#include "snurra/in_window.h"
#ifdef CONFIG_SNURRA_LRCLIB
#include "snurra/lrclib.h"
#endif

#include "qtkit/qtkit_full_screen.h"
#include <QCoreApplication>
#include <QPointer>
#include <QThreadPool>
#include <QContextMenuEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLoggingCategory>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QProgressDialog>
#include <QScreen>
#include <QSettings>
#include <QTimer>
#include <QWindow>

#include <algorithm>
#include <cmath>

#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/lyric_fit.h"
#include "snurra/lyric_hits.h"
#include "snurra/lyrics_maker.h"
#include "snurra/separate.h"
#include "snurra/tile.h"
#if SNURRA_GL
#include "snurra/video_gl.h"
#endif

Q_LOGGING_CATEGORY(screen_log, "snurra.screen", QtInfoMsg)

namespace {
QSettings settings() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")); }

const char *const BEHIND_WORDS[] = { "", "video-black", "moving", "black" };
constexpr int BANDS = 48;
constexpr int HEARD = 2048;

/* An FFT in place, radix 2; `n` a power of two. */
void fft(std::vector<std::complex<float>> &a) {
	const size_t n = a.size();
	for (size_t i = 1, j = 0; i < n; ++i) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1) j ^= bit;
		j ^= bit;
		if (i < j) std::swap(a[i], a[j]);
	}
	for (size_t len = 2; len <= n; len <<= 1) {
		const double turn = -2 * M_PI / double(len);
		const std::complex<float> step(float(std::cos(turn)), float(std::sin(turn)));
		for (size_t i = 0; i < n; i += len) {
			std::complex<float> w(1, 0);
			for (size_t k = 0; k < len / 2; ++k) {
				const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
				a[i + k] = u + v;
				a[i + k + len / 2] = u - v;
				w *= step;
			}
		}
	}
}

/* Words drawn with a dark edge, so they read over any picture. */
void outlined(QPainter &painter, const QPointF &at, const QFont &font, const QString &text, const QColor &fill) {
	QPainterPath path;
	path.addText(at, font, text);
	painter.setPen(QPen(QColor(0, 0, 0, fill.alpha()), std::max(2.0, font.pixelSize() / 9.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	painter.setBrush(Qt::NoBrush);
	painter.drawPath(path);
	painter.setPen(Qt::NoPen);
	painter.setBrush(fill);
	painter.drawPath(path);
}
}

snurra_screen::snurra_screen(std::function<QList<snurra_tile *>()> tiles, QWidget *parent)
        : QWidget(parent, Qt::Window), m_tiles(std::move(tiles)) {
	setObjectName(QStringLiteral("snurra-screen"));
	setWindowTitle(tr("snurra -- the screen"));
	setAccessibleName(tr("The screen for the dancefloor"));
	setToolTip(tr("Put it on the screen the dancefloor sees, then double-click it: full screen. A right-click chooses what is shown"));
	setAttribute(Qt::WA_OpaquePaintEvent);
	setMinimumSize(160, 90);
	resize(640, 360);
	const QString behind = settings().value(QStringLiteral("screen/behind")).toString();
	for (int i = 1; i < 4; ++i)
		if (behind == QLatin1String(BEHIND_WORDS[i])) m_behind = behind_t(i);
	m_words = settings().value(QStringLiteral("screen/words")).toString() != QLatin1String("off");
	m_hits = settings().value(QStringLiteral("screen/words_as")).toString() != QLatin1String("lines");
	m_bands.assign(BANDS, 0.0f);
	m_fft.resize(HEARD);
	m_heard.resize(HEARD);
#ifdef CONFIG_SNURRA_LRCLIB
	connect(&snurra_scanner::shared(), &snurra_scanner::corrected, this, [this](const QString &path, const QString &name) {
		if (path != m_source || name != QLatin1String("lyrics")) return;
		load_lyrics(path);
		emit lyrics_made(path, snurra_lyrics_file(path));
	});
	connect(&snurra_lrclib::shared(), &snurra_lrclib::fetched, this, [this](const QString &track) {
		if (track == m_source) load_lyrics(track);
		judge(track, true);
	});
#endif
	m_timer = new QTimer(this);
	m_timer->setInterval(33);
	connect(m_timer, &QTimer::timeout, this, [this] {
		look();
#if SNURRA_GL
		if (on_card()) return m_gl->show_frames(m_mixed);
#endif
		update();
	});
	/* Made before the window is first shown: added to a window already
	 * on the screen, it stayed black (2026-12-22). */
#if SNURRA_GL
	if (!snurra_fills_inside() && snurra_video_gl_usable()) {
		m_gl = new snurra_video_gl(this);
		m_gl->setGeometry(rect());
		m_gl->paint_over = [this](QPainter &painter, const QRect &) {
			const bool video = m_frame.planes || !m_picture.isNull();
			painter.setRenderHint(QPainter::Antialiasing);
			if (!video && (m_behind == moving || m_behind == video_else_moving)) paint_moving(painter);
			paint_words(painter, video);
		};
		m_gl->on_failed = [this] {
			m_gl->hide();
			m_frame = {};
			update();
		};
		qCDebug(screen_log, "drawn on the graphics card");
	}
#endif
}

snurra_screen::~snurra_screen() {
	watch(false);
}

void snurra_screen::set_behind(behind_t behind) {
	m_behind = behind;
	/* The first is the default, and kept as nothing. */
	QSettings kept = settings();
	if (behind == video_else_moving) kept.remove(QStringLiteral("screen/behind"));
	else kept.setValue(QStringLiteral("screen/behind"), QLatin1String(BEHIND_WORDS[behind]));
	update();
}

void snurra_screen::set_words_shown(bool shown) {
	m_words = shown;
	QSettings kept = settings();
	if (shown) kept.remove(QStringLiteral("screen/words"));
	else kept.setValue(QStringLiteral("screen/words"), QStringLiteral("off"));
	update();
}

void snurra_screen::set_words_hit(bool on) {
	m_hits = on;
	QSettings kept = settings();
	if (on) kept.remove(QStringLiteral("screen/words_as"));
	else kept.setValue(QStringLiteral("screen/words_as"), QStringLiteral("lines"));
	update();
}

/* The decks' sound kept for the moving picture while it is shown, and
 * let go when it is not. */
void snurra_screen::watch(bool on) {
	for (const QPointer<snurra_tile> &tile : m_watched)
		if (tile) tile->deck()->set_watched(false);
	m_watched.clear();
	if (!on || !m_tiles) return;
	for (snurra_tile *tile : m_tiles()) {
		if (!tile) continue;
		tile->deck()->set_watched(true);
		m_watched << tile;
	}
}

/*
 * A window of its own, the picture drawn on the graphics card where it
 * can be (video_gl.h, project.md #video-on-the-card): the deck's frames
 * as planes, and the moving picture and the words painted over them. Not
 * where it fills inside another window, which would be drawn through
 * OpenGL whole.
 */
bool snurra_screen::on_card() const {
#if SNURRA_GL
	return m_gl && !m_gl->failed();
#else
	return false;
#endif
}

void snurra_screen::resizeEvent(QResizeEvent *event) {
#if SNURRA_GL
	if (m_gl) m_gl->setGeometry(rect());
#endif
	QWidget::resizeEvent(event);
}

void snurra_screen::showEvent(QShowEvent *event) {
	QWidget::showEvent(event);
	qCDebug(screen_log, "shown");

	watch(true);
	m_timer->start();
	look();
	emit shown(true);
}

void snurra_screen::hideEvent(QHideEvent *event) {
	QWidget::hideEvent(event);
	qCDebug(screen_log, "hidden");
	m_timer->stop();
	watch(false);
	emit shown(false);
}

void snurra_screen::look() {
	/* The deck heard most, and where in its track it is: a deck playing
	 * a whole player, the track it sounds now. */
	snurra_tile *found = nullptr;
	QString source;
	int64_t at_us = -1;
	float loudest = 0;
	const QList<snurra_tile *> tiles = m_tiles ? m_tiles() : QList<snurra_tile *>();
	for (snurra_tile *tile : tiles) {
		if (!tile || !tile->playing() || tile->deck()->heard_gain() <= loudest) continue;
		snurra_deck *sound = tile->deck();
		snurra_tile_state played = tile->state();
		double frame = double(sound->position_at(snurra_clock_us()));
		if (!played.player.empty()) {
			const int track = tile->player_sounding();
			double track_frame = 0, tempo = 1;
			if (track < 0 || !tile->player_track_at(track, int64_t(frame), track_frame, tempo)) continue;
			played = tile->player_track(track);
			frame = track_frame;
		}
		loudest = sound->heard_gain();
		found = tile;
		source = played.sound_source();
		at_us = int64_t(frame * 1e6 / std::max(1, sound->rate()));
	}
	/* A deck newly loaded while shown: its sound kept too. */
	for (snurra_tile *tile : tiles)
		if (tile && isVisible() && !m_watched.contains(tile)) {
			tile->deck()->set_watched(true);
			m_watched << tile;
		}
	if (source != m_source) {
		qCInfo(screen_log, "following %s", source.isEmpty() ? "nothing" : qPrintable(source));
		load_lyrics(source);
	}
	m_tile = found;
	m_at_us = at_us;
	m_line = m_next = -1;
	m_lit = 0;
	if (!m_lyrics.empty() && at_us >= 0) {
		m_line = m_lyrics.line_at(at_us);
		m_next = m_lyrics.line_after(at_us);
		if (m_line >= 0) {
			const snurra_lyric_line &line = m_lyrics.lines[size_t(m_line)];
			for (const snurra_lyric_word &word : line.words)
				if (word.start_us <= at_us) ++m_lit;
		}
	}
	/*
	 * The decks' one picture (the holder, 2026-12-22: "mixing video from
	 * up to 4 channels onto 1 output channel"): every deck heard that has
	 * a film, each by how loud it is heard, the loudest first -- a
	 * crossfade between two films is seen as it is heard. One heard at
	 * less than a fiftieth of the loudest is left out.
	 */
	const bool video_behind = m_behind == video_else_moving || m_behind == video_else_black;
	std::vector<std::pair<snurra_tile *, double>> heard;
	if (video_behind)
		for (snurra_tile *tile : tiles)
			if (tile && tile->playing() && tile->has_video() && tile->deck()->heard_gain() > 0) heard.push_back({ tile, tile->deck()->heard_gain() });
	std::stable_sort(heard.begin(), heard.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
	if (!heard.empty()) {
		const double floor = heard.front().second / 50;
		heard.erase(std::remove_if(heard.begin(), heard.end(), [floor](const auto &one) { return one.second < floor; }), heard.end());
		if (heard.size() > 4) heard.resize(4);
	}
	const int wide = int(std::lround(width() * devicePixelRatioF()));
	m_frame = {};
	m_picture = QImage();
	m_mixed.clear();
	m_mixed_pictures.clear();
	for (const auto &[tile, gain] : heard) {
		if (on_card()) {
			const snurra_video_frame frame = tile->frame_now(wide);
			if (!frame.valid()) continue;
			m_mixed.push_back({ frame, gain });
		} else {
			const QImage picture = tile->picture_now(wide);
			if (picture.isNull()) continue;
			m_mixed_pictures.push_back({ picture, gain });
		}
	}
	if (!m_mixed.empty()) {
		m_frame = m_mixed.front().first;
		m_picture = m_frame.planes ? QImage() : m_frame.image;
	} else if (!m_mixed_pictures.empty()) {
		m_picture = m_mixed_pictures.front().first;
	}
	const bool pictured = m_frame.planes || !m_picture.isNull();
	if (m_behind == moving || (!pictured && m_behind == video_else_moving)) hear_sound();
}

void snurra_screen::load_lyrics(const QString &source) {
	m_source = source;
	m_lyrics = {};
	if (source.isEmpty()) return;
	m_lyrics = snurra_lyrics_performed(source);
	/* A hit is a thirtieth of a second late by the usual pictures. */
	m_timer->setInterval(m_lyrics.empty() ? 33 : 16);
	qCInfo(screen_log, "%zu lines of lyrics for %s", m_lyrics.lines.size(), qPrintable(source));
}

QString snurra_screen::line_shown() const {
	return m_line >= 0 && m_words ? m_lyrics.lines[size_t(m_line)].text : QString();
}

/* The heard deck's last frames as bands, low to high by octaves' parts,
 * each rising at once and falling slowly; the lowest's jump a push. */
void snurra_screen::hear_sound() {
	const qint64 now = snurra_clock_us() / 1000;
	const float seconds = m_last_ms < 0 ? 0.033f : std::clamp(float(now - m_last_ms) / 1000.0f, 0.0f, 0.2f);
	m_last_ms = now;
	m_turn += seconds * (0.05 + 0.25 * m_low);
	std::vector<float> fresh(BANDS, 0.0f);
	if (m_tile) {
		m_tile->deck()->scope(m_heard.data(), HEARD);
		for (int i = 0; i < HEARD; ++i) {
			const float window = 0.5f - 0.5f * float(std::cos(2 * M_PI * i / (HEARD - 1)));
			m_fft[size_t(i)] = { m_heard[size_t(i)] * window, 0 };
		}
		fft(m_fft);
		const double rate = std::max(1, m_tile->deck()->rate());
		for (int b = 0; b < BANDS; ++b) {
			const double from = 40 * std::pow(400.0, double(b) / BANDS), to = 40 * std::pow(400.0, double(b + 1) / BANDS);
			const int first = std::clamp(int(from * HEARD / rate), 1, HEARD / 2 - 1);
			const int last = std::clamp(int(to * HEARD / rate), first, HEARD / 2 - 1);
			float most = 0;
			for (int k = first; k <= last; ++k) most = std::max(most, std::abs(m_fft[size_t(k)]));
			const float db = 20 * std::log10(std::max(most / (HEARD / 4.0f), 1e-6f));
			fresh[size_t(b)] = std::clamp((db + 60) / 60, 0.0f, 1.0f);
		}
	}
	const float fall = std::exp(-seconds * 3);
	for (int b = 0; b < BANDS; ++b) m_bands[size_t(b)] = std::max(fresh[size_t(b)], m_bands[size_t(b)] * fall);
	const float low = (fresh[0] + fresh[1] + fresh[2] + fresh[3]) / 4;
	if (low > m_low + 0.08f) m_push = 1;
	m_push *= std::exp(-seconds * 5);
	m_low = low;
}

void snurra_screen::paint_moving(QPainter &painter) {
	const QRectF all = rect();
	const QPointF middle = all.center();
	const double size = std::min(all.width(), all.height());
	const double t = snurra_clock_us() / 1e6;
	/* A glow from the middle, its colour turning, brighter on a beat. */
	const QColor deep = QColor::fromHsvF(std::fmod(t * 0.01, 1.0), 0.9, 0.18 + 0.25 * m_push);
	QRadialGradient glow(middle, size * (0.6 + 0.15 * m_push));
	glow.setColorAt(0, deep.lighter(160));
	glow.setColorAt(1, Qt::black);
	painter.fillRect(all, glow);
	/* The bands as rays round a ring, mirrored, turning slowly. */
	const double ring = size * (0.16 + 0.04 * m_push);
	painter.setPen(Qt::NoPen);
	for (int side = 0; side < 2; ++side)
		for (int b = 0; b < BANDS; ++b) {
			const double level = m_bands[size_t(b)];
			const double angle = m_turn * 2 * M_PI + (side ? -1 : 1) * M_PI * (b + 0.5) / BANDS;
			const double length = ring * 0.15 + size * 0.32 * level;
			const QColor colour = QColor::fromHsvF(std::fmod(t * 0.01 + double(b) / BANDS * 0.5, 1.0), 0.75, 0.55 + 0.45 * level);
			painter.save();
			painter.translate(middle);
			painter.rotate(angle * 180 / M_PI);
			painter.setBrush(colour);
			const double wide = std::max(2.0, 2 * M_PI * ring / (2 * BANDS) * 0.6);
			painter.drawRoundedRect(QRectF(ring, -wide / 2, length, wide), wide / 2, wide / 2);
			painter.restore();
		}
}

/*
 * The words as they hit. Each has its place in its line from the start, as
 * large as it is sung hard, and is not there until it is sung: then it
 * comes down from nearly twice its size and off level, by how hard, and
 * settles in a fifth of a second; its later syllables appear with their
 * own hits, and a note held is pushed again. The lead in the middle, the
 * voices behind it smaller, tilted, above and below, each in its colour.
 */
void snurra_screen::paint_hits(QPainter &painter, bool over_video) {
	if (!m_words || m_lyrics.empty() || m_at_us < 0) return;
	const double high = height(), wide = width();
	const int voices = std::max(1, int(m_lyrics.voices.size()));
	static const QColor FRESH[] = { QColor(255, 214, 64), QColor(64, 224, 255), QColor(255, 96, 176), QColor(140, 255, 120) };
	struct placed_t {
		const snurra_lyric_word *word = nullptr;
		double size = 1, across = 0;   /* of the line's letters, and in pixels at that */
		int row = 0;
	};
	/* The voices behind first, the lead over them. */
	for (int v = voices - 1; v >= 0; --v) {
		const int at = m_lyrics.line_at(m_at_us, v);
		if (at < 0) continue;
		const snurra_lyric_line &line = m_lyrics.lines[size_t(at)];
		QFont font = this->font();
		font.setBold(true);
		double pixels = high / (v == 0 ? 6.5 : 13);
		const double room = wide * (v == 0 ? 0.88 : 0.6);
		std::vector<placed_t> words;
		std::vector<double> rows;
		auto place = [&] {
			words.clear();
			rows.assign(1, 0.0);
			for (const snurra_lyric_word &word : line.words) {
				if (word.text.isEmpty() || word.hits.empty()) continue;
				placed_t one{ &word, 1, 0, 0 };
				float hardest = 0;
				for (const snurra_lyric_hit &hit : word.hits) hardest = std::max(hardest, hit.strength);
				one.size = 0.7 + 0.7 * double(hardest);
				QFont its = font;
				its.setPixelSize(std::max(6, int(pixels * one.size)));
				one.across = QFontMetricsF(its).horizontalAdvance(word.text) + 0.3 * pixels;
				if (rows.back() > 0 && rows.back() + one.across > room) rows.push_back(0);
				one.row = int(rows.size()) - 1;
				rows.back() += one.across;
				words.push_back(one);
			}
		};
		place();
		for (int tries = 0; tries < 12 && pixels > high / 40 && (rows.size() > 3 || *std::max_element(rows.begin(), rows.end()) > room); ++tries) {
			pixels *= 0.9;
			place();
		}
		const double row_high = pixels * 1.25, tall = row_high * double(rows.size());
		/* Over a film low, where subtitles are; else in the middle. */
		double top = over_video ? high * 0.93 - tall : (high - tall) / 2;
		double lean = 0;
		if (v > 0) {
			const bool above = v % 2 == 1;
			lean = above ? -5 : 4;
			top = over_video ? high * 0.5 - tall : above ? high * 0.2 - tall / 2 : high * 0.8 - tall / 2;
		}
		painter.save();
		painter.translate(wide / 2, top + tall / 2);
		painter.rotate(lean);
		int row = -1, number = 0;
		double x = 0;
		for (const placed_t &one : words) {
			if (one.row != row) {
				row = one.row;
				x = -rows[size_t(row)] / 2;
			}
			const double centre = x + one.across / 2;
			x += one.across;
			const double side = ++number % 2 ? -1 : 1;
			const snurra_lyric_word &word = *one.word;
			if (m_at_us < word.hits.front().at_us) continue;
			double push = 0, turn = 0, since = 1e9;
			qsizetype letters = word.text.size();
			for (const snurra_lyric_hit &hit : word.hits) {
				if (hit.at_us > m_at_us) {
					if (hit.letter > 0) letters = std::min<qsizetype>(letters, hit.letter);
					break;
				}
				const double ago = double(m_at_us - hit.at_us) / 1e6;
				push += double(hit.strength) * std::exp(-ago / 0.09);
				turn += double(hit.strength) * std::exp(-ago / 0.16);
				since = std::min(since, ago);
			}
			push = std::min(push, 1.2);
			font.setPixelSize(std::max(6, int(pixels * one.size)));
			const QFontMetricsF metrics(font);
			const double scale = 1 + 0.85 * push, glow = std::exp(-since / 0.35);
			const QColor fresh = FRESH[v % 4], calm(255, 255, 255, v == 0 ? 235 : 190);
			const auto between = [glow](int a, int b) { return int(a + (b - a) * glow); };
			const QColor fill(between(calm.red(), fresh.red()), between(calm.green(), fresh.green()), between(calm.blue(), fresh.blue()), between(calm.alpha(), 255));
			painter.save();
			painter.translate(centre, (row + 0.5) * row_high - tall / 2 - 0.12 * pixels * push);
			painter.rotate(side * (2.5 * (one.size - 0.7) + 13 * std::min(turn, 1.2)));
			painter.scale(scale, scale);
			outlined(painter, QPointF(-metrics.horizontalAdvance(word.text) / 2, (metrics.ascent() - metrics.descent()) / 2), font, word.text.left(letters), fill);
			painter.restore();
		}
		painter.restore();
	}
}

void snurra_screen::paint_words(QPainter &painter, bool over_video) {
	if (m_hits) return paint_hits(painter, over_video);
	if (!m_words || m_line < 0) return;
	const snurra_lyric_line &line = m_lyrics.lines[size_t(m_line)];
	const double high = height(), wide = width() * 0.9;
	/* As large as fits two rows across nine tenths of the width. */
	QFont font = this->font();
	font.setBold(true);
	int pixels = int(high / 9);
	QStringList words;
	if (line.words.empty()) words = line.text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
	else
		for (const snurra_lyric_word &word : line.words) words << word.text;
	auto rows_at = [&](int size) {
		font.setPixelSize(size);
		const QFontMetricsF metrics(font);
		std::vector<std::pair<int, int>> rows;   /* first word, count */
		double used = 0;
		for (int i = 0; i < words.size(); ++i) {
			const double one = metrics.horizontalAdvance(words[i] + QLatin1Char(' '));
			if (rows.empty() || used + one > wide) {
				rows.push_back({ i, 0 });
				used = 0;
			}
			++rows.back().second;
			used += one;
		}
		return rows;
	};
	std::vector<std::pair<int, int>> rows = rows_at(pixels);
	while (rows.size() > 2 && pixels > high / 24) rows = rows_at(pixels = pixels * 9 / 10);
	const QFontMetricsF metrics(font);
	const double row_high = metrics.height();
	/* Over a film, low, where subtitles are; else in the middle. */
	double y = over_video ? high * 0.92 - row_high * double(rows.size()) : high / 2 - row_high * double(rows.size()) / 2;
	const QColor lit(255, 214, 64), unlit(255, 255, 255);
	for (const auto &[first, count] : rows) {
		double across = 0;
		for (int i = first; i < first + count; ++i) across += metrics.horizontalAdvance(words[i] + (i + 1 < first + count ? QStringLiteral(" ") : QString()));
		double x = (width() - across) / 2;
		for (int i = first; i < first + count; ++i) {
			const bool sung = !line.words.empty() && i < m_lit;
			outlined(painter, QPointF(x, y + metrics.ascent()), font, words[i], sung ? lit : unlit);
			x += metrics.horizontalAdvance(words[i] + QLatin1Char(' '));
		}
		y += row_high;
	}
	/* The next line, smaller and dimmer, under it. */
	if (m_next >= 0 && m_next != m_line) {
		QFont small = font;
		small.setPixelSize(std::max(8, font.pixelSize() / 2));
		const QFontMetricsF little(small);
		const QString next = m_lyrics.lines[size_t(m_next)].text;
		const QString shown = little.elidedText(next, Qt::ElideRight, wide);
		outlined(painter, QPointF((width() - little.horizontalAdvance(shown)) / 2, y + row_high * 0.25 + little.ascent()), small, shown,
		         QColor(255, 255, 255, 150));
	}
}

void snurra_screen::paintEvent(QPaintEvent *) {
	if (on_card()) return;   /* the card's widget covers it */
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.fillRect(rect(), Qt::black);
	const bool video = !m_mixed_pictures.empty();
	if (video) {
		/* Each picture as large as fits, black about it, over those before
		 * it at its weight's share of all so far: their mean by weight. */
		double so_far = 0;
		painter.setRenderHint(QPainter::SmoothPixmapTransform);
		for (const auto &[picture, weight] : m_mixed_pictures) {
			so_far += weight;
			QSizeF size = picture.size();
			size.scale(this->size(), Qt::KeepAspectRatio);
			const QRectF place(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size);
			painter.setOpacity(weight / so_far);
			painter.drawImage(place, picture);
		}
		painter.setOpacity(1);
	} else if (m_behind == moving || m_behind == video_else_moving) {
		paint_moving(painter);
	}
	paint_words(painter, video);
}

void snurra_screen::mouseDoubleClickEvent(QMouseEvent *) {
	if (!isWindow()) return;   /* it has all the window already */
	if (isFullScreen()) showNormal();
	else qtkit_fill_screen(this);
	qCDebug(screen_log, "%s", isFullScreen() ? "full screen" : "in a window");
}

void snurra_screen::keyPressEvent(QKeyEvent *event) {
	if (event->key() == Qt::Key_Escape && isFullScreen()) showNormal();
	else if (event->key() == Qt::Key_F) mouseDoubleClickEvent(nullptr);
	else QWidget::keyPressEvent(event);
}

void snurra_screen::full_screen_on(int screen) {
	const QList<QScreen *> all = QGuiApplication::screens();
	if (screen < 0 || screen >= all.size()) return;
	qCInfo(screen_log, "full screen on %s", qPrintable(all[screen]->name()));
	/* qtkit's: the window's own place, size and screen are put back as it
	 * leaves; set by hand, Esc left it as large as the projector's screen,
	 * on it (qtkit's note, 2026-12-28). */
	qtkit_fill_screen(this, all[screen]);
}

void snurra_screen::contextMenuEvent(QContextMenuEvent *event) {
	QMenu menu(this);
	const QString texts[] = { tr("The video, else a picture moving with the music"), tr("The video, else black"),
		                      tr("Always a picture moving with the music"), tr("Always black") };
	QMenu *behind = menu.addMenu(tr("Behind the words"));
	for (int i = 0; i < 4; ++i) {
		QAction *one = behind->addAction(texts[i]);
		one->setCheckable(true);
		one->setChecked(m_behind == behind_t(i));
		connect(one, &QAction::triggered, this, [this, i] { set_behind(behind_t(i)); });
	}
	QAction *words = menu.addAction(tr("The words sung"));
	words->setCheckable(true);
	words->setChecked(m_words);
	connect(words, &QAction::toggled, this, [this](bool on) { set_words_shown(on); });
	QAction *hits = menu.addAction(tr("Each word thrown in as it is sung"));
	hits->setCheckable(true);
	hits->setChecked(m_hits);
	hits->setEnabled(m_words);
	connect(hits, &QAction::toggled, this, [this](bool on) { set_words_hit(on); });
	menu.addSeparator();
	QAction *full = !isWindow() ? nullptr : menu.addAction(isFullScreen() ? tr("Back into a window") : tr("Full screen"));
	if (full) connect(full, &QAction::triggered, this, [this] { mouseDoubleClickEvent(nullptr); });
	const QList<QScreen *> screens = QGuiApplication::screens();
	if (isWindow() && screens.size() > 1) {
		QMenu *on = menu.addMenu(tr("Full screen on"));
		for (int i = 0; i < screens.size(); ++i) {
			const QRect place = screens[i]->geometry();
			QAction *one = on->addAction(tr("%1, %2 x %3").arg(screens[i]->name()).arg(place.width()).arg(place.height()));
			connect(one, &QAction::triggered, this, [this, i] { full_screen_on(i); });
		}
	}
	menu.addSeparator();
	if (!m_source.isEmpty() && QFileInfo(m_source).isFile()) {
		const bool can = !snurra_lyrics_maker::program().isEmpty();
		QAction *make = menu.addAction(can ? tr("Make the lyrics of %1").arg(QFileInfo(m_source).fileName())
		                                   : tr("Make the lyrics (needs Whisper)"));
		make->setEnabled(can && !m_queue.contains(m_source));
		connect(make, &QAction::triggered, this, [this, source = m_source] { make_lyrics({ source }); });
	}
	QAction *on_load = menu.addAction(tr("Make the lyrics of each track loaded"));
	on_load->setCheckable(true);
	on_load->setChecked(make_on_load());
	on_load->setEnabled(!snurra_lyrics_maker::program().isEmpty());
	connect(on_load, &QAction::toggled, this, [](bool on) { set_make_on_load(on); });
	snurra_exec_menu(&menu, this, event->globalPos());
}

bool snurra_screen::make_on_load() { return settings().value(QStringLiteral("screen/make_on_load"), true).toBool(); }

void snurra_screen::set_make_on_load(bool on) {
	settings().setValue(QStringLiteral("screen/make_on_load"), on);
}

/* Judged by its voice where that has not been done, off this thread; and
 * where what it had was not its own, made then, as with none. */
void snurra_screen::judge(const QString &path, bool then_make) {
	QPointer<snurra_screen> self(this);
	QThreadPool::globalInstance()->start([self, path, then_make] {
		const bool judged = snurra_lyrics_unjudged(path) && snurra_judge_lyrics(path);
		const bool changed = snurra_hear_hits(path) || judged;
		QMetaObject::invokeMethod(QCoreApplication::instance(), [self, path, then_make, changed] {
			if (!self || !changed) return;
			if (path == self->m_source) self->load_lyrics(path);
			const QString file = snurra_lyrics_file(path);
			emit self->lyrics_made(path, file);
			if (file.isEmpty() && then_make) self->track_loaded(path);
		}, Qt::QueuedConnection);
	});
}

void snurra_screen::track_loaded(const QString &path) {
	if (QFileInfo(path).isFile()) judge(path, true);
	if (!make_on_load() || !QFileInfo(path).isFile() || !snurra_lyrics_file(path).isEmpty() || snurra_lyrics_maker::program().isEmpty()) return;
	qCInfo(screen_log, "making the lyrics of %s, loaded", qPrintable(path));
	make_lyrics({ path }, true);
}

/* Why lyrics were not made, in a box that waits for nobody: the decks
 * go on being played while it is up. */
void snurra_screen::tell(const QString &why) {
	snurra_say(parentWidget() ? parentWidget() : this, QMessageBox::Warning, tr("Make lyrics"), why, QStringLiteral("snurra-lyrics-failed"));
}

bool snurra_screen::making() const { return !m_queue.isEmpty(); }

void snurra_screen::make_lyrics(const QStringList &paths, bool quietly) {
	const bool idle = m_queue.isEmpty();
	for (const QString &path : paths) {
		if (m_queue.contains(path)) continue;
		m_queue << path;
		if (quietly) m_quiet << path;
	}
	if (!m_maker) {
		m_maker = new snurra_lyrics_maker(this);
		connect(m_maker, &snurra_lyrics_maker::progress, this, [this](const QString &doing, int percent) {
			emit lyrics_making(m_maker->source(), tr("Making the lyrics: %1, %2 %").arg(doing).arg(percent));
			if (!m_progress) return;
			m_progress->setLabelText(tr("%1 of %2: %3").arg(m_made + 1).arg(m_made + m_queue.size()).arg(doing));
			m_progress->setValue(percent);
		});
		connect(m_maker, &snurra_lyrics_maker::finished, this, [this](const QString &kept) {
			const QString path = m_queue.takeFirst();
			m_quiet.removeAll(path);
			++m_made;
			/* The track shown now: its words from now. */
			if (path == m_source) load_lyrics(path);
			emit lyrics_made(path, kept);
			judge(path, false);
			make_next();
		});
		connect(m_maker, &snurra_lyrics_maker::failed, this, [this](const QString &why) {
			const QString path = m_queue.takeFirst();
			emit lyrics_making(path, QString());
			if (m_quiet.removeAll(path)) {
				qCWarning(screen_log, "the lyrics of %s, loaded, were not made: %s", qPrintable(path), qPrintable(why));
				make_next();
				return;
			}
			if (m_progress) m_progress->deleteLater();
			m_queue.clear();
			m_quiet.clear();
			tell(QStringLiteral("%1: %2").arg(QFileInfo(path).fileName(), why));
		});
	}
	if (idle) {
		m_made = 0;
		make_next();
	}
}

void snurra_screen::make_next() {
	while (!m_queue.isEmpty()) {
		const QString path = m_queue.first();
		/* Asked of a track not loaded quietly: its progress shown, with a
		 * stop. */
		if (!m_progress && !m_quiet.contains(path)) {
			m_progress = new QProgressDialog(tr("Making lyrics"), tr("Stop"), 0, 100, parentWidget() ? parentWidget() : this);
			m_progress->setObjectName(QStringLiteral("snurra-lyrics-progress"));
			m_progress->setWindowTitle(tr("Make lyrics"));
			m_progress->setMinimumDuration(0);
			m_progress->setAutoClose(false);
			m_progress->setAutoReset(false);
			connect(m_progress, &QProgressDialog::canceled, this, [this] {
				m_maker->cancel();
				m_queue.clear();
				m_quiet.clear();
				if (m_progress) m_progress->deleteLater();
			});
		}
		if (m_maker->start(path)) return;
		const QString why = m_maker->error();
		qCWarning(screen_log, "lyrics of %s not made: %s", qPrintable(path), qPrintable(why));
		m_queue.removeFirst();
		if (!m_quiet.removeAll(path)) {
			if (m_progress) m_progress->deleteLater();
			m_queue.clear();
			m_quiet.clear();
			tell(QStringLiteral("%1: %2").arg(QFileInfo(path).fileName(), why));
			return;
		}
	}
	if (m_progress) m_progress->deleteLater();
}
