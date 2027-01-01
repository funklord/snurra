/*
 * Subtitles (the holder: "yes, subtitles too, embedded and .srt"): a
 * SubRip file read as the files people actually have are written -- CRLF,
 * a byte order mark, Windows-1252, numbers missing, tags -- the text
 * FFmpeg's decoders give for an embedded stream, the cues of a track by
 * time, an embedded stream read as the picture passes it, and in a tile:
 * the words of the time heard on screen, v hiding them and j taking the
 * next track.
 */
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/embed.h"
#include "snurra/lyric_fit.h"
#include "snurra/lyric_hits.h"
#include "snurra/lyrics.h"
#include "snurra/source.h"
#include "snurra/node.h"
#include "snurra/subtitles.h"
#include "snurra/wire.h"
#include "snurra/tile.h"
#include "snurra/video.h"
#include "test_bytes.h"

namespace {

constexpr int64_t SECOND = 1000000;

QString words(const snurra_cue &cue) {
	QStringList lines;
	for (const auto &line : cue.lines) {
		QString text;
		for (const snurra_subtitle_span &span : line) text += span.text;
		lines << text;
	}
	return lines.join(QLatin1Char('|'));
}

QString words_at(const snurra_subtitles &track, int64_t us) {
	QStringList all;
	for (const snurra_cue &cue : track.at(us)) all << words(cue);
	return all.join(QLatin1Char('+'));
}

/* Two cues, over a second and a half each: "one" from 0.5 s, "two" from
 * 2 s. */
const char *const SRT = "1\n00:00:00,500 --> 00:00:01,500\none\n\n2\n00:00:02,000 --> 00:00:02,800\ntwo\n";

}

class subtitles_test : public QObject {
	Q_OBJECT

private slots:
	void initTestCase();
	void a_srt_reads_as_people_write_them();
	void a_srt_time_past_any_film_is_dropped();
	void a_wire_frame_counting_past_its_bytes_is_refused();
	void a_srt_not_in_utf8_is_windows_1252();
	void a_srt_keeps_italic_and_bold_and_drops_other_tags();
	void ass_text_is_its_words_and_styles();
	void a_track_shows_the_cues_of_a_time();
	void a_cue_without_an_end_ends_at_the_next();
	void a_cue_read_again_is_not_doubled();
	void the_srt_beside_a_video_is_found();
	void an_embedded_stream_is_read_as_the_picture_passes();
	void a_blu_ray_picture_subtitle_is_shown_where_it_was_placed();
	void a_seek_into_a_line_shows_that_line();
	void a_tile_shows_the_words_heard_and_v_and_j_change_them();
	void a_hosts_subtitle_file_comes_first_for_its_bytes();
	void lrc_lines_and_words_read_as_people_write_them();
	void lyrics_written_read_back_the_same();
	void voices_sing_at_once_and_words_have_their_hits();
	void hits_are_heard_where_a_voice_pushes();
	void whispers_lines_are_lyrics_and_its_doubts_are_not();
	void only_what_is_sung_is_kept_of_what_whisper_heard();
	void lyrics_beside_a_track_come_before_those_made();

private:
	bool make_video(const QString &name, const QStringList &more);
	QTemporaryDir m_dir;
	QString m_ffmpeg;
};

void subtitles_test::initTestCase() {
	QVERIFY(m_dir.isValid());
	m_ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	qputenv("SNURRA_OUTPUT", "null");
}

void subtitles_test::a_srt_reads_as_people_write_them() {
	/* A byte order mark, CRLF, a cue with no number, one with a period
	 * for the comma and a position after its end, a missing hour, and two
	 * lines of text. Out of order in the file, in order out. */
	const QByteArray data = "\xef\xbb\xbf"
	                        "1\r\n00:00:01,000 --> 00:00:02,500\r\nfirst line\r\nsecond line\r\n\r\n"
	                        "00:00:05.250 --> 00:00:06.000 X1:10 X2:20 Y1:5 Y2:9\r\nno number\r\n\r\n"
	                        "3\r\n00:03,000 --> 00:04,000\r\nno hour\r\n\r\n"
	                        "4\r\n01:00:00,000 --> 01:00:01,000\r\nan hour in\r\n";
	const std::vector<snurra_cue> cues = snurra_read_srt(data);
	QCOMPARE(cues.size(), size_t(4));
	QCOMPARE(cues[0].start_us, SECOND);
	QCOMPARE(cues[0].end_us, 2500000);
	QCOMPARE(words(cues[0]), QStringLiteral("first line|second line"));
	QCOMPARE(cues[1].start_us, 3 * SECOND);
	QCOMPARE(words(cues[1]), QStringLiteral("no hour"));
	QCOMPARE(cues[2].start_us, 5250000);
	QCOMPARE(cues[2].end_us, 6 * SECOND);
	QCOMPARE(words(cues[2]), QStringLiteral("no number"));
	QCOMPARE(cues[3].start_us, 3600 * SECOND);
}

void subtitles_test::a_srt_not_in_utf8_is_windows_1252() {
	/* "cafe" with an e acute as 0xe9 and a right quote as 0x92: not UTF-8. */
	const QByteArray latin = "1\n00:00:01,000 --> 00:00:02,000\ncaf\xe9 isn\x92t\n";
	const std::vector<snurra_cue> cues = snurra_read_srt(latin);
	QCOMPARE(cues.size(), size_t(1));
	QCOMPARE(words(cues[0]), QStringLiteral("café isn’t"));
	/* The same words in UTF-8 are read as UTF-8. */
	const std::vector<snurra_cue> utf8 = snurra_read_srt(QByteArray("1\n00:00:01,000 --> 00:00:02,000\ncaf\xc3\xa9\n"));
	QCOMPARE(words(utf8[0]), QStringLiteral("café"));
}

void subtitles_test::a_srt_keeps_italic_and_bold_and_drops_other_tags() {
	const QByteArray data = "1\n00:00:01,000 --> 00:00:02,000\n{\\an8}<i>Inside</i> <font color=\"#ffff00\">yellow</font> "
	                        "<b>loud</b> &amp; <u>under</u>\n";
	const std::vector<snurra_cue> cues = snurra_read_srt(data);
	QCOMPARE(cues.size(), size_t(1));
	QVERIFY(cues[0].top);
	QCOMPARE(words(cues[0]), QStringLiteral("Inside yellow loud & under"));
	const auto &line = cues[0].lines[0];
	QCOMPARE(line.front().text, QStringLiteral("Inside"));
	QVERIFY(line.front().italic);
	bool bold = false;
	for (const snurra_subtitle_span &span : line)
		if (span.text == QLatin1String("loud")) bold = span.bold && !span.italic;
	QVERIFY(bold);
}

void subtitles_test::ass_text_is_its_words_and_styles() {
	bool top = false;
	const auto lines = snurra_ass_text(QStringLiteral("0,0,Default,,0,0,0,,Hello, {\\i1}world{\\i0}\\Nnext {\\b1}line"), &top);
	QVERIFY(!top);
	QCOMPARE(lines.size(), size_t(2));
	QCOMPARE(lines[0].size(), size_t(2));
	QCOMPARE(lines[0][0].text, QStringLiteral("Hello, "));
	QCOMPARE(lines[0][1].text, QStringLiteral("world"));
	QVERIFY(lines[0][1].italic);
	QCOMPARE(lines[1][1].text, QStringLiteral("line"));
	QVERIFY(lines[1][1].bold);
	/* A drawing is not words; a position at the top is read. */
	const auto drawn = snurra_ass_text(QStringLiteral("1,0,Sign,,0,0,0,,{\\an8\\p1}m 0 0 l 10 0 10 10{\\p0}Sign"), &top);
	QVERIFY(top);
	QCOMPARE(drawn.size(), size_t(1));
	QCOMPARE(drawn[0][0].text, QStringLiteral("Sign"));
}

void subtitles_test::a_track_shows_the_cues_of_a_time() {
	snurra_subtitles track(QStringLiteral("test"));
	for (snurra_cue &cue : snurra_read_srt(SRT)) track.add(std::move(cue));
	QCOMPARE(words_at(track, 0), QString());
	QCOMPARE(words_at(track, 499999), QString());
	QCOMPARE(words_at(track, 500000), QStringLiteral("one"));
	QCOMPARE(words_at(track, 1499999), QStringLiteral("one"));
	QCOMPARE(words_at(track, 1500000), QString());
	QCOMPARE(words_at(track, 2400000), QStringLiteral("two"));
	QCOMPARE(words_at(track, 3 * SECOND), QString());
	/* Overlapping cues both show, earliest first. */
	snurra_cue over;
	over.start_us = 1 * SECOND;
	over.end_us = 2500000;
	over.lines = { { snurra_subtitle_span{ QStringLiteral("over") } } };
	track.add(over);
	QCOMPARE(words_at(track, 1200000), QStringLiteral("one+over"));
}

void subtitles_test::a_cue_without_an_end_ends_at_the_next() {
	snurra_subtitles track(QStringLiteral("blu-ray"));
	snurra_cue first;
	first.start_us = SECOND;
	first.lines = { { snurra_subtitle_span{ QStringLiteral("first") } } };
	track.add(first);
	QCOMPARE(words_at(track, 100 * SECOND), QStringLiteral("first"));
	snurra_cue clear;   /* an empty one: the one before ends */
	clear.start_us = 3 * SECOND;
	track.add(clear);
	QCOMPARE(words_at(track, 2 * SECOND), QStringLiteral("first"));
	QCOMPARE(words_at(track, 3 * SECOND), QString());
	QCOMPARE(track.size(), size_t(1));
	/* An open cue added before one already here ends at that one. */
	snurra_cue later;
	later.start_us = 10 * SECOND;
	later.end_us = 11 * SECOND;
	later.lines = { { snurra_subtitle_span{ QStringLiteral("later") } } };
	track.add(later);
	snurra_cue between;
	between.start_us = 8 * SECOND;
	between.lines = { { snurra_subtitle_span{ QStringLiteral("between") } } };
	track.add(between);
	QCOMPARE(words_at(track, 9 * SECOND), QStringLiteral("between"));
	QCOMPARE(words_at(track, 10 * SECOND), QStringLiteral("later"));
}

void subtitles_test::a_cue_read_again_is_not_doubled() {
	snurra_subtitles track(QStringLiteral("again"));
	for (int pass = 0; pass < 3; ++pass)
		for (snurra_cue &cue : snurra_read_srt(SRT)) track.add(std::move(cue));
	QCOMPARE(track.size(), size_t(2));
	QCOMPARE(words_at(track, SECOND), QStringLiteral("one"));
}

void subtitles_test::the_srt_beside_a_video_is_found() {
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	for (const char *name : { "film.mkv", "film.srt", "film.en.srt", "film.sv.SRT", "other.srt", "film2.srt" }) {
		QFile file(dir.filePath(QString::fromLatin1(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
	}
	const QStringList found = snurra_srt_beside(dir.filePath(QStringLiteral("film.mkv")));
	QCOMPARE(found, (QStringList{ dir.filePath(QStringLiteral("film.srt")), dir.filePath(QStringLiteral("film.en.srt")),
	                              dir.filePath(QStringLiteral("film.sv.SRT")) }));
}

/* Three seconds of picture and tone, 64x48, with `more` arguments for
 * the subtitle inputs and codecs. */
bool subtitles_test::make_video(const QString &name, const QStringList &more) {
	QStringList args{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"),
		          QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc=s=64x48:r=25:d=3"),
		          QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=440:d=3") };
	args << more << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p") << m_dir.filePath(name);
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, args);
	return ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0;
}

void subtitles_test::an_embedded_stream_is_read_as_the_picture_passes() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QFile srt(m_dir.filePath(QStringLiteral("embed.srt")));
	QVERIFY(srt.open(QIODevice::WriteOnly));
	srt.write("1\n00:00:00,500 --> 00:00:01,500\n<i>one</i>\n\n2\n00:00:02,000 --> 00:00:02,800\ntwo\n");
	srt.close();
	struct kind {
		QString name;
		QStringList codec;
	};
	/* Matroska with SubRip and with ASS, MP4 with its own text. */
	const std::vector<kind> kinds{
		{ QStringLiteral("subrip.mkv"), { QStringLiteral("-c:s"), QStringLiteral("srt") } },
		{ QStringLiteral("ass.mkv"), { QStringLiteral("-c:s"), QStringLiteral("ass") } },
		{ QStringLiteral("text.mp4"), { QStringLiteral("-c:s"), QStringLiteral("mov_text") } },
	};
	for (const kind &k : kinds) {
		QVERIFY2(make_video(k.name, QStringList{ QStringLiteral("-i"), srt.fileName(), QStringLiteral("-map"), QStringLiteral("0:v"),
		                                         QStringLiteral("-map"), QStringLiteral("1:a"), QStringLiteral("-map"),
		                                         QStringLiteral("2:s"), QStringLiteral("-metadata:s:s:0"),
		                                         QStringLiteral("language=swe") }
		                                        << k.codec),
		         qPrintable(k.name));
		snurra_video video(m_dir.filePath(k.name));
		QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
		QVERIFY(video.has_video());
		const auto tracks = video.subtitle_tracks();
		QCOMPARE(tracks.size(), size_t(1));
		QVERIFY2(tracks[0]->name().contains(QLatin1String("swe")), qPrintable(tracks[0]->name()));
		/* Walk the picture through the file, as a screen would. */
		for (int64_t t = 0; t <= 3 * SECOND; t += 40000) {
			video.frame_at(t);
			QTest::qWait(2);
		}
		QTRY_COMPARE_WITH_TIMEOUT(tracks[0]->size(), size_t(2), 3000);
		QCOMPARE(words_at(*tracks[0], SECOND), QStringLiteral("one"));
		QVERIFY2(tracks[0]->at(SECOND).front().lines[0][0].italic, qPrintable(k.name));
		QCOMPARE(words_at(*tracks[0], 2400000), QStringLiteral("two"));
		QCOMPARE(words_at(*tracks[0], 1700000), QString());
		QCOMPARE(words_at(*tracks[0], 2900000), QString());
	}
}

namespace {

/*
 * A Blu-ray subtitle stream (PGS, a .sup), written by hand since FFmpeg
 * cannot encode text into pictures: on a 64x48 frame, a white box 48x10
 * at (8, 30) from 1 s, cleared at 2 s. Each segment: "PG", its time at
 * 90 kHz twice, its kind, its length, then what it says.
 */
QByteArray pgs_stream() {
	QByteArray out;
	auto u8 = [](QByteArray &to, int v) { to.append(char(v & 0xff)); };
	auto u16 = [&u8](QByteArray &to, int v) {
		u8(to, v >> 8);
		u8(to, v);
	};
	auto segment = [&](uint32_t pts, int kind, const QByteArray &body) {
		out.append("PG");
		for (int shift = 24; shift >= 0; shift -= 8) u8(out, int(pts >> shift));
		for (int i = 0; i < 4; ++i) u8(out, 0);
		u8(out, kind);
		u16(out, int(body.size()));
		out.append(body);
	};
	auto composition = [&](uint32_t pts, int number, bool shown) {
		QByteArray pcs;
		u16(pcs, 64);
		u16(pcs, 48);
		u8(pcs, 0x10);                  /* frame rate */
		u16(pcs, number);
		u8(pcs, shown ? 0x80 : 0x00);   /* an epoch's start, or normal */
		u8(pcs, 0);                     /* no palette-only update */
		u8(pcs, 0);                     /* palette 0 */
		u8(pcs, shown ? 1 : 0);         /* objects shown */
		if (shown) {
			u16(pcs, 0);   /* object 0 */
			u8(pcs, 0);    /* window 0 */
			u8(pcs, 0);    /* not cropped */
			u16(pcs, 8);
			u16(pcs, 30);
		}
		segment(pts, 0x16, pcs);
		QByteArray wds;
		u8(wds, 1);
		u8(wds, 0);
		u16(wds, 8);
		u16(wds, 30);
		u16(wds, 48);
		u16(wds, 10);
		segment(pts, 0x17, wds);
	};
	constexpr uint32_t SHOW = 90000;
	constexpr uint32_t CLEAR = 180000;
	/* Nothing at 0: ffmpeg starts each input at zero, and would move the
	 * box there. */
	composition(0, 0, false);
	segment(0, 0x80, QByteArray());
	composition(SHOW, 1, true);
	QByteArray pds;
	u8(pds, 0);   /* palette 0, version 0 */
	u8(pds, 0);
	for (int v : { 1, 235, 128, 128, 255 }) u8(pds, v);   /* entry 1: white, opaque */
	segment(SHOW, 0x14, pds);
	QByteArray rle;
	for (int y = 0; y < 10; ++y) {
		/* 48 pixels of colour 1, then the line's end. */
		for (int v : { 0x00, 0x80 | 48, 0x01, 0x00, 0x00 }) u8(rle, v);
	}
	QByteArray ods;
	u16(ods, 0);    /* object 0 */
	u8(ods, 0);     /* version */
	u8(ods, 0xc0);  /* first and last of it */
	const int length = int(rle.size()) + 4;
	u8(ods, length >> 16);
	u16(ods, length);
	u16(ods, 48);
	u16(ods, 10);
	ods.append(rle);
	segment(SHOW, 0x15, ods);
	segment(SHOW, 0x80, QByteArray());
	composition(CLEAR, 2, false);
	segment(CLEAR, 0x80, QByteArray());
	return out;
}

}

void subtitles_test::a_blu_ray_picture_subtitle_is_shown_where_it_was_placed() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QFile sup(m_dir.filePath(QStringLiteral("box.sup")));
	QVERIFY(sup.open(QIODevice::WriteOnly));
	sup.write(pgs_stream());
	sup.close();
	QVERIFY(make_video(QStringLiteral("pgs.mkv"), { QStringLiteral("-i"), sup.fileName(), QStringLiteral("-map"), QStringLiteral("0:v"),
	                                                QStringLiteral("-map"), QStringLiteral("1:a"), QStringLiteral("-map"),
	                                                QStringLiteral("2:s"), QStringLiteral("-c:s"), QStringLiteral("copy") }));
	snurra_video video(m_dir.filePath(QStringLiteral("pgs.mkv")));
	QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
	const auto tracks = video.subtitle_tracks();
	QCOMPARE(tracks.size(), size_t(1));
	for (int64_t t = 0; t <= 3 * SECOND; t += 40000) {
		video.frame_at(t);
		QTest::qWait(2);
	}
	QTRY_VERIFY_WITH_TIMEOUT(!tracks[0]->at(1500000).empty(), 3000);
	QVERIFY(tracks[0]->at(900000).empty());
	/* Its end is a packet of its own, read after the picture. */
	QTRY_VERIFY_WITH_TIMEOUT(tracks[0]->at(2100000).empty(), 3000);
	const snurra_cue cue = tracks[0]->at(1500000).front();
	QVERIFY(cue.lines.empty());
	QCOMPARE(cue.image.size(), QSize(48, 10));
	const QRgb middle = cue.image.pixel(24, 5);
	QVERIFY2(qAlpha(middle) == 255 && qRed(middle) > 240 && qGreen(middle) > 240 && qBlue(middle) > 240,
	         qPrintable(QString::number(middle, 16)));
	QCOMPARE(cue.place.x(), 8.0 / 64);
	QCOMPARE(cue.place.y(), 30.0 / 48);
	QCOMPARE(cue.place.width(), 48.0 / 64);
	QCOMPARE(cue.place.height(), 10.0 / 48);
}

/* A key frame each second, and a line from 1.5 s to 5.5 s: a seek to
 * 4.5 s lands on the key frame at 4 s, after the line began. */
void subtitles_test::a_seek_into_a_line_shows_that_line() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QFile srt(m_dir.filePath(QStringLiteral("long.srt")));
	QVERIFY(srt.open(QIODevice::WriteOnly));
	srt.write("1\n00:00:01,500 --> 00:00:05,500\nthe long line\n\n2\n00:00:06,000 --> 00:00:06,500\nlast\n");
	srt.close();
	QStringList args{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
		          QStringLiteral("-i"), QStringLiteral("testsrc=s=64x48:r=25:d=7"), QStringLiteral("-f"), QStringLiteral("lavfi"),
		          QStringLiteral("-i"), QStringLiteral("sine=f=440:d=7"), QStringLiteral("-i"), srt.fileName(),
		          QStringLiteral("-map"), QStringLiteral("0:v"), QStringLiteral("-map"), QStringLiteral("1:a"), QStringLiteral("-map"),
		          QStringLiteral("2:s"), QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-g"), QStringLiteral("25"),
		          QStringLiteral("-keyint_min"), QStringLiteral("25"), QStringLiteral("-c:s"), QStringLiteral("srt"),
		          QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), m_dir.filePath(QStringLiteral("seek.mkv")) };
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, args);
	QVERIFY(ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0);

	snurra_video video(m_dir.filePath(QStringLiteral("seek.mkv")));
	QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
	const auto tracks = video.subtitle_tracks();
	QCOMPARE(tracks.size(), size_t(1));
	/* Straight to 4.5 s, as a jump or a click on the position does. */
	QTRY_VERIFY_WITH_TIMEOUT(video.frame_at(4500000).pts_us >= 4400000, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(words_at(*tracks[0], 4500000), QStringLiteral("the long line"), 2000);
	/* And again, back and on, the second reader used twice. */
	QTRY_VERIFY_WITH_TIMEOUT(video.frame_at(500000).pts_us >= 400000, 5000);
	QTRY_VERIFY_WITH_TIMEOUT(video.frame_at(6200000).pts_us >= 6100000, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(words_at(*tracks[0], 6200000), QStringLiteral("last"), 2000);
	QCOMPARE(tracks[0]->size(), size_t(2));
}

void subtitles_test::a_tile_shows_the_words_heard_and_v_and_j_change_them() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	/* An embedded track, named, and a .srt beside the file, which comes
	 * first and shows from the start. Cues long enough to be seen. */
	QFile inside(m_dir.filePath(QStringLiteral("inside.srt")));
	QVERIFY(inside.open(QIODevice::WriteOnly));
	inside.write("1\n00:00:00,000 --> 00:00:03,000\nfrom inside\n");
	inside.close();
	QVERIFY(make_video(QStringLiteral("film.mkv"),
	                   { QStringLiteral("-i"), inside.fileName(), QStringLiteral("-map"), QStringLiteral("0:v"),
	                     QStringLiteral("-map"), QStringLiteral("1:a"), QStringLiteral("-map"), QStringLiteral("2:s"),
	                     QStringLiteral("-c:s"), QStringLiteral("srt"), QStringLiteral("-metadata:s:s:0"),
	                     QStringLiteral("title=Inside") }));
	QFile beside(m_dir.filePath(QStringLiteral("film.srt")));
	QVERIFY(beside.open(QIODevice::WriteOnly));
	beside.write("1\n00:00:00,000 --> 00:00:03,000\nfrom beside\n");
	beside.close();

	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(QStringLiteral("film.mkv"));
	state.playing = true;
	state.controls = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QWidget *view = nullptr;
	for (QWidget *child : tile->drawer_above()->findChildren<QWidget *>())
		if (child->accessibleName() == QLatin1String("Video")) view = child;
	QVERIFY(view);
	QCOMPARE(tile->subtitles_name(), QStringLiteral("film.srt"));
	QTRY_COMPARE_WITH_TIMEOUT(view->property("subtitle").toString(), QStringLiteral("from beside"), 2000);

	QTest::keyClick(&node, Qt::Key_V);
	QCOMPARE(tile->subtitles_name(), QString());
	QCOMPARE(view->property("notice").toString(), QStringLiteral("Subtitles off"));
	QTRY_COMPARE_WITH_TIMEOUT(view->property("subtitle").toString(), QString(), 1000);
	QTest::keyClick(&node, Qt::Key_V);
	QCOMPARE(tile->subtitles_name(), QStringLiteral("film.srt"));

	QTest::keyClick(&node, Qt::Key_J);
	QCOMPARE(tile->subtitles_name(), QStringLiteral("Inside"));
	QCOMPARE(view->property("notice").toString(), QStringLiteral("Subtitles: Inside"));
	QTRY_COMPARE_WITH_TIMEOUT(view->property("subtitle").toString(), QStringLiteral("from inside"), 2000);
	QTest::keyClick(&node, Qt::Key_J);
	QCOMPARE(tile->subtitles_name(), QString());
	QTRY_COMPARE_WITH_TIMEOUT(view->property("subtitle").toString(), QString(), 1000);
	QTest::keyClick(&node, Qt::Key_J);
	QCOMPARE(tile->subtitles_name(), QStringLiteral("film.srt"));

	/* x: later by a tenth each. At the start, the line from 0 s now waits
	 * half a second; z takes it back. */
	tile->request_playing(false);
	tile->seek_by(-60 * SECOND);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->position_at(snurra_clock_us()) < 1000, 3000);
	for (int i = 0; i < 5; ++i) QTest::keyClick(&node, Qt::Key_X);
	QCOMPARE(tile->subtitle_delay(), 500000);
	QCOMPARE(view->property("notice").toString(), QStringLiteral("Subtitle delay: 0.5 s"));
	QTRY_COMPARE_WITH_TIMEOUT(view->property("subtitle").toString(), QString(), 1000);
	for (int i = 0; i < 5; ++i) QTest::keyClick(&node, Qt::Key_Z);
	QCOMPARE(tile->subtitle_delay(), 0);
	QTRY_COMPARE_WITH_TIMEOUT(view->property("subtitle").toString(), QStringLiteral("from beside"), 1000);
}

/* embed.h 2: a host playing bytes hands over the .srt it fetched from
 * beside the remote file; it is offered first, before what the file
 * carries, and shown. */
void subtitles_test::a_hosts_subtitle_file_comes_first_for_its_bytes() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QFile inside(m_dir.filePath(QStringLiteral("carried.srt")));
	QVERIFY(inside.open(QIODevice::WriteOnly));
	inside.write("1\n00:00:00,000 --> 00:00:03,000\ncarried\n");
	inside.close();
	QVERIFY(make_video(QStringLiteral("remote.mkv"),
	                   { QStringLiteral("-i"), inside.fileName(), QStringLiteral("-map"), QStringLiteral("0:v"),
	                     QStringLiteral("-map"), QStringLiteral("1:a"), QStringLiteral("-map"), QStringLiteral("2:s"),
	                     QStringLiteral("-c:s"), QStringLiteral("srt") }));
	QTemporaryDir fetched;
	QVERIFY(fetched.isValid());
	QFile srt(fetched.filePath(QStringLiteral("remote.en.srt")));
	QVERIFY(srt.open(QIODevice::WriteOnly));
	srt.write("1\n00:00:00,000 --> 00:00:03,000\nfetched\n");
	srt.close();
	QFile film(m_dir.filePath(QStringLiteral("remote.mkv")));
	QVERIFY(film.open(QIODevice::ReadOnly));
	auto bytes = std::make_shared<memory_bytes>(film.readAll());
	bytes->arrive(0, bytes->size());

	snurra_player player;
	player.resize(400, 300);
	player.show();
	snurra_media media;
	media.name = QStringLiteral("remote.mkv");
	media.bytes = bytes;
	media.subtitles = { srt.fileName() };
	QVERIFY(player.open(media));
	snurra_tile *tile = player.findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_COMPARE_WITH_TIMEOUT(tile->subtitles_name(), QStringLiteral("remote.en.srt"), 5000);
	tile->next_subtitles();
	QCOMPARE(tile->subtitles_name(), QStringLiteral("track 1"));
}

/*
 * LRC as it is found: tags of other kinds skipped, two times before one
 * line (a chorus), an empty line ending the one before, the enhanced
 * form's words, and [offset:]. A line is shown through a gap of under two
 * seconds, and not after one.
 */
void subtitles_test::lrc_lines_and_words_read_as_people_write_them() {
	const QByteArray file = "[ar:Somebody]\r\n[ti:A song]\r\n"
	                        "[00:01.00]First line\r\n"
	                        "[00:04.50]<00:04.50>Two <00:05.00>words <00:05.80>\r\n"
	                        "[00:12.00][00:20.00]The chorus\r\n"
	                        "[00:15.00]\r\n";
	const snurra_lyrics lyrics = snurra_read_lrc(file);
	QCOMPARE(int(lyrics.lines.size()), 4);
	QCOMPARE(lyrics.lines[0].text, QStringLiteral("First line"));
	QCOMPARE(lyrics.lines[0].end_us, int64_t(4500000));
	QCOMPARE(lyrics.lines[1].text, QStringLiteral("Two words"));
	QCOMPARE(int(lyrics.lines[1].words.size()), 2);
	QCOMPARE(lyrics.lines[1].words[1].start_us, int64_t(5000000));
	QCOMPARE(lyrics.lines[1].words[1].end_us, int64_t(5800000));
	QCOMPARE(lyrics.lines[1].end_us, int64_t(5800000));
	QCOMPARE(lyrics.lines[2].text, QStringLiteral("The chorus"));
	QCOMPARE(lyrics.lines[2].end_us, int64_t(15000000));
	QCOMPARE(lyrics.lines[3].start_us, int64_t(20000000));
	/* Through 4.5 s, a gap of none; after "words", six seconds of none. */
	QCOMPARE(lyrics.line_at(2000000), 0);
	QCOMPARE(lyrics.line_at(5500000), 1);
	QCOMPARE(lyrics.line_at(8000000), -1);
	QCOMPARE(lyrics.line_after(8000000), 2);
	QCOMPARE(lyrics.line_at(500000), -1);
	const snurra_lyrics sooner = snurra_read_lrc("[offset:+500]\n[00:01.00]Early\n");
	QCOMPARE(sooner.lines[0].start_us, int64_t(500000));
	/* Not UTF-8: Latin-1, an e with its accent kept. */
	QCOMPARE(snurra_read_lrc("[00:01.00]caf\xE9\n").lines[0].text, QStringLiteral("café"));
}

void subtitles_test::lyrics_written_read_back_the_same() {
	snurra_lyrics made;
	made.lines.push_back({ 1000000, 2500000, { { 1000000, 1500000, QStringLiteral("Get") }, { 1500000, 2500000, QStringLiteral("up") } }, QStringLiteral("Get up") });
	made.lines.push_back({ 2600000, 4000000, { { 2600000, 4000000, QStringLiteral("stand") } }, QStringLiteral("stand") });
	made.lines.push_back({ 9000000, 10000000, {}, QStringLiteral("untimed words") });
	const QByteArray written = snurra_write_lrc(made);
	/* The gap after "stand" is said as an empty line. */
	QVERIFY2(written.contains("\n[00:04.00]\n"), written.constData());
	const snurra_lyrics read = snurra_read_lrc(written);
	QCOMPARE(read.lines.size(), made.lines.size());
	for (size_t i = 0; i < made.lines.size(); ++i) {
		QCOMPARE(read.lines[i].text, made.lines[i].text);
		QCOMPARE(read.lines[i].start_us, made.lines[i].start_us);
		QCOMPARE(read.lines[i].end_us, made.lines[i].end_us);
		QCOMPARE(read.lines[i].words.size(), made.lines[i].words.size());
		for (size_t w = 0; w < made.lines[i].words.size(); ++w) {
			QCOMPARE(read.lines[i].words[w].start_us, made.lines[i].words[w].start_us);
			QCOMPARE(read.lines[i].words[w].end_us, made.lines[i].words[w].end_us);
		}
	}
}

/*
 * More than one voice at a time, and each word with the hits it is sung
 * with (lyric_hits.h; the holder, 2027-01-01: "front singer and
 * simultaneous chorus/backing ... sub word hits and intensity"): what
 * stands in brackets is a voice of its own, sung meanwhile; a syllable
 * begins at each hit; and all of it is the same once written and read.
 */
void subtitles_test::voices_sing_at_once_and_words_have_their_hits() {
	QCOMPARE(snurra_syllables_of(QStringLiteral("stand")), (std::vector<int>{ 0 }));
	QCOMPARE(snurra_syllables_of(QStringLiteral("love")), (std::vector<int>{ 0 }));
	QCOMPARE(snurra_syllables_of(QStringLiteral("music")), (std::vector<int>{ 0, 2 }));
	QCOMPARE(snurra_syllables_of(QStringLiteral("everybody")).size(), size_t(5));
	QCOMPARE(snurra_syllables_of(QStringLiteral("tsk")), (std::vector<int>{ 0 }));
	QCOMPARE(snurra_syllables_of(QString()), (std::vector<int>{ 0 }));

	const snurra_lyrics whole = snurra_read_lrc("[00:10.00]<00:10.00>feel <00:10.50>the <00:10.80>music <00:11.60>(ooh <00:12.00>yeah) <00:13.00>\n"
	                                            "[00:14.00](all night)\n[00:16.00]no brackets here\n");
	snurra_lyrics split = snurra_split_voices(whole);
	QCOMPARE(split.voices, (QStringList{ QStringLiteral("lead"), QStringLiteral("backing") }));
	QCOMPARE(split.lines.size(), size_t(4));
	QCOMPARE(split.lines[0].text, QStringLiteral("feel the music"));
	QCOMPARE(split.lines[1].text, QStringLiteral("ooh yeah"));
	QCOMPARE(split.lines[1].voice, 1);
	QCOMPARE(split.lines[1].start_us, int64_t(11600000));
	QCOMPARE(split.lines[2].text, QStringLiteral("all night"));
	QCOMPARE(split.lines[2].voice, 1);

	const std::vector<snurra_attack> attacks{ { 10020000, 0.9f }, { 10800000, 1.0f }, { 11200000, 0.5f }, { 11610000, 0.3f }, { 12010000, 0.4f }, { 12500000, 0.6f } };
	snurra_place_hits(split, attacks);
	const snurra_lyric_word &music = split.lines[0].words[2];
	QCOMPARE(music.hits.size(), size_t(2));
	QCOMPARE(music.hits[0].letter, 0);
	QCOMPARE(music.hits[1].letter, 2);
	QCOMPARE(music.hits[1].at_us, int64_t(11200000));
	QCOMPARE(music.hits[1].strength, 0.5f);
	/* Held and pushed again: one syllable, two hits. */
	QCOMPARE(split.lines[1].words[1].hits.size(), size_t(2));
	QCOMPARE(split.lines[1].words[1].hits[1].letter, 0);
	/* A word nobody pushes still begins, softly. */
	QCOMPARE(split.lines[0].words[1].hits.size(), size_t(1));
	QCOMPARE(split.lines[0].words[1].hits[0].at_us, int64_t(10500000));
	/* A line with no words' times has them now, in order and within it. */
	const snurra_lyric_line &last = split.lines[3];
	QCOMPARE(last.words.size(), size_t(3));
	for (size_t i = 0; i < last.words.size(); ++i) {
		QVERIFY(!last.words[i].hits.empty());
		QVERIFY(last.words[i].start_us >= last.start_us && last.words[i].start_us < last.end_us);
		if (i) QVERIFY(last.words[i].start_us > last.words[i - 1].start_us);
	}

	/* With none heard, no slower than spoken, however long it is held. */
	snurra_lyrics held;
	held.lines.push_back({ 1000000, 21000000, { { 1000000, 21000000, QStringLiteral("music"), {} } }, QStringLiteral("music") });
	snurra_place_hits(held, {});
	QCOMPARE(held.lines[0].words[0].hits.size(), size_t(2));
	QVERIFY(held.lines[0].words[0].hits[1].at_us <= 1300000);

	/* The others sing while the lead does. */
	snurra_lyrics both;
	both.voices = { QStringLiteral("lead"), QStringLiteral("backing") };
	both.lines.push_back({ 1000000, 5000000, { { 1000000, 5000000, QStringLiteral("hold"), { { 1000000, 1, 0 } } } }, QStringLiteral("hold") });
	both.lines.push_back({ 2000000, 3000000, { { 2000000, 3000000, QStringLiteral("ooh"), { { 2000000, 0.25f, 0 } } } }, QStringLiteral("ooh"), 1 });
	both.lines.push_back({ 6000000, 7000000, { { 6000000, 7000000, QStringLiteral("on"), {} } }, QStringLiteral("on") });
	QCOMPARE(both.line_at(2500000), 0);
	QCOMPARE(both.line_at(2500000, 1), 1);
	QCOMPARE(both.line_after(1500000), 2);
	QCOMPARE(both.line_at(4900000), 0);
	/* As an .lrc others can read: the voice behind in its own form. */
	const snurra_lyrics shared = snurra_read_lrc(snurra_write_lrc(both));
	QCOMPARE(shared.lines.size(), size_t(3));
	QCOMPARE(shared.lines[1].voice, 1);
	QCOMPARE(shared.lines[1].text, QStringLiteral("ooh"));
	QCOMPARE(shared.lines[1].start_us, int64_t(2000000));
	QCOMPARE(shared.lines[0].end_us, int64_t(5000000));

	for (const snurra_lyrics &one : { split, both }) {
		const QByteArray written = snurra_write_form(snurra_lyrics_form(one, QStringLiteral("mark")));
		snurra_form form;
		QString why, of;
		snurra_lyrics read;
		QVERIFY2(snurra_read_form(written, form, why), qPrintable(why));
		QVERIFY(snurra_lyrics_of_form(form, read, &of));
		QCOMPARE(of, QStringLiteral("mark"));
		QCOMPARE(read.voices, one.voices);
		QCOMPARE(snurra_write_form(snurra_lyrics_form(read, of)), written);
		QCOMPARE(read.lines.size(), one.lines.size());
		for (size_t i = 0; i < read.lines.size(); ++i) QCOMPARE(read.lines[i].text, one.lines[i].text);
	}
	/* From a file anybody may have made. */
	snurra_form odd;
	QString why;
	snurra_lyrics none;
	QVERIFY(snurra_read_form("(lyrics (voice \"lead\" (line 1 2 (\"\" 1 2) (\"a\" -5 1e99 (99 nan 7))) (line) (line 3)) (voice))", odd, why));
	QVERIFY(snurra_lyrics_of_form(odd, none));
	QCOMPARE(none.lines.size(), size_t(1));
	QCOMPARE(none.lines[0].words[0].hits[0].letter, 0);
	QCOMPARE(none.lines[0].words[0].hits[0].strength, 1.0f);
}

/* Heard in the voice itself: bursts of a tone as a voice pushes, of three
 * strengths, over what leaks into a vocals stem between them. */
void subtitles_test::hits_are_heard_where_a_voice_pushes() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("voice.wav"));
	const double at[] = { 1.0, 1.5, 2.25, 4.0, 4.3 }, loud[] = { 1, 0.5, 0.25, 1, 0.5 };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 6, [&](int i) {
			const double t = i / 48000.0;
			double level = 0.001;
			for (int k = 0; k < 5; ++k)
				if (const double ago = t - at[k]; ago >= 0) level = std::max(level, loud[k] * std::min(1.0, ago / 0.015) * std::exp(-ago / 0.08));
			return int(20000 * level * std::sin(2 * M_PI * 220 * t));
		}));
	}
	const std::unique_ptr<snurra_source> source = snurra_open_source(path, 22050, 0);
	QVERIFY(source);
	const std::vector<snurra_attack> attacks = snurra_voice_attacks(*source, 22050);
	QCOMPARE(attacks.size(), size_t(5));
	for (size_t k = 0; k < 5; ++k)
		QVERIFY2(std::abs(double(attacks[k].at_us) / 1e6 - at[k]) < 0.025, qPrintable(QStringLiteral("%1 for %2").arg(double(attacks[k].at_us) / 1e6).arg(at[k])));
	QVERIFY(attacks[0].strength > attacks[1].strength && attacks[1].strength > attacks[2].strength);
	QVERIFY(attacks[3].strength > 0.9f);
}

/* Whisper's JSON, as it wrote it for "Get Up, Stand Up" (2026-12-15),
 * with a segment it doubted as speech and one looping on itself. */
void subtitles_test::whispers_lines_are_lyrics_and_its_doubts_are_not() {
	const QByteArray json = R"({"text": "...", "language": "en", "segments": [
	  {"start": 7.72, "end": 12.82, "text": " Get up, stand up", "no_speech_prob": 0.01, "avg_logprob": -0.2, "compression_ratio": 1.3,
	   "words": [{"word": " Get", "start": 7.72, "end": 8.1}, {"word": " up,", "start": 8.1, "end": 8.6}, {"word": " stand", "start": 9.0, "end": 9.5}, {"word": " up", "start": 9.5, "end": 12.82}]},
	  {"start": 13.0, "end": 15.0, "text": " Thank you.", "no_speech_prob": 0.9, "avg_logprob": -1.4, "compression_ratio": 0.8, "words": [{"word": " Thank", "start": 13.0, "end": 14.0}]},
	  {"start": 16.0, "end": 30.0, "text": " la la la la", "no_speech_prob": 0.1, "avg_logprob": -0.5, "compression_ratio": 3.1, "words": []},
	  {"start": 33.14, "end": 37.76, "text": " Preacher man", "no_speech_prob": 0.02, "avg_logprob": -0.3, "compression_ratio": 1.1,
	   "words": [{"word": " Preacher", "start": 33.14, "end": 34.0}, {"word": " man", "start": 34.0, "end": 37.76}]}]})";
	QString language;
	const snurra_lyrics lyrics = snurra_lyrics_from_whisper(json, &language);
	QCOMPARE(language, QStringLiteral("en"));
	QCOMPARE(int(lyrics.lines.size()), 2);
	QCOMPARE(lyrics.lines[0].text, QStringLiteral("Get up, stand up"));
	QCOMPARE(lyrics.lines[0].words[2].start_us, int64_t(9000000));
	QCOMPARE(lyrics.lines[1].text, QStringLiteral("Preacher man"));
	QCOMPARE(lyrics.lines[1].end_us, int64_t(37760000));
	QVERIFY(snurra_lyrics_from_whisper("not json").empty());
}

/* "Thank you." where nobody sings, and its like (2026-12-20): away; as a
 * song's own line, kept. */
void subtitles_test::only_what_is_sung_is_kept_of_what_whisper_heard() {
	for (const char *filler : { "Thank you.", " Thank you very much. Thank you!", "Thanks for watching!", "We'll be right back.", "We\u2019ll be right back", ".", "...", "You", "Transcription by CastingWords",
	                            "Subtitles by the Amara.org community", "Amen." })
		QVERIFY2(snurra_lyric_filler(QString::fromUtf8(filler)), filler);
	for (const char *sung : { "Thank you for the music", "I want to thank you", "You and I", "We'll be right back where we started from here", "Oh yeah", "Amen brother" })
		QVERIFY2(!snurra_lyric_filler(QString::fromUtf8(sung)), sung);
	auto line = [](double from, double to, const char *text) {
		return snurra_lyric_line{ int64_t(from * 1e6), int64_t(to * 1e6), {}, QString::fromUtf8(text) };
	};
	snurra_lyrics heard;
	heard.lines = { line(1, 2, "Thank you."), line(10, 13, "Hello there"), line(14, 15, "Thank you"), line(16, 18, "Goodbye now"), line(40, 42, "words in a solo"), line(50, 51, "Thank you.") };
	/* A voice from 10 s to 20, and a breath of one at 50. */
	snurra_voice voice;
	voice.known = true;
	voice.over_db = -4;
	for (int i = 0; i < 60 * SNURRA_VOICE_LOOKS; ++i) {
		const double at = double(i) / SNURRA_VOICE_LOOKS;
		voice.level.push_back((at >= 10 && at < 20) || (at >= 50 && at < 51) ? 1.0f : 0.0f);
	}
	QStringList kept;
	for (const snurra_lyric_line &one : snurra_lyrics_sung(heard, voice).lines) kept << one.text;
	QCOMPARE(kept, (QStringList{ "Hello there", "Thank you", "Goodbye now" }));
	voice.over_db = -43;   /* what leaks into the vocals of an instrumental */
	QVERIFY(snurra_lyrics_sung(heard, voice).empty());
	/* Nothing known of the voice: only the filler goes. */
	QCOMPARE(snurra_lyrics_sung(heard, {}).lines.size(), size_t(4));
}

void subtitles_test::lyrics_beside_a_track_come_before_those_made() {
	QTemporaryDir dir;
	QTemporaryDir cache;
	const QByteArray was = qgetenv("SNURRA_CACHE");
	qputenv("SNURRA_CACHE", cache.path().toUtf8());
	auto clean = qScopeGuard([was] { qputenv("SNURRA_CACHE", was); });
	const QString track = dir.filePath(QStringLiteral("song.flac"));
	auto write = [](const QString &path, const QByteArray &data) {
		QFile out(path);
		QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(data);
	};
	write(track, "not really a flac");
	QVERIFY(snurra_lyrics_file(track).isEmpty());
	const QString kept = snurra_lyrics_kept_file(track);
	QVERIFY(kept.startsWith(cache.path() + QStringLiteral("/lyrics/")));
	write(kept, "[re:snurra lyrics 999]\n[00:01.00]made by another version\n");
	QVERIFY2(snurra_lyrics_file(track).isEmpty(), "lyrics of another version given");
	write(kept, "[re:snurra]\n[00:01.00]Thank you.\n");   /* the first, version 1 */
	QVERIFY(snurra_lyrics_file(track).isEmpty());
	write(dir.filePath(QStringLiteral("song.lrc")), "[re:snurra lyrics 1]\n[00:01.00]Thank you.\n");   /* and as it wrote them beside it */
	QVERIFY(snurra_lyrics_file(track).isEmpty());
	QCOMPARE(snurra_lyrics_repeat_of(track), -1.0);
	write(kept, "[re:snurra lyrics 2]\n[00:01.00]made here\n");
	QFile::remove(dir.filePath(QStringLiteral("song.lrc")));
	QCOMPARE(snurra_lyrics_file(track), kept);
	write(dir.filePath(QStringLiteral("song.en.srt")), "1\n00:00:01,000 --> 00:00:02,000\nfrom <i>a</i> file\n\n");
	QCOMPARE(snurra_lyrics_file(track), dir.filePath(QStringLiteral("song.en.srt")));
	QCOMPARE(snurra_read_lyrics(snurra_lyrics_file(track)).lines[0].text, QStringLiteral("from a file"));
	write(dir.filePath(QStringLiteral("song.lrc")), "[00:01.00]beside\n");
	QCOMPARE(snurra_lyrics_beside(track), QStringList({ dir.filePath(QStringLiteral("song.lrc")), dir.filePath(QStringLiteral("song.en.srt")) }));
	QCOMPARE(snurra_read_lyrics(snurra_lyrics_file(track)).lines[0].text, QStringLiteral("beside"));
}

int run_subtitles_tests(int argc, char **argv) {
	subtitles_test test;
	return QTest::qExec(&test, argc, argv);
}

/*
 * Found by fuzzing (2026-11-24): a time of twenty digits overflowed the
 * sum in 64 bits, undefined behaviour (seen by UBSan; here it wraps
 * negative and was dropped anyway, so this pins the intent and the
 * sanitizer harness proves the fix). Six digits a field is past any
 * film, so such a cue is dropped as any unreadable one is, and the cue
 * after it is kept.
 */
void subtitles_test::a_srt_time_past_any_film_is_dropped() {
	const std::vector<snurra_cue> cues = snurra_read_srt(
	        "1\n53333333333332802:00:00,000 --> 53333333333332802:00:01,000\nnever\n\n"
	        "2\n999999:00:00,000 --> 999999:00:01,000\nlate\n\n"
	        "3\n00:00:01,000 --> 00:00:02,000\nkept\n");
	QCOMPARE(cues.size(), size_t(2));
	QCOMPARE(words(cues[0]), QStringLiteral("kept"));
	QCOMPARE(cues[1].start_us, qint64(999999) * 3600 * SECOND);
}

/*
 * Found by fuzzing the wire (2026-11-24): a frame whose list of states
 * gave a count past its bytes made Qt's reader reserve 140 GB -- an
 * out-of-memory under ASan, a refused allocation Qt passed over in a plain
 * build. Now such a count marks the frame corrupt and it is dropped, and
 * the next frame arrives. The plain build cannot tell the two apart; the
 * sanitizer harness (project.md) is what proved it.
 */
void subtitles_test::a_wire_frame_counting_past_its_bytes_is_refused() {
	/* As the fuzzer gave it, its two whole frames: an empty one, then
	 * one of 29 bytes. */
	QByteArray buffer = QByteArray::fromBase64("AAAAAAAAAB0dHR0dHR0dHR0dAAAAAAAAAAAAAADUAAAAAAAAAAAAAAAAAAA=").left(37);
	snurra_wire::message m;
	m.type = snurra_wire::STATUS;
	m.states << snurra_tile_state{};
	buffer += snurra_wire::encode(m);
	const QList<snurra_wire::message> found = snurra_wire::decode(buffer);
	QCOMPARE(found.size(), 1);
	QCOMPARE(found.at(0).type, snurra_wire::STATUS);
	QCOMPARE(found.at(0).states.size(), 1);
}

#include "subtitles_test.moc"
