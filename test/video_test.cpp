/*
 * The picture's timing (project.md sec 3b: the drawer that opens upward;
 * the holder: codecs come with tests of how they keep time). Short videos
 * whose frame N is grey at a level that names N modulo 16, made with the
 * ffmpeg command-line tool in several codecs -- B-frames reordered, intra
 * only, a container that starts the picture after the sound -- read back
 * through snurra_video: at every time asked, the frame a screen shows
 * then, by its time and by its picture, and never one from the future,
 * forward, after a seek back and after a jump ahead.
 */
#include <QDir>
#include <QProcessEnvironment>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QTcpServer>

#include <atomic>
#include <functional>
#include <thread>
#include <QTcpSocket>
#include <QSignalSpy>
#include <QDataStream>
#include <QLabel>
#include <QSlider>
#include <QMimeData>
#include <QAbstractItemModel>
#include <QTreeView>
#include <QScrollBar>
#include <QToolButton>
#include <QMenu>
#include <QMessageBox>
#include <QMutex>
#include <QPushButton>
#include <QProcess>
#include <QScopeGuard>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QFile>
#include <QDateTime>
#include <QFileInfo>
#include <QtEndian>
#include <cstring>
#include <QtTest>
#include <QDBusConnection>
#include <QDBusObjectPath>

#include <algorithm>
#include <cmath>
#include <vector>

#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/embed.h"
#include "snurra/library.h"
#include "snurra/separate.h"
#include "snurra/stem_sum.h"
#include "snurra/stems_cache.h"
#include "snurra/stems_upkeep.h"
#include "snurra/app_state.h"
#include "snurra/scanner.h"
#include "snurra/node.h"
#include "snurra/peaks.h"
#include "snurra/beats.h"
#include "snurra/bytes_input.h"
#include "snurra/source.h"

extern "C" {
#include <libavformat/avformat.h>
}
#include "snurra/tile.h"
#include "snurra/video.h"
#if SNURRA_GL
#include "snurra/video_gl.h"
#endif
#include "test_bytes.h"

namespace {

/* The index a picture says: frame n is made grey at (n % 16) * 12 + 24. */
int index_of(const QImage &image) {
	/* Limited range: RGB = (Y - 16) * 255 / 219, about. */
	const double y = qRed(image.pixel(image.width() / 2, image.height() / 2)) * 219.0 / 255.0 + 16;
	return int(std::lround((y - 24) / 12));
}

}

class video_test : public QObject {
	Q_OBJECT

private slots:
	void initTestCase();
	void every_codec_shows_the_frame_of_its_time_data();
	void every_codec_shows_the_frame_of_its_time();
	void a_track_without_a_picture_has_no_video();
	void a_window_shows_one_picture_mixed_through_a_crossfade();
	void the_video_drawer_opens_upward_and_shows_what_is_heard();
	void a_film_window_widened_stays_on_the_screen();
	void full_screen_asked_before_the_picture_comes_with_it();
	void a_paused_picture_is_made_again_full_screen();
	void a_4k_frame_is_made_within_its_budget();
	void a_period_steps_one_frame_on_paused();
	void plus_and_minus_move_the_picture_against_the_sound();
	void less_and_greater_step_along_the_train();
	void the_full_screen_picture_takes_the_players_keys();
	void a_url_plays_with_its_picture();
	void an_https_address_goes_by_the_way_given();
	void a_live_stream_counts_up_and_does_not_seek();
	void a_films_sound_can_come_from_a_file_of_its_own();
	void a_film_holds_the_portals_inhibit_while_it_plays();
	void a_desktops_player_controls_play_and_pause_it();
	void a_url_that_never_answers_lets_the_window_close();
	void an_hls_stream_plays_and_seeks_data();
	void an_hls_stream_plays_and_seeks();
	void a_picture_from_bytes_is_the_files_picture();
	void a_picture_without_sound_is_not_a_failure();
	void a_picture_is_shown_at_its_meant_shape_and_turn();
	void a_films_other_sound_track_plays_from_where_it_is();
	void a_stem_file_is_a_stack_of_its_stems();
	void a_stem_file_names_its_own_stems();
	void a_plain_track_is_separated_into_its_stems_once();
	void stems_are_kept_beside_the_track_and_go_with_its_folder();
	void stems_are_written_off_the_thread_that_separates();
	void stems_beside_are_written_under_a_name_of_their_own();
	void stems_in_the_cache_are_found_again_by_their_sound();
	void stems_in_the_cache_are_removed_only_at_a_press();
	void stems_are_removed_by_the_upkeep_only_once_replaced();
	void stems_add_up_to_their_tune_or_are_not_kept();
	void stems_upkeep_runs_once_a_day_and_only_while_quiet();
	void stems_out_of_date_are_made_again_and_then_replaced();
	void a_files_waveform_is_kept_until_it_changes();
	void a_cover_pictures_title_is_not_the_tracks();
	void colours_are_ffmpegs_own_data();
	void colours_are_ffmpegs_own();
	void planes_carry_ffmpegs_colours_data();
	void planes_carry_ffmpegs_colours();
	void a_full_screen_button_shows_while_the_pointer_moves();
	void a_picture_is_made_as_wide_as_it_is_shown();
	void a_local_films_srt_is_found_when_its_bytes_are_given();
	void a_dj_decks_film_starts_with_its_picture_closed();
	void a_picture_made_small_is_averaged_not_picked();
	void a_skip_shows_the_frame_heard_not_one_behind();
	void a_far_target_while_on_the_way_is_a_new_seek();
	void the_library_shows_a_files_own_title_and_artist();
	void a_large_library_lists_and_is_tagged_without_remaking_the_list();
	void kinds_no_type_database_knows_are_listed_where_ffmpeg_plays_them();
	void a_crate_lists_the_tunes_put_in_it();
	void a_mixs_chapters_are_its_tracklist();
	void a_mix_loaded_with_its_length_shows_its_tracklist();

private:
	bool make(const QString &name, const QStringList &video_args, double offset);
	std::vector<int64_t> frame_times(const QString &name);
	QTemporaryDir m_dir;
	QString m_ffmpeg;
	QString m_ffprobe;
};

void video_test::initTestCase() {
	QVERIFY(m_dir.isValid());
	m_ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	m_ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
	qputenv("SNURRA_OUTPUT", "null");   /* paced by the clock, no device */
}

/*
 * When each picture is shown, in microseconds of the track, as a second
 * tool reads the file: ffprobe's time for every video frame, less the
 * sound's start -- the zero a deck counts from. In time order; frame n of
 * that order is the n-th made, and carries its grey.
 */
std::vector<int64_t> video_test::frame_times(const QString &name) {
	auto probe = [this, &name](const QStringList &what) {
		QProcess ffprobe;
		ffprobe.start(m_ffprobe, QStringList{ QStringLiteral("-v"), QStringLiteral("error") } << what
		                                 << QStringLiteral("-of") << QStringLiteral("csv=p=0") << m_dir.filePath(name));
		ffprobe.waitForFinished(30000);
		return QString::fromLatin1(ffprobe.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
	};
	const QStringList audio = probe({ QStringLiteral("-select_streams"), QStringLiteral("a:0"), QStringLiteral("-show_entries"),
	                                  QStringLiteral("stream=start_time") });
	/* The first field: a frame with side data has more after a comma. */
	auto seconds = [](const QString &line) { return line.section(QLatin1Char(','), 0, 0).trimmed().toDouble(); };
	const double zero = audio.isEmpty() ? 0 : seconds(audio.first());
	std::vector<int64_t> times;
	for (const QString &line : probe({ QStringLiteral("-select_streams"), QStringLiteral("v:0"), QStringLiteral("-show_entries"),
	                                   QStringLiteral("frame=best_effort_timestamp_time") }))
		times.push_back(std::llround((seconds(line) - zero) * 1e6));
	std::sort(times.begin(), times.end());
	return times;
}

/* Three seconds, 64x48 at 25 a second, with a tone; the picture `offset`
 * seconds after the sound. */
bool video_test::make(const QString &name, const QStringList &video_args, double offset) {
	QStringList args{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y") };
	if (offset > 0) args << QStringLiteral("-itsoffset") << QString::number(offset);
	args << QStringLiteral("-f") << QStringLiteral("lavfi") << QStringLiteral("-i")
	     << QStringLiteral("nullsrc=s=64x48:r=25:d=3,geq=lum='mod(N\\,16)*12+24':cb=128:cr=128")
	     << QStringLiteral("-f") << QStringLiteral("lavfi") << QStringLiteral("-i")
	     << QStringLiteral("sine=f=440:d=3") << video_args;
	/* 8-bit 4:2:0 unless the codec's row says otherwise (10-bit). */
	if (!video_args.contains(QStringLiteral("-pix_fmt"))) args << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p");
	args << m_dir.filePath(name);
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, args);
	return ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0;
}

void video_test::every_codec_shows_the_frame_of_its_time_data() {
	QTest::addColumn<QString>("name");
	QTest::addColumn<QStringList>("video");
	QTest::addColumn<double>("offset");
	const QString c = QStringLiteral("-c:v");
	QTest::newRow("h264, B-frames") << QStringLiteral("h264.mp4")
	                                << QStringList{ c, QStringLiteral("libx264"), QStringLiteral("-bf"), QStringLiteral("3"),
	                                                QStringLiteral("-g"), QStringLiteral("25") }
	                                << 0.0;
	QTest::newRow("h264, picture 0.2 s late") << QStringLiteral("late.mp4")
	                                          << QStringList{ c, QStringLiteral("libx264"), QStringLiteral("-bf"),
	                                                          QStringLiteral("3"), QStringLiteral("-g"), QStringLiteral("25") }
	                                          << 0.2;
	QTest::newRow("mpeg4") << QStringLiteral("mpeg4.mkv") << QStringList{ c, QStringLiteral("mpeg4"), QStringLiteral("-q:v"), QStringLiteral("2") }
	                       << 0.0;
	QTest::newRow("vp9, opus") << QStringLiteral("vp9.webm")
	                           << QStringList{ c, QStringLiteral("libvpx-vp9"), QStringLiteral("-crf"), QStringLiteral("10"),
	                                           QStringLiteral("-b:v"), QStringLiteral("0"), QStringLiteral("-c:a"),
	                                           QStringLiteral("libopus") }
	                           << 0.0;
	QTest::newRow("h265, 10-bit") << QStringLiteral("hevc10.mkv")
	                              << QStringList{ c, QStringLiteral("libx265"), QStringLiteral("-pix_fmt"),
	                                              QStringLiteral("yuv420p10le"), QStringLiteral("-x265-params"),
	                                              QStringLiteral("log-level=error") }
	                              << 0.0;
	QTest::newRow("av1, 10-bit") << QStringLiteral("av1.mkv")
	                             /* libaom: SVT-AV1 refuses a picture under 64 high */
	                             << QStringList{ c, QStringLiteral("libaom-av1"), QStringLiteral("-pix_fmt"),
	                                             QStringLiteral("yuv420p10le"), QStringLiteral("-cpu-used"), QStringLiteral("8") }
	                             << 0.0;
	QTest::newRow("qtrle, rgb") << QStringLiteral("qtrle.mov")
	                            << QStringList{ c, QStringLiteral("qtrle"), QStringLiteral("-pix_fmt"), QStringLiteral("rgb24") }
	                            << 0.0;
	QTest::newRow("png, rgb") << QStringLiteral("png.mkv")
	                          << QStringList{ c, QStringLiteral("png"), QStringLiteral("-pix_fmt"), QStringLiteral("rgb24") }
	                          << 0.0;
	/* FFmpeg's GIF decoder hands over BGRA, not its palette: a paletted
	 * PNG is what comes through as a palette, and a grey one as grey. */
	QTest::newRow("png, palette") << QStringLiteral("pal.mkv")
	                              << QStringList{ QStringLiteral("-vf"),
	                                              QStringLiteral("split[a][b];[a]palettegen[p];[b][p]paletteuse"), c,
	                                              QStringLiteral("png"), QStringLiteral("-pix_fmt"), QStringLiteral("pal8") }
	                              << 0.0;
	QTest::newRow("png, grey") << QStringLiteral("grey.mkv")
	                           << QStringList{ c, QStringLiteral("png"), QStringLiteral("-pix_fmt"), QStringLiteral("gray") }
	                           << 0.0;
	QTest::newRow("gif, bgra") << QStringLiteral("anim.gif")
	                              /* Its palette made from its own frames, as a GIF is: FFmpeg's
	                               * fixed one flattens the greys before snurra ever sees them. */
	                              << QStringList{ QStringLiteral("-vf"),
	                                              QStringLiteral("split[a][b];[a]palettegen[p];[b][p]paletteuse"), c,
	                                              QStringLiteral("gif"), QStringLiteral("-pix_fmt"), QStringLiteral("pal8") }
	                              << 0.0;
	QTest::newRow("mjpeg") << QStringLiteral("mjpeg.mkv") << QStringList{ c, QStringLiteral("mjpeg"), QStringLiteral("-q:v"), QStringLiteral("2") }
	                       << 0.0;
}

void video_test::every_codec_shows_the_frame_of_its_time() {
	QFETCH(QString, name);
	QFETCH(QStringList, video);
	QFETCH(double, offset);
	if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) QSKIP("no ffmpeg and ffprobe to make and read the videos with");
	QVERIFY2(make(name, video, offset), "ffmpeg could not make the video");
	const std::vector<int64_t> times = frame_times(name);
	QCOMPARE(int(times.size()), 75);
	/* The late one late by what it was made; the rest within a container's
	 * own small offset (Matroska rounds to a millisecond, Opus primes). */
	QVERIFY2(qAbs(times.front() - int64_t(std::lround(offset * 1e6))) <= 10000,
	         qPrintable(QStringLiteral("the first picture is at %1 us").arg(times.front())));

	snurra_video reader(m_dir.filePath(name));
	QTRY_VERIFY_WITH_TIMEOUT(reader.has_video(), 5000);
	QCOMPARE(reader.size(), QSize(64, 48));

	int checked = 0;
	int future = 0;
	QString wrong;
	/* At `t`, the frame shown is the last whose time is not after t. */
	auto check = [&](int64_t t) {
		if (!wrong.isEmpty()) return;
		const auto after = std::upper_bound(times.begin(), times.end(), t);
		const int n = int(after - times.begin()) - 1;
		const int64_t expected = n < 0 ? INT64_MIN : times[size_t(n)];
		QElapsedTimer waited;
		waited.start();
		snurra_video_frame frame;
		for (;;) {
			frame = reader.frame_at(t);
			if (frame.valid() && frame.pts_us > t) ++future;
			if (expected == INT64_MIN ? !frame.valid() : frame.pts_us == expected) break;
			if (waited.elapsed() > 3000) {
				wrong = QStringLiteral("at %1 us: shown %2, not %3").arg(t).arg(frame.pts_us).arg(expected);
				return;
			}
			QTest::qWait(1);
		}
		if (expected != INT64_MIN) {
			if (index_of(frame.image) != n % 16)
				wrong = QStringLiteral("at %1 us: the picture of frame %2 says %3").arg(t).arg(n).arg(index_of(frame.image));
		}
		++checked;
	};

	for (int64_t t = 0; t < 2950000; t += 13000) check(t);   /* forward, off the frames' grid */
	for (int64_t t : { 2500000, 1000017, 300000, 2000000, 40000, 2900000, 120000 }) check(t);   /* seeks and jumps */
	qInfo("%s: %d times checked, %d frames from the future", qPrintable(name), checked, future);
	QVERIFY2(wrong.isEmpty(), qPrintable(wrong));
	QCOMPARE(future, 0);
}

void video_test::a_track_without_a_picture_has_no_video() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString path = m_dir.filePath(QStringLiteral("tone.flac"));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
	                         QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=440:d=1"), path });
	QVERIFY(ffmpeg.waitForFinished(30000) && ffmpeg.exitCode() == 0);
	std::atomic<int> opened{ -1 };
	snurra_video reader(path);
	reader.set_on_open([&opened](bool has) { opened = has ? 1 : 0; });
	/* Set after the start, so the reader may already have opened. */
	QTRY_VERIFY_WITH_TIMEOUT(opened.load() == 0 || (opened.load() == -1 && !reader.has_video()), 3000);
	QTest::qWait(300);
	QVERIFY(!reader.has_video());
	QVERIFY(!reader.frame_at(500000).valid());
}

/*
 * The drawer (project.md sec 3b): a playing tile of a 4:3 video opens it
 * above its waveform, flush, as tall as the picture at the tile's width;
 * closed and opened again, the tile stays where it was on the screen --
 * the window grows up. While it plays, the frame on screen is the one for
 * what is heard: never ahead of it, never more than one frame behind (the
 * 16 ms it is looked at). Maximized, the picture is full screen; Escape
 * brings it back.
 */
/*
 * One picture to a window (the holder, 2026-11-21: "only one video
 * window, that for now mixes the two videos with an effect if they are
 * in transition"): two films in a train show in one drawer over the
 * window's bar -- the first's while it plays alone, the second's
 * dissolved over it through their crossfade, then the second's alone --
 * and never two drawers at once.
 */
void video_test::a_window_shows_one_picture_mixed_through_a_crossfade() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QVERIFY(make(QStringLiteral("first.mp4"), { QStringLiteral("-c:v"), QStringLiteral("libx264") }, 0));
	QVERIFY(make(QStringLiteral("second.mp4"), { QStringLiteral("-c:v"), QStringLiteral("libx264") }, 0));
	snurra_node node;
	snurra_tile_state one;
	one.source = m_dir.filePath(QStringLiteral("first.mp4"));
	one.playing = true;
	one.controls = true;
	one.position_us = 1000000;
	one.sampled_at_us = snurra_clock_us();
	snurra_tile_state two = one;
	two.source = m_dir.filePath(QStringLiteral("second.mp4"));
	two.position_us = 0;
	two.playing = false;   /* the train starts it, at its moment */
	two.controls = false;
	two.column = 1;
	snurra_tile *a = node.add_tile(one);
	snurra_tile *b = node.add_tile(two);
	node.move(100, 400);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->video_open(), 5000);
	QVERIFY(!b->video_open());
	QWidget *bar = node.findChild<QWidget *>(QStringLiteral("snurra-bar"));
	QVERIFY(bar);
	QTRY_VERIFY_WITH_TIMEOUT(a->drawer_above()->geometry().bottom() < bar->geometry().top(), 2000);
	QWidget *view = nullptr;
	for (QWidget *child : a->drawer_above()->findChildren<QWidget *>())
		if (child->accessibleName() == QLatin1String("Video")) view = child;
	QVERIFY(view);
	double most = 0;
	bool both = false;
	QElapsedTimer waited;
	waited.start();
	while (!b->video_open() && waited.elapsed() < 6000) {
		QTest::qWait(20);
		most = std::max(most, view->property("mix").toDouble());
		both = both || (a->video_open() && b->video_open());
	}
	qInfo("the second dissolved in as far as %.2f", most);
	QVERIFY2(most > 0.2, "the crossfade showed no mix");
	QVERIFY(!both);
	QTRY_VERIFY_WITH_TIMEOUT(b->video_open() && !a->video_open(), 4000);
}

void video_test::the_video_drawer_opens_upward_and_shows_what_is_heard() {
	if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) QSKIP("no ffmpeg and ffprobe");
	const QString name = QStringLiteral("drawer.mp4");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-bf"), QStringLiteral("3") }, 0));
	const std::vector<int64_t> times = frame_times(name);

	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(name);
	state.playing = true;
	state.controls = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.move(100, 400);   /* room above it to grow into */
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QWidget *drawer = tile->drawer_above();
	QTRY_COMPARE_WITH_TIMEOUT(drawer->height(), (drawer->width() - 4) * 48 / 64 + 4, 2000);
	/* On top of the window, over its bar (one picture to a window). */
	QWidget *bar = node.findChild<QWidget *>(QStringLiteral("snurra-bar"));
	QVERIFY(bar);
	QTRY_COMPARE_WITH_TIMEOUT(drawer->geometry().bottom() + 1, bar->geometry().top(), 2000);

	tile->set_video_open(false);
	QTRY_VERIFY_WITH_TIMEOUT(!drawer->isVisible(), 2000);
	QTest::qWait(100);
	const QPoint closed = tile->mapToGlobal(QPoint());
	tile->set_video_open(true);
	QTRY_VERIFY_WITH_TIMEOUT(drawer->isVisible(), 2000);
	QTest::qWait(100);
	QCOMPARE(tile->mapToGlobal(QPoint()), closed);

	QWidget *view = nullptr;
	for (QWidget *child : drawer->findChildren<QWidget *>())
		if (child->accessibleName() == QLatin1String("Video")) view = child;
	QVERIFY(view);
	int same = 0;
	int behind = 0;
	int ahead = 0;
	int worse = 0;
	for (int i = 0; i < 60; ++i) {
		QTest::qWait(23);
		const int64_t heard = snurra_frames_to_us(tile->deck()->position_at(snurra_clock_us()), tile->deck()->rate());
		const int64_t shown = view->property("pts").toLongLong();
		const auto after = std::upper_bound(times.begin(), times.end(), heard);
		const int n = int(after - times.begin()) - 1;
		if (n < 0 || heard > 2900000) continue;
		if (shown == times[size_t(n)]) ++same;
		else if (shown > heard) ++ahead;
		else if (n >= 1 && shown == times[size_t(n - 1)]) ++behind;
		else ++worse;
	}
	qInfo("drawer: the frame heard on screen %d times, one behind %d, ahead %d, further behind %d", same, behind, ahead, worse);
	QCOMPARE(ahead, 0);
	QCOMPARE(worse, 0);
	QVERIFY2(same > behind, "the picture was mostly a frame behind");

	/* mplayer's f, to the window, as a key press. */
	QTest::keyClick(&node, Qt::Key_F);
	QVERIFY2(tile->full_screen(), "f did not show the picture full screen");
	QWidget *full = nullptr;
	QTRY_VERIFY_WITH_TIMEOUT(([&] {
		                         for (QWidget *top : QApplication::topLevelWidgets())
			                         if (top->accessibleName() == QLatin1String("Video") && top->isVisible()) full = top;
		                         return full != nullptr;
	                         }()),
	                         2000);
	QVERIFY(full->isFullScreen() || full->windowState() & Qt::WindowFullScreen);
	QTest::keyClick(full, Qt::Key_Escape);
	QTRY_VERIFY_WITH_TIMEOUT(([&] {
		                         for (QWidget *top : QApplication::topLevelWidgets())
			                         if (top->accessibleName() == QLatin1String("Video") && top->isVisible()) return false;
		                         return true;
	                         }()),
	                         2000);
}

/* Widened, the picture grows the window upward (the tiles stay put):
 * as wide as the screen, a 4:3 picture was taller than it, and the top
 * went off the screen (seen in Xvfb, 2026-12-13). The window stays on the
 * screen, the picture in what room is left, its shape kept. */
void video_test::a_film_window_widened_stays_on_the_screen() {
	if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) QSKIP("no ffmpeg and ffprobe");
	const QString name = QStringLiteral("wide.mp4");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264") }, 0));
	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(name);
	state.controls = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.move(100, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	const QRect room = node.screen()->availableGeometry();
	node.resize(room.width(), node.height());
	QTest::qWait(300);
	QTRY_VERIFY2_WITH_TIMEOUT(room.contains(node.frameGeometry()),
	                          qPrintable(QStringLiteral("window at %1,%2 %3x%4 on a screen %5x%6")
	                                             .arg(node.frameGeometry().x())
	                                             .arg(node.frameGeometry().y())
	                                             .arg(node.frameGeometry().width())
	                                             .arg(node.frameGeometry().height())
	                                             .arg(room.width())
	                                             .arg(room.height())),
	                          3000);
	QVERIFY(tile->drawer_above()->isVisible());
	QVERIFY(tile->drawer_above()->height() < (tile->drawer_above()->width() - 4) * 48 / 64);
}

/* mplayer's -fs: asked for as the tile opens, before its picture has been
 * found, and shown full screen once it is. */
void video_test::full_screen_asked_before_the_picture_comes_with_it() {
	if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) QSKIP("no ffmpeg and ffprobe");
	const QString name = QStringLiteral("full.mp4");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264") }, 0));
	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(name);
	state.controls = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	tile->set_full_screen(true);
	QVERIFY(!tile->video_open());
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->full_screen(), 5000);
	tile->set_full_screen(false);
	QVERIFY(!tile->full_screen());
	/* With the drawer's picture closed, full screen closed by the window
	 * system: no frames go on being made for nobody. */
	tile->set_video_open(false);
	tile->set_full_screen(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->full_screen(), 5000);
	QTimer *frames = tile->findChild<QTimer *>(QStringLiteral("snurra-frames"));
	QVERIFY(frames && frames->isActive());
	QWidget *view = nullptr;
	for (QWidget *top : QApplication::topLevelWidgets())
		/* This film's, not one an earlier test's tile has yet to take down. */
		if (top->accessibleName() == QLatin1String("Video") && top->isVisible() && top->windowTitle().contains(QLatin1String("full")))
			view = top;
	QVERIFY(view);
	QVERIFY(view->close());
	QTRY_VERIFY_WITH_TIMEOUT(!tile->full_screen(), 2000);
	QVERIFY(!frames->isActive());
}

/* Paused, then full screen: the frame shown is made again at the width it
 * is shown, not left at the drawer's, scaled up, until it played. And a
 * jump back gives the last picture until the reader is there, for the
 * screen, not none. */
void video_test::a_paused_picture_is_made_again_full_screen() {
	if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) QSKIP("no ffmpeg and ffprobe");
	const QString film = m_dir.filePath(QStringLiteral("wide.mp4"));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("testsrc2=s=1280x720:r=25:d=4"), QStringLiteral("-c:v"),
	                         QStringLiteral("libx264"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), film });
	QVERIFY(ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0);
	snurra_node node;
	snurra_tile_state state;
	state.source = film;
	state.controls = true;
	state.position_us = 2000000;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.resize(420, 300);
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	/* The drawer on the graphics card too (a window made ready for it,
	 * video_gl.h) draws from the planes: nothing is made small there. */
	QWidget *drawer = nullptr;
	for (QWidget *w : node.findChildren<QWidget *>())
		if (w->accessibleName() == QLatin1String("Video")) drawer = w;
	QVERIFY(drawer);
	const bool drawer_on_card = drawer->property("card").toBool();
	int in_drawer = 0;
	if (!drawer_on_card) {
		QTRY_VERIFY_WITH_TIMEOUT(!tile->picture_now().isNull(), 5000);
		QTest::qWait(500);
		in_drawer = tile->picture_now().width();
		QVERIFY2(in_drawer < 600, qPrintable(QString::number(in_drawer)));
	}
	tile->set_full_screen(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->full_screen(), 5000);
	QWidget *full = nullptr;
	for (QWidget *top : QApplication::topLevelWidgets())
		if (top->accessibleName() == QLatin1String("Video") && top->isVisible()) full = top;
	QVERIFY(full);
	/* On the graphics card, drawn from the frame's planes, at the film's
	 * own size, which the card scales (video_gl.h). */
	if (full->property("card").toBool())
		QTRY_COMPARE_WITH_TIMEOUT(full->property("made").toSize(), QSize(1280, 720), 5000);
	else
		QTRY_VERIFY2_WITH_TIMEOUT(tile->picture_now().width() > in_drawer * 3 / 2, qPrintable(QString::number(tile->picture_now().width())), 5000);
	/* And what the full-screen view shows, not only what it could: the
	 * frame made again has the time of the one shown, and was passed over. */
	if (!drawer_on_card)
		QTRY_VERIFY2_WITH_TIMEOUT(full->property("made").toSize().width() > in_drawer * 3 / 2,
		                          qPrintable(QString::number(full->property("made").toSize().width())), 5000);
	tile->set_full_screen(false);
	tile->seek_by(-2000000);
	if (drawer_on_card) QVERIFY2(tile->frame_now(0).valid(), "a jump back gave no frame while the reader went there");
	else QVERIFY2(!tile->picture_now().isNull(), "a jump back gave no picture while the reader went there");
}

/*
 * What making a frame costs, held to a budget whatever else the machine
 * runs (the holder, 2026-12-22: "performance tests that are somehow
 * independent of load"). Counted in the threads' own processor time, which
 * stands still while they wait, so another program's load hardly moves it;
 * and against a yardstick timed in this thread, in this run -- a table
 * read and a store a pixel, as many pixels -- so a slower or busier
 * machine's caches and memory move both alike. A 4K film shown at
 * 2560x1440, as full screen on the holder's 3440x1440 screen.
 */
void video_test::a_4k_frame_is_made_within_its_budget() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString film = m_dir.filePath(QStringLiteral("4k.mp4"));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("testsrc2=s=3840x2160:r=25:d=3"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
	                         QStringLiteral("-preset"), QStringLiteral("ultrafast"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), film });
	QVERIFY(ffmpeg.waitForFinished(120000) && ffmpeg.exitCode() == 0);
	snurra_video video(film);
	video.set_shown_width(2560);
	QTRY_VERIFY_WITH_TIMEOUT(video.opened() && video.has_video(), 10000);
	/* Asked along, as a player asks: its frames made ahead as they go. The
	 * time asked for waits for them, 20 s at most in all: the budget is of
	 * processor time, and at a load of 116 the wall's 1.4 s made 8. */
	QElapsedTimer waited;
	waited.start();
	for (int64_t at = 0; at < 2800000 && video.converted() < 40; at += 40000) {
		video.frame_at(at);
		do QTest::qWait(20);
		while (video.converted() < at / 40000 / 2 && waited.elapsed() < 20000);
	}
	QVERIFY2(video.converted() >= 20, qPrintable(QString::number(video.converted())));
	const double pixels = 2560.0 * 1440.0;
	const double per_pixel = double(video.convert_ns()) / double(video.converted()) / pixels;
	/* The yardstick: the best of five, as a measure is taken. */
	std::vector<uint8_t> from(size_t(3840) * 2160);
	for (size_t i = 0; i < from.size(); ++i) from[i] = uint8_t(i * 7);
	std::vector<uint32_t> into(static_cast<size_t>(pixels));
	uint32_t table[256];
	for (int i = 0; i < 256; ++i) table[i] = 0xff000000u | uint32_t(i * 65793);
	int64_t yardstick = INT64_MAX;
	for (int turn = 0; turn < 5; ++turn) {
		const int64_t began = snurra_thread_cpu_ns();
		for (int y = 0; y < 1440; ++y) {
			const uint8_t *row = from.data() + size_t(y) * 3 / 2 * 3840;
			uint32_t *out = into.data() + size_t(y) * 2560;
			for (int x = 0; x < 2560; ++x) out[x] = table[row[x * 3 / 2]];
		}
		yardstick = std::min(yardstick, snurra_thread_cpu_ns() - began);
	}
	const double ratio = per_pixel * pixels / double(yardstick);
	qInfo("a 4K frame made at 2560x1440: %.2f ns a pixel of processor time, %.1f times the yardstick's %.2f ms", per_pixel, ratio,
	      double(yardstick) / 1e6);
	QVERIFY2(into[12345] != 0, "the yardstick was not run");
	/* Measured on the ml350, 2026-12-22: by libswscale 4 times the
	 * yardstick, by snurra's own conversion 15; the budget leaves room
	 * for machines and builds, and no room for a step back to before. */
#if SNURRA_SWSCALE
	const double BUDGET = qEnvironmentVariableIsSet("SNURRA_OWN_CONVERSION") ? 20 : 6;
#else
	const double BUDGET = 20;
#endif
	QVERIFY2(ratio < BUDGET, qPrintable(QStringLiteral("%1 times the yardstick, over %2").arg(ratio, 0, 'f', 1).arg(BUDGET)));
}

/* mplayer's .: paused, the frame after the one shown, each time exactly the
 * next a second tool counts in the file -- a playing tile pauses first. */
void video_test::a_period_steps_one_frame_on_paused() {
	if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) QSKIP("no ffmpeg and ffprobe");
	const QString name = QStringLiteral("step.mp4");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-bf"), QStringLiteral("3") }, 0));
	const std::vector<int64_t> times = frame_times(name);
	QVERIFY(times.size() > 20);

	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(name);
	state.playing = true;
	state.controls = true;
	state.position_us = times[10] + 1000;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QWidget *view = nullptr;
	for (QWidget *child : tile->drawer_above()->findChildren<QWidget *>())
		if (child->accessibleName() == QLatin1String("Video")) view = child;
	QVERIFY(view);
	QTest::keyClick(&node, Qt::Key_Period);
	QVERIFY2(!tile->playing(), ". did not pause");
	QTRY_VERIFY_WITH_TIMEOUT(view->property("pts").toLongLong() != INT64_MIN, 2000);
	QTest::qWait(300);   /* the pause, and the step it took, settled */
	for (int step = 0; step < 5; ++step) {
		const int64_t shown = view->property("pts").toLongLong();
		const auto at = std::find(times.begin(), times.end(), shown);
		QVERIFY2(at != times.end() && at + 1 != times.end(), "the frame shown is not one of the file's");
		QTest::keyClick(&node, Qt::Key_Period);
		QTRY_COMPARE_WITH_TIMEOUT(view->property("pts").toLongLong(), *(at + 1), 2000);
		QVERIFY(!tile->playing());
	}
}

/* mplayer's + and -: paused, five presses of + show the frame half a second
 * after what is heard, and the sound stays where it was; - brings it back. */
void video_test::plus_and_minus_move_the_picture_against_the_sound() {
	if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) QSKIP("no ffmpeg and ffprobe");
	const QString name = QStringLiteral("delay.mp4");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264") }, 0));
	const std::vector<int64_t> times = frame_times(name);
	QVERIFY(times.size() > 40);

	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(name);
	state.controls = true;
	state.position_us = times[10] + 1000;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	tile->set_video_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QWidget *view = nullptr;
	for (QWidget *child : tile->drawer_above()->findChildren<QWidget *>())
		if (child->accessibleName() == QLatin1String("Video")) view = child;
	QVERIFY(view);
	QTRY_COMPARE_WITH_TIMEOUT(view->property("pts").toLongLong(), times[10], 3000);
	const qint64 heard = tile->state().position_us;

	/* The frame for a time: the last that begins at or before it. */
	auto frame_for = [&](int64_t us) { return *(std::upper_bound(times.begin(), times.end(), us) - 1); };
	for (int i = 0; i < 5; ++i) QTest::keyClick(&node, Qt::Key_Plus);
	QCOMPARE(tile->sound_delay(), qint64(500000));
	QTRY_COMPARE_WITH_TIMEOUT(view->property("pts").toLongLong(), frame_for(heard + 500000), 3000);
	QCOMPARE(tile->state().position_us, heard);
	for (int i = 0; i < 5; ++i) QTest::keyClick(&node, Qt::Key_Minus);
	QCOMPARE(tile->sound_delay(), qint64(0));
	QTRY_COMPARE_WITH_TIMEOUT(view->property("pts").toLongLong(), times[10], 3000);
}

/* mplayer's < and >: the playlist's previous and next file, here the train's
 * tile -- from its start, the one before stopping; nothing past the last,
 * and before the first, the first's start. */
void video_test::less_and_greater_step_along_the_train() {
	snurra_node node;
	QList<snurra_tile *> tiles;
	for (int column = 0; column < 3; ++column) {
		snurra_tile_state state;
		state.source = m_dir.filePath(QStringLiteral("nothing-%1.flac").arg(column));   /* silence, a minute */
		state.duration_us = 60000000;
		state.controls = column == 0;
		state.playing = column == 0;
		state.column = column;
		state.sampled_at_us = snurra_clock_us();
		tiles << node.add_tile(state);
	}
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(tiles[0]->playing(), 3000);
	QTest::qWait(1500);

	auto only = [&](int playing) {
		for (int i = 0; i < tiles.size(); ++i)
			if (tiles[i]->playing() != (i == playing)) return false;
		return true;
	};
	auto into = [&](int i) { return tiles[i]->state().position_now(); };
	QTest::keyClick(&node, Qt::Key_Greater);
	QTRY_VERIFY_WITH_TIMEOUT(only(1), 3000);
	QVERIFY2(into(1) < 500000, "> did not start the next tile from its start");
	QTest::keyClick(&node, Qt::Key_Greater);
	QTRY_VERIFY_WITH_TIMEOUT(only(2), 3000);
	QTest::keyClick(&node, Qt::Key_Greater);
	QTest::qWait(300);
	QVERIFY2(only(2) && into(2) > 200000, "> past the last moved");
	QTest::keyClick(&node, Qt::Key_Less);
	QTRY_VERIFY_WITH_TIMEOUT(only(1), 3000);
	QTest::keyClick(&node, Qt::Key_Less);
	QTRY_VERIFY_WITH_TIMEOUT(only(0), 3000);
	QTest::qWait(1000);
	QTest::keyClick(&node, Qt::Key_Less);
	QTest::qWait(300);
	QVERIFY(only(0));
	QVERIFY2(into(0) < 800000, "< at the first did not go back to its start");
}

/* Full screen is a window of its own, and every key the player takes must
 * work there too: space pauses, o puts the time over the picture, f comes
 * back. Only Escape did. And the pointer is not left on the film. */
void video_test::the_full_screen_picture_takes_the_players_keys() {
	if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) QSKIP("no ffmpeg and ffprobe");
	const QString name = QStringLiteral("keys.mp4");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264") }, 0));
	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(name);
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	tile->set_full_screen(true);
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->full_screen(), 5000);
	QWidget *full = nullptr;
	for (QWidget *top : QApplication::topLevelWidgets())
		if (top->accessibleName() == QLatin1String("Video") && top->isVisible()) full = top;
	QVERIFY(full);

	/* The pointer goes when still, and comes back when moved. */
	QTRY_COMPARE_WITH_TIMEOUT(full->cursor().shape(), Qt::BlankCursor, 3000);
	/* Sent, not QTest::mouseMove: that sends nothing when the pointer is
	 * already there, as an earlier test can leave it, and the check then
	 * failed in a full run only. */
	const QPointF moved = full->rect().center() + QPointF(7, 5);
	QMouseEvent move(QEvent::MouseMove, moved, full->mapToGlobal(moved), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
	QApplication::sendEvent(full, &move);
	QTRY_VERIFY_WITH_TIMEOUT(full->cursor().shape() != Qt::BlankCursor, 1000);

	QVERIFY(tile->playing());
	QTest::keyClick(full, Qt::Key_Space);
	QVERIFY2(!tile->playing(), "space in full screen did not pause");
	/* mplayer's wheel: a notch the small jump -- here 10 s, from 2.5 s
	 * back to the start; half notches add up, and cancel. */
	auto wheel = [&](int delta) {
		QWheelEvent event(QPointF(full->rect().center()), QPointF(full->mapToGlobal(full->rect().center())), QPoint(),
		                  QPoint(0, delta), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
		QApplication::sendEvent(full, &event);
	};
	tile->hold_at(snurra_us_to_frames(2500000, tile->deck()->rate()));
	QTRY_COMPARE_WITH_TIMEOUT(tile->state().position_us, qint64(2500000), 2000);
	wheel(60);
	wheel(-60);
	wheel(-60);
	QTest::qWait(200);
	QCOMPARE(tile->state().position_us, qint64(2500000));
	wheel(-60);   /* the second half of a notch: now a whole one */
	QTRY_COMPARE_WITH_TIMEOUT(tile->state().position_us, qint64(0), 2000);

	QTest::keyClick(full, Qt::Key_O);
	QTRY_VERIFY_WITH_TIMEOUT(QRegularExpression(QStringLiteral("^0:00:0\\d / 0:00:03$")).match(full->property("clock").toString()).hasMatch(),
	                         2000);
	QTest::keyClick(full, Qt::Key_O);
	QTRY_VERIFY_WITH_TIMEOUT(full->property("clock").toString().isEmpty(), 2000);
	/* A file dropped on the picture -- all there is of the window, full
	 * screen -- is a lane of its own below, coming in where the timeline
	 * ends (2026-12-12: tunes no longer follow each other). */
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(m_dir.filePath(name)) });
	QDragEnterEvent enter(full->rect().center(), Qt::CopyAction, &mime, Qt::LeftButton, {});
	QApplication::sendEvent(full, &enter);
	QVERIFY2(enter.isAccepted(), "the full-screen picture refuses a file");
	QDropEvent drop(QPointF(full->rect().center()), Qt::CopyAction, &mime, Qt::LeftButton, {});
	QApplication::sendEvent(full, &drop);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 2000);
	for (snurra_tile *other : node.findChildren<snurra_tile *>())
		if (other != tile) {
			QCOMPARE(qMakePair(other->row(), other->column()), qMakePair(1, 0));
			QVERIFY(other->lane_start_us() > 0);
		}
	QTest::keyClick(full, Qt::Key_F);
	QVERIFY2(!tile->full_screen(), "f in full screen did not come back");
}

/*
 * An HTTP server for one file, on this thread: each request answered with
 * the whole file and closed -- no ranges, so FFmpeg reads it as a stream,
 * the harder case. With no file, it accepts and never answers.
 */
class one_file_server : public QTcpServer {
public:
	explicit one_file_server(const QByteArray &body, bool answer = true, bool sized = true)
	    : m_body(body), m_answer(answer), m_sized(sized) {
		connect(this, &QTcpServer::newConnection, this, [this] {
			while (QTcpSocket *socket = nextPendingConnection()) {
				m_held << socket;
				connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
					m_request[socket] += socket->readAll();
					if (!m_answer || !m_request[socket].contains("\r\n\r\n")) return;
					/* Unsized, as a radio's: the body ends when the connection does. */
					socket->write("HTTP/1.1 200 OK\r\nContent-Type: video/x-matroska\r\n"
					              + (m_sized ? "Content-Length: " + QByteArray::number(m_body.size()) + "\r\n" : QByteArray())
					              + "Connection: close\r\n\r\n");
					socket->write(m_body);
					socket->disconnectFromHost();
				});
			}
		});
	}
	QString url(const QString &name) const { return QStringLiteral("http://127.0.0.1:%1/%2").arg(serverPort()).arg(name); }

private:
	QByteArray m_body;
	bool m_answer;
	bool m_sized;
	QList<QTcpSocket *> m_held;
	QHash<QTcpSocket *, QByteArray> m_request;
};

/* mplayer's http://...: the sound plays and the picture opens, from a
 * server that gives the file only as a stream. */
void video_test::a_url_plays_with_its_picture() {
	if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) QSKIP("no ffmpeg and ffprobe");
	const QString name = QStringLiteral("url.mkv");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264") }, 0));
	QFile file(m_dir.filePath(name));
	QVERIFY(file.open(QIODevice::ReadOnly));
	one_file_server server(file.readAll());
	QVERIFY(server.listen(QHostAddress::LocalHost));
	QVERIFY(snurra_is_url(server.url(name)));
	QVERIFY(!snurra_is_url(m_dir.filePath(name)));
	QVERIFY(!snurra_is_url(QStringLiteral("tone:440")));

	snurra_node node;
	snurra_tile_state state;
	state.source = server.url(name);
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QTRY_VERIFY_WITH_TIMEOUT(tile->state().duration_us < 4000000, 5000);   /* the film's own length */
	QTRY_VERIFY_WITH_TIMEOUT(tile->state().position_us > 1000000, 5000);
	QVERIFY(!tile->deck()->failed());
}

/*
 * A radio, as mplayer plays one: a live Matroska (written with no duration
 * and no cues) served as a stream, so nothing says how long it is. The
 * tile shows where it is and that it is live, not "of 3:00" -- the
 * stand-in's three minutes -- and its position cannot be moved.
 */
void video_test::a_live_stream_counts_up_and_does_not_seek() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString name = QStringLiteral("live.mka");
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
	                         QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=440:d=6"),
	                         QStringLiteral("-c:a"), QStringLiteral("pcm_s16le"), QStringLiteral("-live"), QStringLiteral("1"),
	                         QStringLiteral("-f"), QStringLiteral("matroska"), m_dir.filePath(name) });
	QVERIFY(ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0);
	QFile file(m_dir.filePath(name));
	QVERIFY(file.open(QIODevice::ReadOnly));
	one_file_server server(file.readAll(), true, false);
	QVERIFY(server.listen(QHostAddress::LocalHost));

	snurra_node node;
	snurra_tile_state state;
	state.source = server.url(name);
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->state().position_us > 1000000, 5000);
	QVERIFY(!tile->deck()->failed());
	QVERIFY2(tile->live(), "a stream with no length is not taken for live");
	/* The controls are a drawer of the window's, not the tile's child. */
	QLabel *time = node.findChild<QLabel *>(QStringLiteral("snurra-time"));
	QVERIFY(time);
	QTRY_VERIFY_WITH_TIMEOUT(time->text().endsWith(QLatin1String(" live")), 2000);
	QVERIFY2(!time->text().contains(QLatin1String("3:00")), qPrintable(time->text()));
	QSlider *position = nullptr;
	for (QSlider *slider : node.findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Position")) position = slider;
	QVERIFY(position && !position->isEnabled());
	/* A seek asked anyway is not taken: the time goes on from where it was. */
	const qint64 before = tile->state().position_us;
	tile->seek_by(60000000);
	QTest::qWait(300);
	QVERIFY2(tile->state().position_us < before + 2000000, "a live stream was sought");
	QVERIFY(tile->state().position_us >= before);
}

/*
 * mplayer's -audiofile: a film's picture from one file and its sound from
 * another, as a site serves them. The picture is the film's (3 s); the
 * deck plays the sound file, so the tile's length is the sound's (5 s).
 */
void video_test::a_films_sound_can_come_from_a_file_of_its_own() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString film = QStringLiteral("picture.mkv");
	QVERIFY(make(film, { QStringLiteral("-c:v"), QStringLiteral("mpeg4") }, 0));
	const QString sound = m_dir.filePath(QStringLiteral("sound.wav"));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
	                         QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=880:d=5"), sound });
	QVERIFY(ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0);

	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(film);
	state.sound = sound;
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(tile->state().duration_us - 5000000) < 50000, 5000);
	QVERIFY(!tile->deck()->failed());
	QCOMPARE(tile->state().sound, sound);
}

/*
 * The desktop portal's Inhibit, stood in for on a bus of the test's own:
 * each Inhibit hands out a request object, whose Close is counted.
 */
class fake_request : public QObject {
	Q_OBJECT
	Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Request")
public:
	explicit fake_request(int *closed, QObject *parent) : QObject(parent), m_closed(closed) {}
public slots:
	void Close() { ++*m_closed; }
private:
	int *m_closed;
};

class fake_inhibit : public QObject {
	Q_OBJECT
	Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Inhibit")
public:
	explicit fake_inhibit(QDBusConnection bus) : m_bus(bus) {}
	int asked = 0;
	int closed = 0;
	uint flags = 0;
public slots:
	QDBusObjectPath Inhibit(const QString &, uint flags_given, const QVariantMap &) {
		flags = flags_given;
		const QString path = QStringLiteral("/org/freedesktop/portal/desktop/request/test/%1").arg(++asked);
		m_bus.registerObject(path, new fake_request(&closed, this), QDBusConnection::ExportAllSlots);
		return QDBusObjectPath(path);
	}
private:
	QDBusConnection m_bus;
};

/*
 * What a desktop's media keys and player applet talk to (MPRIS,
 * app/now_playing.h), on a bus of the test's own: a snurra of two tunes
 * is not there until it plays, then says the track, its length and where
 * it is; paused, gone on, stepped and sought from there, it does so, and
 * says each; a track gone by is not sought; a second snurra is a second
 * player.
 */
void video_test::a_desktops_player_controls_play_and_pause_it() {
	if (QStandardPaths::findExecutable(QStringLiteral("dbus-daemon")).isEmpty()) QSKIP("no dbus-daemon");
	const QString socket = m_dir.filePath(QStringLiteral("player-bus"));
	QProcess daemon;
	daemon.start(QStringLiteral("dbus-daemon"), { QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--nopidfile"),
	                                              QStringLiteral("--address=unix:path=") + socket });
	QVERIFY(daemon.waitForStarted());
	auto end_daemon = qScopeGuard([&daemon] {
		daemon.terminate();
		if (!daemon.waitForFinished(3000)) daemon.kill();
		daemon.waitForFinished(3000);
	});
	QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(socket), 5000);
	const QString address = QStringLiteral("unix:path=") + socket;
	for (const char *name : { "first tune.wav", "second tune.wav" }) {
		QFile file(m_dir.filePath(QString::fromLatin1(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 60, [](int i) { return (i / 200) % 2 ? 6000 : -6000; }));
	}
	QProcess player;
	QProcessEnvironment with = QProcessEnvironment::systemEnvironment();
	with.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"), address);
	with.insert(QStringLiteral("SNURRA_OUTPUT"), QStringLiteral("null"));
	/* Its own place for snurras to find each other: one already running
	 * on the desktop would have this one open paused, as a waveform. */
	const QString runtime = m_dir.filePath(QStringLiteral("player-runtime"));
	QVERIFY(QDir().mkpath(runtime));
	with.insert(QStringLiteral("SNURRA_RUNTIME_DIR"), runtime);
	player.setProcessEnvironment(with);
	auto end_player = qScopeGuard([&player] {
		player.terminate();
		if (!player.waitForFinished(5000)) player.kill();
		player.waitForFinished(3000);
	});
	QDBusConnection bus = QDBusConnection::connectToBus(address, QStringLiteral("player"));
	QVERIFY(bus.isConnected());
	auto leave = qScopeGuard([] { QDBusConnection::disconnectFromBus(QStringLiteral("player")); });
	auto players = [&bus] { return bus.interface()->registeredServiceNames().value().filter(QStringLiteral("org.mpris.MediaPlayer2.snurra")); };
	player.start(QStringLiteral(SNURRA_BIN), { QStringLiteral("--paused"), m_dir.filePath(QStringLiteral("first tune.wav")), m_dir.filePath(QStringLiteral("second tune.wav")) });
	QVERIFY(player.waitForStarted());
	QTest::qWait(2500);
	QCOMPARE(players(), QStringList());   /* never played: nothing to control */
	player.terminate();
	QVERIFY(player.waitForFinished(5000));
	player.start(QStringLiteral(SNURRA_BIN), { m_dir.filePath(QStringLiteral("first tune.wav")), m_dir.filePath(QStringLiteral("second tune.wav")) });
	QVERIFY(player.waitForStarted());
	QTRY_COMPARE_WITH_TIMEOUT(players().size(), 1, 15000);
	const QString name = players().first();
	const QString interface = QStringLiteral("org.mpris.MediaPlayer2.Player");
	auto property = [&](const char *what) {
		QDBusMessage call = QDBusMessage::createMethodCall(name, QStringLiteral("/org/mpris/MediaPlayer2"), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
		call << interface << QString::fromLatin1(what);
		return QDBusReply<QDBusVariant>(bus.call(call)).value().variant();
	};
	auto metadata = [&] { return qdbus_cast<QVariantMap>(property("Metadata")); };
	auto ask = [&](const char *what, const QVariantList &args = {}) {
		QDBusMessage call = QDBusMessage::createMethodCall(name, QStringLiteral("/org/mpris/MediaPlayer2"), interface, QString::fromLatin1(what));
		call.setArguments(args);
		return bus.call(call).type() == QDBusMessage::ReplyMessage;
	};
	auto status = [&] { return property("PlaybackStatus").toString(); };
	auto position = [&] { return property("Position").toLongLong(); };
	QCOMPARE(status(), QStringLiteral("Playing"));
	QVERIFY2(metadata().value(QStringLiteral("xesam:title")).toString().contains(QLatin1String("first tune")), qPrintable(metadata().value(QStringLiteral("xesam:title")).toString()));
	QTRY_COMPARE_WITH_TIMEOUT(metadata().value(QStringLiteral("mpris:length")).toLongLong(), 60000000, 3000);
	QVERIFY(ask("PlayPause"));
	QTRY_COMPARE_WITH_TIMEOUT(status(), QStringLiteral("Paused"), 3000);
	const qint64 stood = position();
	QTest::qWait(400);
	QCOMPARE(position(), stood);
	QVERIFY(ask("Play"));
	QTRY_COMPARE_WITH_TIMEOUT(status(), QStringLiteral("Playing"), 3000);
	QTRY_VERIFY_WITH_TIMEOUT(position() > stood + 200000, 3000);
	QVERIFY(ask("SetPosition", { metadata().value(QStringLiteral("mpris:trackid")), qint64(30000000) }));
	QTRY_VERIFY2_WITH_TIMEOUT(position() > 29500000 && position() < 34000000, qPrintable(QString::number(position())), 3000);
	QVERIFY(ask("SetPosition", { QVariant::fromValue(QDBusObjectPath(QStringLiteral("/se/vibes/snurra/track/0"))), qint64(1000000) }));
	QVERIFY(ask("Seek", { qint64(10000000) }));
	QTRY_VERIFY2_WITH_TIMEOUT(position() > 39500000 && position() < 46000000, qPrintable(QString::number(position())), 3000);
	QVERIFY(property("CanGoNext").toBool());
	QVERIFY(ask("Next"));
	QTRY_VERIFY_WITH_TIMEOUT(metadata().value(QStringLiteral("xesam:title")).toString().contains(QLatin1String("second tune")), 3000);
	QTRY_VERIFY_WITH_TIMEOUT(status() == QLatin1String("Playing") && position() < 5000000, 3000);
	QVERIFY(ask("Previous"));
	QTRY_VERIFY_WITH_TIMEOUT(metadata().value(QStringLiteral("xesam:title")).toString().contains(QLatin1String("first tune")), 3000);

	QProcess second;
	second.setProcessEnvironment(with);
	auto end_second = qScopeGuard([&second] {
		second.terminate();
		if (!second.waitForFinished(5000)) second.kill();
		second.waitForFinished(3000);
	});
	second.start(QStringLiteral(SNURRA_BIN), { QStringLiteral("--dj"), m_dir.filePath(QStringLiteral("second tune.wav")) });
	QVERIFY(second.waitForStarted());
	QTest::qWait(1500);
	QCOMPARE(players().size(), 1);   /* its deck stands still */
	player.terminate();
	QVERIFY(player.waitForFinished(5000));
	QTRY_COMPARE_WITH_TIMEOUT(players().size(), 0, 3000);
}

/*
 * A film keeps a Wayland screen on through the portal (tile.cpp), where
 * there is no X server to reset: asked to inhibit idle while it plays where
 * it is seen, and the inhibit closed when it pauses and when it goes. On a
 * bus of the test's own -- a dbus-daemon it starts and ends -- with a
 * stand-in portal, so the person's own screen saver is never touched.
 */
void video_test::a_film_holds_the_portals_inhibit_while_it_plays() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	if (QStandardPaths::findExecutable(QStringLiteral("dbus-daemon")).isEmpty()) QSKIP("no dbus-daemon");
	if (!QGuiApplication::platformName().startsWith(QLatin1String("offscreen"))) QSKIP("on X11 the heartbeat keeps it on");
	const QString socket = m_dir.filePath(QStringLiteral("bus"));
	QProcess daemon;
	daemon.start(QStringLiteral("dbus-daemon"), { QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--nopidfile"),
	                                              QStringLiteral("--address=unix:path=") + socket });
	QVERIFY(daemon.waitForStarted());
	auto end_daemon = qScopeGuard([&daemon] {
		daemon.terminate();
		if (!daemon.waitForFinished(3000)) daemon.kill();
		daemon.waitForFinished(3000);
	});
	QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(socket), 5000);
	const QByteArray address = "unix:path=" + QFile::encodeName(socket);
	qputenv("DBUS_SESSION_BUS_ADDRESS", address);
	auto no_bus = qScopeGuard([] { qunsetenv("DBUS_SESSION_BUS_ADDRESS"); });
	QDBusConnection portal_bus = QDBusConnection::connectToBus(QString::fromLatin1(address), QStringLiteral("portal"));
	QVERIFY(portal_bus.isConnected());
	fake_inhibit portal(portal_bus);
	QVERIFY(portal_bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"), &portal, QDBusConnection::ExportAllSlots));
	QVERIFY(portal_bus.registerService(QStringLiteral("org.freedesktop.portal.Desktop")));
	QVERIFY(QDBusConnection::sessionBus().isConnected());

	const QString film = QStringLiteral("awake.mkv");
	QVERIFY(make(film, { QStringLiteral("-c:v"), QStringLiteral("mpeg4") }, 0));
	{
		snurra_node node;
		snurra_tile_state state;
		state.source = m_dir.filePath(film);
		state.duration_us = 180000000;
		state.controls = true;
		state.playing = true;
		state.sampled_at_us = snurra_clock_us();
		snurra_tile *tile = node.add_tile(state);
		node.show();
		QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
		QTRY_COMPARE_WITH_TIMEOUT(portal.asked, 1, 3000);
		QCOMPARE(portal.flags, uint(8));
		QTest::qWait(300);
		QCOMPARE(portal.asked, 1);   /* held, not asked again each tick */
		tile->set_playing(false);
		QTRY_COMPARE_WITH_TIMEOUT(portal.closed, 1, 3000);
		tile->set_playing(true);
		QTRY_COMPARE_WITH_TIMEOUT(portal.asked, 2, 3000);
		QTest::qWait(200);   /* the handle back before the tile goes */
	}
	QTRY_COMPARE_WITH_TIMEOUT(portal.closed, 2, 3000);
	QDBusConnection::disconnectFromBus(QStringLiteral("portal"));
}

/*
 * An HTTP server for a folder, on this thread: GET /name answered with that
 * file whole and closed, 404 for any other -- an HLS rendition, a playlist
 * and its segments, as a site or hydra's proxy serves one.
 */
class folder_server : public QTcpServer {
public:
	explicit folder_server(const QString &folder) : m_folder(folder) {
		connect(this, &QTcpServer::newConnection, this, [this] {
			while (QTcpSocket *socket = nextPendingConnection()) {
				m_held << socket;
				connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
					m_request[socket] += socket->readAll();
					if (!m_request[socket].contains("\r\n\r\n")) return;
					const QByteArray line = m_request[socket].left(m_request[socket].indexOf("\r\n"));
					QString path = QString::fromLatin1(line.split(' ').value(1)).section(QLatin1Char('?'), 0, 0).mid(1);
					/* Asked as a proxy is: the whole address, and the word of
					 * those it is for. */
					if (path.startsWith(QLatin1String("ttp://"))) {
						m_asked << path.mid(6);
						if (!m_request[socket].contains("X-Snurra-Word: the word\r\n")) path = QStringLiteral("none");
						path = path.section(QLatin1Char('/'), 3);
					}
					QFile file(QDir(m_folder).filePath(path));
					if (path.contains(QLatin1String("..")) || !file.open(QIODevice::ReadOnly)) {
						socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
					} else {
						const QByteArray body = file.readAll();
						++m_served;
						socket->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size())
						              + "\r\nConnection: close\r\n\r\n");
						socket->write(body);
					}
					socket->disconnectFromHost();
				});
			}
		});
	}
	QString url(const QString &name) const { return QStringLiteral("http://127.0.0.1:%1/%2").arg(serverPort()).arg(name); }
	int served() const { return m_served; }
	QStringList asked() const { return m_asked; }   /* by whole addresses, without their scheme */

private:
	QString m_folder;
	QStringList m_asked;
	int m_served = 0;
	QList<QTcpSocket *> m_held;
	QHash<QTcpSocket *, QByteArray> m_request;
};

/*
 * An https address where FFmpeg has no TLS of its own, as on a phone: by
 * the proxy given it (snurra_proxy.java there, a server here), a playlist
 * as its pieces -- one beside it, one on another https server, one on a
 * port of its own -- each asked with the word. And what an address becomes.
 */
void video_test::an_https_address_goes_by_the_way_given() {
	const struct {
		const char *address, *asked, *server;
	} each[] = {
		{ "https://a.b/c?d=https://e", "http://a.b:443/c?d=https://e", "a.b:443" },
		{ "HTTPS://A.b", "http://A.b:443", "a.b:443" },
		{ "https://a.b?q", "http://a.b:443/?q", "a.b:443" },
		{ "https://me:word@a.b:8443/c", "http://me:word@a.b:8443/c", "a.b:8443" },
		{ "https://[::1]/c", "http://[::1]:443/c", "[::1]:443" },
		{ "https://[::1]:99/c", "http://[::1]:99/c", "[::1]:99" },
		{ "crypto+https://a.b/c", "crypto+http://a.b:443/c", "a.b:443" },
		{ "http://a.b/c", "", "" },
		{ "https:///c", "", "" },
		{ "/a/https://b", "", "" },
	};
	for (const auto &one : each) {
		QByteArray server;
		QCOMPARE(snurra_by_proxy(one.address, &server), QByteArray(one.asked));
		QCOMPARE(server, QByteArray(one.server));
	}
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString folder = m_dir.filePath(QStringLiteral("by_proxy"));
	QVERIFY(QDir().mkpath(folder));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
	                         QStringLiteral("sine=f=440:d=6"), QStringLiteral("-c:a"), QStringLiteral("aac"), QStringLiteral("-f"), QStringLiteral("hls"),
	                         QStringLiteral("-hls_time"), QStringLiteral("2"), QStringLiteral("-hls_playlist_type"), QStringLiteral("vod"),
	                         QDir(folder).filePath(QStringLiteral("index.m3u8")) });
	QVERIFY(ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0);
	QFile list(QDir(folder).filePath(QStringLiteral("index.m3u8")));
	QVERIFY(list.open(QIODevice::ReadWrite));
	QByteArray said = list.readAll();
	said.replace("index1.ts", "https://pieces.invalid/index1.ts").replace("index2.ts", "https://odd.invalid:8443/index2.ts");
	list.resize(0);
	list.seek(0);
	list.write(said);
	list.close();
	folder_server server(folder);
	QVERIFY(server.listen(QHostAddress::LocalHost));
	QMutex lock;
	QList<QByteArray> secured;
	snurra_set_https_way([&, port = int(server.serverPort())] {
		snurra_https_way way;
		way.port = port;
		way.word = "the word";
		way.secure = [&](const QByteArray &authority) {
			const QMutexLocker hold(&lock);
			secured << authority;
		};
		return way;
	});
	const auto as_it_was = qScopeGuard([] { snurra_set_https_way(nullptr); });
	std::atomic<bool> done{ false };
	int64_t frames = 0;
	double loudest = 0;
	std::thread reader([&] {
		const std::unique_ptr<snurra_source> source = snurra_open_source(QStringLiteral("https://list.invalid/index.m3u8"), 48000, 0);
		std::vector<float> sound(2 * 4800);
		for (int n; source && !source->stand_in() && (n = source->read(sound.data(), 4800)) > 0; frames += n)
			for (int i = 0; i < 2 * n; ++i) loudest = std::max(loudest, std::abs(double(sound[size_t(i)])));
		done = true;
	});
	const auto joined = qScopeGuard([&reader] { reader.join(); });
	QTRY_VERIFY_WITH_TIMEOUT(done, 20000);
	qInfo("read by the proxy: %.2f s, asked %s", double(frames) / 48000, qPrintable(server.asked().join(QLatin1Char(' '))));
	QVERIFY(std::abs(double(frames) / 48000 - 6) < 0.2 && loudest > 0.05);
	for (const char *one : { "list.invalid:443/index.m3u8", "list.invalid:443/index0.ts", "pieces.invalid:443/index1.ts", "odd.invalid:8443/index2.ts" })
		QVERIFY2(server.asked().contains(QLatin1String(one)), one);
	const QMutexLocker hold(&lock);
	QVERIFY(secured.contains("list.invalid:443") && secured.contains("pieces.invalid:443") && secured.contains("odd.invalid:8443"));
}

/*
 * An HLS stream, and a DASH one (hydra hands snurra such URLs; project.md
 * said whether one plays was unmeasured): a 6 s film -- a 440 Hz tone under a test picture --
 * cut by ffmpeg into 2 s segments and a playlist, served over HTTP. Opened
 * by its playlist's URL, the sound is 6 s of 440 Hz through every segment;
 * sought to 4 s it goes on from there; and a tile shows its picture.
 */
void video_test::an_hls_stream_plays_and_seeks_data() {
	QTest::addColumn<QString>("format");
	QTest::newRow("HLS") << QStringLiteral("hls");
	QTest::newRow("DASH") << QStringLiteral("dash");
}

void video_test::an_hls_stream_plays_and_seeks() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QFETCH(QString, format);
	const bool hls = format == QLatin1String("hls");
	const QString folder = m_dir.filePath(format);
	QVERIFY(QDir().mkpath(folder));
	const QStringList cut = hls ? QStringList{ QStringLiteral("-f"), QStringLiteral("hls"), QStringLiteral("-hls_time"), QStringLiteral("2"),
		                                   QStringLiteral("-hls_playlist_type"), QStringLiteral("vod"),
		                                   QDir(folder).filePath(QStringLiteral("index.m3u8")) }
	                            : QStringList{ QStringLiteral("-f"), QStringLiteral("dash"), QStringLiteral("-seg_duration"), QStringLiteral("2"),
		                                   QDir(folder).filePath(QStringLiteral("index.mpd")) };
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, QStringList{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
	                                    QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=s=320x240:r=25:d=6"),
	                                    QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=440:d=6"),
	                                    QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-g"), QStringLiteral("50"),
	                                    QStringLiteral("-c:a"), QStringLiteral("aac") }
	                           + cut);
	QVERIFY(ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0);
	const int segments = QDir(folder).entryList({ hls ? QStringLiteral("*.ts") : QStringLiteral("chunk-*") }).size();
	QVERIFY(segments >= 3);
	folder_server server(folder);
	QVERIFY(server.listen(QHostAddress::LocalHost));
	const QString url = server.url(hls ? QStringLiteral("index.m3u8") : QStringLiteral("index.mpd"));

	constexpr int RATE = 48000;
	/* Off this thread, which serves the requests: opening and reading block. */
	auto off_thread = [](const std::function<void()> &work) {
		std::atomic<bool> done{ false };
		std::thread worker([&] {
			work();
			done = true;
		});
		QElapsedTimer waited;
		waited.start();
		while (!done && waited.elapsed() < 30000) QTest::qWait(10);
		const bool finished = done;
		worker.join();   /* a hung read is bounded by the test's own timeout */
		return finished;
	};
	std::unique_ptr<snurra_source> source;
	QVERIFY(off_thread([&] { source = snurra_open_source(url, RATE, RATE); }));
	QVERIFY(source);
	qInfo("%s: %d segments, length %lld frames", qPrintable(format), segments, (long long)source->length());
	QVERIFY2(std::abs(source->length() - 6 * RATE) < RATE / 5, qPrintable(QString::number(source->length())));
	std::vector<float> left;
	std::vector<float> block(2 * 4096);
	QVERIFY(off_thread([&] {
		for (int n; (n = source->read(block.data(), 4096)) > 0;)
			for (int i = 0; i < n; ++i) left.push_back(block[size_t(2 * i)]);
	}));
	/* Counted from well under to well over: in the near silence the encoder
	 * begins with, what rounding leaves crosses nothing over and over. */
	int crossings = 0;
	bool under = false;
	for (float one : left) {
		if (under && one > 0.01f) ++crossings;
		under = one < -0.01f || (under && one <= 0.01f);
	}
	const double hz = left.empty() ? 0 : crossings * double(RATE) / double(left.size());
	qInfo("%s: read %zu frames, %.1f Hz, %d requests served", qPrintable(format), left.size(), hz, server.served());
	QVERIFY2(std::abs(double(left.size()) - 6 * RATE) < RATE / 5, qPrintable(QString::number(left.size())));
	QVERIFY2(std::abs(hz - 440) < 3, qPrintable(QString::number(hz)));
	/* FFmpeg 7.1's DASH demuxer loses some 70 ms at a segment's join
	 * (2026-11-14): the same rendition decoded by the ffmpeg program jumps
	 * at the same place and is the same 285327 frames, while its audio
	 * segments joined by hand are whole, 288671. Upstream's, so expected
	 * here -- and reported as passing the day it is mended. */
	if (!hls) QEXPECT_FAIL("DASH", "FFmpeg 7.1's DASH demuxer loses audio at a segment join", Continue);
	/* And unbroken across the segments' joins: no step between two
	 * samples steeper than the tone's own, but for the fade in at the
	 * start. */
	float amplitude = 0;
	for (float v : left) amplitude = std::max(amplitude, std::abs(v));
	const double steepest = 2 * M_PI * 440 / RATE * amplitude;
	double worst = 0;
	size_t worst_at = 0;
	for (size_t i = size_t(RATE / 10); i + 1 < size_t(6 * RATE) && i + 1 < left.size(); ++i)
		if (std::abs(double(left[i + 1] - left[i])) > worst) {
			worst = std::abs(double(left[i + 1] - left[i]));
			worst_at = i;
		}
	qInfo("%s: steepest step %.4f at frame %zu, the tone's own %.4f", qPrintable(format), worst, worst_at, steepest);
	QVERIFY2(worst < 1.2 * steepest, qPrintable(QStringLiteral("a jump of %1 at frame %2").arg(worst).arg(worst_at)));

	/* Sought to 4 s, into the last segment: some 2 s are left. */
	size_t rest = 0;
	QVERIFY(off_thread([&] {
		source->seek(4 * RATE);
		for (int n; (n = source->read(block.data(), 4096)) > 0;) rest += size_t(n);
	}));
	/* Exactly: what is left after 4 s, as reading through gave it. The
	 * first frame of the segment sought into has no time; placed anyway,
	 * it played from the segment's start, 2 s early (195048 left). */
	qInfo("%s: sought to 4 s, %zu frames left, %zu read through past 4 s", qPrintable(format), rest, left.size() - size_t(4 * RATE));
	/* Against a read-through that lost frames at the join too: no exact
	 * reference while the demuxer loses them. */
	if (!hls) QEXPECT_FAIL("DASH", "FFmpeg 7.1's DASH demuxer loses audio at a segment join", Continue);
	QVERIFY2(std::abs(double(rest) - double(left.size() - size_t(4 * RATE))) <= 2, qPrintable(QString::number(rest)));

	/* And as a tile, its picture with it. */
	snurra_node node;
	snurra_tile_state state;
	state.source = url;
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 10000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile->state().duration_us - 6000000) < 200000, 10000);
	QTRY_VERIFY_WITH_TIMEOUT(tile->state().position_us > 1000000, 10000);
	QVERIFY(!tile->deck()->failed());
}

/* A server that takes the connection and says nothing: the window still
 * closes at once, its readers' network waits given up. */
void video_test::a_url_that_never_answers_lets_the_window_close() {
	one_file_server server(QByteArray(), false);
	QVERIFY(server.listen(QHostAddress::LocalHost));
	auto *node = new snurra_node;
	snurra_tile_state state;
	state.source = server.url(QStringLiteral("silent.mkv"));
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	node->add_tile(state);
	node->show();
	QTest::qWait(1000);   /* both readers waiting on the server by now */
	QElapsedTimer closing;
	closing.start();
	delete node;
	qInfo("url: closed in %lld ms with the server silent", closing.elapsed());
	QVERIFY(closing.elapsed() < 2000);
}

/* From a host's bytes (embed.h, BeerSSH's files over SSH): every frame the
 * file gives at a time, the bytes give too -- by time and by picture. */
void video_test::a_picture_from_bytes_is_the_files_picture() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString name = QStringLiteral("bytes.mp4");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-bf"), QStringLiteral("3") }, 0));
	QFile file(m_dir.filePath(name));
	QVERIFY(file.open(QIODevice::ReadOnly));
	auto bytes = std::make_shared<memory_bytes>(file.readAll());
	bytes->arrive(0, bytes->size());
	snurra_video from_file(m_dir.filePath(name));
	snurra_video from_bytes(bytes, name);
	QTRY_VERIFY_WITH_TIMEOUT(from_file.has_video() && from_bytes.has_video(), 5000);
	int same = 0;
	for (int64_t t = 0; t < 2950000; t += 13000) {
		snurra_video_frame a;
		snurra_video_frame b;
		QElapsedTimer waited;
		waited.start();
		for (;;) {
			a = from_file.frame_at(t);
			b = from_bytes.frame_at(t);
			if (a.valid() && b.valid() && a.pts_us == b.pts_us) break;
			QVERIFY2(waited.elapsed() < 3000, qPrintable(QStringLiteral("at %1 us: the file gave %2, the bytes %3")
			                                                     .arg(t).arg(a.pts_us).arg(b.pts_us)));
			QTest::qWait(1);
		}
		QVERIFY2(a.image == b.image, qPrintable(QStringLiteral("at %1 us the pictures differ").arg(t)));
		++same;
	}
	qInfo("bytes: %d times, the file's frame each time", same);
}

/* A picture with no sound (a GIF, a screen recording): the sound gives up
 * at once, but the file plays -- no failure said, the drawer open. And a
 * file with neither still says it. */
void video_test::a_picture_without_sound_is_not_a_failure() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QVERIFY(make(QStringLiteral("silent.gif"), { QStringLiteral("-c:v"), QStringLiteral("gif"), QStringLiteral("-an") }, 0));
	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(QStringLiteral("silent.gif"));
	state.playing = true;
	state.controls = true;
	state.duration_us = 180000000;   /* as the player opens anything: three minutes until known */
	snurra_tile *tile = node.add_tile(state);
	QSignalSpy failed(tile, &snurra_tile::failed);
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QTest::qWait(500);
	QCOMPARE(failed.count(), 0);
	/* As long as its picture, not the stand-in silence's three minutes,
	 * and done when the picture is. */
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(tile->state().duration_us - 3000000) < 100000, 3000);
	QTRY_VERIFY_WITH_TIMEOUT(!tile->playing(), 6000);

	QFile junk(m_dir.filePath(QStringLiteral("notes.mp4")));
	QVERIFY(junk.open(QIODevice::WriteOnly));
	junk.write("not a picture, not a sound\n");
	junk.close();
	snurra_tile_state other = state;
	other.source = junk.fileName();
	other.column = 1;
	snurra_tile *nothing = node.add_tile(other);
	QSignalSpy said(nothing, &snurra_tile::failed);
	QTRY_COMPARE_WITH_TIMEOUT(said.count(), 1, 5000);
}

/*
 * Pixels twice as wide as tall (anamorphic, as DVDs are) are shown twice
 * as wide; a clip stored sideways with a matrix saying turn it a quarter
 * (as phones record upright video) is shown turned -- the same way
 * ffmpeg's own output turns it, read back as the reference.
 */
void video_test::a_picture_is_shown_at_its_meant_shape_and_turn() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	auto run = [this](const QStringList &args) {
		QProcess ffmpeg;
		ffmpeg.start(m_ffmpeg, QStringList{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y") } << args);
		return ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0;
	};
	const QString left_white = QStringLiteral("nullsrc=s=64x48:r=25:d=1,geq=lum='if(lt(X\\,32)\\,235\\,16)':cb=128:cr=128");
	QVERIFY(run({ QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), left_white, QStringLiteral("-vf"),
	              QStringLiteral("setsar=2"), QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-pix_fmt"),
	              QStringLiteral("yuv420p"), m_dir.filePath(QStringLiteral("wide.mkv")) }));
	{
		snurra_video video(m_dir.filePath(QStringLiteral("wide.mkv")));
		QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
		QCOMPARE(video.size(), QSize(128, 48));
		snurra_video_frame frame;
		QTRY_VERIFY_WITH_TIMEOUT((frame = video.frame_at(100000)).valid(), 5000);
		QCOMPARE(frame.image.size(), QSize(128, 48));
		QVERIFY(qRed(frame.image.pixel(60, 24)) > 200);   /* white to the middle */
		QVERIFY(qRed(frame.image.pixel(68, 24)) < 50);
	}

	QVERIFY(run({ QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), left_white, QStringLiteral("-c:v"),
	              QStringLiteral("libx264"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
	              m_dir.filePath(QStringLiteral("flat.mp4")) }));
	QVERIFY(run({ QStringLiteral("-display_rotation:v:0"), QStringLiteral("90"), QStringLiteral("-i"),
	              m_dir.filePath(QStringLiteral("flat.mp4")), QStringLiteral("-c"), QStringLiteral("copy"),
	              m_dir.filePath(QStringLiteral("turned.mp4")) }));
	/* ffmpeg turns it on decoding by default: its first frame, grey. */
	QVERIFY(run({ QStringLiteral("-i"), m_dir.filePath(QStringLiteral("turned.mp4")), QStringLiteral("-frames:v"),
	              QStringLiteral("1"), QStringLiteral("-f"), QStringLiteral("rawvideo"), QStringLiteral("-pix_fmt"),
	              QStringLiteral("gray"), m_dir.filePath(QStringLiteral("turned.gray")) }));
	QFile reference_file(m_dir.filePath(QStringLiteral("turned.gray")));
	QVERIFY(reference_file.open(QIODevice::ReadOnly));
	const QByteArray reference = reference_file.readAll();
	QCOMPARE(reference.size(), 48 * 64);   /* 48 wide, 64 tall: turned */

	snurra_video video(m_dir.filePath(QStringLiteral("turned.mp4")));
	QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
	QCOMPARE(video.size(), QSize(48, 64));
	snurra_video_frame frame;
	QTRY_VERIFY_WITH_TIMEOUT((frame = video.frame_at(0)).valid(), 5000);
	QCOMPARE(frame.image.size(), QSize(48, 64));
	int differ = 0;
	for (int y = 4; y < 64; y += 8)
		for (int x = 4; x < 48; x += 8) {
			const bool ours = qRed(frame.image.pixel(x, y)) > 128;
			const bool theirs = static_cast<unsigned char>(reference[y * 48 + x]) > 128;
			if (ours != theirs) ++differ;
		}
	QCOMPARE(differ, 0);
}

/*
 * mplayer's #: a film with two sound tracks, English silent and Swedish a
 * tone. The source lists both by language and plays the first; the other
 * chosen, the next seek reads it, from exactly that frame. In a window, #
 * takes the next and says so.
 */
void video_test::a_films_other_sound_track_plays_from_where_it_is() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
	                         QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc=s=64x48:r=25:d=4"),
	                         QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
	                         QStringLiteral("anullsrc=r=48000:cl=stereo"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("sine=f=1000:r=48000:d=4"), QStringLiteral("-map"),
	                         QStringLiteral("0:v"), QStringLiteral("-map"), QStringLiteral("1:a"), QStringLiteral("-map"),
	                         QStringLiteral("2:a"), QStringLiteral("-t"), QStringLiteral("4"), QStringLiteral("-c:a"),
	                         QStringLiteral("flac"), QStringLiteral("-metadata:s:a:0"), QStringLiteral("language=eng"),
	                         QStringLiteral("-metadata:s:a:1"), QStringLiteral("language=swe"), QStringLiteral("-pix_fmt"),
	                         QStringLiteral("yuv420p"), m_dir.filePath(QStringLiteral("two.mkv")) });
	QVERIFY(ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0);

	auto loudness = [](snurra_source &source) {
		std::vector<float> lr(2 * 4800);
		const int got = source.read(lr.data(), 4800);
		double sum = 0;
		for (int i = 0; i < 2 * got; ++i) sum += double(lr[size_t(i)]) * lr[size_t(i)];
		return got > 0 ? std::sqrt(sum / (2 * got)) : -1.0;
	};
	std::unique_ptr<snurra_source> source = snurra_open_source(m_dir.filePath(QStringLiteral("two.mkv")), 48000, 0);
	QVERIFY(source && !source->stand_in());
	QCOMPARE(source->audio_tracks(), (QStringList{ QStringLiteral("eng"), QStringLiteral("swe") }));
	QCOMPARE(source->audio_track(), 0);
	QVERIFY(loudness(*source) < 0.001);
	QVERIFY(source->choose_audio_track(1));
	QCOMPARE(source->audio_track(), 1);
	source->seek(48000);
	QCOMPARE(source->position(), int64_t(48000));
	const double tone = loudness(*source);
	QVERIFY2(tone > 0.05, qPrintable(QString::number(tone)));
	QCOMPARE(source->position(), int64_t(48000 + 4800));
	QVERIFY(!source->choose_audio_track(5));
	QVERIFY(source->choose_audio_track(0));
	source->seek(0);
	QVERIFY(loudness(*source) < 0.001);

	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(QStringLiteral("two.mkv"));
	state.playing = true;
	state.controls = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->audio_tracks().size(), 2, 5000);
	QCOMPARE(tile->deck()->audio_track(), 0);
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QTest::keyClick(&node, Qt::Key_NumberSign);
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->audio_track(), 1, 2000);
	QWidget *view = nullptr;
	for (QWidget *child : tile->drawer_above()->findChildren<QWidget *>())
		if (child->accessibleName() == QLatin1String("Video")) view = child;
	QVERIFY(view);
	QCOMPARE(view->property("notice").toString(), QStringLiteral("Sound: swe"));
	QTest::keyClick(&node, Qt::Key_NumberSign);
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->audio_track(), 0, 2000);
}

int run_video_tests(int argc, char **argv) {
	video_test test;
	return QTest::qExec(&test, argc, argv);
}

#include "video_test.moc"

/*
 * An MP3's cover is a picture stream, and taggers title it "Album cover";
 * with no title in the container, snurra_read_tags took the first
 * stream's, so every such track was called "Album cover" on a deck and in
 * the library (seen 2026-11-24). Only a sound stream's title counts; one
 * tagged properly keeps its own.
 */
void video_test::a_cover_pictures_title_is_not_the_tracks() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	auto make = [this](const QString &name, const QStringList &tags) {
		const QString path = m_dir.filePath(name);
		QStringList args{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"),
		                  QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=d=1"),
		                  QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("color=c=red:s=16x16:d=1"),
		                  QStringLiteral("-map"), QStringLiteral("0"), QStringLiteral("-map"), QStringLiteral("1"), QStringLiteral("-frames:v"), QStringLiteral("1"),
		                  QStringLiteral("-c:v"), QStringLiteral("mjpeg"), QStringLiteral("-disposition:v"), QStringLiteral("attached_pic"),
		                  QStringLiteral("-metadata:s:v"), QStringLiteral("title=Album cover") };
		args << tags << path;
		QProcess ffmpeg;
		ffmpeg.start(m_ffmpeg, args);
		return ffmpeg.waitForFinished(30000) && ffmpeg.exitCode() == 0 ? path : QString();
	};
	const QString bare = make(QStringLiteral("bare.mp3"), {});
	QVERIFY(!bare.isEmpty());
	QCOMPARE(snurra_read_tags(bare).title, QString());
	const QString tagged = make(QStringLiteral("tagged.mp3"), { QStringLiteral("-metadata"), QStringLiteral("title=Juno Juice"),
	                                                             QStringLiteral("-metadata"), QStringLiteral("artist=James Saunders") });
	QVERIFY(!tagged.isEmpty());
	QCOMPARE(snurra_read_tags(tagged).title, QStringLiteral("Juno Juice"));
	QCOMPARE(snurra_read_tags(tagged).artist, QStringLiteral("James Saunders"));
}

/*
 * A file's waveform is kept (peaks.cpp): reading one decodes the whole of
 * its sound, which for a three hour set took some 100 s of a core at each
 * open. A WAV loud in its first half is read; rewritten loud in its second
 * half, the same size and given back its time, it is the kept waveform
 * that comes, unread; given a new time, the new one.
 */
void video_test::a_files_waveform_is_kept_until_it_changes() {
	const QString path = m_dir.filePath(QStringLiteral("kept.wav"));
	auto write = [&path](bool loud_first) {
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return false;
		file.write(make_wav_of(48000, [loud_first](int i) { return (i < 24000) == loud_first ? 16000 : 0; }));
		return true;
	};
	auto read = [&path] {
		std::vector<float> columns(10, -1);
		std::atomic<int> done{ 0 };
		{
			snurra_peaks peaks(path, 48000, 10, [&](int first, const std::vector<snurra_peak> &values) {
				for (size_t i = 0; i < values.size(); ++i) columns[size_t(first) + i] = values[i].all;
				done += int(values.size());
			});
			QElapsedTimer waited;
			waited.start();
			while (done.load() < 10 && waited.elapsed() < 10000) QTest::qWait(10);
		}
		return columns;
	};
	QVERIFY(write(true));
	QDateTime when;
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadWrite));
		when = file.fileTime(QFileDevice::FileModificationTime);
	}
	const std::vector<float> first = read();
	QVERIFY2(first[0] > 0.4f && first[9] < 0.01f, qPrintable(QStringLiteral("%1 .. %2").arg(first[0]).arg(first[9])));
	QVERIFY(QFileInfo::exists(qEnvironmentVariable("SNURRA_CACHE") + QStringLiteral("/peaks/") + snurra_kept_key(path, -1) + QStringLiteral("-10b")));

	QVERIFY(write(false));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadWrite));
		QVERIFY(file.setFileTime(when, QFileDevice::FileModificationTime));
	}
	const std::vector<float> kept = read();
	QVERIFY2(kept == first, "the same size and time read the file again");

	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadWrite));
		QVERIFY(file.setFileTime(when.addSecs(60), QFileDevice::FileModificationTime));
	}
	const std::vector<float> again = read();
	QVERIFY2(again[0] < 0.01f && again[9] > 0.4f, qPrintable(QStringLiteral("changed, still %1 .. %2").arg(again[0]).arg(again[9])));
}

/*
 * A stem file's own names (project.md sec 3e): the JSON in moov/udta/stem
 * says what each track after the mix is, in its order, so a file with its
 * vocals first is not called "drums" there. Boxes written by hand: an mdat
 * with a 64-bit size before the moov, and a moov running to the end (size
 * 0). A name left empty keeps that place's usual one; a box whose size
 * leaves its parent, or a manifest that is not the format's, keeps all
 * four; a manifest listing twenty stems opens eight.
 */
void video_test::a_stem_file_names_its_own_stems() {
#ifdef CONFIG_SNURRA_STEMS
	auto box = [](const char *type, const QByteArray &body, bool to_end = false) {
		QByteArray out(4, 0);
		qToBigEndian<quint32>(to_end ? 0 : quint32(8 + body.size()), out.data());
		return out + QByteArray(type, 4) + body;
	};
	auto wide_box = [](const char *type, const QByteArray &body) {
		QByteArray out(16, 0);
		qToBigEndian<quint32>(1, out.data());
		memcpy(out.data() + 4, type, 4);
		qToBigEndian<quint64>(quint64(16 + body.size()), out.data() + 8);
		return out + body;
	};
	auto stem_file = [&](const QString &name, const QByteArray &manifest, bool overrun = false) {
		QByteArray stem = box("stem", manifest + QByteArray(2, 0));
		if (overrun) qToBigEndian<quint32>(quint32(stem.size() + 100), stem.data());
		const QByteArray udta = box("udta", box("meta", QByteArray(12, 'm')) + stem);
		const QByteArray moov = box("moov", box("mvhd", QByteArray(100, 'v')) + udta, true);
		const QString path = m_dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(box("ftyp", "M4A mp42isom") + wide_box("mdat", QByteArray(3000, 'a')) + moov);
		return path;
	};
	const QStringList usual{ QStringLiteral("drums"), QStringLiteral("bass"), QStringLiteral("other"), QStringLiteral("vocals") };
	const QByteArray own = R"({"version": 1, "mastering_dsp": {}, "stems": [
		{"name": "Vocals", "color": "#56B4E9"}, {"name": "Drums", "color": "#009E73"},
		{"name": "", "color": "#CC79A7"}, {"name": "Synth", "color": "#D55E00"}]})";
	QCOMPARE(snurra_stem_names(stem_file(QStringLiteral("own.stem.mp4"), own)),
	         (QStringList{ QStringLiteral("Vocals"), QStringLiteral("Drums"), QStringLiteral("other"), QStringLiteral("Synth") }));
	QCOMPARE(snurra_stem_names(stem_file(QStringLiteral("overrun.stem.m4a"), own, true)), usual);
	QCOMPARE(snurra_stem_names(stem_file(QStringLiteral("unversioned.stem.mp4"), R"({"stems": [{"name": "Vocals"}]})")), usual);
	QCOMPARE(snurra_stem_names(stem_file(QStringLiteral("garbage.stem.mp4"), "not json")), usual);
	QByteArray many = R"({"version": 1, "stems": [)";
	for (int i = 0; i < 20; ++i) many += QByteArray(i ? "," : "") + R"({"name": "s)" + QByteArray::number(i) + "\"}";
	many += "]}";
	const QStringList eight = snurra_stem_names(stem_file(QStringLiteral("many.stem.mp4"), many));
	QCOMPARE(eight.size(), 8);
	QCOMPARE(eight.last(), QStringLiteral("s7"));
	/* Not a stem file by its name: nothing is read. */
	QVERIFY(snurra_stem_names(stem_file(QStringLiteral("own.mp4"), own)).isEmpty());
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * Stems (project.md sec 3e, step 1): a .stem.mp4 of five sound tracks --
 * the mix, then drums, bass, other and vocals -- where track k is silent
 * until k * 0.4 s, so what is read says which track it is. Dropped on an
 * empty window it is four lanes, one stem each from the start, the mix
 * left out; each deck opens on its stem, the title says which, and the
 * waveform is read from the stem too. Dropped again, four more lanes
 * below. A handover carries the track.
 */
void video_test::a_stem_file_is_a_stack_of_its_stems() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString path = m_dir.filePath(QStringLiteral("song.stem.mp4"));
	QStringList args{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y") };
	for (int k = 0; k < 5; ++k)
		args << QStringLiteral("-f") << QStringLiteral("lavfi") << QStringLiteral("-i")
		     << QStringLiteral("aevalsrc='if(gte(t,%1),0.5*sin(2*PI*440*t),0)':d=2:s=48000").arg(k * 0.4);
	for (int k = 0; k < 5; ++k) args << QStringLiteral("-map") << QString::number(k);
	args << QStringLiteral("-c:a") << QStringLiteral("aac") << path;
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, args);
	QVERIFY(ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0);
	QCOMPARE(snurra_stem_names(path).size(), 4);
	QVERIFY(snurra_stem_names(m_dir.filePath(QStringLiteral("song.mp4"))).isEmpty());

	/* Each track's own: the first loud column comes k * 0.4 s in. */
	for (int k = 0; k < 5; ++k) {
		std::vector<float> columns(100, -1);
		std::atomic<int> done{ 0 };
		{
			snurra_peaks peaks(path, 48000, 100, [&](int first, const std::vector<snurra_peak> &values) {
				for (size_t i = 0; i < values.size(); ++i) columns[size_t(first) + i] = values[i].all;
				done += int(values.size());
			}, k);
			QTRY_COMPARE_WITH_TIMEOUT(done.load(), 100, 10000);
		}
		int loud = 0;
		while (loud < 100 && columns[size_t(loud)] < 0.1f) ++loud;
		QVERIFY2(qAbs(loud - k * 20) <= 2, qPrintable(QStringLiteral("track %1 is loud from column %2").arg(k).arg(loud)));
	}

	snurra_node node;
	node.add_lanes({ path }, 0);
	QCOMPARE(node.tile_count(), 4);
	const QStringList stems{ QStringLiteral("drums"), QStringLiteral("bass"), QStringLiteral("other"), QStringLiteral("vocals") };
	QList<snurra_tile *> lanes(4, nullptr);
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) {
		QCOMPARE(tile->column(), 0);
		QVERIFY(tile->row() >= 0 && tile->row() < 4);
		lanes[tile->row()] = tile;
	}
	for (int i = 0; i < 4; ++i) {
		QVERIFY(lanes[i]);
		QTRY_COMPARE_WITH_TIMEOUT(lanes[i]->deck()->audio_track(), i + 1, 5000);
		QCOMPARE(lanes[i]->state().audio_track, i + 1);
		QLabel *title = lanes[i]->findChild<QLabel *>(QStringLiteral("snurra-handle"));
		QVERIFY(title);
		QCOMPARE(title->text(), QStringLiteral("song -- ") + stems[i]);
	}
	node.add_lanes({ path }, 0);
	QCOMPARE(node.tile_count(), 8);
	QList<int> rows;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) rows << tile->row();
	std::sort(rows.begin(), rows.end());
	QCOMPARE(rows, (QList<int>{ 0, 1, 2, 3, 4, 5, 6, 7 }));

	QByteArray bytes;
	QDataStream out(&bytes, QIODevice::WriteOnly);
	out << lanes[2]->state();
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.audio_track, 3);
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * Stems from a plain track (project.md sec 3e, step 2): Demucs -- here a
 * stand-in that hands over four FLAC files as Demucs lays them out --
 * run from the player's menu; what it makes kept as one .stem.mka, the
 * track's own sound (Vorbis, which MP4 cannot hold) first; the tile
 * replaced by a lane a stem, each playing its own. Asked again, the kept
 * file is used and Demucs is not run. A Demucs that fails says why.
 */
void video_test::a_plain_track_is_separated_into_its_stems_once() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QDir work(m_dir.filePath(QStringLiteral("separating")));
	QVERIFY(work.mkpath(QStringLiteral("made")));
	/* Each loud from its own time, stem k from 0.4 (k + 1) and faint until
	 * then; the mix, which is their sum, from 0. */
	auto tone = [&](const QString &to, const QString &level, const QString &codec) {
		QProcess ffmpeg;
		ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
		                         QStringLiteral("lavfi"), QStringLiteral("-i"),
		                         QStringLiteral("aevalsrc='(%1)*sin(2*PI*440*t)|(%1)*sin(2*PI*440*t)':d=2:s=44100").arg(level),
		                         QStringLiteral("-c:a"), codec, to });
		return ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0;
	};
	const QStringList stems{ QStringLiteral("drums"), QStringLiteral("bass"), QStringLiteral("other"), QStringLiteral("vocals") };
	QStringList levels;
	for (int k = 0; k < 4; ++k) {
		levels << QStringLiteral("if(gte(t,%1),0.2,0.07)").arg(0.4 * (k + 1));
		QVERIFY(tone(work.filePath(QStringLiteral("made/%1.flac").arg(stems[k])), levels[k], QStringLiteral("flac")));
	}
	const QString song = work.filePath(QStringLiteral("song.ogg"));
	QVERIFY(tone(song, levels.join(QLatin1Char('+')), QStringLiteral("libvorbis")));
	/* Demucs' layout: OUT/MODEL/<--filename>, here {stem}.{ext}. */
	const QString demucs = work.filePath(QStringLiteral("demucs"));
	{
		QFile script(demucs);
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write("#!/bin/sh\n"
		             "out=\n"
		             "while [ $# -gt 0 ]; do case \"$1\" in -o) out=$2; shift ;; esac; shift; done\n"
		             "[ -n \"$out\" ] || exit 3\n"
		             "mkdir -p \"$out/htdemucs\" || exit 4\n"
		             "printf ' 40%%|####      | 1/2\\r100%%|##########| 2/2\\n' >&2\n"
		             "for s in drums bass other vocals; do cp \"$SNURRA_TEST_STEMS/$s.flac\" \"$out/htdemucs/\" || exit 5; done\n"
		             "echo ran >> \"$SNURRA_TEST_STEMS/runs\"\n");
		script.close();
		QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
	}
	qputenv("SNURRA_DEMUCS", demucs.toLocal8Bit());
	qputenv("SNURRA_TEST_STEMS", work.filePath(QStringLiteral("made")).toLocal8Bit());
	const auto restore = qScopeGuard([] {
		qunsetenv("SNURRA_DEMUCS");
		qunsetenv("SNURRA_TEST_STEMS");
	});
	QVERIFY(snurra_separation::kept(song).isEmpty());

	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	node.add_lanes({ song }, 0);
	QCOMPARE(node.tile_count(), 1);
	/* By the bar's "stems", where the window shows the track's name (the
	 * holder, 2026-12-14: "Still no idea how to control stems"). */
	QToolButton *bar_stems = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-stems"));
	QVERIFY(bar_stems);
	node.resize(900, node.height());
	QTRY_VERIFY_WITH_TIMEOUT(bar_stems->isVisible(), 2000);
	QCOMPARE(bar_stems->accessibleName(), QStringLiteral("Make stems"));
	bar_stems->click();
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 4, 30000);
	/* Its stems the lanes now: nothing left to make. */
	QTRY_VERIFY_WITH_TIMEOUT(!bar_stems->isVisible(), 2000);
	const QString kept = snurra_separation::kept(song);
	QVERIFY(!kept.isEmpty());
	QCOMPARE(QFileInfo(kept).fileName(), QStringLiteral("song.stem.mka"));
	QCOMPARE(snurra_stem_names(kept), stems);
	/* Nothing of Demucs' working left beside it. */
	QCOMPARE(QDir(QFileInfo(kept).path() + QStringLiteral("/..")).entryList({ QStringLiteral("work-*") }, QDir::Dirs).size(), 0);
	/* The stems, their version and what they are of, and nothing else. */
	QCOMPARE(QDir(QFileInfo(kept).path()).entryList(QDir::Files),
	         (QStringList{ QStringLiteral("song.stem.mka"), QStringLiteral("song.stem.mka.of"), QStringLiteral("song.stem.mka.version") }));
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   /* the tile replaced */
	QCOMPARE(node.findChildren<snurra_tile *>().size(), 4);
	QList<snurra_tile *> lanes(4, nullptr);
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) {
		QVERIFY(tile->row() >= 0 && tile->row() < 4);
		lanes[tile->row()] = tile;
	}
	for (int i = 0; i < 4; ++i) {
		QVERIFY(lanes[i]);
		QTRY_COMPARE_WITH_TIMEOUT(lanes[i]->deck()->audio_track(), i + 1, 5000);
		QLabel *title = lanes[i]->findChild<QLabel *>(QStringLiteral("snurra-handle"));
		QVERIFY(title);
		QCOMPARE(title->text(), QStringLiteral("song -- ") + stems[i]);
	}
	/* Each track its own: the mix loud from the start, stem k from
	 * 0.4 (k + 1) s, 20 columns a 0.4 s. */
	for (int k = 0; k < 5; ++k) {
		std::vector<float> columns(100, -1);
		std::atomic<int> done{ 0 };
		{
			snurra_peaks peaks(kept, 48000, 100, [&](int first, const std::vector<snurra_peak> &values) {
				for (size_t i = 0; i < values.size(); ++i) columns[size_t(first) + i] = values[i].all;
				done += int(values.size());
			}, k);
			QTRY_COMPARE_WITH_TIMEOUT(done.load(), 100, 10000);
		}
		int loud = 0;
		while (loud < 100 && columns[size_t(loud)] < 0.1f) ++loud;
		QVERIFY2(qAbs(loud - k * 20) <= 2, qPrintable(QStringLiteral("track %1 is loud from column %2").arg(k).arg(loud)));
	}

	/* Again: from what was kept, Demucs not run a second time. */
	snurra_node again;
	again.add_lanes({ song }, 0);
	again.separate(again.findChild<snurra_tile *>());
	QTRY_COMPARE_WITH_TIMEOUT(again.tile_count(), 4, 5000);
	QFile runs(work.filePath(QStringLiteral("made/runs")));
	QVERIFY(runs.open(QIODevice::ReadOnly));
	QCOMPARE(runs.readAll(), QByteArray("ran\n"));

	/* A Demucs that fails: its own last line, and nothing kept. */
	{
		QFile script(demucs);
		QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Truncate));
		script.write("#!/bin/sh\necho 'RuntimeError: out of memory' >&2\nexit 1\n");
	}
	const QString other = work.filePath(QStringLiteral("other.ogg"));
	/* A sound of its own: a copy of the song would take the song's stems
	 * by its sound (stems_in_the_cache_are_found_again_by_their_sound). */
	QVERIFY(tone(other, QStringLiteral("0.3"), QStringLiteral("libvorbis")));
	snurra_separation separation;
	QSignalSpy failed(&separation, &snurra_separation::failed);
	QVERIFY(separation.start(other));
	QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 10000);
	QCOMPARE(failed.first().first().toString(), QStringLiteral("Demucs failed: RuntimeError: out of memory"));
	QVERIFY(snurra_separation::kept(other).isEmpty());
	QVERIFY(!separation.running());

	/* None at all: said, not started. */
	qputenv("SNURRA_DEMUCS", work.filePath(QStringLiteral("none")).toLocal8Bit());
	QVERIFY(snurra_separation::program().isEmpty());
	QVERIFY(!separation.start(other));
	QVERIFY(separation.error().contains(QStringLiteral("Demucs")));
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

namespace {
#ifdef CONFIG_SNURRA_STEMS
/* A stand-in Demucs, in its layout: OUT/MODEL/{stem}.{ext}, the tune's
 * own sound in four parts; or, where $SNURRA_TEST_STEMS has one, its
 * files as they are. */
bool write_fake_demucs(const QString &to) {
	QFile script(to);
	if (!script.open(QIODevice::WriteOnly)) return false;
	script.write("#!/bin/sh\n"
	             "out=; tune=\n"
	             "while [ $# -gt 0 ]; do case \"$1\" in -o) out=$2; shift ;; -n|-d|--filename|--clip-mode) shift ;; -*) ;; *) tune=$1 ;; esac; shift; done\n"
	             "[ -n \"$out\" ] || exit 3\n"
	             "mkdir -p \"$out/htdemucs\" || exit 4\n"
	             "if [ -f \"$SNURRA_TEST_STEMS/drums.flac\" ]; then cp \"$SNURRA_TEST_STEMS\"/*.flac \"$out/htdemucs/\" || exit 5\n"
	             "else\n"
	             "	cd \"$out/htdemucs\" || exit 6\n"
	             "	ffmpeg -nostdin -v error -i \"$tune\" -af volume=0.25 -map a -c:a flac drums.flac || exit 7\n"
	             "	for s in bass other vocals; do cp drums.flac $s.flac || exit 8; done\n"
	             "fi\n"
	             "nice > \"$SNURRA_TEST_STEMS/nice\"\n"
	             "echo ran >> \"$SNURRA_TEST_STEMS/runs\"\n");
	script.close();
	return script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

/* A separation run to its end: what it kept, or why not. */
QString separate_now(const QString &track) {
	snurra_separation separation;
	QSignalSpy finished(&separation, &snurra_separation::finished);
	QSignalSpy failed(&separation, &snurra_separation::failed);
	if (!separation.start(track)) return QStringLiteral("not started: ") + separation.error();
	if (!QTest::qWaitFor([&] { return !finished.isEmpty() || !failed.isEmpty(); }, 30000)) return QStringLiteral("not done");
	return failed.isEmpty() ? finished.first().first().toString() : QStringLiteral("failed: ") + failed.first().first().toString();
}
#endif
}

/*
 * What Demucs made is written off the thread that separates (separate.h):
 * 100 to 150 MB to a USB 2 stick took 10 to 30 s on the GUI's thread, and
 * froze the decks mid-set. A write made slow here: the thread's own timer
 * keeps firing meanwhile, and finished() comes back to it.
 */
void video_test::stems_are_written_off_the_thread_that_separates() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QDir work(m_dir.filePath(QStringLiteral("off-thread")));
	QVERIFY(work.mkpath(QStringLiteral("made")) && work.mkpath(QStringLiteral("music")));
	auto tone = [&](const QString &to, int hz, const QString &codec) {
		QProcess ffmpeg;
		ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
		                         QStringLiteral("-i"), QStringLiteral("sine=f=%1:d=2:sample_rate=44100").arg(hz), QStringLiteral("-c:a"), codec, to });
		return ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0;
	};
	const QStringList names{ QStringLiteral("drums"), QStringLiteral("bass"), QStringLiteral("other"), QStringLiteral("vocals") };
	const QString song = work.filePath(QStringLiteral("music/song.ogg"));
	QVERIFY(tone(song, 440, QStringLiteral("libvorbis")));
	QVERIFY(write_fake_demucs(work.filePath(QStringLiteral("demucs"))));
	qputenv("SNURRA_DEMUCS", work.filePath(QStringLiteral("demucs")).toLocal8Bit());
	qputenv("SNURRA_TEST_STEMS", work.filePath(QStringLiteral("made")).toLocal8Bit());
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);
	std::atomic<bool> writing{ false };
	std::atomic<QThread *> writer{ nullptr };
	snurra_stems_keeping_hook = [&] {
		writer = QThread::currentThread();
		writing = true;
		std::this_thread::sleep_for(std::chrono::milliseconds(1500));
		writing = false;
	};
	const auto restore = qScopeGuard([] {
		snurra_stems_keeping_hook = nullptr;
		qunsetenv("SNURRA_DEMUCS");
		qunsetenv("SNURRA_TEST_STEMS");
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), false);
	});
	int ticks_while_writing = 0;
	QTimer timer;
	timer.setInterval(20);
	QObject::connect(&timer, &QTimer::timeout, [&] {
		if (writing) ++ticks_while_writing;
	});
	timer.start();
	snurra_separation separation;
	QSignalSpy finished(&separation, &snurra_separation::finished);
	QVERIFY(separation.start(song));
	QTRY_VERIFY_WITH_TIMEOUT(writer.load() != nullptr, 20000);
	QVERIFY(separation.running());
	QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
	QVERIFY(!separation.running());
	QVERIFY(writer.load() != QThread::currentThread());
	/* 75 at 20 ms in 1.5 s; a loaded machine lets far fewer through, but
	 * none at all is the GUI's thread held. */
	QVERIFY2(ticks_while_writing >= 10, qPrintable(QStringLiteral("the timer fired %1 times in the write").arg(ticks_while_writing)));
	QCOMPARE(finished.first().first().toString(), snurra_separation::beside_file(song));
	QCOMPARE(snurra_stem_names(snurra_separation::beside_file(song)), names);
	/* Demucs behind what plays, whatever this process is at. */
	QFile nice(work.filePath(QStringLiteral("made/nice")));
	QVERIFY(nice.open(QIODevice::ReadOnly));
	const int behind = nice.readAll().trimmed().toInt();
	QVERIFY2(behind >= 10, qPrintable(QStringLiteral("Demucs ran at nice %1").arg(behind)));

	/* Stopped while it writes: written all the same, nothing said, and
	 * the separation gone before the write ends harms nothing. */
	const QString again = work.filePath(QStringLiteral("music/again.ogg"));
	QVERIFY(tone(again, 330, QStringLiteral("libvorbis")));
	writer = nullptr;
	{
		auto *gone = new snurra_separation;
		QVERIFY(gone->start(again));
		QTRY_VERIFY_WITH_TIMEOUT(writer.load() != nullptr, 20000);
		delete gone;
	}
	QTRY_VERIFY_WITH_TIMEOUT(!snurra_separation::kept(again).isEmpty(), 10000);
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * Written beside under a name of this write's own (separate.h): another
 * snurra writing the same track's, on a share, keeps its temporary file,
 * and one left by a write that never ended, an hour old, goes. A copy of
 * the stems cut short is not used. A track's name too long for the stem
 * file's is shortened, not a reason to leave the folder; nor is a stem
 * FFmpeg cannot read, which only that track's separation fails of. And
 * kept() asks the files once in a while, not each time.
 */
void video_test::stems_beside_are_written_under_a_name_of_their_own() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QDir work(m_dir.filePath(QStringLiteral("own-name")));
	QVERIFY(work.mkpath(QStringLiteral("made")) && work.mkpath(QStringLiteral("broken")) && work.mkpath(QStringLiteral("music"))
	        && work.mkpath(QStringLiteral("stick")));
	auto tone = [&](const QString &to, int hz, const QString &codec) {
		QProcess ffmpeg;
		ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
		                         QStringLiteral("-i"), QStringLiteral("sine=f=%1:d=12:sample_rate=44100").arg(hz), QStringLiteral("-c:a"), codec, to });
		return ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0;
	};
	const QStringList names{ QStringLiteral("drums"), QStringLiteral("bass"), QStringLiteral("other"), QStringLiteral("vocals") };
	for (int k = 0; k < 4; ++k) QVERIFY(tone(work.filePath(QStringLiteral("broken/%1.flac").arg(names[k])), 220 * (k + 1), QStringLiteral("flac")));
	{
		/* Not FLAC at all: FFmpeg's own error, not the folder's. */
		QFile drums(work.filePath(QStringLiteral("broken/drums.flac")));
		QVERIFY(drums.open(QIODevice::WriteOnly | QIODevice::Truncate));
		drums.write(QByteArray(4096, 'x'));
	}
	QVERIFY(write_fake_demucs(work.filePath(QStringLiteral("demucs"))));
	qputenv("SNURRA_DEMUCS", work.filePath(QStringLiteral("demucs")).toLocal8Bit());
	qputenv("SNURRA_TEST_STEMS", work.filePath(QStringLiteral("made")).toLocal8Bit());
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);
	const auto restore = qScopeGuard([] {
		qunsetenv("SNURRA_DEMUCS");
		qunsetenv("SNURRA_TEST_STEMS");
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), false);
	});

	/* A stem FFmpeg cannot read: that track failed, its folder still
	 * written to for the next. */
	const QString first = work.filePath(QStringLiteral("music/first.ogg"));
	QVERIFY(tone(first, 440, QStringLiteral("libvorbis")));
	qputenv("SNURRA_TEST_STEMS", work.filePath(QStringLiteral("broken")).toLocal8Bit());
	const QString said = separate_now(first);
	QVERIFY2(said.startsWith(QStringLiteral("failed: ")), qPrintable(said));
	QVERIFY(!QFileInfo::exists(work.filePath(QStringLiteral("music/.snurra-stems"))));
	qputenv("SNURRA_TEST_STEMS", work.filePath(QStringLiteral("made")).toLocal8Bit());

	/* Another's temporary file, of a snurra before this one's names and
	 * being written now, and one left two hours ago. */
	const QString song = work.filePath(QStringLiteral("music/song.ogg"));
	QVERIFY(tone(song, 550, QStringLiteral("libvorbis")));
	const QString beside = snurra_separation::beside_file(song);
	QVERIFY(QDir().mkpath(QFileInfo(beside).path()));
	const QString theirs = beside + QStringLiteral(".part"), left = beside + QStringLiteral(".0123456789ab.part");
	for (const QString &name : { theirs, left }) {
		QFile file(name);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("half a file");
	}
	{
		QFile file(left);
		QVERIFY(file.open(QIODevice::ReadWrite));
		QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(-7200), QFileDevice::FileModificationTime));
	}
	QCOMPARE(separate_now(song), beside);
	QCOMPARE(snurra_stem_names(beside), names);
	QVERIFY2(QFileInfo::exists(theirs), "another write's temporary file taken");
	QVERIFY2(!QFileInfo::exists(left), "a temporary file left two hours ago kept");
	QFile file(theirs);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), QByteArray("half a file"));
	file.close();
	QCOMPARE(QDir(QFileInfo(beside).path()).entryList(QDir::Files | QDir::Hidden), (QStringList{ QFileInfo(beside).fileName(), QFileInfo(theirs).fileName() }));

	/* Asked again at once: the files not looked at again. */
	QCOMPARE(snurra_separation::kept(song), beside);
	const int looked = snurra_separation::looked();
	QCOMPARE(snurra_separation::kept(song), beside);
	QCOMPARE(snurra_separation::looked(), looked);

	/* Copied to a stick and cut short, as a copy not let finish: not
	 * used, though its header says it all. */
	const QString copied = work.filePath(QStringLiteral("stick/song.ogg"));
	const QString copied_beside = snurra_separation::beside_file(copied);
	QVERIFY(QDir().mkpath(QFileInfo(copied_beside).path()));
	QVERIFY(QFile::copy(song, copied));
	{
		QFile whole(beside), cut(copied_beside);
		QVERIFY(whole.open(QIODevice::ReadOnly) && cut.open(QIODevice::WriteOnly));
		cut.write(whole.read(whole.size() / 2));
	}
	QVERIFY(snurra_separation::kept(copied).isEmpty());
	/* Whole, it is. */
	QVERIFY(QFile::remove(copied_beside) && QFile::copy(beside, copied_beside));
	QTRY_COMPARE_WITH_TIMEOUT(snurra_separation::kept(copied), copied_beside, snurra_separation::KEPT_CHECKED_MS + 3000);

	/* A name as long as a file's can be: the stem file's shortened to fit
	 * with its temporary name, beside all the same, and found by the same
	 * rule; two such alike to the cut keep one each. */
	const QString longest = QString(250, QLatin1Char('a')), other = QString(249, QLatin1Char('a')) + QLatin1Char('b');
	const QString long_one = work.filePath(QStringLiteral("music/") + longest + QStringLiteral(".ogg"));
	const QString long_two = work.filePath(QStringLiteral("music/") + other + QStringLiteral(".ogg"));
	QVERIFY(tone(long_one, 660, QStringLiteral("libvorbis")) && tone(long_two, 770, QStringLiteral("libvorbis")));
	const QString long_beside = snurra_separation::beside_file(long_one);
	QVERIFY(QFile::encodeName(QFileInfo(long_beside).fileName()).size() + 18 <= 255);
	QVERIFY(QFileInfo(long_beside).fileName().endsWith(QLatin1String(".stem.mka")));
	QVERIFY(QFileInfo(long_beside).fileName() != QFileInfo(snurra_separation::beside_file(long_two)).fileName());
	QCOMPARE(separate_now(long_one), long_beside);
	QCOMPARE(snurra_separation::kept(long_one), long_beside);
	/* The folder still taken for the next. */
	const QString after = work.filePath(QStringLiteral("music/after.ogg"));
	QVERIFY(tone(after, 880, QStringLiteral("libvorbis")));
	QCOMPARE(separate_now(after), snurra_separation::beside_file(after));
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

namespace {
#ifdef CONFIG_SNURRA_STEMS
/* A test's own stems: tones for Demucs to "make", a stand-in Demucs, the
 * cache a folder of the test's own (the index of the cache follows it),
 * and writing beside the music as asked. Put back as it goes. */
struct stems_bench {
	QString ffmpeg;
	QDir work;
	QStringList names{ QStringLiteral("drums"), QStringLiteral("bass"), QStringLiteral("other"), QStringLiteral("vocals") };
	QByteArray cache_before = qgetenv("SNURRA_CACHE");
	stems_bench(const QString &ffmpeg_, const QString &dir) : ffmpeg(ffmpeg_), work(dir) {}
	~stems_bench() {
		qunsetenv("SNURRA_DEMUCS");
		qunsetenv("SNURRA_TEST_STEMS");
		qputenv("SNURRA_CACHE", cache_before);
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), false);
	}
	bool run(const QStringList &arguments) {
		QProcess one;
		one.start(ffmpeg, QStringList{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y") } + arguments);
		return one.waitForFinished(60000) && one.exitCode() == 0;
	}
	bool tone(const QString &to, int hz, int seconds, const QString &codec) {
		return run({ QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=%1:d=%2:sample_rate=44100").arg(hz).arg(seconds),
		             QStringLiteral("-c:a"), codec, to });
	}
	/* Noise, which FLAC cannot make small: a sine's 20 s fit in less than
	 * the sound's key reads. */
	bool noise(const QString &to, int seconds) {
		return run({ QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("anoisesrc=d=%1:r=44100:a=0.3").arg(seconds),
		             QStringLiteral("-ac"), QStringLiteral("2"), QStringLiteral("-c:a"), QStringLiteral("flac"), to });
	}
	/* Its tags changed, its sound copied as it is. */
	bool retag(const QString &from, const QString &to) {
		return run({ QStringLiteral("-i"), from, QStringLiteral("-map"), QStringLiteral("0"), QStringLiteral("-c"), QStringLiteral("copy"),
		             QStringLiteral("-metadata"), QStringLiteral("title=Another title"), QStringLiteral("-metadata"), QStringLiteral("artist=Somebody else"), to });
	}
	bool ready(bool beside) {
		if (!work.mkpath(QStringLiteral("made")) || !work.mkpath(QStringLiteral("music")) || !work.mkpath(QStringLiteral("elsewhere"))
		    || !work.mkpath(QStringLiteral("cache")))
			return false;
		if (!write_fake_demucs(work.filePath(QStringLiteral("demucs")))) return false;
		qputenv("SNURRA_DEMUCS", work.filePath(QStringLiteral("demucs")).toLocal8Bit());
		qputenv("SNURRA_TEST_STEMS", work.filePath(QStringLiteral("made")).toLocal8Bit());
		qputenv("SNURRA_CACHE", work.filePath(QStringLiteral("cache")).toLocal8Bit());
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), beside);
		return true;
	}
	int runs() const {
		QFile file(work.filePath(QStringLiteral("made/runs")));
		return file.open(QIODevice::ReadOnly) ? int(file.readAll().count('\n')) : 0;
	}
};
#endif
}

#ifdef CONFIG_SNURRA_STEMS
namespace {
/* Four sounds of their own, half as loud as one another, both channels;
 * the drums with a peak past full scale. */
constexpr int SUM_FRAMES = 6 * 44100;
std::vector<std::vector<float>> four_sounds() {
	std::vector<std::vector<float>> sounds(4, std::vector<float>(size_t(2 * SUM_FRAMES)));
	uint32_t dice = 12345;
	double low = 0;
	for (int i = 0; i < SUM_FRAMES; ++i) {
		const double t = i / 44100.0;
		dice = dice * 1664525u + 1013904223u;
		const double noise = double(dice) / 4294967296.0 - 0.5;
		low += 0.02 * (noise - low);
		const double beat = std::exp(-std::fmod(t, 0.47) * 9);
		/* Silent for the last of it: Matroska's whole milliseconds cut a
		 * WAV's end by up to one. */
		if (i >= SUM_FRAMES - 441) break;
		sounds[0][size_t(2 * i)] = sounds[0][size_t(2 * i + 1)] = float(1.35 * beat * std::sin(2 * M_PI * 130 * t * (1 + 0.3 * beat)));
		sounds[1][size_t(2 * i)] = sounds[1][size_t(2 * i + 1)] = float(0.2 * std::sin(2 * M_PI * (55 + 11 * int(t)) * t));
		sounds[2][size_t(2 * i)] = float(2 * low);
		sounds[2][size_t(2 * i + 1)] = float(0.2 * noise);
		sounds[3][size_t(2 * i)] = sounds[3][size_t(2 * i + 1)] = float(0.15 * std::sin(2 * M_PI * 700 * t + 5 * std::sin(2 * M_PI * 3.1 * t)));
	}
	return sounds;
}

/* A WAV of floats, as Demucs writes one when asked for no clipping. */
bool write_floats(const QString &to, const std::vector<float> &sound, int channels = 2) {
	QFile file(to);
	if (!file.open(QIODevice::WriteOnly)) return false;
	QByteArray head;
	QDataStream out(&head, QIODevice::WriteOnly);
	out.setByteOrder(QDataStream::LittleEndian);
	const quint32 bytes = quint32(sound.size() * sizeof(float));
	out.writeRawData("RIFF", 4);
	out << quint32(36 + bytes);
	out.writeRawData("WAVEfmt ", 8);
	out << quint32(16) << quint16(3) << quint16(channels) << quint32(44100) << quint32(44100 * 4 * channels) << quint16(4 * channels) << quint16(32);
	out.writeRawData("data", 4);
	out << bytes;
	file.write(head);
	return file.write(reinterpret_cast<const char *>(sound.data()), bytes) == bytes;
}

std::vector<snurra_stem_sound> kept_sounds(const QString &stems) {
	std::vector<snurra_stem_sound> sounds;
	for (int k = 1; k <= 4; ++k) sounds.push_back({ stems, k, 1 });
	return sounds;
}
}
#endif

/*
 * Stems that do not add up to their tune are put right or not kept
 * (stem_sum.h, project.md #stem-sum; the holder, 2027-01-01: "levels for
 * stems so the waveforms become almost inseparable after mixing, this
 * should be made into the verification test after a successful stem
 * separation"). A stand-in Demucs that leaves them be; an older one, that
 * knows no such thing and turns the loud drums down by their peak; one
 * whose stems begin an encoder's delay late; a tune of one channel; and
 * one that hands over another tune's.
 */
void video_test::stems_add_up_to_their_tune_or_are_not_kept() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	stems_bench bench(m_ffmpeg, m_dir.filePath(QStringLiteral("adding-up")));
	QVERIFY(bench.ready(false));
	QDir &work = bench.work;
	const std::vector<std::vector<float>> sounds = four_sounds();
	std::vector<float> sum(sounds[0].size());
	float peak = 0;
	for (size_t i = 0; i < sum.size(); ++i) {
		for (const std::vector<float> &one : sounds) sum[i] += one[i];
		peak = std::max(peak, std::abs(sounds[0][i]));
	}
	QVERIFY(peak > 1.1f);
	auto made = [&](int k) { return work.filePath(QStringLiteral("made/%1.wav").arg(bench.names[k])); };
	const QString demucs = work.filePath(QStringLiteral("demucs"));
	auto stand_in = [&] {
		QFile script(demucs);
		if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
		script.write("#!/bin/sh\n"
		             "out=\n");
		script.write("while [ $# -gt 0 ]; do case \"$1\" in -o) out=$2; shift ;; esac; shift; done\n"
		             "mkdir -p \"$out/htdemucs\" && cp \"$SNURRA_TEST_STEMS\"/*.wav \"$out/htdemucs/\"\n");
		script.close();
		return script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
	};
	/* How far the kept stems are from the tune as a deck reads them, and
	 * how loud the drums are. */
	auto kept_as = [&](const QString &tune, double &left, double &drums) {
		const QString said = separate_now(tune);
		if (said != snurra_separation::kept_file(tune)) return said;
		const snurra_stem_sum now = snurra_weigh_stems(tune, kept_sounds(said));
		left = now.left_db;
		drums = now.peaks.empty() ? 0 : now.peaks[0];
		return now.why;
	};
	double left = 0, drums = 0;

	const QString tune = work.filePath(QStringLiteral("music/whole.wav"));
	QVERIFY(write_floats(tune, sum));
	for (int k = 0; k < 4; ++k) QVERIFY(write_floats(made(k), sounds[size_t(k)]));
	QVERIFY(stand_in());
	QCOMPARE(kept_as(tune, left, drums), QString());
	QVERIFY2(left < -60, qPrintable(QString::number(left)));
	QVERIFY2(std::abs(drums - peak) < 0.001, qPrintable(QStringLiteral("drums to %1 of %2").arg(drums).arg(peak)));

	/* Turned down by its peak, as Demucs does unasked. */
	std::vector<float> down = sounds[0];
	/* And in 16 bits, by 32767 and cut off: its peak 32442 of 32768. */
	for (float &v : down) v = std::trunc(v / (1.01f * peak) * 32767) / 32768;
	QVERIFY(write_floats(made(0), down));
	std::vector<snurra_stem_sound> as_made;
	for (int k = 0; k < 4; ++k) as_made.push_back({ made(k), 0, 1 });
	const snurra_stem_sum wrong = snurra_weigh_stems(tune, as_made);
	QVERIFY2(wrong.read && wrong.left_db > -15 && wrong.left_db < -3, qPrintable(QString::number(wrong.left_db)));
	QVERIFY2(std::abs(wrong.levels[0] - 1.01 * peak) < 0.002, qPrintable(QString::number(wrong.levels[0])));
	for (size_t k = 1; k < 4; ++k) QCOMPARE(wrong.levels[k], 1.0);
	const QString older = work.filePath(QStringLiteral("music/older.wav"));
	QVERIFY(write_floats(older, sum));
	/* Not the stems of the one before, which has the same sound. */
	QVERIFY(QFile::remove(tune) && QDir(work.filePath(QStringLiteral("cache/stems"))).removeRecursively());
	QCOMPARE(kept_as(older, left, drums), QString());
	QVERIFY2(left < -60, qPrintable(QString::number(left)));
	QVERIFY2(std::abs(drums - peak) < 0.002, qPrintable(QStringLiteral("drums to %1 of %2").arg(drums).arg(peak)));
	/* Stems made before they were weighed: mended where they are. */
	const QString old = snurra_separation::kept_file(older);
	QStringList files;
	for (int k = 0; k < 4; ++k) {
		files << work.filePath(QStringLiteral("made/%1.flac").arg(bench.names[k]));
		QVERIFY(bench.run({ QStringLiteral("-i"), made(k), QStringLiteral("-sample_fmt"), QStringLiteral("s16"), files.last() }));
	}
	QString why;
	QVERIFY(QFile::remove(old) && snurra_mux_stems(older, files, bench.names, old, &why));
	for (const QString &file : std::as_const(files)) QVERIFY(QFile::remove(file));
	QVERIFY(snurra_weigh_stems(older, kept_sounds(old)).left_db > -15);
	QVERIFY2(snurra_separation::mend_kept(older, why), qPrintable(why));
	QCOMPARE(snurra_stem_names(old), bench.names);
	QVERIFY(snurra_weigh_stems(older, kept_sounds(old)).left_db < -60);
	const QDateTime mended = QFileInfo(old).lastModified();
	QVERIFY(snurra_separation::mend_kept(older, why));
	QCOMPARE(QFileInfo(old).lastModified(), mended);   /* once */

	/* Late by an MP3 encoder's delay. */
	constexpr int LATE = 1105;
	for (int k = 0; k < 4; ++k) {
		std::vector<float> late(size_t(2 * LATE), 0.0f);
		late.insert(late.end(), sounds[size_t(k)].begin(), sounds[size_t(k)].end());
		QVERIFY(write_floats(made(k), late));
	}
	QVERIFY(QDir(work.filePath(QStringLiteral("cache/stems"))).removeRecursively());
	const QString behind = work.filePath(QStringLiteral("music/behind.wav"));
	QVERIFY(QFile::rename(older, behind));
	QCOMPARE(kept_as(behind, left, drums), QString());
	QVERIFY2(left < -60, qPrintable(QString::number(left)));

	/* One channel: in two, 3 dB lower than Demucs writes it. */
	const QString single = work.filePath(QStringLiteral("music/single.wav"));
	std::vector<float> one(sum.size() / 2);
	for (size_t i = 0; i < one.size(); ++i) one[i] = sum[2 * i] - sounds[2][2 * i];
	QVERIFY(write_floats(single, one, 1));
	for (int k = 0; k < 4; ++k) QVERIFY(write_floats(made(k), k == 2 ? std::vector<float>(sum.size(), 0.0f) : sounds[size_t(k)]));
	QCOMPARE(kept_as(single, left, drums), QString());
	QVERIFY2(left < -60, qPrintable(QString::number(left)));

	/* What Demucs puts in no stem -- a rumble, and its own error, 20 dB
	 * under the tune here -- goes into the one that takes the rest, and the
	 * others are as they were made. */
	const QString rumbling = work.filePath(QStringLiteral("music/rumbling.wav"));
	std::vector<float> more = sum;
	for (size_t i = 0; i < more.size() - 882; ++i) more[i] += float(0.02 * std::sin(2 * M_PI * 12 * double(i / 2) / 44100) + 0.03 * std::sin(double(i * i % 9973)));
	QVERIFY(write_floats(rumbling, more));
	as_made.clear();
	for (int k = 0; k < 4; ++k) {
		QVERIFY(write_floats(made(k), sounds[size_t(k)]));
		as_made.push_back({ made(k), 0, 1 });
	}
	const double without = snurra_weigh_stems(rumbling, as_made).left_db;
	QVERIFY2(without > -25 && without < -14, qPrintable(QString::number(without)));
	QCOMPARE(kept_as(rumbling, left, drums), QString());
	QVERIFY2(left < -60, qPrintable(QString::number(left)));
	QVERIFY2(std::abs(drums - peak) < 0.001, qPrintable(QStringLiteral("drums to %1 of %2").arg(drums).arg(peak)));

	/* AAC that holds its noise as a level alone: what its decoder makes up
	 * for it is another noise each time one source goes back to the start,
	 * and the stems are the tune for all that. */
	std::vector<float> hissing = sum;
	uint32_t dice = 777;
	for (size_t i = 0; i < hissing.size() - 882; ++i) hissing[i] += 0.1f * (float(dice = dice * 1664525u + 1013904223u) / 4294967296.0f - 0.5f);
	const QString hiss = work.filePath(QStringLiteral("made/hiss.raw")), noisy = work.filePath(QStringLiteral("music/noisy.m4a"));
	QVERIFY(write_floats(hiss, hissing));
	QVERIFY(bench.run({ QStringLiteral("-i"), hiss, QStringLiteral("-c:a"), QStringLiteral("aac"), QStringLiteral("-b:a"), QStringLiteral("96k"), noisy }));
	QVERIFY(QFile::remove(hiss));
	const std::unique_ptr<snurra_source> read = snurra_open_source(noisy, 44100, 0);
	std::vector<float> once(sum.size()), twice(sum.size());
	for (std::vector<float> *into : { &once, &twice }) {
		read->seek(0);
		for (int got = 0, n; got < int(sum.size() / 2) && (n = read->read(into->data() + 2 * got, int(sum.size() / 2) - got)) > 0;) got += n;
	}
	double apart = 0, whole = 0;
	for (size_t i = 0; i < once.size(); ++i) {
		apart += std::pow(double(once[i]) - twice[i], 2);
		whole += double(once[i]) * once[i];
	}
	QVERIFY2(apart > whole * 1e-5, "this encoder holds no noise as a level");
	/* What Demucs would make of it as it read it: nobody's own error. */
	std::vector<float> others = once;
	for (size_t i = 0; i < others.size(); ++i) others[i] -= sounds[0][i] + sounds[1][i] + sounds[3][i];
	QVERIFY(write_floats(made(2), others));
	QCOMPARE(kept_as(noisy, left, drums), QString());
	QVERIFY2(left < -60, qPrintable(QString::number(left)));

	/* Another's: said, and nothing kept. */
	const QString other = work.filePath(QStringLiteral("music/other.wav"));
	std::vector<float> backwards(sum.rbegin(), sum.rend());
	QVERIFY(write_floats(other, backwards));
	const QString said = separate_now(other);
	QVERIFY2(said.startsWith(QStringLiteral("failed: ")) && said.contains(QStringLiteral("do not add up")), qPrintable(said));
	QVERIFY(snurra_separation::kept(other).isEmpty());
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * A tune moved, renamed or retagged finds its stems in the cache again by
 * its sound (separate.h, sound_key), where its path's key finds none, and
 * Demucs is not run again; another tune does not, nor one of the same
 * start cut shorter. Beside the music a retag keeps them too.
 */
void video_test::stems_in_the_cache_are_found_again_by_their_sound() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	stems_bench bench(m_ffmpeg, m_dir.filePath(QStringLiteral("by-sound")));
	QVERIFY(bench.ready(false));
	QDir &work = bench.work;

	const QString song = work.filePath(QStringLiteral("music/song.ogg"));
	QVERIFY(bench.tone(song, 440, 2, QStringLiteral("libvorbis")));
	const qint64 song_size = QFileInfo(song).size();
	const QString cached = snurra_separation::kept_file(song);
	QCOMPARE(separate_now(song), cached);
	QCOMPARE(bench.runs(), 1);
	/* Its mix is the track's sound, copied bit for bit: one key. */
	QVERIFY(!snurra_separation::sound_key(song).isEmpty());
	QCOMPARE(snurra_separation::sound_key(cached), snurra_separation::sound_key(song));

	/* Moved and renamed: its path's key finds nothing, its sound does. */
	const QString moved = work.filePath(QStringLiteral("elsewhere/renamed.ogg"));
	QVERIFY(QFile::rename(song, moved));
	QVERIFY(!QFileInfo::exists(snurra_separation::kept_file(moved)));
	QCOMPARE(snurra_separation::kept(moved), cached);
	QCOMPARE(bench.runs(), 1);
	/* And where it is now is written down. */
	const QList<snurra_separation::cached_t> all = snurra_separation::cached();
	QCOMPARE(all.size(), qsizetype(1));
	QCOMPARE(all.first().source, moved);

	/* Retagged: the file is no longer what it was, its sound is. */
	const QString retagged = work.filePath(QStringLiteral("elsewhere/retagged.ogg"));
	QVERIFY(bench.retag(moved, retagged));
	QVERIFY(QFile::remove(moved));
	QVERIFY2(QFileInfo(retagged).size() != song_size, "the retag left the file as it was");
	QCOMPARE(snurra_separation::kept(retagged), cached);
	QCOMPARE(bench.runs(), 1);

	/* Its length written down wrong, as an MP3's was: the stems themselves
	 * are asked before they are refused, and it is put right. */
	QFile of(cached + QStringLiteral(".of"));
	QVERIFY(of.open(QIODevice::ReadOnly));
	QList<QByteArray> lines = of.readAll().split('\n');
	of.close();
	QVERIFY(lines.size() >= 4);
	lines[3] = "300.000";
	QVERIFY(of.open(QIODevice::WriteOnly) && of.write(lines.join('\n')) > 0);
	of.close();
	QDir root = QFileInfo(cached).dir();
	QVERIFY(root.cdUp() && root.mkdir(QStringLiteral("looked at anew")));
	const QString again = work.filePath(QStringLiteral("elsewhere/again.ogg"));
	QVERIFY(QFile::rename(retagged, again));
	QCOMPARE(snurra_separation::kept(again), cached);
	QVERIFY(of.open(QIODevice::ReadOnly));
	QVERIFY(std::abs(of.readAll().split('\n').value(3).toDouble() - 2) < 0.5);
	QCOMPARE(bench.runs(), 1);

	/* Another tune: none. */
	const QString other = work.filePath(QStringLiteral("music/other.ogg"));
	QVERIFY(bench.tone(other, 550, 2, QStringLiteral("libvorbis")));
	QVERIFY(snurra_separation::kept(other).isEmpty());

	/* Of the same start, cut shorter without a new encode: the same key,
	 * and still not its stems, being 12 s short of them. */
	const QString whole = work.filePath(QStringLiteral("music/whole.flac"));
	QVERIFY(bench.noise(whole, 20));
	QVERIFY(QFileInfo(whole).size() > 4 * 256 * 1024);
	QCOMPARE(separate_now(whole), snurra_separation::kept_file(whole));
	QCOMPARE(bench.runs(), 2);
	const QString cut = work.filePath(QStringLiteral("elsewhere/cut.flac"));
	QVERIFY(bench.run({ QStringLiteral("-i"), whole, QStringLiteral("-t"), QStringLiteral("8"), QStringLiteral("-c"), QStringLiteral("copy"), cut }));
	QCOMPARE(snurra_separation::sound_key(cut), snurra_separation::sound_key(whole));
	QVERIFY(snurra_separation::kept(cut).isEmpty());

	/* Beside the music: retagged where it is, its stems its own still. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);
	const QString near = work.filePath(QStringLiteral("music/near.ogg"));
	QVERIFY(bench.tone(near, 660, 2, QStringLiteral("libvorbis")));
	const QString beside = snurra_separation::beside_file(near);
	QCOMPARE(separate_now(near), beside);
	QCOMPARE(bench.runs(), 3);
	const qint64 near_size = QFileInfo(near).size();
	const QString tagged = work.filePath(QStringLiteral("music/near-tagged.ogg"));
	QVERIFY(bench.retag(near, tagged));
	QVERIFY(QFile::remove(near) && QFile::rename(tagged, near));
	QVERIFY(QFileInfo(near).size() != near_size);
	QTRY_COMPARE_WITH_TIMEOUT(snurra_separation::kept(near), beside, snurra_separation::KEPT_CHECKED_MS + 3000);
	QCOMPARE(bench.runs(), 3);
	/* An MP3, whose packets say no time: its end was taken to be at some
	 * 11 s, and retagged it did not match the stems beside it. */
	const QString mp3 = work.filePath(QStringLiteral("music/long.mp3"));
	QVERIFY(bench.run({ QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("anoisesrc=d=45:a=0.3:r=44100:seed=3"), QStringLiteral("-ac"), QStringLiteral("2"),
	                    QStringLiteral("-c:a"), QStringLiteral("libmp3lame"), QStringLiteral("-b:a"), QStringLiteral("320k"), mp3 }));
	QVERIFY(QFileInfo(mp3).size() > 4 * 256 * 1024);
	const QString long_beside = snurra_separation::beside_file(mp3);
	QCOMPARE(separate_now(mp3), long_beside);
	QCOMPARE(bench.runs(), 4);
	const QString mp3_tagged = work.filePath(QStringLiteral("music/long-tagged.mp3"));
	QVERIFY(bench.retag(mp3, mp3_tagged));
	QVERIFY(QFile::remove(mp3) && QFile::rename(mp3_tagged, mp3));
	QTRY_COMPARE_WITH_TIMEOUT(snurra_separation::kept(mp3), long_beside, snurra_separation::KEPT_CHECKED_MS + 3000);
	QCOMPARE(bench.runs(), 4);
	/* Its sound changed, though: made again, as before. */
	QVERIFY(bench.tone(near, 770, 2, QStringLiteral("libvorbis")));
	QTRY_VERIFY_WITH_TIMEOUT(snurra_separation::kept(near).isEmpty(), snurra_separation::KEPT_CHECKED_MS + 3000);
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * The cache's stems removed only at a press (stems_cache.h): those no tune
 * answers to -- their track not where it was, and no tune of the library
 * or the music folder of their sound -- and, asked again, all of them;
 * never one beside the music, and nothing at all by looking, by a menu
 * opened, or by a question answered no.
 */
void video_test::stems_in_the_cache_are_removed_only_at_a_press() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	stems_bench bench(m_ffmpeg, m_dir.filePath(QStringLiteral("at-a-press")));
	QVERIFY(bench.ready(false));
	QDir &work = bench.work;
	const QString music = snurra_music_folder();
	QVERIFY(!music.isEmpty() && QDir().mkpath(music));

	/* Each its own sound: a stays, b is deleted, c moved (and listed), d
	 * moved into the music folder (not listed), e and f made before what
	 * stems are of was written down -- e's tune stays, f's is deleted. */
	QStringList tunes;
	QStringList files;
	for (int i = 0; i < 6; ++i) {
		const QString tune = work.filePath(QStringLiteral("music/%1.ogg").arg(QChar(QLatin1Char(char('a' + i)))));
		QVERIFY(bench.tone(tune, 440 + 110 * i, 2, QStringLiteral("libvorbis")));
		QCOMPARE(separate_now(tune), snurra_separation::kept_file(tune));
		tunes << tune;
		files << snurra_separation::kept_file(tune);
	}
	QCOMPARE(bench.runs(), 6);
	/* And one beside the music, which neither removal is of. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);
	const QString near = work.filePath(QStringLiteral("music/g.ogg"));
	QVERIFY(bench.tone(near, 1200, 2, QStringLiteral("libvorbis")));
	const QString beside = snurra_separation::beside_file(near);
	QCOMPARE(separate_now(near), beside);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), false);

	QVERIFY(QFile::remove(tunes[1]));
	const QString c_moved = work.filePath(QStringLiteral("elsewhere/c moved.ogg"));
	QVERIFY(QFile::rename(tunes[2], c_moved));
	/* d goes into the music folder only once the decks' library, which
	 * reads that folder and asks after its tunes' stems, is gone. */
	const QString d_moved = QDir(music).filePath(QStringLiteral("stems-at-a-press-d.ogg"));
	const auto restore = qScopeGuard([d_moved] { QFile::remove(d_moved); });
	for (int i : { 4, 5 }) QVERIFY(QFile::remove(files[i] + QStringLiteral(".of")));
	QVERIFY(QFile::remove(tunes[5]));
	const QStringList library{ tunes[0], c_moved, tunes[4] };
	auto there = [&](const QList<int> &which) {
		for (int i = 0; i < files.size(); ++i)
			if (QFileInfo::exists(files[i]) != which.contains(i)) return QStringLiteral("%1 %2").arg(files[i], QFileInfo::exists(files[i]) ? QStringLiteral("there") : QStringLiteral("gone"));
		return QFileInfo::exists(beside) ? QString() : QStringLiteral("the stems beside the music gone");
	};

	/* Looked at in every way short of a press: nothing removed. The
	 * moved ones are not asked for, so that only the press can learn
	 * where they went. */
	QCOMPARE(snurra_separation::kept(tunes[0]), files[0]);
	QCOMPARE(snurra_separation::kept(tunes[4]), files[4]);
	int count = 0;
	QVERIFY(snurra_separation::cache_bytes(&count) > 0);
	QCOMPARE(count, 6);
	QCOMPARE(snurra_separation::cached().size(), qsizetype(6));
	QCOMPARE(there({ 0, 1, 2, 3, 4, 5 }), QString());
#ifdef CONFIG_SNURRA_DJ
	{
		/* The decks' library offers it on a right-click, and opening that
		 * removes nothing. */
		snurra_dj dj;
		snurra_library *browser = dj.findChild<snurra_library *>();
		QVERIFY(browser && browser->on_menu);
		QMenu menu;
		browser->on_menu(menu, { tunes[0] });
		QMenu *cache = menu.findChild<QMenu *>(QStringLiteral("snurra-stems-cache"));
		QVERIFY(cache);
		QVERIFY2(cache->title().startsWith(QStringLiteral("Stems in the cache: 6 tune(s), ")), qPrintable(cache->title()));
		QVERIFY(cache->findChild<QAction *>(QStringLiteral("snurra-stems-remove-unanswered")));
		QVERIFY(cache->findChild<QAction *>(QStringLiteral("snurra-stems-remove-all")));
	}
	QCOMPARE(there({ 0, 1, 2, 3, 4, 5 }), QString());
#endif
	QVERIFY(QFile::rename(tunes[3], d_moved));

	QWidget host;
	auto press = [&](const char *action, const char *question) -> QMessageBox * {
		QMenu menu;
		snurra_stems_cache::add_menu(&menu, &host, [&] { return library; });
		QAction *one = menu.findChild<QAction *>(QLatin1String(action));
		if (!one || !one->isEnabled()) return nullptr;
		one->trigger();
		QMessageBox *box = nullptr;
		(void)QTest::qWaitFor([&] { return (box = host.findChild<QMessageBox *>(QLatin1String(question))) != nullptr; }, 30000);
		return box;
	};
	auto answer = [&](QMessageBox *box, QMessageBox::StandardButton with) {
		const QString name = box->objectName();
		box->button(with)->click();
		return QTest::qWaitFor([&] { return host.findChild<QMessageBox *>(name) == nullptr; }, 5000);
	};

	/* Pressed, and answered no: nothing. */
	QMessageBox *ask = press("snurra-stems-remove-unanswered", "snurra-stems-remove-unanswered-ask");
	QVERIFY(ask);
	QVERIFY2(ask->text().startsWith(QStringLiteral("Remove the stems of 2 tune(s) no tune here answers to")), qPrintable(ask->text()));
	/* Named, a line each after the question, in no order of their own. */
	QStringList named = ask->text().split(QLatin1Char('\n')).mid(2);
	named.sort();
	QCOMPARE(named, (QStringList{ QStringLiteral("b"), QStringLiteral("f") }));
	QVERIFY(answer(ask, QMessageBox::Cancel));
	QCOMPARE(there({ 0, 1, 2, 3, 4, 5 }), QString());

	/* Answered yes: the two whose tunes are gone, and only they, their
	 * folders with them. */
	ask = press("snurra-stems-remove-unanswered", "snurra-stems-remove-unanswered-ask");
	QVERIFY(ask);
	QVERIFY(answer(ask, QMessageBox::Yes));
	QTRY_VERIFY_WITH_TIMEOUT(host.findChild<QMessageBox *>(QStringLiteral("snurra-stems-removed")), 5000);
	QVERIFY2(host.findChild<QMessageBox *>(QStringLiteral("snurra-stems-removed"))->text().startsWith(QStringLiteral("2 stem file(s) removed from the cache")),
	         qPrintable(host.findChild<QMessageBox *>(QStringLiteral("snurra-stems-removed"))->text()));
	QVERIFY(answer(host.findChild<QMessageBox *>(QStringLiteral("snurra-stems-removed")), QMessageBox::Ok));
	QCOMPARE(there({ 0, 2, 3, 4 }), QString());
	QVERIFY(!QFileInfo::exists(QFileInfo(files[1]).path()) && !QFileInfo::exists(QFileInfo(files[5]).path()));
	/* The moved still found, as before. */
	QCOMPARE(snurra_separation::kept(c_moved), files[2]);
	QCOMPARE(snurra_separation::kept(d_moved), files[3]);
	/* And none left to ask of. */
	ask = press("snurra-stems-remove-unanswered", "snurra-stems-none-unanswered");
	QVERIFY(ask);
	QVERIFY(answer(ask, QMessageBox::Ok));
	QCOMPARE(there({ 0, 2, 3, 4 }), QString());

	/* All, answered no and then yes: the cache's, and not the one beside. */
	ask = press("snurra-stems-remove-all", "snurra-stems-remove-all-ask");
	QVERIFY(ask);
	QVERIFY2(ask->text().startsWith(QStringLiteral("Remove all 4 stem file(s) in the cache")), qPrintable(ask->text()));
	QVERIFY(answer(ask, QMessageBox::Cancel));
	QCOMPARE(there({ 0, 2, 3, 4 }), QString());
	ask = press("snurra-stems-remove-all", "snurra-stems-remove-all-ask");
	QVERIFY(ask);
	QVERIFY(answer(ask, QMessageBox::Yes));
	QTRY_VERIFY_WITH_TIMEOUT(host.findChild<QMessageBox *>(QStringLiteral("snurra-stems-removed")), 5000);
	QCOMPARE(there({}), QString());
	QVERIFY(snurra_separation::cache_bytes(&count) == 0 && count == 0);
	QCOMPARE(QDir(work.filePath(QStringLiteral("cache/stems"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden), QStringList());
	QVERIFY(snurra_separation::kept(tunes[0]).isEmpty());
	QCOMPARE(snurra_separation::kept(near), beside);
	/* Nothing left, nothing offered. */
	QVERIFY(!press("snurra-stems-remove-all", "snurra-stems-remove-all-ask"));
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

namespace {
#ifdef CONFIG_SNURRA_STEMS
/* A stem file of the cache said to be of an older version, as one made
 * before a new model would be. */
bool make_old_in_cache(const QString &stems) {
	QFile version(stems + QStringLiteral(".version"));
	return version.open(QIODevice::WriteOnly) && version.write("0\n") == 2;
}

/* A stem file beside the music said, in its own tags, to be of an older
 * version: copied with the tag changed and put back over it. */
bool make_old_beside(stems_bench &bench, const QString &stems) {
	const QString copy = stems + QStringLiteral(".old.mka");
	if (!bench.run({ QStringLiteral("-i"), stems, QStringLiteral("-map"), QStringLiteral("0"), QStringLiteral("-c"), QStringLiteral("copy"),
	                 QStringLiteral("-metadata"), QStringLiteral("SNURRA_STEMS_VERSION=0"), copy }))
		return false;
	return QFile::remove(stems) && QFile::rename(copy, stems);
}

/* Each sound the bench makes its own: 300 Hz up, 37 apart. */
int next_hz = 300;
#endif
}

/*
 * The stems' upkeep (separate.h, sweep): each rule that removes, and each
 * that keeps. Removed: the cache's stems of a tune gone with no tune of
 * their sound, of an old version and gone; beside, the folder of a file
 * gone. Kept: a present tune's current stems in the cache and beside, a
 * moved tune's, a separation's work-*, a write beside not an hour old.
 * Out of date but of a tune still there, in the cache and beside: kept,
 * and named to be made again. Beside a track moved elsewhere: into the
 * cache, found there for the tune where it is now.
 */
void video_test::stems_are_removed_by_the_upkeep_only_once_replaced() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	stems_bench bench(m_ffmpeg, m_dir.filePath(QStringLiteral("upkeep-rules")));
	QVERIFY(bench.ready(false));
	QDir &work = bench.work;
	QVERIFY(work.mkpath(QStringLiteral("near")));
	auto tune = [&](const QString &name) {
		const QString path = work.filePath(name);
		return bench.tone(path, next_hz += 37, 2, QStringLiteral("libvorbis")) ? path : QString();
	};
	/* In the cache. */
	const QString kept_tune = tune(QStringLiteral("music/kept.ogg"));
	const QString gone_tune = tune(QStringLiteral("music/gone.ogg"));
	const QString moved_tune = tune(QStringLiteral("music/moved.ogg"));
	const QString old_tune = tune(QStringLiteral("music/old.ogg"));
	const QString old_gone_tune = tune(QStringLiteral("music/old-gone.ogg"));
	QStringList cached;
	for (const QString &one : { kept_tune, gone_tune, moved_tune, old_tune, old_gone_tune }) {
		QVERIFY(!one.isEmpty());
		cached << snurra_separation::kept_file(one);
		QCOMPARE(separate_now(one), cached.last());
	}
	const QString &kept_stems = cached[0], &gone_stems = cached[1], &moved_stems = cached[2], &old_stems = cached[3], &old_gone_stems = cached[4];
	QVERIFY(make_old_in_cache(old_stems) && make_old_in_cache(old_gone_stems));
	QCOMPARE(snurra_separation::version_of(old_stems), 0);
	QCOMPARE(snurra_separation::version_of(kept_stems), snurra_separation::version());
	/* A separation going on: its work folder, with a stem file in it of a
	 * tune that will be gone, which nothing else would keep. */
	const QString working = work.filePath(QStringLiteral("cache/stems/work-abc123/x.stem.mka"));
	QVERIFY(QDir().mkpath(QFileInfo(working).path()));
	QVERIFY(QFile::copy(gone_stems, working));

	/* Beside the music. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);
	const QString near_kept = tune(QStringLiteral("near/kept.ogg"));
	const QString near_gone = tune(QStringLiteral("near/gone.ogg"));
	const QString near_old = tune(QStringLiteral("near/old.ogg"));
	const QString near_moved = tune(QStringLiteral("near/moved.ogg"));
	QStringList beside;
	for (const QString &one : { near_kept, near_gone, near_old, near_moved }) {
		QVERIFY(!one.isEmpty());
		beside << snurra_separation::beside_file(one);
		QCOMPARE(separate_now(one), beside.last());
	}
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), false);
	const QString &near_kept_stems = beside[0], &near_gone_stems = beside[1], &near_old_stems = beside[2], &near_moved_stems = beside[3];
	QVERIFY(make_old_beside(bench, near_old_stems));
	QCOMPARE(snurra_separation::version_of(near_old_stems), 0);
	/* A write beside going on, its track not there yet, and an older one
	 * of a sound no tune has beside it: neither touched while it goes. */
	const QString near_writing = work.filePath(QStringLiteral("near/.snurra-stems/writing.ogg/writing.stem.mka.0123456789ab.part"));
	const QString near_written = work.filePath(QStringLiteral("near/.snurra-stems/writing.ogg/writing.stem.mka"));
	QVERIFY(QDir().mkpath(QFileInfo(near_writing).path()));
	QVERIFY(QFile::copy(near_kept_stems, near_writing));
	QVERIFY(QFile::copy(near_gone_stems, near_written));
	QCOMPARE(bench.runs(), 9);

	QVERIFY(QFile::remove(gone_tune) && QFile::remove(old_gone_tune) && QFile::remove(near_gone));
	const QString moved_to = work.filePath(QStringLiteral("elsewhere/moved.ogg"));
	QVERIFY(QFile::rename(moved_tune, moved_to));
	const QString near_moved_to = work.filePath(QStringLiteral("elsewhere/near-moved.ogg"));
	QVERIFY(QFile::rename(near_moved, near_moved_to));
	const QStringList tunes{ kept_tune, moved_to, old_tune, near_kept, near_old, near_moved_to };
	/* Out of date in the cache, where its tune has current ones beside it:
	 * the one kind that is removed. */
	const QString spare_stems = snurra_separation::kept_file(near_kept);
	QVERIFY(QDir().mkpath(QFileInfo(spare_stems).path()) && QFile::copy(near_kept_stems, spare_stems) && make_old_in_cache(spare_stems));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);
	const QStringList folders{ work.filePath(QStringLiteral("music")), work.filePath(QStringLiteral("near")), work.filePath(QStringLiteral("elsewhere")) };

	const snurra_separation::swept_t swept = snurra_separation::sweep(tunes, folders);
	QVERIFY(swept.finished);
	QStringList removed;
	qint64 bytes = 0;
	for (const auto &one : swept.removed) {
		removed << one.file;
		bytes += one.bytes;
	}
	removed.sort();
	const QStringList want{ spare_stems };
	QCOMPARE(removed, want);
	QVERIFY(bytes > 0);
	QCOMPARE(swept.bytes, bytes);
	for (const QString &one : want) QVERIFY2(!QFileInfo::exists(one), qPrintable(one));
	/* Kept: those whose tune is not found, whatever their version -- it may
	 * be on a share not mounted --, what a present tune uses, the moved
	 * tune's, work, a write. */
	QCOMPARE(swept.unfound, 3);
	for (const QString &one : { gone_stems, old_gone_stems, near_gone_stems, kept_stems, moved_stems, old_stems, working, near_kept_stems, near_old_stems, near_writing, near_written })
		QVERIFY2(QFileInfo::exists(one), qPrintable(one));
	QCOMPARE(snurra_separation::kept(kept_tune), kept_stems);
	QCOMPARE(snurra_separation::kept(near_kept), near_kept_stems);
	/* Out of date, their tunes there: to be made again, the stale named. */
	QCOMPARE(swept.remake.size(), qsizetype(2));
	QMap<QString, QStringList> remake;
	for (const auto &one : swept.remake) remake.insert(one.tune, one.stale);
	QCOMPARE(remake.value(old_tune), QStringList{ old_stems });
	QCOMPARE(remake.value(near_old), QStringList{ near_old_stems });
	/* Beside a track moved: beside it where it is now, and found there. */
	QCOMPARE(swept.moved, 1);
	QVERIFY(!QFileInfo::exists(near_moved_stems));
	QCOMPARE(snurra_separation::kept(near_moved_to), snurra_separation::beside_file(near_moved_to));
	QCOMPARE(bench.runs(), 9);

	/* Swept again: nothing more goes, the same to make again. */
	const snurra_separation::swept_t again = snurra_separation::sweep(tunes, folders);
	QVERIFY(again.finished);
	QCOMPARE(again.removed.size(), qsizetype(0));
	QCOMPARE(again.remake.size(), qsizetype(2));

	/* No tune to be found at all, as with the music's share not mounted:
	 * every stem file stays. */
	const int before = int(snurra_separation::cached().size());
	QVERIFY(QFile::rename(work.filePath(QStringLiteral("music")), work.filePath(QStringLiteral("unmounted"))));
	const snurra_separation::swept_t none = snurra_separation::sweep({}, folders);
	QVERIFY(none.finished);
	QCOMPARE(none.removed.size(), qsizetype(0));
	QCOMPARE(int(snurra_separation::cached().size()), before);
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * The upkeep's own bounds (stems_upkeep.h): at most once a day, and only
 * while nothing plays and snurra is in front and awake; stopped halfway
 * when something starts to play, and then not counted as the day's. The
 * menu says when it last ran and what it removed.
 */
void video_test::stems_upkeep_runs_once_a_day_and_only_while_quiet() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	stems_bench bench(m_ffmpeg, m_dir.filePath(QStringLiteral("upkeep-bounds")));
	QVERIFY(bench.ready(false));
	QDir &work = bench.work;
	QStringList gone;
	for (int i = 0; i < 3; ++i) {
		const QString tune = work.filePath(QStringLiteral("music/%1.ogg").arg(i));
		QVERIFY(bench.tone(tune, next_hz += 37, 2, QStringLiteral("libvorbis")));
		gone << snurra_separation::kept_file(tune);
		QCOMPARE(separate_now(tune), gone.last());
		QVERIFY(make_old_in_cache(gone.last()));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);
		QCOMPARE(separate_now(tune), snurra_separation::beside_file(tune));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), false);
	}
	auto left = [&] { return int(std::count_if(gone.begin(), gone.end(), [](const QString &one) { return QFileInfo::exists(one); })); };
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("stems"));
	snurra_stems_upkeep &upkeep = snurra_stems_upkeep::shared();
	std::atomic<bool> playing{ true };
	std::atomic<int> asked{ 0 };
	std::atomic<int> plays_after{ -1 };   /* asked this many times, it plays */
	upkeep.set_quiet([&] {
		const int now = ++asked;
		if (plays_after.load() >= 0 && now > plays_after.load()) return false;
		return !playing.load();
	});
	auto back = qScopeGuard([&] {
		upkeep.set_quiet({});
		snurra_app_state_changed(Qt::ApplicationActive);
		snurra_app_state::shared().set_rest_after(5000);
	});
	QSignalSpy swept(&upkeep, &snurra_stems_upkeep::swept);
	const QDateTime day = QDateTime::currentDateTime();
	QVERIFY(snurra_stems_upkeep::due(day));
	QVERIFY(!snurra_stems_upkeep::last().at.isValid());

	/* Something plays: not started. */
	QVERIFY(!upkeep.look(day));
	playing = false;
	/* Behind, and at rest: not started. */
	snurra_app_state::shared().set_rest_after(50);
	snurra_app_state_changed(Qt::ApplicationHidden);
	QVERIFY(!upkeep.look(day));
	QTRY_VERIFY_WITH_TIMEOUT(snurra_app_at_rest(), 5000);
	QVERIFY(!upkeep.look(day));
	snurra_app_state_changed(Qt::ApplicationActive);
	QTRY_VERIFY_WITH_TIMEOUT(!snurra_app_at_rest(), 5000);
	QCOMPARE(left(), 3);
	QCOMPARE(swept.size(), 0);

	/* Starts to play halfway: stopped, one file looked at, and not the
	 * day's -- due still. */
	asked = 0;
	plays_after = 3;
	QVERIFY(upkeep.look(day));
	QTRY_COMPARE_WITH_TIMEOUT(swept.size(), 1, 30000);
	QCOMPARE(swept.first().first().toBool(), false);
	QVERIFY(left() >= 2);
	QVERIFY(!snurra_stems_upkeep::last().at.isValid());
	QVERIFY(snurra_stems_upkeep::due(day));

	/* Quiet, in front: all three out of date gone, and it says so. */
	plays_after = -1;
	QVERIFY(upkeep.look(day));
	QVERIFY(!upkeep.look(day));   /* one at a time */
	QTRY_COMPARE_WITH_TIMEOUT(swept.size(), 2, 30000);
	QCOMPARE(swept.last().first().toBool(), true);
	QCOMPARE(left(), 0);
	const snurra_stems_upkeep::last_t last = snurra_stems_upkeep::last();
	QCOMPARE(last.at.toString(Qt::ISODate), day.toString(Qt::ISODate));
	QCOMPARE(last.removed, 3);
	QVERIFY(last.bytes > 0);
	{
		QWidget host;
		QMenu menu;
		snurra_stems_cache::add_menu(&menu, &host, [] { return QStringList(); });
		QAction *said = menu.findChild<QAction *>(QStringLiteral("snurra-stems-swept"));
		QVERIFY(said);
		QVERIFY2(said->text().startsWith(QStringLiteral("Last kept up to date ")) && said->text().contains(QStringLiteral(": 3 old stem file(s) removed, ")),
		         qPrintable(said->text()));
	}

	/* Once a day: not an hour after, but a day after. */
	QVERIFY(!snurra_stems_upkeep::due(day.addSecs(3600)));
	QVERIFY(!upkeep.look(day.addSecs(3600)));
	QVERIFY(!upkeep.look(day.addSecs(snurra_stems_upkeep::EVERY_SECS - 60)));
	QCOMPARE(swept.size(), 2);
	QVERIFY(upkeep.look(day.addSecs(snurra_stems_upkeep::EVERY_SECS)));
	QTRY_COMPARE_WITH_TIMEOUT(swept.size(), 3, 30000);
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * Stems out of date made again by the scanner, last of all
 * (snurra_scanner::remake_stems), and the stale ones removed only once the
 * new are kept: not while Demucs runs, not where it fails.
 */
void video_test::stems_out_of_date_are_made_again_and_then_replaced() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	stems_bench bench(m_ffmpeg, m_dir.filePath(QStringLiteral("upkeep-remake")));
	QVERIFY(bench.ready(false));
	QDir &work = bench.work;
	const QString song = work.filePath(QStringLiteral("music/song.ogg"));
	QVERIFY(bench.tone(song, next_hz += 37, 2, QStringLiteral("libvorbis")));
	const QString old = snurra_separation::kept_file(song);
	QCOMPARE(separate_now(song), old);
	QVERIFY(make_old_in_cache(old));
	QVERIFY(snurra_separation::kept(song).isEmpty());
	const snurra_separation::swept_t swept = snurra_separation::sweep({ song }, { work.filePath(QStringLiteral("music")) });
	QCOMPARE(swept.remake.size(), qsizetype(1));
	QCOMPARE(swept.remake.first().stale, QStringList{ old });
	QVERIFY(QFileInfo::exists(old));

	/* The new ones go beside, so the old in the cache is another file. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);
	snurra_scanner &scanner = snurra_scanner::shared();
	scanner.set_quiet([] { return true; });
	auto back = qScopeGuard([&scanner] { scanner.set_quiet({}); });
	QSignalSpy made(&scanner, &snurra_scanner::made);

	/* Demucs failing: nothing replaced, the stale kept. */
	const QString demucs = work.filePath(QStringLiteral("demucs"));
	const QString failing = work.filePath(QStringLiteral("failing"));
	{
		QFile script(failing);
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write("#!/bin/sh\necho ran >> \"$SNURRA_TEST_STEMS/runs\"\necho 'RuntimeError: no model' >&2\nexit 1\n");
		script.close();
		QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
	}
	qputenv("SNURRA_DEMUCS", failing.toLocal8Bit());
	scanner.remake_stems(song, swept.remake.first().stale);
	QTRY_COMPARE_WITH_TIMEOUT(bench.runs(), 2, 30000);
	QTRY_COMPARE_WITH_TIMEOUT(scanner.remakes_left(), 0, 10000);
	QTest::qWait(500);
	QVERIFY(QFileInfo::exists(old));
	QVERIFY(!QFileInfo::exists(snurra_separation::beside_file(song)));
	QCOMPARE(made.size(), 0);

	/* A slow Demucs: while it runs the stale are still there; once the
	 * new are kept, they are gone. */
	{
		QFile script(demucs);
		QVERIFY(script.open(QIODevice::Append));
		script.write("sleep 2\n");
	}
	qputenv("SNURRA_DEMUCS", demucs.toLocal8Bit());
	scanner.remake_stems(song, swept.remake.first().stale);
	QTRY_COMPARE_WITH_TIMEOUT(bench.runs(), 3, 30000);
	QVERIFY(QFileInfo::exists(old));
	QTRY_COMPARE_WITH_TIMEOUT(made.size(), 1, 30000);
	QCOMPARE(made.first().at(0).toString(), song);
	QVERIFY(!QFileInfo::exists(old));
	QVERIFY(!QFileInfo::exists(old + QStringLiteral(".version")) && !QFileInfo::exists(old + QStringLiteral(".of")));
	QTRY_COMPARE_WITH_TIMEOUT(snurra_separation::kept(song), snurra_separation::beside_file(song), snurra_separation::KEPT_CHECKED_MS + 3000);
	/* And the upkeep finds nothing more to do. */
	const snurra_separation::swept_t after = snurra_separation::sweep({ song }, { work.filePath(QStringLiteral("music")) });
	QCOMPARE(after.remake.size(), qsizetype(0));
	QCOMPARE(after.removed.size(), qsizetype(0));
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * Stems kept beside the track (separate.h; the holder, 2026-12-24: "keep
 * stems beside the music, cache as fallback"): in a hidden folder of its
 * own folder, nothing of the cache's; found again from a copy of the
 * folder, though the copy's time is new; not used once the track has
 * changed, and made again there. A folder that cannot be written takes
 * them in the cache, and so does every one with scan/beside off.
 */
void video_test::stems_are_kept_beside_the_track_and_go_with_its_folder() {
#ifdef CONFIG_SNURRA_STEMS
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QDir work(m_dir.filePath(QStringLiteral("beside")));
	QVERIFY(work.mkpath(QStringLiteral("made")) && work.mkpath(QStringLiteral("music")) && work.mkpath(QStringLiteral("locked")));
	auto tone = [&](const QString &to, int hz, const QString &codec) {
		QProcess ffmpeg;
		ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
		                         QStringLiteral("-i"), QStringLiteral("sine=f=%1:d=2:sample_rate=44100").arg(hz), QStringLiteral("-c:a"), codec, to });
		return ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0;
	};
	const QStringList names{ QStringLiteral("drums"), QStringLiteral("bass"), QStringLiteral("other"), QStringLiteral("vocals") };
	const QString demucs = work.filePath(QStringLiteral("demucs"));
	QVERIFY(write_fake_demucs(demucs));

	qputenv("SNURRA_DEMUCS", demucs.toLocal8Bit());
	qputenv("SNURRA_TEST_STEMS", work.filePath(QStringLiteral("made")).toLocal8Bit());
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);
	const QString locked = work.filePath(QStringLiteral("locked"));
	const auto restore = qScopeGuard([locked] {
		qunsetenv("SNURRA_DEMUCS");
		qunsetenv("SNURRA_TEST_STEMS");
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), false);
		QFile::setPermissions(locked, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
	});
	auto runs = [&] {
		QFile file(work.filePath(QStringLiteral("made/runs")));
		return file.open(QIODevice::ReadOnly) ? int(file.readAll().count('\n')) : 0;
	};
	auto separate = [](const QString &track) {
		snurra_separation separation;
		QSignalSpy finished(&separation, &snurra_separation::finished);
		QSignalSpy failed(&separation, &snurra_separation::failed);
		if (!separation.start(track)) return QStringLiteral("not started: ") + separation.error();
		if (!QTest::qWaitFor([&] { return !finished.isEmpty() || !failed.isEmpty(); }, 30000)) return QStringLiteral("not done");
		return failed.isEmpty() ? finished.first().first().toString() : QStringLiteral("failed: ") + failed.first().first().toString();
	};

	/* Beside it, and nothing in the cache. */
	const QString song = work.filePath(QStringLiteral("music/song.ogg"));
	QVERIFY(tone(song, 440, QStringLiteral("libvorbis")));
	QVERIFY(snurra_separation::kept(song).isEmpty());
	const QString beside = snurra_separation::beside_file(song);
	QCOMPARE(beside, work.filePath(QStringLiteral("music/.snurra-stems/song.ogg/song.stem.mka")));
	QCOMPARE(separate(song), beside);
	QCOMPARE(snurra_separation::kept(song), beside);
	QCOMPARE(snurra_stem_names(beside), names);
	QVERIFY(!QFileInfo::exists(snurra_separation::kept_file(song)));
	/* Only it, nothing half written left. */
	QCOMPARE(QDir(QFileInfo(beside).path()).entryList(QDir::Files | QDir::Hidden), QStringList{ QStringLiteral("song.stem.mka") });
	QCOMPARE(runs(), 1);

	/* The folder copied elsewhere, its files' times new: its stems go
	 * with it, and nothing is made again. */
	const QString copied = work.filePath(QStringLiteral("stick/song.ogg"));
	const QString copied_beside = snurra_separation::beside_file(copied);
	QVERIFY(QDir().mkpath(QFileInfo(copied_beside).path()));
	QVERIFY(QFile::copy(song, copied) && QFile::copy(beside, copied_beside));
	{
		QFile file(copied);
		QVERIFY(file.open(QIODevice::ReadWrite));
		QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(3600), QFileDevice::FileModificationTime));
	}
	QVERIFY(QFileInfo(copied).lastModified() != QFileInfo(song).lastModified());
	QCOMPARE(snurra_separation::kept(copied), copied_beside);
	QCOMPARE(runs(), 1);

	/* The track changed: its stems are no longer it, and are made again
	 * in their place. */
	QVERIFY(tone(song, 660, QStringLiteral("libvorbis")));
	/* Once its answer of a moment ago is old (kept() keeps it a while). */
	QTRY_VERIFY_WITH_TIMEOUT(snurra_separation::kept(song).isEmpty(), snurra_separation::KEPT_CHECKED_MS + 3000);
	QCOMPARE(separate(song), beside);
	QCOMPARE(snurra_separation::kept(song), beside);
	QCOMPARE(runs(), 2);
	/* The copy still has its own. */
	QCOMPARE(snurra_separation::kept(copied), copied_beside);

	/* Writing beside turned off: the cache. */
	const QString cached = work.filePath(QStringLiteral("music/cached.ogg"));
	QVERIFY(tone(cached, 330, QStringLiteral("libvorbis")));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), false);
	QCOMPARE(separate(cached), snurra_separation::kept_file(cached));
	QVERIFY(!QFileInfo::exists(snurra_separation::beside_file(cached)));
	QCOMPARE(snurra_separation::kept(cached), snurra_separation::kept_file(cached));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);

	/* A folder that cannot be written: the cache, and nothing left in it. */
	const QString held = work.filePath(QStringLiteral("locked/held.ogg")), more = work.filePath(QStringLiteral("locked/more.ogg"));
	QVERIFY(tone(held, 550, QStringLiteral("libvorbis")) && tone(more, 770, QStringLiteral("libvorbis")));
	QVERIFY(QFile::setPermissions(locked, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
	{
		QFile probe(work.filePath(QStringLiteral("locked/probe")));
		if (probe.open(QIODevice::WriteOnly)) {
			probe.remove();
			QSKIP("a folder read only by its mode is written to here (root?)");
		}
	}
	QCOMPARE(separate(held), snurra_separation::kept_file(held));
	QCOMPARE(snurra_separation::kept(held), snurra_separation::kept_file(held));
	QVERIFY(!QFileInfo::exists(work.filePath(QStringLiteral("locked/.snurra-stems"))));
	/* And the next of it goes there at once. */
	QCOMPARE(separate(more), snurra_separation::kept_file(more));
	QCOMPARE(snurra_separation::kept(more), snurra_separation::kept_file(more));
	QCOMPARE(runs(), 5);
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * Colour, not grey alone (2026-11-13, when the conversion went to whole
 * numbers): solid colours encoded as BT.601 and BT.709, limited range,
 * and full range, read back through snurra and through ffmpeg's own RGB,
 * the reference -- within a few steps of 255, what 4:2:0 and rounding
 * leave. A matrix taken wrong, or a channel swapped, is tens off.
 */
void video_test::colours_are_ffmpegs_own_data() {
	QTest::addColumn<QStringList>("coding");
	QTest::newRow("BT.601 limited") << QStringList{ QStringLiteral("-vf"), QStringLiteral("format=yuv420p") };
	QTest::newRow("BT.709 limited") << QStringList{ QStringLiteral("-vf"), QStringLiteral("scale=out_color_matrix=bt709,format=yuv420p"),
		                                         QStringLiteral("-colorspace"), QStringLiteral("bt709") };
	QTest::newRow("BT.601 full") << QStringList{ QStringLiteral("-vf"), QStringLiteral("scale=out_range=full,format=yuvj420p"),
		                                      QStringLiteral("-color_range"), QStringLiteral("pc") };
	QTest::newRow("BT.709 4:4:4") << QStringList{ QStringLiteral("-vf"), QStringLiteral("scale=out_color_matrix=bt709,format=yuv444p"),
		                                       QStringLiteral("-colorspace"), QStringLiteral("bt709") };
	QTest::newRow("NV12") << QStringList{ QStringLiteral("-vf"), QStringLiteral("format=nv12"), QStringLiteral("-c:v"), QStringLiteral("rawvideo") };
	QTest::newRow("BT.709 10-bit") << QStringList{ QStringLiteral("-vf"), QStringLiteral("scale=out_color_matrix=bt709,format=yuv420p10le"),
		                                        QStringLiteral("-colorspace"), QStringLiteral("bt709") };
	/* Decoded on the graphics card where there is one (CUDA's comes back
	 * as NV12), else by the processors. */
	QTest::newRow("h264") << QStringList{ QStringLiteral("-vf"), QStringLiteral("format=yuv420p"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
		                               QStringLiteral("-qp"), QStringLiteral("0") };
}

void video_test::planes_carry_ffmpegs_colours_data() {
	colours_are_ffmpegs_own_data();
}

/*
 * Frames for a view that draws them on the graphics card (video_gl.h):
 * their planes as decoded, no picture made where none is asked, and the
 * shader's colour sums on them giving ffmpeg's own colour.
 */
void video_test::planes_carry_ffmpegs_colours() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
#if !SNURRA_GL
	QSKIP("built without OpenGL widgets");
#else
	QFETCH(QStringList, coding);
	const QStringList colours{ QStringLiteral("0xe03020"), QStringLiteral("0x20c040"), QStringLiteral("0x3040e0"), QStringLiteral("0xd8a080") };
	QString last;
	for (const QString &colour : colours) {
		/* Matroska keeps the matrix and range said; raw NV12 goes in NUT. */
		const bool raw = coding.contains(QStringLiteral("-c:v"));
		const QString path = m_dir.filePath(raw ? QStringLiteral("planes.nut") : QStringLiteral("planes.mkv"));
		last = path;
		QStringList args{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
			          QStringLiteral("-i"), QStringLiteral("color=c=%1:s=64x48:r=25:d=1").arg(colour) };
		args << coding;
		if (!coding.contains(QStringLiteral("-c:v"))) args << QStringLiteral("-c:v") << QStringLiteral("ffv1");
		QProcess make;
		make.start(m_ffmpeg, args << path);
		QVERIFY(make.waitForFinished(60000) && make.exitCode() == 0);
		QProcess reference;
		reference.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-i"), path, QStringLiteral("-frames:v"),
		                            QStringLiteral("1"), QStringLiteral("-f"), QStringLiteral("rawvideo"), QStringLiteral("-pix_fmt"),
		                            QStringLiteral("rgb24"), QStringLiteral("-") });
		QVERIFY(reference.waitForFinished(60000));
		const QByteArray rgb = reference.readAllStandardOutput();
		QCOMPARE(rgb.size(), 64 * 48 * 3);
		/* Asked as it opens; the frames it made before it was asked carry
		 * none, so one well after them is looked at (the colour is the
		 * same throughout). */
		snurra_video video(path);
		video.set_planes_wanted(true, 0, true);
		QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
		snurra_video_frame frame;
		QTRY_VERIFY_WITH_TIMEOUT((frame = video.frame_at(600000)).valid() && frame.pts_us >= 500000, 5000);
		QVERIFY2(frame.planes, "the frame came without its planes");
		QVERIFY2(frame.image.isNull(), "a picture was made where none was asked");
		const snurra_video_planes &planes = *frame.planes;
		QCOMPARE(planes.shown, QSize(64, 48));
		if (coding.join(QLatin1Char(' ')).contains(QLatin1String("bt709"))) QCOMPARE(int(planes.matrix), int(snurra_video_planes::bt709));
		if (coding.contains(QStringLiteral("pc"))) QVERIFY(planes.full_range);
		const int x = 32, y = 24;
		const int cx = x >> planes.chroma_shift_x, cy = y >> planes.chroma_shift_y;
		/* A sample as a texture reads it: 0..1 of a byte, or of 16 bits. */
		auto sample = [&planes](int plane, int row, int column) {
			const uint8_t *at = planes.data[plane] + row * planes.stride[plane];
			if (!planes.deep) return at[column] / 255.0;
			return (at[column * 2] | at[column * 2 + 1] << 8) / 65535.0;
		};
		double yuv[3] = { sample(0, y, x), 0, 0 };
		if (planes.layout == snurra_video_planes::nv12) {
			yuv[1] = sample(1, cy, cx * 2);
			yuv[2] = sample(1, cy, cx * 2 + 1);
		} else {
			yuv[1] = sample(1, cy, cx);
			yuv[2] = sample(2, cy, cx);
		}
		if (coding.join(QLatin1Char(' ')).contains(QLatin1String("10le"))) QVERIFY2(planes.deep && planes.depth == 10, "10 bits not given as such");
		float matrix[9], offset[3];
		snurra_video_gl_matrix(planes, matrix, offset);
		const int middle = (24 * 64 + 32) * 3;
		for (int c = 0; c < 3; ++c) {
			const double value = matrix[c * 3] * yuv[0] + matrix[c * 3 + 1] * yuv[1] + matrix[c * 3 + 2] * yuv[2] + offset[c];
			const int got = int(std::lround(std::clamp(value, 0.0, 1.0) * 255));
			const int want = uchar(rgb[middle + c]);
			QVERIFY2(qAbs(want - got) <= 4, qPrintable(QStringLiteral("%1, channel %2: ffmpeg %3, the planes %4").arg(colour).arg(c).arg(want).arg(got)));
		}
	}
	/* Asked a picture beside them, one is made that wide. */
	snurra_video video(last);
	video.set_planes_wanted(true, 32, true);
	QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
	snurra_video_frame frame;
	QTRY_VERIFY_WITH_TIMEOUT((frame = video.frame_at(600000)).valid() && frame.pts_us >= 500000, 5000);
	QVERIFY(frame.planes);
	QCOMPARE(frame.image.width(), 32);
#endif
}

void video_test::colours_are_ffmpegs_own() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QFETCH(QStringList, coding);
	const QStringList colours{ QStringLiteral("0xe03020"), QStringLiteral("0x20c040"), QStringLiteral("0x3040e0"),
		                   QStringLiteral("0xd8a080"), QStringLiteral("0xc020c0") };
	for (const QString &colour : colours) {
		const QString path = m_dir.filePath(coding.contains(QStringLiteral("-c:v")) ? QStringLiteral("colour.nut") : QStringLiteral("colour.mkv"));
		QProcess make;
		make.start(m_ffmpeg, QStringList{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
		                                  QStringLiteral("lavfi"), QStringLiteral("-i"),
		                                  QStringLiteral("color=c=%1:s=64x48:r=25:d=1").arg(colour) }
		                         << coding
		                         << (coding.contains(QStringLiteral("-c:v")) ? QStringList() : QStringList{ QStringLiteral("-c:v"), QStringLiteral("ffv1") })
		                         << path);
		QVERIFY(make.waitForFinished(60000) && make.exitCode() == 0);
		QProcess reference;
		reference.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-i"), path, QStringLiteral("-frames:v"),
		                            QStringLiteral("1"), QStringLiteral("-f"), QStringLiteral("rawvideo"), QStringLiteral("-pix_fmt"),
		                            QStringLiteral("rgb24"), QStringLiteral("-") });
		QVERIFY(reference.waitForFinished(60000));
		const QByteArray rgb = reference.readAllStandardOutput();
		QCOMPARE(rgb.size(), 64 * 48 * 3);
		const int middle = (24 * 64 + 32) * 3;
		snurra_video video(path);
		QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
		snurra_video_frame frame;
		QTRY_VERIFY_WITH_TIMEOUT((frame = video.frame_at(100000)).valid(), 5000);
		const QRgb ours = frame.image.pixel(32, 24);
		const int want[3] = { uchar(rgb[middle]), uchar(rgb[middle + 1]), uchar(rgb[middle + 2]) };
		const int got[3] = { qRed(ours), qGreen(ours), qBlue(ours) };
		for (int c = 0; c < 3; ++c)
			QVERIFY2(qAbs(want[c] - got[c]) <= 4, qPrintable(QStringLiteral("%1: ffmpeg %2,%3,%4, snurra %5,%6,%7")
			                                                         .arg(colour).arg(want[0]).arg(want[1]).arg(want[2])
			                                                         .arg(got[0]).arg(got[1]).arg(got[2])));
	}
}

/*
 * The full-screen button, as YouTube's (the holder, 2026-11-13): hidden
 * on a still picture, in its bottom right corner while the pointer moves
 * over it, gone again after; pressed, full screen, where the same button
 * -- now "Leave full screen" -- comes with a move and brings it back.
 */
void video_test::a_full_screen_button_shows_while_the_pointer_moves() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString name = QStringLiteral("button.mp4");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264") }, 0));
	snurra_node node;
	snurra_tile_state state;
	state.source = m_dir.filePath(name);
	state.controls = true;
	state.playing = false;
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QWidget *small = nullptr;
	for (QWidget *w : node.findChildren<QWidget *>())
		if (w->accessibleName() == QLatin1String("Video")) small = w;
	QVERIFY(small);
	auto button_of = [](QWidget *view) {
		for (QToolButton *b : view->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly)) return b;
		return static_cast<QToolButton *>(nullptr);
	};
	auto move_over = [](QWidget *view) {
		const QPointF at = view->rect().center();
		QMouseEvent move(QEvent::MouseMove, at, view->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
		QApplication::sendEvent(view, &move);
	};
	QToolButton *button = button_of(small);
	QVERIFY(button);
	QVERIFY2(!button->isVisible(), "the button is on a still picture");
	move_over(small);
	QVERIFY(button->isVisible());
	QVERIFY2(button->geometry().right() > small->width() * 3 / 4 && button->geometry().bottom() > small->height() * 3 / 4,
	         "the button is not in the bottom right corner");
	QTRY_VERIFY_WITH_TIMEOUT(!button->isVisible(), 3000);
	move_over(small);
	button->click();
	QTRY_VERIFY_WITH_TIMEOUT(tile->full_screen(), 3000);
	QWidget *full = nullptr;
	for (QWidget *top : QApplication::topLevelWidgets())
		if (top->accessibleName() == QLatin1String("Video") && top->isVisible()) full = top;
	QVERIFY(full);
	QToolButton *leave = button_of(full);
	QVERIFY(leave);
	move_over(full);
	QVERIFY(leave->isVisible());
	QCOMPARE(leave->accessibleName(), QStringLiteral("Leave full screen"));
	leave->click();
	QTRY_VERIFY_WITH_TIMEOUT(!tile->full_screen(), 3000);
}

/*
 * A picture is made as wide as it is shown (2026-11-13): a 640 wide film
 * asked for 200 is made 200 wide, its shape kept, and asked for 4000 is
 * made at its own 640, never up. In a tile, the drawer's width; full
 * screen, the screen's.
 */
void video_test::a_picture_is_made_as_wide_as_it_is_shown() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString path = m_dir.filePath(QStringLiteral("wide640.mp4"));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("testsrc2=s=640x480:r=25:d=4"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("sine=d=4"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
	                         QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), path });
	QVERIFY(ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0);
	{
		snurra_video video(path);
		video.set_shown_width(200);
		QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
		snurra_video_frame frame;
		QTRY_VERIFY_WITH_TIMEOUT((frame = video.frame_at(0)).valid(), 5000);
		QCOMPARE(frame.image.size(), QSize(200, 150));
	}
	{
		snurra_video video(path);
		video.set_shown_width(4000);
		QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
		snurra_video_frame frame;
		QTRY_VERIFY_WITH_TIMEOUT((frame = video.frame_at(0)).valid(), 5000);
		QCOMPARE(frame.image.size(), QSize(640, 480));
	}
	snurra_node node;
	snurra_tile_state state;
	state.source = path;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QWidget *small = nullptr;
	for (QWidget *w : node.findChildren<QWidget *>())
		if (w->accessibleName() == QLatin1String("Video")) small = w;
	QVERIFY(small && small->width() < 640);
	/* The picture fitted in the view, 4:3, in device pixels. */
	auto fitted = [](const QWidget *view) {
		return int(std::lround(std::min(double(view->width()), view->height() * 4.0 / 3) * view->devicePixelRatioF()));
	};
	/* On the card, drawn from the planes at the film's own size. */
	QTRY_COMPARE_WITH_TIMEOUT(small->property("made").toSize().width(), small->property("card").toBool() ? 640 : fitted(small), 3000);
	tile->set_full_screen(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->full_screen(), 3000);
	QWidget *full = nullptr;
	for (QWidget *top : QApplication::topLevelWidgets())
		if (top->accessibleName() == QLatin1String("Video") && top->isVisible()) full = top;
	QVERIFY(full);
	/* On the graphics card, the frame is drawn from its planes as decoded
	 * and the card scales it (video_gl.h). */
	const bool card = full->property("card").toBool();
	QTRY_COMPARE_WITH_TIMEOUT(full->property("made").toSize().width(), card ? 640 : qMin(640, fitted(full)), 3000);
	/* Fitted, not the view's width: a screen wider than the picture's
	 * shape (the holder's 3440 x 1440 with a 16:9 film) had it made as
	 * wide as the screen and scaled down again on every paint. */
	full->resize(1200, 300);
	QTRY_COMPARE_WITH_TIMEOUT(full->property("made").toSize().width(), card ? 640 : 400, 3000);
	tile->set_full_screen(false);
}

/*
 * A host that gives a local film as both its bytes and its path, as
 * BeerSSH does (inbox 20261113T0834Z): the .srt beside the path is found,
 * not looked for beside the bytes' name alone.
 */
void video_test::a_local_films_srt_is_found_when_its_bytes_are_given() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("host")));
	const QString name = QStringLiteral("host/film.mp4");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264") }, 0));
	QFile srt(m_dir.filePath(QStringLiteral("host/film.srt")));
	QVERIFY(srt.open(QIODevice::WriteOnly));
	srt.write("1\n00:00:00,000 --> 00:00:03,000\nBESIDE THE FILE\n\n");
	srt.close();
	QFile file(m_dir.filePath(name));
	QVERIFY(file.open(QIODevice::ReadOnly));
	auto bytes = std::make_shared<memory_bytes>(file.readAll());
	bytes->arrive(0, bytes->size());
	snurra_media media;
	media.name = QStringLiteral("film.mp4");
	media.path = m_dir.filePath(name);
	media.bytes = bytes;
	snurra_player player;
	QVERIFY(player.open(media));
	snurra_tile *tile = player.findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_COMPARE_WITH_TIMEOUT(tile->subtitles_name(), QStringLiteral("film.srt"), 5000);
}

/*
 * A film on a DJ deck: its picture found and its button offered, closed
 * -- a deck is its waveform and controls -- where the single player opens
 * it with the controls. The button opens it.
 */
void video_test::a_dj_decks_film_starts_with_its_picture_closed() {
#ifdef CONFIG_SNURRA_DJ
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString name = QStringLiteral("deck.mp4");
	QVERIFY(make(name, { QStringLiteral("-c:v"), QStringLiteral("libx264") }, 0));
	snurra_media media;
	media.path = m_dir.filePath(name);

	snurra_player player;
	QVERIFY(player.open(media));
	QToolButton *opened = nullptr;
	QTRY_VERIFY_WITH_TIMEOUT((opened = player.findChild<QToolButton *>(QStringLiteral("snurra-video"))), 5000);
	QVERIFY2(opened->isChecked(), "the single player's picture was not opened");

	snurra_dj dj;
	QVERIFY(dj.load(0, media));
	QToolButton *button = nullptr;
	QTRY_VERIFY_WITH_TIMEOUT((button = dj.findChild<QToolButton *>(QStringLiteral("snurra-video"))), 5000);
	QVERIFY2(!button->isChecked(), "the deck's picture opened");
	/* Said in the window's word, not an arrow beside the pull's arrow. */
	QCOMPARE(button->text(), QStringLiteral("video"));
	QWidget *above = dj.findChild<QWidget *>(QStringLiteral("snurra-drawer-above"));
	QVERIFY(above && above->isHidden());
	button->click();
	QVERIFY(button->isChecked());
	QVERIFY(!above->isHidden());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Anti-aliasing (the holder, 2026-11-13): a picture of one-pixel black and
 * white stripes, 1280 wide, shown 160 wide is grey -- each pixel the mean
 * of the eight stripes it covers -- not black or white as one stripe in
 * eight picked would make it.
 */
void video_test::a_picture_made_small_is_averaged_not_picked() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString path = m_dir.filePath(QStringLiteral("stripes.mkv"));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("nullsrc=s=1280x720:r=25:d=1,geq=lum='if(mod(X\\,2)\\,235\\,16)':cb=128:cr=128"),
	                         QStringLiteral("-c:v"), QStringLiteral("ffv1"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv444p"), path });
	QVERIFY(ffmpeg.waitForFinished(60000) && ffmpeg.exitCode() == 0);
	snurra_video video(path);
	video.set_shown_width(160);
	QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
	snurra_video_frame frame;
	QTRY_VERIFY_WITH_TIMEOUT((frame = video.frame_at(0)).valid(), 5000);
	QCOMPARE(frame.image.width(), 160);
	int darkest = 255;
	int lightest = 0;
	for (int x = 2; x < 158; ++x) {
		const int grey = qRed(frame.image.pixel(x, 45));
		darkest = std::min(darkest, grey);
		lightest = std::max(lightest, grey);
	}
	QVERIFY2(darkest > 90 && lightest < 165, qPrintable(QStringLiteral("from %1 to %2, not grey").arg(darkest).arg(lightest)));
}

/*
 * A skip while playing (the holder, 2026-11-13: "slight video jitter"):
 * a film with a key frame each 10 s, skipped 9 s on, makes the reader
 * decode some 280 frames from the key frame while the sound goes on. The
 * first picture shown after it is the frame heard then, within a few
 * frames -- not the frame the skip asked for, by then behind the sound,
 * followed by every frame since.
 */
void video_test::a_skip_shows_the_frame_heard_not_one_behind() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString path = m_dir.filePath(QStringLiteral("longgop.mp4"));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("testsrc2=s=1920x1080:r=30:d=20"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("sine=d=20"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
	                         QStringLiteral("-preset"), QStringLiteral("veryfast"), QStringLiteral("-g"), QStringLiteral("300"),
	                         QStringLiteral("-keyint_min"), QStringLiteral("300"), QStringLiteral("-sc_threshold"), QStringLiteral("0"),
	                         QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), path });
	QVERIFY(ffmpeg.waitForFinished(120000) && ffmpeg.exitCode() == 0);
	snurra_node node;
	snurra_tile_state state;
	state.source = path;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->video_open(), 5000);
	QWidget *view = nullptr;
	for (QWidget *w : node.findChildren<QWidget *>())
		if (w->accessibleName() == QLatin1String("Video")) view = w;
	QVERIFY(view);
	QTest::qWait(600);
	tile->seek_by(9000000);
	QElapsedTimer waited;
	waited.start();
	qint64 shown = -1;
	while (waited.elapsed() < 5000) {
		QTest::qWait(2);
		const qint64 pts = view->property("pts").toLongLong();
		if (pts >= 9000000) {
			shown = pts;
			break;
		}
	}
	QVERIFY2(shown >= 0, "no picture after the skip");
	const qint64 heard = qint64(snurra_frames_to_us(tile->frame_now(), tile->deck()->rate()));
	qInfo("after the skip: picture %lld us, sound %lld us, %lld ms behind", shown, heard, (heard - shown) / 1000);
	QVERIFY2(heard - shown < 150000, qPrintable(QStringLiteral("the first picture after the skip, %1 us, is %2 ms behind the sound at %3 us")
	                                                    .arg(shown).arg((heard - shown) / 1000).arg(heard)));
}

/*
 * A jump while the reader is still on its way somewhere (the holder,
 * 2026-11-13: "jumping takes a long time to load video"): a key frame
 * each 20 s; asked for 19.9 s, the reader decodes from the start; asked
 * for 45 s while it is on its way, it seeks to the key frame at 40 s --
 * some 150 frames more -- rather than decode on through every frame to
 * 45 s (some 1350).
 */
void video_test::a_far_target_while_on_the_way_is_a_new_seek() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString path = m_dir.filePath(QStringLiteral("keys20.mp4"));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("testsrc2=s=640x360:r=30:d=50"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("sine=d=50"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
	                         QStringLiteral("-preset"), QStringLiteral("ultrafast"), QStringLiteral("-g"), QStringLiteral("600"),
	                         QStringLiteral("-keyint_min"), QStringLiteral("600"), QStringLiteral("-sc_threshold"), QStringLiteral("0"),
	                         QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), path });
	QVERIFY(ffmpeg.waitForFinished(120000) && ffmpeg.exitCode() == 0);
	snurra_video video(path);
	QTRY_VERIFY_WITH_TIMEOUT(video.opened(), 5000);
	video.frame_at(0);
	QTRY_VERIFY_WITH_TIMEOUT(video.frame_at(0).valid(), 5000);
	const int64_t at_start = video.decoded();
	video.frame_at(19900000);
	QTRY_VERIFY_WITH_TIMEOUT(video.decoded() > at_start + 30, 5000);
	snurra_video_frame frame;
	QTRY_VERIFY_WITH_TIMEOUT((frame = video.frame_at(45000000)).valid() && frame.pts_us > 44900000, 15000);
	qInfo("45 s while on the way to 19.9 s: %lld pictures decoded", (long long)video.decoded());
	QVERIFY2(video.decoded() < 1000, qPrintable(QStringLiteral("%1 pictures decoded").arg(video.decoded())));
}

/*
 * The library's names and artists (2026-11-13): a FLAC and an Opus
 * tagged with title and artist show them -- the Opus's on its stream, as
 * Ogg keeps them -- and an untagged file keeps its own name, a YouTube ID
 * and all (the holder: no cleanup removes those); search finds a file by
 * its artist. No file is renamed.
 */
/*
 * Crates (Serato's; rekordbox's playlists): tunes put in one by name are
 * kept in an .m3u8 of whole paths in snurra's data folder; the crate
 * shown lists those and nothing else of their folder, grows and shrinks
 * as tunes are added and taken out, and is there again at the next
 * start. A name that would leave the crates' folder is refused.
 */
void video_test::a_crate_lists_the_tunes_put_in_it() {
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("sub")));
	QStringList paths;
	for (const char *name : { "a.wav", "b.wav", "sub/c.wav" }) {
		QFile file(dir.filePath(QString::fromLatin1(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(QByteArray(64, '\0'));
		paths << file.fileName();
	}
	auto forget = qScopeGuard([] {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.remove(QStringLiteral("library/folder"));
		kept.remove(QStringLiteral("library/before_crate"));
	});
	snurra_library library(dir.path());
	QTRY_COMPARE_WITH_TIMEOUT(library.shown().size(), 3, 5000);
	QVERIFY(library.crate().isEmpty());
	QVERIFY(library.add_to_crate(QStringLiteral("Friday"), { paths[0], paths[2] }));
	QVERIFY(snurra_library::crates().contains(QStringLiteral("Friday")));
	const QString file = snurra_library::crate_file(QStringLiteral("Friday"));
	QVERIFY(file.startsWith(snurra_library::crates_folder()));
	QCOMPARE(snurra_playlist(file), (QStringList{ paths[0], paths[2] }));
	/* Shown: those two, from their own folders, nothing else. */
	library.set_folder(file, true);
	QCOMPARE(library.crate(), QStringLiteral("Friday"));
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QStringList shown = library.shown();
	shown.sort();
	QCOMPARE(shown, (QStringList{ paths[0], paths[2] }));
	/* Added to while shown, a tune there already not twice. */
	QVERIFY(library.add_to_crate(QStringLiteral("Friday"), { paths[1], paths[0] }));
	QTRY_COMPARE_WITH_TIMEOUT(library.shown().size(), 3, 5000);
	QCOMPARE(snurra_playlist(file).size(), 3);
	QVERIFY(library.remove_from_crate(QStringLiteral("Friday"), { paths[0] }));
	QTRY_COMPARE_WITH_TIMEOUT(library.shown().size(), 2, 5000);
	QVERIFY(!library.shown().contains(paths[0]));
	/* The next start shows the crate it was left on. */
	snurra_library again;
	QCOMPARE(again.crate(), QStringLiteral("Friday"));
	QTRY_COMPARE_WITH_TIMEOUT(again.shown().size(), 2, 5000);
	/* And knows the folder it was opened from: started in the crate, it
	 * had no way back (2026-12-13). */
	again.show();
	QVERIFY(QTest::qWaitForWindowExposed(&again));
	QVERIFY(again.go_back());
	QCOMPARE(QDir(again.folder()), QDir(dir.path()));
	again.hide();
	/* Not a name for a file elsewhere. */
	QVERIFY(!library.add_to_crate(QStringLiteral("../escape"), { paths[1] }));
	QVERIFY(!library.add_to_crate(QStringLiteral(".hidden"), { paths[1] }));
	QVERIFY(!library.add_to_crate(QStringLiteral("  "), { paths[1] }));
	QVERIFY(!QFileInfo::exists(snurra_library::crates_folder() + QStringLiteral("/../escape.m3u8")));
	/* In the folders' view, Up -- and Back -- out of the crate to the
	 * folder it was opened from, as its menu's "Back to": a greyed Up
	 * there read as a dead end (2026-12-13). */
	library.set_view(snurra_library::folder_view);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QToolButton *up = library.findChild<QToolButton *>(QStringLiteral("snurra-folder-up"));
	QVERIFY(up && up->isVisible());
	QVERIFY(up->isEnabled());
	up->click();
	QVERIFY(library.crate().isEmpty());
	QCOMPARE(QDir(library.folder()), QDir(dir.path()));
	QVERIFY(!library.go_back());   /* the top of the folder: nothing to go back out of */
	QVERIFY(!up->isEnabled());
	library.set_folder(file, true);
	QVERIFY(library.go_back());
	QVERIFY(library.crate().isEmpty());
	QFile::remove(file);
}

void video_test::the_library_shows_a_files_own_title_and_artist() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	auto make_tagged = [this, &dir](const QString &name, const QStringList &tags) {
		QProcess ffmpeg;
		ffmpeg.start(m_ffmpeg, QStringList{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
		                                    QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=d=1") }
		                               << tags << dir.filePath(name));
		return ffmpeg.waitForFinished(30000) && ffmpeg.exitCode() == 0;
	};
	QVERIFY(make_tagged(QStringLiteral("01 track.flac"), { QStringLiteral("-metadata"), QStringLiteral("title=Night Drive"),
		                                               QStringLiteral("-metadata"), QStringLiteral("artist=Somebody") }));
	QVERIFY(make_tagged(QStringLiteral("02 track.opus"), { QStringLiteral("-c:a"), QStringLiteral("libopus"), QStringLiteral("-metadata"),
		                                               QStringLiteral("title=Morning"), QStringLiteral("-metadata"),
		                                               QStringLiteral("artist=Someone Else") }));
	const QString untagged = QStringLiteral("HI-LO - Impulse (Official Music Video)-FYLJdKxTxJ0");
	QVERIFY(make_tagged(untagged + QStringLiteral(".wav"), {}));
	const QStringList before = QDir(dir.path()).entryList(QDir::Files, QDir::Name);

	snurra_library library(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading(), 20000);   /* sorted by the names its tags gave, for good */
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	auto row_of = [&library](const QString &file) { return int(library.shown().indexOf(file)); };
	const int flac = row_of(dir.filePath(QStringLiteral("01 track.flac")));
	const int opus = row_of(dir.filePath(QStringLiteral("02 track.opus")));
	const int wav = row_of(dir.filePath(untagged + QStringLiteral(".wav")));
	QVERIFY(flac >= 0 && opus >= 0 && wav >= 0);
	QTRY_COMPARE_WITH_TIMEOUT(model->index(flac, 0).data().toString(), QStringLiteral("Night Drive"), 5000);
	QCOMPARE(model->index(flac, 1).data().toString(), QStringLiteral("Somebody"));
	QTRY_COMPARE_WITH_TIMEOUT(model->index(opus, 0).data().toString(), QStringLiteral("Morning"), 5000);
	QCOMPARE(model->index(opus, 1).data().toString(), QStringLiteral("Someone Else"));
	QCOMPARE(model->index(wav, 0).data().toString(), untagged);
	QVERIFY(model->index(wav, 1).data().toString().isEmpty());

	library.set_search(QStringLiteral("somebody"));
	QCOMPARE(library.shown(), QStringList{ dir.filePath(QStringLiteral("01 track.flac")) });
	QCOMPARE(QDir(dir.path()).entryList(QDir::Files, QDir::Name), before);
}

/*
 * A phone's library (the holder, 2026-12-15: "the loading and selection
 * is slow triggering bugs making the view almost impossible to use"):
 * every tune found and every tag read remade the whole list -- a reset
 * a row -- so the list jumped back to the tune chosen, under a finger
 * scrolling, until the last tag was in. Sorted by name, as a DJ sorts,
 * 3000 tagged tunes list, are tagged, and the list is never remade: the
 * tune chosen stays chosen and the list stays where it was scrolled.
 */
/* The browser lists by name. Qt's own type database, the one Android
 * uses, knows no WavPack, TTA, APE, E-AC-3, VOB or most tracker modules,
 * and the phone's browser left them out (2026-12-15). A module only
 * where this FFmpeg can play one. */
void video_test::kinds_no_type_database_knows_are_listed_where_ffmpeg_plays_them() {
	for (const char *name : { "a.flac", "a.mp3", "a.opus", "a.wv", "a.tta", "a.ape", "a.eac3", "a.VOB", "a.caf", "a.mka", "a.ts", "a.m2ts", "a.mts" })
		QVERIFY2(snurra_playable_by_name(QString::fromLatin1(name)), name);
	for (const char *name : { "a.txt", "a.cue", "a.m3u", "a.pls", "a.jpg", "a.nfo", "a.log", "a", "a.mid", "a.MIDI" })
		QVERIFY2(!snurra_playable_by_name(QString::fromLatin1(name)), name);
	const bool openmpt = av_find_input_format("libopenmpt") != nullptr;
	for (const char *name : { "a.xm", "a.s3m", "a.it", "a.mod" })
		QCOMPARE(snurra_playable_by_name(QString::fromLatin1(name)), openmpt);
	qInfo("this FFmpeg %s libopenmpt", openmpt ? "has" : "has no");
}

void video_test::a_large_library_lists_and_is_tagged_without_remaking_the_list() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	QProcess ffmpeg;
	const QString first = dir.filePath(QStringLiteral("0000 tune.flac"));
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("sine=d=0.2"), QStringLiteral("-metadata"), QStringLiteral("title=Night Drive"),
	                         QStringLiteral("-metadata"), QStringLiteral("artist=Somebody"), first });
	QVERIFY(ffmpeg.waitForFinished(30000) && ffmpeg.exitCode() == 0);
	constexpr int TUNES = 3000;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("sub")));
	for (int i = 1; i < TUNES; ++i)
		QVERIFY(QFile::copy(first, dir.filePath(QStringLiteral("%1%2 tune.flac").arg(i % 7 ? QString() : QStringLiteral("sub/")).arg(i, 4, 10, QLatin1Char('0')))));
	/* The list, and under folders and as a tree: remade there, a batch at
	 * a time at most, and still where it was. */
	for (const auto view_mode : { snurra_library::list_view, snurra_library::folder_view, snurra_library::tree_view }) {
		QTemporaryDir empty;
		snurra_library library(empty.path());
		library.set_view(view_mode);
		library.resize(400, 600);
		library.show();
		QVERIFY(QTest::qWaitForWindowExposed(&library));
		QTreeView *view = library.findChild<QTreeView *>();
		QAbstractItemModel *model = view->model();
		view->sortByColumn(0, Qt::AscendingOrder);
		int resets = 0;
		connect(model, &QAbstractItemModel::modelAboutToBeReset, &library, [&resets] { ++resets; });
		QElapsedTimer took;
		took.start();
		library.set_folder(dir.path());
		/* Chosen and scrolled as soon as there is something to choose: two
		 * tunes, at the top, folders above them where there are. */
		QTRY_VERIFY_WITH_TIMEOUT(model->rowCount() >= 500, 20000);
		const int top = view_mode == snurra_library::list_view ? 0 : 1;
		view->setCurrentIndex(model->index(top + 200, 0));
		view->selectionModel()->select(model->index(top + 202, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
		const QString path = library.current();
		QVERIFY(!path.isEmpty());
		QCOMPARE(library.chosen().size(), 2);
		QStringList chosen = library.chosen();
		chosen.sort();
		view->verticalScrollBar()->setValue(view->verticalScrollBar()->maximum() / 3);
		QVERIFY(view->verticalScrollBar()->value() > 0);
		/* The same tune at the top of what is seen, whatever comes in above
		 * it: the same scroll, as this asked until 2026-12-17, slid the list
		 * on under the eye, a row for each. */
		auto at_top = [view] { return view->indexAt(QPoint(4, 1)).siblingAtColumn(0).data(Qt::UserRole + 1).toString(); };   /* its path */
		const QString scrolled = at_top();
		QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 30000);
		const qint64 listed = took.elapsed();
		auto all_tagged = [&library] {
			QAbstractItemModel *shown = library.findChild<QTreeView *>()->model();
			for (int row = 0; row < shown->rowCount(); ++row)
				if (!shown->hasChildren(shown->index(row, 0)) && shown->index(row, 1).data().toString() != QLatin1String("Somebody")) return false;
			return true;
		};
		/* shown() is the folder's own under folders: the sub folder's aside. */
		const int own = view_mode == snurra_library::list_view ? TUNES : TUNES - (TUNES - 1) / 7;
		QTRY_VERIFY_WITH_TIMEOUT(all_tagged(), 60000);
		QCOMPARE(int(library.shown().size()), view_mode == snurra_library::tree_view ? int(library.shown().size()) : own);
		qInfo("view %d: %d tunes listed in %lld ms, tagged in %lld ms; the list remade %d time(s)", int(view_mode), TUNES, listed,
		      took.elapsed(), resets);
		QCOMPARE(library.current(), path);
		QStringList still = library.chosen();
		still.sort();
		QCOMPARE(still, chosen);
		QTRY_COMPARE(at_top(), scrolled);
		/* Flat, never; else once a batch found (500) or tagged (200), at most. */
		if (view_mode == snurra_library::list_view) QCOMPARE(resets, 0);
		else QVERIFY2(resets <= TUNES / 500 + TUNES / 200 + 4, qPrintable(QString::number(resets)));
	}
}

/*
 * Chapters, a mix's tracklist (hydra's saved mixes, inbox 20261113T1442Z):
 * a Matroska file of three, 0, 3 and 6 s. The tile has them, says the one
 * playing after the file's name, and mplayer's @ and ! step between them.
 */
void video_test::a_mixs_chapters_are_its_tracklist() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	const QString meta = dir.filePath(QStringLiteral("chapters.txt"));
	QFile file(meta);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(";FFMETADATA1\n"
	           "[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=3000\ntitle=One - First\n"
	           "[CHAPTER]\nTIMEBASE=1/1000\nSTART=3000\nEND=6000\ntitle=Two - Second\n"
	           "[CHAPTER]\nTIMEBASE=1/1000\nSTART=6000\nEND=9000\ntitle=Three - Third\n");
	file.close();
	const QString mix = dir.filePath(QStringLiteral("mix.mka"));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("sine=d=9"), QStringLiteral("-i"), meta, QStringLiteral("-map_metadata"),
	                         QStringLiteral("1"), QStringLiteral("-map_chapters"), QStringLiteral("1"), QStringLiteral("-c:a"),
	                         QStringLiteral("libopus"), mix });
	QVERIFY(ffmpeg.waitForFinished(30000) && ffmpeg.exitCode() == 0);
	const std::vector<snurra_chapter> read = snurra_read_chapters(mix);
	QCOMPARE(int(read.size()), 3);
	QVERIFY(qAbs(read[1].start_us - 3000000) < 30000);
	QCOMPARE(read[2].title, QStringLiteral("Three - Third"));

	snurra_node node;
	snurra_tile_state state;
	state.source = mix;
	state.controls = true;
	state.duration_us = 9000000;
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QCOMPARE(tile->chapter_count(), 3);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() > 0, 3000);
	tile->hold_at(snurra_us_to_frames(4000000, tile->deck()->rate()));
	QTRY_COMPARE_WITH_TIMEOUT(tile->chapter_title(), QStringLiteral("Two - Second"), 2000);
	QLabel *title = tile->findChild<QLabel *>(QStringLiteral("snurra-handle"));
	QVERIFY(title && title->text().endsWith(QStringLiteral(" -- Two - Second")));
	QTest::keyClick(&node, Qt::Key_At);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(tile->state().position_us - read[2].start_us) < 30000, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(tile->chapter_title(), QStringLiteral("Three - Third"), 2000);
	QTest::keyClick(&node, Qt::Key_Exclam);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(tile->state().position_us - read[1].start_us) < 30000, 2000);
	QTest::keyClick(&node, Qt::Key_Exclam);
	QTest::keyClick(&node, Qt::Key_Exclam);
	QTRY_VERIFY_WITH_TIMEOUT(tile->state().position_us < 30000, 2000);
}

/*
 * A mix loaded with its length already known -- as the library and a
 * kept tile give it -- has its tracklist on its waveform too: the marks
 * waited for the length to change, which it then never did, while the
 * title named the track playing (the holder, 2026-12-22).
 */
void video_test::a_mix_loaded_with_its_length_shows_its_tracklist() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString meta = m_dir.filePath(QStringLiteral("known.txt"));
	{
		QFile file(meta);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(";FFMETADATA1\n[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=3000\ntitle=One\n"
		           "[CHAPTER]\nTIMEBASE=1/1000\nSTART=3000\nEND=6000\ntitle=Two\n");
	}
	const QString mix = m_dir.filePath(QStringLiteral("known.mka"));
	QProcess ffmpeg;
	ffmpeg.start(m_ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                         QStringLiteral("-i"), QStringLiteral("sine=d=6"), QStringLiteral("-i"), meta, QStringLiteral("-map_chapters"),
	                         QStringLiteral("1"), QStringLiteral("-c:a"), QStringLiteral("flac"), mix });
	QVERIFY(ffmpeg.waitForFinished(30000) && ffmpeg.exitCode() == 0);
	snurra_node node;
	snurra_tile_state state;
	state.source = mix;
	state.playing = false;
	snurra_tile *first = node.add_tile(state);
	QTRY_VERIFY_WITH_TIMEOUT(first->state().duration_us > 0, 5000);
	state.duration_us = first->state().duration_us;   /* known as it loads */
	snurra_tile *known = node.add_tile(state);
	QWidget *waveform = known->findChild<QWidget *>(QStringLiteral("snurra-waveform"));
	QVERIFY(waveform);
	QTRY_COMPARE_WITH_TIMEOUT(waveform->property("chapters").toInt(), 2, 3000);
}
