#include <QSaveFile>
#include <QDirIterator>
#include <QApplication>

#include <algorithm>
#include <cstdio>
#include <random>

/* qmake's build writes the version here (snurra.pro); snurra.mk's gives
 * it on the command line. */
#if __has_include("version_stamp.h")
#include "version_stamp.h"
#endif
#ifndef SNURRA_VERSION_TEXT
#define SNURRA_VERSION_TEXT "unknown"   /* built without VERSION's word */
#endif
#include <QCommandLineParser>
#include <QCursor>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QGuiApplication>
#include <QIcon>
#include <QPointer>
#include <QRegularExpression>
#include <QScreen>
#include <QSocketNotifier>
#include <QTimer>
#include <QWindow>

#include <condition_variable>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <unistd.h>

#ifdef Q_OS_ANDROID
#include <QtCore/private/qandroidextras_p.h>
#endif

#ifdef CONFIG_SNURRA_STEMS
#include "snurra/separate.h"
#endif
#include "snurra/discogs.h"
#include "snurra/scanner.h"
#include "snurra/scan_steps.h"
#include "snurra/scan_export.h"
#include "snurra/app_state.h"
#include "snurra/clock.h"
#include "snurra/embed.h"
#include "snurra/in_window.h"
#include "snurra/library.h"
#include "snurra/midi.h"
#include "snurra/node.h"
#include "snurra/set_file.h"
#include "snurra/sound_ends.h"
#include "snurra/source.h"
#ifdef CONFIG_SNURRA_STEMS
#include "snurra/stems_upkeep.h"
#endif
#include "snurra/palette.h"
#include "qtkit/qtkit_plain.h"
#include "qtkit/qtkit_start.h"
#include "qtkit/qtkit_stop_signals.h"
#include "qtkit/qtkit_theme.h"
#include "snurra/tile.h"
#include "snurra/wire.h"
#ifdef CONFIG_SNURRA_LYRICS
#include <QEventLoop>
#include "snurra/lyrics.h"
#include "snurra/lyrics_maker.h"
#endif

#include "estate.h"   /* the player's, app/: the estate's music through fuzznet's node */
#include "now_playing.h"
#include "crash_trace.h"
#ifdef Q_OS_ANDROID
#include "step_back.h"
#include "qtkit/qtkit_back_key.h"
#include "storage_access.h"
#include "listening.h"
#include "hang_watch.h"
#include "opened.h"
#include "estate_node.h"
#include "estate_page.h"
#endif

extern "C" {
#include <libavutil/log.h>
}

/* The program's own choices at its start, as a library's logs are its own. */
Q_LOGGING_CATEGORY(main_log, "snurra.main", QtInfoMsg)

namespace {



/*
 * A time as mplayer's -ss takes one: seconds, or minutes:seconds, or
 * hours:minutes:seconds, the last part with a fraction if it likes. -1 for
 * what is none of these.
 */
/*
 * mplayer's "-": what arrives on standard input, as `curl ... | mplayer -`
 * plays it -- bytes still arriving (project.md sec 1, the library's
 * centre), read by a thread of their own into memory and kept, so a seek
 * back finds them; the size known once the input ends. One reader of
 * the input, however many sources open "-" (the waveform's second read
 * included). Only this process has this input: a tile of it handed to
 * another process plays silence there.
 */
class stdin_bytes : public snurra_bytes {
public:
	stdin_bytes() : m_shared(std::make_shared<shared>()) {
		std::thread([held = m_shared] {
			snurra_name_thread("snurra stdin");
			std::vector<uint8_t> chunk(1 << 16);
			for (;;) {
				const ssize_t got = ::read(STDIN_FILENO, chunk.data(), chunk.size());
				if (got < 0 && errno == EINTR) continue;
				std::lock_guard<std::mutex> lock(held->lock);
				if (got <= 0) {
					held->ended = true;
					held->arrived.notify_all();
					return;
				}
				held->bytes.insert(held->bytes.end(), chunk.begin(), chunk.begin() + got);
				held->arrived.notify_all();
			}
		}).detach();
	}
	int64_t size() const override {
		std::lock_guard<std::mutex> lock(m_shared->lock);
		return m_shared->ended ? int64_t(m_shared->bytes.size()) : -1;
	}
	int64_t read(int64_t offset, uint8_t *out, int64_t n) override {
		std::lock_guard<std::mutex> lock(m_shared->lock);
		const int64_t here = int64_t(m_shared->bytes.size());
		if (offset >= here) return m_shared->ended ? -1 : 0;
		const int64_t taken = std::min(n, here - offset);
		std::memcpy(out, m_shared->bytes.data() + offset, size_t(taken));
		return taken;
	}
	bool has(int64_t offset, int64_t n) const override {
		std::lock_guard<std::mutex> lock(m_shared->lock);
		return offset + n <= int64_t(m_shared->bytes.size());
	}
	void wait(int ms) override {
		std::unique_lock<std::mutex> lock(m_shared->lock);
		if (m_shared->ended) return;
		m_shared->arrived.wait_for(lock, std::chrono::milliseconds(ms));
	}

private:
	struct shared {
		mutable std::mutex lock;
		std::condition_variable arrived;
		std::vector<uint8_t> bytes;
		bool ended = false;
	};
	std::shared_ptr<shared> m_shared;
};

static std::shared_ptr<snurra_bytes> stdin_resolver(const QString &name) {
	if (name != QLatin1String("-")) return nullptr;
	static std::mutex made_lock;
	static std::shared_ptr<snurra_bytes> made;
	std::lock_guard<std::mutex> lock(made_lock);
	if (!made) made = std::make_shared<stdin_bytes>();
	return made;
}

/*
 * mplayer's -geometry: "+x+y" or "x:y" a place, "WxH+x+y" a size and a
 * place, "WxH" a size alone (then where the pointer is). A minus counts
 * from the right or bottom edge, as X11's geometry does, against the
 * primary screen -- reckoned once the window's size is known, since it
 * is the window's far edge that stands there. Not `read` for what it
 * cannot read.
 */
struct geometry_t {
	bool read = false;
	QSize size;            /* empty where none was given */
	bool placed = false;
	int x = 0, y = 0;
	bool from_right = false, from_bottom = false;
};

static geometry_t parse_geometry(const QString &text) {
	static const QRegularExpression colon(QStringLiteral("^(\\d+):(\\d+)$"));
	static const QRegularExpression x11(QStringLiteral("^(?:(\\d+)x(\\d+))?(?:([+-]\\d+)([+-]\\d+))?$"));
	geometry_t made;
	if (const QRegularExpressionMatch m = colon.match(text); m.hasMatch()) {
		made.read = made.placed = true;
		made.x = m.captured(1).toInt();
		made.y = m.captured(2).toInt();
		return made;
	}
	const QRegularExpressionMatch m = x11.match(text);
	if (!m.hasMatch() || text.isEmpty()) return made;
	made.read = true;
	if (!m.captured(1).isEmpty()) made.size = QSize(m.captured(1).toInt(), m.captured(2).toInt());
	if (!m.captured(3).isEmpty()) {
		made.placed = true;
		made.x = m.captured(3).toInt();
		made.y = m.captured(4).toInt();
		made.from_right = m.captured(3).startsWith(QLatin1Char('-'));
		made.from_bottom = m.captured(4).startsWith(QLatin1Char('-'));
	}
	return made;
}

/*
 * The moment the first window is on the screen, for the start-up bench
 * (test/bench_test.cpp): with $SNURRA_SAY_SHOWN set, the first exposure of
 * a window, once it has been painted, is said on stderr as the shared
 * clock's microseconds (clock.h), which the starting process compares with
 * its own; "exit" ends the program there too. Nothing without it.
 */
namespace {
class first_shown : public QObject {
public:
	explicit first_shown(bool leave) : m_leave(leave) {}
	bool eventFilter(QObject *watched, QEvent *event) override {
		if (m_said || event->type() != QEvent::Expose) return false;
		QWindow *window = qobject_cast<QWindow *>(watched);
		if (!window || !window->isExposed()) return false;
		m_said = true;
		/* After this exposure is delivered, which paints the window. */
		QTimer::singleShot(0, this, [this, title = window->title()] {
			std::fprintf(stderr, "snurra: first window shown at %lld us (%s)\n", (long long)snurra_clock_us(), qPrintable(title));
			std::fflush(stderr);
			if (m_leave) QCoreApplication::exit(0);
		});
		return false;
	}

private:
	bool m_leave;
	bool m_said = false;
};
}

static void say_first_shown(QApplication &app) {
	const QByteArray asked = qgetenv("SNURRA_SAY_SHOWN");
	if (asked.isEmpty()) return;
	app.installEventFilter(new first_shown(asked == "exit"));
}

/* Where `window`, at its size now, stands for `asked`. */
static QPoint geometry_place(const geometry_t &asked, const QWidget *window) {
	const QRect screen = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->geometry() : QRect(0, 0, 1920, 1080);
	const QSize frame = window->frameGeometry().size().expandedTo(window->size());
	QPoint at(asked.x, asked.y);
	if (asked.from_right) at.setX(screen.right() + 1 + asked.x - frame.width());
	if (asked.from_bottom) at.setY(screen.bottom() + 1 + asked.y - frame.height());
	return at;
}

qint64 parse_time_us(const QString &text) {
	const QStringList parts = text.trimmed().split(QLatin1Char(':'));
	if (parts.size() > 3) return -1;
	double seconds = 0;
	for (int i = 0; i < parts.size(); ++i) {
		bool ok = false;
		const double part = i + 1 < parts.size() ? double(parts.at(i).toUInt(&ok)) : parts.at(i).toDouble(&ok);
		if (!ok || part < 0) return -1;
		seconds = seconds * 60 + part;
	}
	return qint64(seconds * 1e6 + 0.5);
}

}

/* What says or works something out and shows no window is asked over ssh
 * and by scripts too, where there is no display and Qt would end the
 * program before it was read. */
static void need_no_display(int argc, char *argv[]) {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
	if (qEnvironmentVariableIsSet("DISPLAY") || qEnvironmentVariableIsSet("WAYLAND_DISPLAY") || qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) return;
	static const QStringList QUIET{ QStringLiteral("version"), QStringLiteral("help"), QStringLiteral("scan"), QStringLiteral("export-scans"), QStringLiteral("import-mapping"), QStringLiteral("import-bindings"), QStringLiteral("import-genres"), QStringLiteral("check-stems"), QStringLiteral("mend-stems") };
	for (int i = 1; i < argc && qstrcmp(argv[i], "--") != 0; ++i) {
		const QString said = QString::fromLocal8Bit(argv[i]);
		if (said != QLatin1String("-h") && !(said.startsWith(QLatin1String("--")) && QUIET.contains(said.mid(2).section(QLatin1Char('='), 0, 0)))) continue;
		qputenv("QT_QPA_PLATFORM", "offscreen");
		return;
	}
#else
	Q_UNUSED(argc)
	Q_UNUSED(argv)
#endif
}

/*
 * snurra: one tile per process (project.md sec 3b). Started with a file,
 * it opens a tile for it at the pointer -- where the file was clicked in a
 * file manager, on X11. Started with --adopt, it is taking a tile another
 * snurra is letting go, and shows nothing until that tile arrives.
 */
int main(int argc, char *argv[]) {
	snurra_trace_crashes(SNURRA_VERSION_TEXT);
	need_no_display(argc, argv);
	QApplication app(argc, argv);
	snurra_end_at_once_on_exit();
	say_first_shown(app);
	/* Dark where the desktop is, and following it when it changes
	 * (project.md sec 3b): qtkit's, as every GUI here; $SNURRA_THEME says
	 * dark or light over it. A host embedding the library keeps its own. */
	qtkit_follow_desktop(app, "SNURRA_THEME");
	/* And readable as WCAG AA has it, the least moved that is: a
	 * highlight under its words, a placeholder (project.md
	 * #accessibility). */
	snurra_keep_readable(app);
	/* Every mend qtkit has for a whole program, and those it comes to have,
	 * by one call (qtkit 8668e03): names shown as written, not as markup;
	 * a button tapped beside a field with the keyboard up does what it
	 * says; menus kept in a phone's window; text and display size followed;
	 * and every list, tree and read-only text scrolled by a finger as
	 * Android's own are (qtkit 52cc439), the library's too -- its own
	 * gesture chose rows under the finger meant to scroll it. */
	qtkit_start(app);
	/* The right-click menu's About: the line --version prints, the
	 * address escaped, since the box reads rich text and would drop it
	 * as an unknown tag. */
	snurra_set_about(QStringLiteral("<p><b>snurra</b> %1</p><p>A small media player that mixes.</p><p>%2</p>")
	                         .arg(QStringLiteral(SNURRA_VERSION_TEXT),
	                              QStringLiteral("Copyright (C) 2026 Nabeel Sowan <nabeel@vibes.se>").toHtmlEscaped()));
	QCoreApplication::setApplicationName(QStringLiteral("snurra"));
	QCoreApplication::setApplicationVersion(QStringLiteral(SNURRA_VERSION_TEXT));
	/* Its own icon, the record make install puts in the icon theme, on
	 * every window; where it is not installed, the same PNGs compiled in
	 * (packaging/icon.qrc) -- the generic player's icon it fell back to
	 * is in neither hicolor nor TDE's crystalsvg, so an uninstalled snurra
	 * had none. And the desktop entry named, reverse-DNS as the entry's
	 * file is, which is where Wayland finds the icon. */
	QGuiApplication::setDesktopFileName(QStringLiteral("se.vibes.snurra"));
	QIcon compiled_in;
	for (int size : {16, 22, 32, 48, 64, 128}) compiled_in.addFile(QStringLiteral(":/icon/%1.png").arg(size), QSize(size, size));
	QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("se.vibes.snurra"), compiled_in));
	/* SIGTERM, SIGINT and SIGHUP end the event loop rather than the process,
	 * so the engine closes its output: a shared ALSA device (dmix) frees its
	 * shared memory only when its last client closes, and a player killed at
	 * logout left two segments and a semaphore set behind each time. A
	 * second one ends it where it stands, should that ending hang. */
	qtkit_on_stop_signals();
	/* FFmpeg's errors only, as it reads files: its warnings went to the
	 * terminal a bare `snurra FILE` was typed in, three "Could not update
	 * timestamps for skipped samples" for an opus DJ set (2026-12-13),
	 * saying nothing a listener can act on. The player's own; a host
	 * linking the library keeps FFmpeg's level as it set it. */
	av_log_set_level(AV_LOG_ERROR);
	/* The README's picture (tool/screenshot.py, `make screenshots`): the
	 * largest window shown, grabbed into the file $SNURRA_SCREENSHOT
	 * names four seconds after start -- time for the waveforms to be
	 * read -- and then the process ends, with 3 if nothing was written. */
	const QString screenshot = qEnvironmentVariable("SNURRA_SCREENSHOT");
	if (!screenshot.isEmpty()) {
		QTimer::singleShot(4000, &app, [screenshot] {
			QWidget *largest = nullptr;
			for (QWidget *window : QApplication::topLevelWidgets()) {
				const int area = window->width() * window->height();
				if (window->isVisible() && (!largest || area > largest->width() * largest->height())) largest = window;
			}
			QCoreApplication::exit(largest && largest->grab().save(screenshot) ? 0 : 3);
		});
	}
	/* "fuzznet:ROOT" opened from the user's node, in this process and in
	 * every tile process it starts, each running this same main. */
	snurra_estate_install(stdin_resolver);

	QCommandLineParser parser;
	/* mplayer's options are one dash and a word (-ss, -fs), and are what
	 * the hands type; --ss works as well. */
	parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);
	parser.addHelpOption();
	parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("What to play: files, playlists, or a folder, played through and then the folders in it."));
	const QCommandLineOption adopt(QStringLiteral("adopt"), QStringLiteral("Take a tile from this socket."),
	                               QStringLiteral("socket"));
	const QCommandLineOption token(QStringLiteral("token"), QStringLiteral("The handover's token."),
	                               QStringLiteral("token"));
	const QCommandLineOption index(QStringLiteral("index"), QStringLiteral("Which tile."), QStringLiteral("n"));
	const QCommandLineOption at(QStringLiteral("at"), QStringLiteral("Where, as x,y."), QStringLiteral("x,y"));
	const QCommandLineOption paused(QStringLiteral("paused"), QStringLiteral("Open without playing."));
	const QCommandLineOption output(QStringLiteral("output"),
	                                QStringLiteral("Where to play: alsa:<device>, aaudio[:exclusive], qt, null."),
	                                QStringLiteral("spec"));
	const QCommandLineOption layout(QStringLiteral("layout"),
	                                QStringLiteral("The look: drawers (the normal one, where the window system can), or square."),
	                                QStringLiteral("look"));
	const QCommandLineOption version(QStringLiteral("version"), QStringLiteral("Say which snurra this is, and whose."));
	/* mplayer's, by the names its users type: where to start, the picture
	 * full screen, a subtitle file, the level in per cent, the speed. */
	const QCommandLineOption start_at(QStringList{ QStringLiteral("ss"), QStringLiteral("start") },
	                                  QStringLiteral("Start there: seconds, m:ss or h:mm:ss."), QStringLiteral("time"));
	const QCommandLineOption full_screen(QStringList{ QStringLiteral("fs"), QStringLiteral("full-screen") },
	                                     QStringLiteral("Show the picture full screen."));
	const QCommandLineOption subtitles(QStringLiteral("sub"), QStringLiteral("Subtitle files, comma-separated, before those beside the file."),
	                                   QStringLiteral("file"));
	const QCommandLineOption volume(QStringLiteral("volume"), QStringLiteral("The level, 0 to 100."), QStringLiteral("per-cent"));
	const QCommandLineOption speed(QStringLiteral("speed"), QStringLiteral("The speed, 0.25 to 4."), QStringLiteral("factor"));
	const QCommandLineOption playlist(QStringLiteral("playlist"), QStringLiteral("Play the files a playlist names (.m3u, .pls), as a train."),
	                                  QStringLiteral("file"));
	const QCommandLineOption dj(QStringLiteral("dj"), QStringLiteral("Open the DJ player: two decks, a crossfader and the music under them."));
	const QCommandLineOption listen(QStringLiteral("listen"),
	                                QStringLiteral("Headphones for the DJ player, on this output (as --output): each deck's \"listen\" plugs them in there."),
	                                QStringLiteral("spec"));
	const QCommandLineOption player_name(QStringLiteral("name"),
	                                     QStringLiteral("This player's name for controllers, as an emergency mix's: its play and stop on buttons of their own."),
	                                     QStringLiteral("player"));
	const QCommandLineOption decks(QStringLiteral("decks"), QStringLiteral("The DJ player's decks: 2 or 4."), QStringLiteral("count"));
	const QCommandLineOption loop(QStringLiteral("loop"), QStringLiteral("Play it all this many times; 0 for ever."), QStringLiteral("times"));
	const QCommandLineOption audio_file(QStringList{ QStringLiteral("audiofile"), QStringLiteral("audio-file") },
	                                    QStringLiteral("The sound, from a file or URL of its own beside the picture's."),
	                                    QStringLiteral("file"));
	const QCommandLineOption chapters_file(QStringLiteral("chapters-file"),
	                                       QStringLiteral("A tracklist for the first file, in FFmpeg's metadata format, as chapters."),
	                                       QStringLiteral("file"));
	const QCommandLineOption shuffle(QStringLiteral("shuffle"), QStringLiteral("Play the files in a random order."));
	const QCommandLineOption import_mapping(QStringLiteral("import-mapping"),
	                                        QStringLiteral("Bind a controller as a Mixxx mapping (.midi.xml) does, its plain bindings only."),
	                                        QStringLiteral("file"));
	const QCommandLineOption import_bindings(QStringLiteral("import-bindings"),
	                                         QStringLiteral("Bind a controller by a file of snurra's own binding lines (\"*/ch1/note127 -> ch_1_jog_touch (button)\"), "
	                                                        "on top of what is bound; a line \"ch_1_play -> ch1/note29 127 0 0.5 1\" is a light."),
	                                         QStringLiteral("file"));
	const QCommandLineOption import_genres(QStringLiteral("import-genres"),
	                                       QStringLiteral("Show the genres Discogs says of your tunes, from a file tool/genre_discogs.py found them into; then end."),
	                                       QStringLiteral("file"));
	const QCommandLineOption check_stems(QStringLiteral("check-stems"), QStringLiteral("Say how the stems kept of the files given add up to them; then end."));
	const QCommandLineOption mend_stems(QStringLiteral("mend-stems"),
	                                    QStringLiteral("Put right the levels of stems kept of the files given before 0.63, which do not add up to them; then end."));
	const QCommandLineOption make_lyrics(QStringLiteral("make-lyrics"),
	                                     QStringLiteral("Make the lyrics of the files given, with Demucs and Whisper, for the decks' screen; then end."));
	const QCommandLineOption scan(QStringLiteral("scan"),
	                              QStringLiteral("Scan the files and folders given in full -- beats, key, cues, the year they sound like -- and end. "
	                                             "With VALUES, those and all they need: stems,lyrics too."),
	                              QStringLiteral("values"));
	const QCommandLineOption export_scans(QStringLiteral("export-scans"),
	                                      QStringLiteral("Write what the full scans of the files and folders given found to FILE, rekordbox's XML or, named .json, all of it; then end."),
	                                      QStringLiteral("file"));
	const QCommandLineOption follow(QStringLiteral("follow"),
	                                QStringLiteral("Show the player a deck view plays, following it (its \"In a window too\")."),
	                                QStringLiteral("socket"));
	/* mplayer's everyday options (the holder's own use, sec 1): what they
	 * mean here, and the ones about mplayer's own console, remote and
	 * chatter taken and let be -- snurra has none of those to quiet --
	 * so a habit or a script typing them is not refused. */
	const QCommandLineOption no_sound(QStringList{ QStringLiteral("nosound"), QStringLiteral("mute") },
	                                  QStringLiteral("Start muted (mplayer's -nosound)."));
	const QCommandLineOption no_video(QStringLiteral("novideo"), QStringLiteral("Keep the picture closed (mplayer's -novideo)."));
	const QCommandLineOption end_at(QStringLiteral("endpos"),
	                                QStringLiteral("Stop this long after the start (after -ss), and end, as mplayer does."),
	                                QStringLiteral("time"));
	const QCommandLineOption on_top(QStringLiteral("ontop"), QStringLiteral("Keep the window above others."));
	const QCommandLineOption geometry(QStringLiteral("geometry"),
	                                  QStringLiteral("Where the window opens: +x+y, x:y, or WxH+x+y, as mplayer's -geometry."),
	                                  QStringLiteral("place"));
	QCommandLineOption quiet(QStringList{ QStringLiteral("quiet"), QStringLiteral("really-quiet"), QStringLiteral("nolirc"),
	                                      QStringLiteral("noconsolecontrols"), QStringLiteral("nojoystick"),
	                                      QStringLiteral("nomouseinput"), QStringLiteral("fixed-vo") },
	                         QStringLiteral("mplayer's: taken, nothing to do here."));
	quiet.setFlags(QCommandLineOption::HiddenFromHelp);
	parser.addOptions({ no_sound, no_video, end_at, on_top, geometry, quiet });
#ifdef CONFIG_SNURRA_LYRICS
	parser.addOption(make_lyrics);
#endif
	parser.addOptions({ scan, export_scans });
#ifdef CONFIG_SNURRA_STEMS
	parser.addOptions({ check_stems, mend_stems });
#endif
	parser.addOptions({ follow, adopt, token, index, at, paused, output, layout, version, start_at, full_screen, subtitles, volume, speed,
	                    playlist, loop, shuffle, audio_file, chapters_file, dj, decks, listen, player_name, import_mapping, import_bindings, import_genres });
	parser.process(app);
	/* The first line keeps its shape for whatever reads it; the copyright
	 * holder on a line of their own. */
	if (parser.isSet(version)) {
		std::printf("snurra %s\nCopyright (C) 2026 Nabeel Sowan <nabeel@vibes.se>\n", SNURRA_VERSION_TEXT);
		return 0;
	}
#ifdef CONFIG_SNURRA_STEMS
	if (parser.isSet(check_stems) || parser.isSet(mend_stems)) {
		int wrong = 0;
		for (const QString &name : parser.positionalArguments()) {
			const QString tune = QFileInfo(name).absoluteFilePath();
			QString said;
			const bool right = parser.isSet(mend_stems) ? snurra_separation::mend_kept(tune, said) : snurra_separation::weigh_kept(tune, said);
			wrong += !right;
			std::printf("%s %s: %s\n", right ? "ok " : "NO ", qPrintable(name), qPrintable(said));
			std::fflush(stdout);
		}
		return wrong > 0;
	}
#endif
	if (parser.isSet(import_genres)) {
		QString why;
		const int tunes = snurra_import_discogs(parser.value(import_genres), why);
		if (tunes < 0) std::fprintf(stderr, "snurra: %s was not taken in: %s\n", qPrintable(parser.value(import_genres)), qPrintable(why));
		else std::printf("the genres of %d tunes taken in\n", tunes);
		return tunes < 0;
	}
	/* A Mixxx mapping's plain bindings into the settings, where a running
	 * deck view reads them within a second; its scripts are not run (the
	 * holder, 2026-11-21). What was not taken is said, a line each. */
	if (parser.isSet(import_mapping)) {
		const QString path = parser.value(import_mapping);
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly)) {
			std::fprintf(stderr, "snurra: cannot read %s\n", qPrintable(path));
			return 1;
		}
		snurra_bindings bindings;
		bindings.load();
		QStringList skipped;
		const int bound = bindings.import_mixxx(file.readAll(), &skipped);
		if (bound < 0) {
			std::fprintf(stderr, "snurra: %s is not a Mixxx controller mapping\n", qPrintable(path));
			return 1;
		}
		bindings.save();
		std::printf("snurra: %d controls bound from %s, from whichever port sends them\n", bound, qPrintable(path));
		for (const QString &line : skipped) std::printf("  not taken: %s\n", qPrintable(line));
		return 0;
	}
	/* The same of snurra's own lines: what a mapping cannot say. Taken
	 * on top of what is bound, the person's choice as a learn is. */
	if (parser.isSet(import_bindings)) {
		const QString path = parser.value(import_bindings);
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly)) {
			std::fprintf(stderr, "snurra: cannot read %s\n", qPrintable(path));
			return 1;
		}
		snurra_bindings bindings;
		bindings.load();
		QStringList skipped;
		const int taken = bindings.import_lines(QString::fromUtf8(file.readAll()).split(QLatin1Char('\n')), &skipped);
		if (taken < 0) {
			std::fprintf(stderr, "snurra: %s holds no binding\n", qPrintable(path));
			return 1;
		}
		bindings.save();
		std::printf("snurra: %d bindings and lights taken from %s\n", taken, qPrintable(path));
		for (const QString &line : skipped) std::printf("  not taken: %s\n", qPrintable(line));
		return 0;
	}
#ifdef CONFIG_SNURRA_LYRICS
	/* Lyrics made for a crate before the night, one file after another,
	 * said as they go; those with lyrics already left as they are. */
	if (parser.isSet(make_lyrics)) {
		int made = 0, failed = 0;
		for (const QString &path : parser.positionalArguments()) {
			if (!snurra_lyrics_file(path).isEmpty()) {
				std::printf("snurra: %s has lyrics already: %s\n", qPrintable(path), qPrintable(snurra_lyrics_file(path)));
				continue;
			}
			snurra_lyrics_maker maker;
			QEventLoop wait;
			QString said;
			QObject::connect(&maker, &snurra_lyrics_maker::finished, &wait, [&](const QString &kept) {
				said = kept;
				wait.exit(0);
			});
			QObject::connect(&maker, &snurra_lyrics_maker::failed, &wait, [&](const QString &why) {
				said = why;
				wait.exit(1);
			});
			if (!maker.start(path)) {
				std::fprintf(stderr, "snurra: %s: %s\n", qPrintable(path), qPrintable(maker.error()));
				++failed;
				continue;
			}
			std::printf("snurra: making the lyrics of %s\n", qPrintable(path));
			std::fflush(stdout);
			if (wait.exec() == 0) {
				std::printf("snurra: %d lines, kept in %s\n", int(snurra_read_lyrics(said).lines.size()), qPrintable(said));
				++made;
			} else {
				std::fprintf(stderr, "snurra: %s: %s\n", qPrintable(path), qPrintable(said));
				++failed;
			}
			std::fflush(stdout);
		}
		std::printf("snurra: lyrics made for %d, not for %d\n", made, failed);
		return failed ? 1 : 0;
	}
#endif
	if (parser.isSet(scan) || parser.isSet(export_scans)) {
		QStringList paths;
		for (const QString &given : parser.positionalArguments()) {
			const QFileInfo info(given);
			if (info.isFile()) paths << (snurra_is_playlist(given) ? snurra_playlist(given, 50000) : QStringList{ info.absoluteFilePath() });
			QDirIterator in(info.isDir() ? info.absoluteFilePath() : QString(), QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
			while (info.isDir() && in.hasNext())
				if (const QString path = in.next(); snurra_playable_by_name(path)) paths << path;
		}
		if (paths.isEmpty()) {
			std::fprintf(stderr, "snurra: no files given to scan\n");
			return 1;
		}
		if (parser.isSet(scan)) {
			QStringList wanted = parser.value(scan).split(QLatin1Char(','), Qt::SkipEmptyParts);
			wanted.removeAll(QStringLiteral("all"));
			for (const QString &one : std::as_const(wanted))
				if (!snurra_scan_all().step_for(one)) {
					std::fprintf(stderr, "snurra: nothing scans for \"%s\"\n", qPrintable(one));
					return 1;
				}
			QEventLoop wait;
			int done = 0;
			QObject::connect(&snurra_scanner::shared(), &snurra_scanner::scanned, &wait, [&](const QString &path) {
				std::printf("%d of %d: %s\n", ++done, int(paths.size()), qPrintable(path));
				std::fflush(stdout);
				if (done == paths.size()) wait.quit();
			});
			snurra_scanner::shared().scan(paths, wanted);
			wait.exec();
		}
		if (parser.isSet(export_scans)) {
			const QString to = parser.value(export_scans);
			const QByteArray said = to.endsWith(QLatin1String(".json"), Qt::CaseInsensitive) ? snurra_scans_json(paths) : snurra_rekordbox_xml(paths, QStringLiteral("snurra"));
			QSaveFile file(to);
			if (!file.open(QIODevice::WriteOnly) || file.write(said) != said.size() || !file.commit()) {
				std::fprintf(stderr, "snurra: cannot write %s: %s\n", qPrintable(to), qPrintable(file.errorString()));
				return 1;
			}
			std::printf("snurra: %d tunes written to %s\n", int(paths.size()), qPrintable(to));
		}
		return 0;
	}
	if (parser.isSet(layout)) qputenv("SNURRA_LAYOUT", parser.value(layout).toLocal8Bit());
	/* As $SNURRA_OUTPUT, which the engine reads -- and which an app on
	 * Android cannot be given, its arguments being all it has. A process
	 * this one starts to adopt a tile inherits it. */
	if (parser.isSet(output)) qputenv("SNURRA_OUTPUT", parser.value(output).toLocal8Bit());

	/* The DJ player (embed.h 3), as a window of its own; with files, the
	 * first two on its decks. On a phone it is the app (the holder,
	 * 2026-11-13: one static screen, the browser under the decks). */
	bool as_dj = parser.isSet(dj) || parser.isSet(decks) || parser.isSet(listen);
#ifdef Q_OS_ANDROID
	as_dj = as_dj || parser.positionalArguments().isEmpty();
#endif
#ifndef CONFIG_SNURRA_DJ
	/* Built without the decks view (Kconfig): said, and no window. */
	if (parser.isSet(dj) || parser.isSet(decks) || parser.isSet(listen)) {
		fprintf(stderr, "snurra: built without the decks view (CONFIG_SNURRA_DJ)\n");
		return 2;
	}
	(void)as_dj;
#else
	if (as_dj) {
#ifdef Q_OS_ANDROID
		snurra_watch_for_hangs();
#endif
		snurra_dj *player = new snurra_dj;
		player->setAttribute(Qt::WA_DeleteOnClose);
		/* The estate's music in its browser, where a node answers. */
		if (snurra_library *browser = player->findChild<snurra_library *>()) {
#ifdef Q_OS_ANDROID
			/* Its own, since no app reaches another's (estate_page.h):
			 * named before it is first asked, there or not. */
			qputenv("SNURRA_FUZZNET_SOCKET", QFile::encodeName(snurra_estate_node::socket_in(snurra_estate_folder())));
			snurra_estate_of_its_own(browser, snurra_estate_offer(browser));
#else
			snurra_estate_offer(browser);
#endif
		}
#ifdef CONFIG_SNURRA_STEMS
		/* The stems kept up to date, once a day, unasked (stems_upkeep.h). */
		snurra_stems_upkeep::shared().start([browser = QPointer<snurra_library>(player->findChild<snurra_library *>())] {
			return browser ? browser->tunes() : QStringList();
		});
#endif
		player->setWindowTitle(QStringLiteral("snurra -- DJ"));
		if (parser.isSet(decks)) player->set_deck_count(parser.value(decks).toInt());
		/* On the wire (project.md sec 3f): windows of tiles hand theirs onto
		 * its decks, and its decks out into windows. */
		player->listen();
		/* MIDI controllers, bound as the person chose; Alt held on a
		 * control learns one (project.md sec 3f). */
		player->take_controllers();
		new now_playing(player, [player](int direction) { player->step(direction); }, nullptr, [player] { return player->mixing(); });
		if (parser.isSet(listen)) {
			for (const QString &spec : parser.values(listen)) player->add_listener(spec);
		} else {
			player->take_headphones();
		}
		/* Opened from a window's "Open in the decks": its player, asked for. */
		if (parser.isSet(adopt)) player->adopt(parser.value(adopt), parser.value(token));
		/* A folder given is the music under the decks, for this start only;
		 * the tunes given are loaded on the decks in turn. A folder taken
		 * for a tune was put on deck A, which said it could not play it
		 * (seen on a private X server, 2026-12-24). */
		QStringList given;
		for (const QString &one : parser.positionalArguments()) {
			if (QFileInfo(one).isDir()) {
				qCInfo(main_log, "%s is a folder: the browser shows it", qPrintable(one));
				player->set_browser_folder(QFileInfo(one).absoluteFilePath());
			} else {
				given.append(one);
			}
		}
		for (int deck = 0; deck < player->deck_count() && deck < given.size(); ++deck) {
			snurra_media media;
			/* A name with a scheme as it is -- tone:440, fuzznet:ROOT, a URL --
			 * which made absolute was a file under the current folder, and
			 * the deck said it could not play it (seen in Xvfb, 2026-11-18). */
			media.path = snurra_source_of(given.at(deck));
			player->load(deck, media);
		}
#ifdef Q_OS_ANDROID
		new qtkit_back_key(app, [player = QPointer<snurra_dj>(player)] { return snurra_step_back(player); });
		snurra_keep_in_window(app);
		/* Out of sight with nothing playing, at rest (app_state.h): Android
		 * ended it for the processor it took there, the Fold3 twenty times
		 * from 2026-12-19. */
		snurra_app_state::shared().keep_awake_while([player = QPointer<snurra_dj>(player)] { return player && player->at_work(); });
		snurra_follow_app_state();
		snurra_listen_on(player);
		player->set_layout_by_screen(true);
		player->showMaximized();
		/* A tune given by another app, a file manager say: on a deck that
		 * stands still. */
		snurra_take_opened([player = QPointer<snurra_dj>(player)](const snurra_media &media) {
			if (player) player->open(media);
		});
		/* But where a playlist was opened, which stands in the browser. */
		const auto show_all = [player] {
			if (!snurra_is_playlist(player->browser_folder())) player->set_browser_folder(QStringLiteral("/storage/emulated/0"));
		};
		/* The music is the phone's shared storage, readable once asked:
		 * looked through when the answer comes, not before. */
		/* One at a time: the kit exports the single form only. Audio and
		 * video from Android 13, all storage before it. */
		QtAndroidPrivate::requestPermission(QStringLiteral("android.permission.READ_MEDIA_AUDIO"))
		        .then(player, [player, show_all](QtAndroidPrivate::PermissionResult) {
			        QtAndroidPrivate::requestPermission(QStringLiteral("android.permission.READ_MEDIA_VIDEO"))
			                .then(player, [player, show_all](QtAndroidPrivate::PermissionResult) {
				                QtAndroidPrivate::requestPermission(QStringLiteral("android.permission.READ_EXTERNAL_STORAGE"))
				                        .then(player, [player, show_all](QtAndroidPrivate::PermissionResult) {
					                        show_all();
					                        snurra_ask_all_files(player, [show_all] {
						                        show_all();
					                        });
				                        });
			                });
		        });
#else
		/* Room for the waveforms above the decks, their heads and the
		 * browser (sec 3f, 2026-11-24): nine tenths of the screen's free
		 * room, never under the 1000 x 700 it was. */
		const QRect room = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->availableGeometry() : QRect(0, 0, 1000, 700);
		player->resize(std::max(1000, room.width() * 9 / 10), std::max(700, room.height() * 9 / 10));
		player->show();
#endif
		return app.exec();
	}
#endif

	snurra_node node;
	if (!node.listen()) {
		std::fprintf(stderr, "snurra: %s\n", qPrintable(node.listen_error()));
		return 1;
	}
	new now_playing(&node, [&node](int direction) { node.step(direction); }, [&node] { return node.follows_decks(); });
	/* A named player takes controllers, its bindings its own (sec 3f). */
	if (parser.isSet(player_name)) node.take_controllers(parser.value(player_name));

	if (parser.isSet(follow)) {
		node.follow(parser.value(follow));
		node.show();
		return app.exec();
	}

	if (parser.isSet(adopt)) {
		const QStringList xy = parser.value(at).split(QLatin1Char(','));
		const QPoint where = xy.size() == 2 ? QPoint(xy.at(0).toInt(), xy.at(1).toInt()) : QPoint();
		node.adopt(parser.value(adopt), parser.value(token), parser.value(index).toInt(), where);
		return app.exec();
	}

	/*
	 * Only the first snurra opens with controls and plays (project.md sec
	 * 3c); one opened while another runs is a waveform, paused, until its
	 * controls are pulled out. Within one launch the first file is first.
	 */
	/* A playlist, named or given with -playlist as mplayer's, is the files
	 * it names, in its place in the train. */
	QStringList files;
	for (const QString &name : parser.values(playlist)) files << snurra_playlist(name);
	/* A set saved (set_file.h) is tiles of its own, laid out as they were. */
	QStringList sets;
	QString folder;
	for (const QString &name : parser.positionalArguments()) {
		if (snurra_is_set(name) && QFileInfo(name).isFile()) {
			sets << QFileInfo(name).absoluteFilePath();
			continue;
		}
		/* A folder is its first file, and the rest of it and of the folders
		 * in it as each ends (snurra_node::set_play_on). */
		if (QFileInfo(name).isDir()) {
			const QString root = QFileInfo(name).absoluteFilePath();
			const QStringList in_it = snurra_sound_ends::first_in(root, nullptr);
			if (in_it.isEmpty()) {
				std::fprintf(stderr, "snurra: nothing to play in %s\n", qPrintable(name));
				return 1;
			}
			files << in_it.first();
			folder = root;
			continue;
		}
		files << (snurra_is_playlist(name) && QFileInfo(name).isFile() ? snurra_playlist(name) : QStringList{ name });
	}
	/* Several files named are what was asked for, and end where they end. */
	if (!folder.isEmpty() && files.size() == 1) node.set_play_on(true, folder);
	else if (files.size() <= 1 && snurra_node::play_on_kept()) node.set_play_on(true);
	/* mplayer's -shuffle, as `mplayer -shuffle *.mp3` is typed: the train
	 * in a random order, the playlists' files among the rest. */
	if (parser.isSet(shuffle)) std::shuffle(files.begin(), files.end(), std::mt19937(std::random_device{}()));
	qint64 start_us = 0;
	if (parser.isSet(start_at) && (start_us = parse_time_us(parser.value(start_at))) < 0) {
		std::fprintf(stderr, "snurra: -ss takes seconds, m:ss or h:mm:ss, not \"%s\"\n", qPrintable(parser.value(start_at)));
		return 2;
	}
	qint64 end_us = -1;
	if (parser.isSet(end_at) && (end_us = parse_time_us(parser.value(end_at))) <= 0) {
		std::fprintf(stderr, "snurra: -endpos takes seconds, m:ss or h:mm:ss, not \"%s\"\n", qPrintable(parser.value(end_at)));
		return 2;
	}
	geometry_t placed;
	if (parser.isSet(geometry) && !(placed = parse_geometry(parser.value(geometry))).read) {
		std::fprintf(stderr, "snurra: -geometry takes +x+y, x:y or WxH+x+y, not \"%s\"\n", qPrintable(parser.value(geometry)));
		return 2;
	}
	/* Refused before anything opens, as -ss and -endpos are: not after a
	 * moment of sound. */
	int loop_times = 0;
	if (parser.isSet(loop)) {
		bool number = false;
		loop_times = parser.value(loop).toInt(&number);
		if (!number || loop_times < 0) {
			std::fprintf(stderr, "snurra: -loop takes a count, 0 for ever, not \"%s\"\n", qPrintable(parser.value(loop)));
			return 2;
		}
	}
	bool first = !snurra_wire::any_peer_alive(node.socket_path());
	int column = 0;
	for (const QString &file : files) {
		snurra_tile_state state;
		/* "-" is the standard input, as mplayer's, never a file of that name. */
		state.source = file != QLatin1String("-") && QFileInfo::exists(file) ? QFileInfo(file).absoluteFilePath() : file;
		/* Three minutes for what has no length of its own: silence, for
		 * a name nothing can play, still behaves as a tile. Past where a
		 * start is asked for, which this length would otherwise clamp. */
		state.duration_us = 180000000 + (column == 0 ? start_us : 0);
		/* The start, the full screen and the subtitles are the first
		 * file's: a launch of several is a train, started at its head. */
		if (column == 0) state.position_us = start_us;
		/* mplayer's -audiofile, mpv's --audio-file: a site's film comes as
		 * a picture and a sound, and hydra hands both over. */
		if (column == 0 && parser.isSet(audio_file)) {
			const QString sound = parser.value(audio_file);
			state.sound = QFileInfo::exists(sound) ? QFileInfo(sound).absoluteFilePath() : sound;
		}
		/* mpv's --chapters-file: a streamed set's tracklist, which hydra
		 * writes for a player that reads one. Read now; the file is
		 * hydra's to overwrite with the next. */
		if (column == 0 && parser.isSet(chapters_file))
			for (const snurra_chapter &chapter : snurra_read_chapters(parser.value(chapters_file)))
				state.chapters << qMakePair(chapter.start_us, chapter.title);
		/* Given to the deck as it opens, so the first block is heard at
		 * them; the tile clamps both. */
		if (parser.isSet(volume)) state.level = qBound(0, parser.value(volume).toInt(), 100);
		if (parser.isSet(speed)) state.tempo = parser.value(speed).toFloat();
		state.sampled_at_us = snurra_clock_us();
		state.controls = first;
		state.playing = first && !parser.isSet(paused);
		first = false;
		state.column = column++;
		snurra_tile *tile = node.add_tile(state);
		if (state.column == 0) {
			if (parser.isSet(subtitles)) tile->set_subtitle_files(parser.value(subtitles).split(QLatin1Char(','), Qt::SkipEmptyParts));
			if (parser.isSet(full_screen)) tile->set_full_screen(true);
			/* mplayer's -endpos: played that long from where it started,
			 * the player ends, as mplayer does -- the first file's, as
			 * -ss is. */
			if (end_us > 0) {
				const qint64 stop_at = start_us + end_us;
				QTimer *watch = new QTimer(&node);
				watch->setInterval(20);
				const QPointer<snurra_tile> watched = tile;
				QObject::connect(watch, &QTimer::timeout, &node, [watched, stop_at, watch] {
					/* Closed before, by q or its close: nothing to end. */
					if (!watched) {
						watch->stop();
						return;
					}
					const snurra_tile_state now = watched->state();
					if (now.position_now(snurra_clock_us()) < stop_at) return;
					watch->stop();
					watched->set_playing(false);
					QCoreApplication::quit();
				});
				watch->start();
			}
		}
		if (parser.isSet(no_sound)) tile->toggle_mute();
		if (parser.isSet(no_video)) tile->set_picture_closed_at_first(true);
	}
	for (const QString &set : sets) {
		const QList<snurra_tile *> before = node.findChildren<snurra_tile *>();
		if (node.open_set(set, first && !parser.isSet(paused))) first = false;
		/* The set's own tiles: a toggle again of those muted already
		 * would sound them. */
		if (parser.isSet(no_sound))
			for (snurra_tile *tile : node.findChildren<snurra_tile *>())
				if (!before.contains(tile)) tile->toggle_mute();
	}
	if (parser.isSet(loop)) node.set_loop(loop_times);
	/* At the pointer -- where the file was clicked, on X11 -- and clamped
	 * to the screen it is on (project.md sec 3b), so a file by the edge
	 * does not open half off it. */
	auto show_at_pointer = [](QWidget *window, bool sized = false) {
		if (!sized) window->adjustSize();
		const QPoint pointer = QCursor::pos();
		QRect place(pointer - QPoint(window->width() / 2, window->height() / 2), window->size());
		if (const QScreen *screen = QGuiApplication::screenAt(pointer)) {
			const QRect room = screen->availableGeometry();
			place.moveLeft(qBound(room.left(), place.left(), qMax(room.left(), room.right() + 1 - place.width())));
			place.moveTop(qBound(room.top(), place.top(), qMax(room.top(), room.bottom() + 1 - place.height())));
		}
		window->move(place.topLeft());
		window->show();
	};
	/*
	 * Started with nothing to play: the library (project.md sec 3b), not a
	 * tile of three minutes' silence. The window of tiles waits, hidden,
	 * for a tune double-clicked there; the process goes once both are
	 * closed.
	 */
	if (files.isEmpty() && sets.isEmpty()) {
		snurra_library *library = new snurra_library;
		library->setAttribute(Qt::WA_DeleteOnClose);
		snurra_estate_offer(library);
		node.set_stays_open(true);
		QObject::connect(library, &snurra_library::play_requested, &node, [&node, library, show_at_pointer](const QString &path) {
			if (node.plays_on()) node.set_play_on(true, library->folder());
			node.play_file(path);
			if (!node.isVisible()) show_at_pointer(&node);
		});
		QObject::connect(library, &snurra_library::track_requested, &node, [&node, show_at_pointer](const QString &path, qint64 from_us, qint64 to_us) {
			node.play_part(path, from_us, to_us);
			if (!node.isVisible()) show_at_pointer(&node);
		});
		QObject::connect(library, &QObject::destroyed, &node, [&node] { node.set_stays_open(false); });
		library->resize(640, 420);
		library->move(QCursor::pos() - QPoint(320, 210));
		library->show();
		return app.exec();
	}
	if (parser.isSet(on_top)) node.setWindowFlag(Qt::WindowStaysOnTopHint);
	if (placed.read) {
		node.adjustSize();
		if (!placed.size.isEmpty()) node.resize(placed.size.expandedTo(node.minimumSizeHint()));
	}
	if (placed.placed) {
		node.move(geometry_place(placed, &node));
		node.show();
		return app.exec();
	}
	/* A size alone, or none: where the pointer is. */
	show_at_pointer(&node, !placed.size.isEmpty());
	return app.exec();
}
