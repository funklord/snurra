#include "snurra/scanner.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSettings>
#include <QTimer>

#include <algorithm>

#ifdef Q_OS_LINUX
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include "snurra/app_state.h"
#include "snurra/clock.h"
#include "snurra/engine.h"
#ifdef CONFIG_SNURRA_KNOWN
#include "snurra/known_tunes.h"
#endif
#include "snurra/lyric_fit.h"
#include "snurra/lyric_hits.h"
#include "snurra/lyrics.h"
#include "snurra/scan_steps.h"
#ifdef CONFIG_SNURRA_STEMS
#include "snurra/separate.h"
#endif
#ifdef CONFIG_SNURRA_LYRICS
#include "snurra/lyrics_maker.h"
#endif

Q_LOGGING_CATEGORY(scanner_log, "snurra.scanner", QtInfoMsg)

namespace {
/* This thread alone behind the rest of the machine: what plays comes first. */
void yield_to_others() {
#ifdef Q_OS_LINUX
	setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 10);
#endif
}
}

snurra_scanner &snurra_scanner::shared() {
	static snurra_scanner one;
	/* Stopped with the application, not after it: a static's end comes once
	 * Qt is gone, and what waits there for Demucs or Whisper in a loop of
	 * its own hears no timer and no process any more, so it went round at
	 * full speed for ever and the program never ended -- two closed windows
	 * stood so for a day and a half, a core each (found 2026-12-20). */
	static const bool ends = [] {
		qAddPostRoutine([] { shared().stop(); });
		return true;
	}();
	Q_UNUSED(ends);
	return one;
}

snurra_scanner::snurra_scanner() = default;

snurra_scanner::~snurra_scanner() {
	stop();
}

void snurra_scanner::stop() {
	m_stop.store(true);
	for (;;) {
		std::vector<std::thread> ending;
		{
			std::lock_guard<std::mutex> hold(m_lock);
			m_glances.clear();
			m_jobs.clear();
			m_remakes.clear();
			ending.swap(m_threads);
		}
		m_wake.notify_all();
		if (ending.empty()) return;
		qCDebug(scanner_log, "ending %zu threads that scan", ending.size());
		/* One of them may have started another meanwhile: round again. */
		for (std::thread &one : ending) one.join();
	}
}

void snurra_scanner::glance(const QStringList &paths) {
	{
		std::lock_guard<std::mutex> hold(m_lock);
		for (auto it = paths.crbegin(); it != paths.crend(); ++it) {
			if (m_glanced.contains(*it)) continue;
			m_glanced.insert(*it);
			m_glances.push_back(*it);
		}
		if (m_glances.empty()) return;
		if (!m_quick_started) {
			m_quick_started = true;
			m_threads.emplace_back([this] { glancing(); });
		}
	}
	m_wake.notify_all();
}

void snurra_scanner::scan(const QStringList &paths, const QStringList &wanted) {
	{
		std::lock_guard<std::mutex> hold(m_lock);
		for (const QString &path : paths) m_jobs.push_back({ path, wanted, {} });
		if (m_jobs.empty()) return;
		start_full();
		qCInfo(scanner_log, "%d tunes to scan in full (%s)", int(paths.size()), wanted.isEmpty() ? "all but what is asked for by name" : qUtf8Printable(wanted.join(QLatin1Char(' '))));
	}
	m_wake.notify_all();
}

bool snurra_scanner::can(const QString &name) {
	const snurra_scan_step *step = snurra_scan_all().step_for(name);
	if (!step) return false;
#ifdef CONFIG_SNURRA_STEMS
	if (name == QLatin1String("stems")) return !snurra_separation::program().isEmpty();
#endif
	return true;
}

void snurra_scanner::again(const QString &path, const QString &name) {
	{
		std::lock_guard<std::mutex> hold(m_lock);
		m_jobs.insert(m_jobs.begin(), { path, { name }, { name } });
		start_full();
	}
	qCInfo(scanner_log, "%s: its %s asked for again by a person, before all else", qUtf8Printable(path), qUtf8Printable(name));
	m_wake.notify_all();
}

bool snurra_scanner::refuse(const QString &path, const QString &name, bool wrong) {
	QStringList after;
	{
		std::lock_guard<std::mutex> hold(m_keeping);
		snurra_scans known = snurra_known_scans(path);
		if (!snurra_refuse_scan(path, name, wrong, known)) {
			qCInfo(scanner_log, "%s: its %s not %s: nothing there to", qUtf8Printable(path), qUtf8Printable(name), wrong ? "refused" : "taken back");
			return false;
		}
		snurra_keep_scans(path, known);
		/* What was made of it in full, and all that was made of that. */
		QStringList moved{ name };
		for (const snurra_scan_step &step : snurra_scan_all().steps()) {
			const QStringList takes = step.needs + step.uses;
			if (std::none_of(takes.begin(), takes.end(), [&](const QString &one) { return moved.contains(one); })) continue;
			for (const auto &one : step.gives) {
				if (known.value(one.name).tier != SNURRA_SCAN_FULL || !step.full) continue;
				moved << one.name;
				if (!step.asked_only) after << one.name;
			}
		}
	}
	emit made(path, { name });
	emit corrected(path, name);
	if (!after.isEmpty()) scan({ path }, after);
	return true;
}

/* Under m_lock. */
void snurra_scanner::start_full() {
	if (m_full_started) return;
	m_full_started = true;
	/* A quarter of the cores: the decks, their readers and the rest of
	 * what the person does have the others. */
	const int threads = std::clamp(int(std::thread::hardware_concurrency()) / 4, 1, 6);
	for (int i = 0; i < threads; ++i) m_threads.emplace_back([this] { scanning(); });
}

void snurra_scanner::first(const QStringList &paths) {
	if (paths.isEmpty()) return;
	{
		std::lock_guard<std::mutex> hold(m_lock);
		for (auto it = paths.crbegin(); it != paths.crend(); ++it) m_jobs.insert(m_jobs.begin(), { *it, {}, {} });
		start_full();
		qCDebug(scanner_log, "%d tunes in use to scan in full first", int(paths.size()));
	}
	m_wake.notify_all();
}

bool snurra_scanner::ahead_on() {
#ifdef Q_OS_ANDROID
	const bool usual = false;   /* a phone's battery */
#else
	const bool usual = true;
#endif
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("scan/ahead"), usual).toBool();
}

bool snurra_scanner::quick_on() {
#ifdef Q_OS_ANDROID
	const bool usual = false;   /* the holder, 2026-12-19: "I did not tell it to scan anything." */
#else
	const bool usual = true;
#endif
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("scan/quick"), usual).toBool();
}

bool snurra_scanner::lyrics_ahead_on() {
	return ahead_on() && QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("scan/lyrics_ahead"), true).toBool();
}

void snurra_scanner::ahead(const QStringList &paths) {
	if (!ahead_on()) return;
	int asked = 0;
	{
		std::lock_guard<std::mutex> hold(m_lock);
		for (const QString &path : paths) {
			if (m_ahead_asked.contains(path)) continue;
			m_ahead_asked.insert(path);
			m_ahead.push_back(path);
			++asked;
		}
		if (asked == 0) return;
		start_full();
		qCInfo(scanner_log, "%d tunes to scan ahead, %zu in all", asked, m_ahead.size());
	}
	m_wake.notify_all();
}

bool snurra_scanner::remake_on() {
#if defined(Q_OS_ANDROID) || !defined(CONFIG_SNURRA_STEMS)
	/* Demucs is minutes of every core a tune, and a phone has none to run. */
	const bool usual = false;
#else
	const bool usual = true;
#endif
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("stems/remake"), usual).toBool();
}

void snurra_scanner::remake_stems(const QString &path, const QStringList &stale) {
	if (!remake_on()) {
		qCInfo(scanner_log, "%s: its stems out of date, not made again here (stems/remake off): the %d stale kept", qUtf8Printable(path), int(stale.size()));
		return;
	}
	{
		std::lock_guard<std::mutex> hold(m_lock);
		for (remake_t &one : m_remakes)
			if (one.path == path) {
				for (const QString &file : stale)
					if (!one.stale.contains(file)) one.stale << file;
				return;
			}
		m_remakes.push_back({ path, stale });
		if (!m_remaking_started) {
			m_remaking_started = true;
			m_threads.emplace_back([this] { remaking(); });
		}
		qCInfo(scanner_log, "%s: its stems to be made again, last of all; %zu tunes so", qUtf8Printable(path), m_remakes.size());
	}
	m_wake.notify_all();
}

int snurra_scanner::remakes_left() const {
	std::lock_guard<std::mutex> hold(m_lock);
	return int(m_remakes.size());
}

void snurra_scanner::set_quiet(std::function<bool()> quiet) {
	std::lock_guard<std::mutex> hold(m_lock);
	m_quiet = std::move(quiet);
}

bool snurra_scanner::quiet() const {
	std::function<bool()> asked;
	{
		std::lock_guard<std::mutex> hold(m_lock);
		asked = m_quiet;
	}
	if (asked) return asked();
	/* Nothing heard going out for ten seconds. */
	constexpr int64_t QUIET_US = 10000000;
	const int64_t last = snurra_heard_last_us();
	return last == 0 || snurra_clock_us() - last > QUIET_US;
}

int snurra_scanner::lyrics_left() const {
	std::lock_guard<std::mutex> hold(m_lock);
	return int(m_lyrics.size());
}

void snurra_scanner::set_paused(bool paused) {
	{
		std::lock_guard<std::mutex> hold(m_lock);
		if (m_paused.load() == paused) return;
		m_paused.store(paused);
		qCInfo(scanner_log, "%s, with %d tunes asked, %d ahead, %zu glances and %zu lyrics left, those being scanned among them", paused ? "paused" : "going on",
		       int(m_jobs.size()) + m_busy, int(m_ahead.size()) + m_ahead_busy, m_glances.size(), m_lyrics.size());
	}
	m_wake.notify_all();
}

void snurra_scanner::stop_scans() {
	std::lock_guard<std::mutex> hold(m_lock);
	if (!m_jobs.empty()) qCInfo(scanner_log, "stopped with %zu tunes left", m_jobs.size());
	m_jobs.clear();
	m_batch.fetch_add(1);
}

int snurra_scanner::left() const {
	std::lock_guard<std::mutex> hold(m_lock);
	return int(m_jobs.size()) + m_busy;
}

void snurra_scanner::found_elsewhere(const QString &path, const QStringList &names) {
	qCDebug(scanner_log, "%s: its %s known from a deck", qUtf8Printable(path), qUtf8Printable(names.join(QStringLiteral(", "))));
	emit made(path, names);
}

/* Over what is there by now: the other tier's thread may have been at the
 * same tune. */
void snurra_scanner::keep(const QString &path, const snurra_scans &known, const QStringList &names, const QStringList &anew) {
	QStringList news;
	{
		std::lock_guard<std::mutex> hold(m_keeping);
		snurra_scans now = snurra_known_scans(path);
		for (const QString &name : names) {
			snurra_scanned made = known.value(name);
			const snurra_scanned was = now.value(name);
			if (!anew.contains(name)) {
				if (!snurra_scan_pipeline::better(made, was) || was.value.value(QLatin1String("hand")).toBool()) continue;
				/* Refused while it was being found. */
				snurra_scan_pipeline::refused_still(name, made, was);
			}
			now.insert(name, made);
			news << name;
		}
		if (!news.isEmpty()) snurra_keep_scans(path, now);
	}
	if (!news.isEmpty()) emit made(path, news);
}

void snurra_scanner::glancing() {
	snurra_name_thread("snurra glances");
	for (;;) {
		QString path;
		{
			std::unique_lock<std::mutex> hold(m_lock);
			m_wake.wait(hold, [this] { return m_stop.load() || (!m_paused.load() && !m_glances.empty()); });
			if (m_stop.load()) return;
			path = m_glances.back();
			m_glances.pop_back();
		}
		snurra_scans known = snurra_known_scans(path);
		/* Lyrics too, which a glance finds beside the file or in it. */
		QStringList wanted;
		for (const snurra_scan_step &step : snurra_scan_all().steps())
			if (step.quick)
				for (const auto &one : step.gives) wanted << one.name;
		snurra_scan_all().run(path, known, SNURRA_SCAN_QUICK, wanted, [&](const QStringList &names) { keep(path, known, names); },
		                      [this] { return m_stop.load() || m_paused.load(); });
		/* Paused halfway: the next again, once it goes on. */
		if (m_paused.load() && !m_stop.load()) {
			std::lock_guard<std::mutex> hold(m_lock);
			m_glances.push_back(path);
		}
	}
}

void snurra_scanner::scanning() {
	yield_to_others();
	for (;;) {
		/* Again each time: Qt's JNI names a thread QtThread as it first
		 * reaches Java, as reading a phone's file does. */
		snurra_name_thread("snurra scans");
		job_t job;
		uint64_t batch = 0;
		bool is_ahead = false;
		{
			std::unique_lock<std::mutex> hold(m_lock);
			m_wake.wait(hold, [this] { return m_stop.load() || (!m_paused.load() && (!m_jobs.empty() || !m_ahead.empty())); });
			if (m_stop.load()) return;
			/* What was asked, and what is in use, before what is ahead. */
			if (!m_jobs.empty()) {
				job = m_jobs.front();
				m_jobs.erase(m_jobs.begin());
				++m_busy;
				batch = m_batch.load();
			} else {
				job = { m_ahead.front(), {}, {} };
				m_ahead.erase(m_ahead.begin());
				is_ahead = true;
				++m_ahead_busy;
				batch = m_batch.load();
			}
		}
		const auto given_up = [this, batch, is_ahead] { return m_stop.load() || m_paused.load() || (!is_ahead && m_batch.load() != batch); };
		snurra_scans known = snurra_known_scans(job.path);
		/* Again, where there is only the quick way here: that. */
		const snurra_scan_step *asked = job.anew.isEmpty() ? nullptr : snurra_scan_all().step_for(job.anew.first());
		snurra_scan_all().run(job.path, known, asked && !asked->full ? SNURRA_SCAN_QUICK : SNURRA_SCAN_FULL, job.wanted,
		                      [&](const QStringList &names) { keep(job.path, known, names, job.anew); }, given_up, job.anew);
		/* Paused halfway: first in its lane again, once it goes on, the
		 * steps it finished kept and passed over then. */
		if (m_paused.load() && !m_stop.load() && (is_ahead || m_batch.load() == batch)) {
			std::lock_guard<std::mutex> hold(m_lock);
			if (is_ahead) {
				--m_ahead_busy;
				m_ahead.insert(m_ahead.begin(), job.path);
			} else {
				--m_busy;
				m_jobs.insert(m_jobs.begin(), job);
			}
			qCDebug(scanner_log, "%s given up as it was paused; scanned again first", qUtf8Printable(job.path));
			continue;
		}
#ifdef CONFIG_SNURRA_KNOWN
		/* No step of the pipeline: what it makes is one index of them all,
		 * and not a value that goes beside the tune to another machine. */
		if (job.wanted.isEmpty() && !given_up()) snurra_known_tunes::shared().learn(job.path, given_up);
#endif
		if (is_ahead) {
			/* Its words last, once every tune ahead is scanned. */
			{
				std::lock_guard<std::mutex> hold(m_lock);
				--m_ahead_busy;
			}
			if (lyrics_ahead_on() && !m_stop.load()) {
				std::lock_guard<std::mutex> hold(m_lock);
				m_lyrics.push_back(job.path);
				if (!m_lyrics_started) {
					m_lyrics_started = true;
					m_threads.emplace_back([this] { hearing_lyrics(); });
				}
			}
			m_wake.notify_all();
			continue;
		}
		for (const QString &name : std::as_const(job.anew)) emit corrected(job.path, name);
		int left = 0;
		{
			std::lock_guard<std::mutex> hold(m_lock);
			--m_busy;
			left = int(m_jobs.size()) + m_busy;
		}
		emit scanned(job.path, left);
	}
}

/*
 * The library's lyrics, last: one tune at a time, once nothing in full is
 * left to do, and only while nothing plays -- Demucs and Whisper take the
 * graphics card and the processor for some half a minute a tune. A tune
 * with lyrics already, or heard to have none, is passed over.
 */
void snurra_scanner::hearing_lyrics() {
	yield_to_others();
	snurra_name_thread("snurra lyrics");
	constexpr auto LOOK_AGAIN = std::chrono::seconds(5);
	for (;;) {
		QString path;
		{
			std::unique_lock<std::mutex> hold(m_lock);
			m_wake.wait(hold, [this] {
				return m_stop.load() || (!m_paused.load() && !m_lyrics.empty() && m_jobs.empty() && m_ahead.empty() && m_busy == 0 && m_ahead_busy == 0);
			});
			if (m_stop.load()) return;
		}
		if (!quiet()) {
			std::unique_lock<std::mutex> hold(m_lock);
			m_wake.wait_for(hold, LOOK_AGAIN, [this] { return m_stop.load(); });
			continue;
		}
		{
			std::lock_guard<std::mutex> hold(m_lock);
			if (m_lyrics.empty()) continue;
			path = m_lyrics.front();
			m_lyrics.erase(m_lyrics.begin());
		}
		if (!snurra_lyrics_file(path).isEmpty() || !snurra_lyrics_made_file(path).isEmpty()) continue;
		if (snurra_lyrics_judged_now(path) == SNURRA_LYRICS_REFUSED) {
			qCDebug(scanner_log, "%s: its lyrics refused by a person, and not heard unasked", qUtf8Printable(path));
			continue;
		}
#ifdef CONFIG_SNURRA_LYRICS
		if (snurra_lyrics_maker::program().isEmpty()) {
			qCInfo(scanner_log, "no Whisper: the lyrics of %zu tunes are not heard ahead", size_t(lyrics_left()) + 1);
			std::lock_guard<std::mutex> hold(m_lock);
			m_lyrics.clear();
			continue;
		}
		snurra_lyrics_maker maker;
		maker.set_vocals_only(true);
		QEventLoop loop;
		bool made = false;
		QObject::connect(&maker, &snurra_lyrics_maker::finished, &loop, [&] {
			made = true;
			loop.quit();
		});
		QObject::connect(&maker, &snurra_lyrics_maker::failed, &loop, [&](const QString &why) {
			qCWarning(scanner_log, "the lyrics of %s were not heard ahead: %s", qUtf8Printable(path), qUtf8Printable(why));
			loop.quit();
		});
		/* Given up at once when snurra ends. */
		QTimer stopping;
		QObject::connect(&stopping, &QTimer::timeout, &loop, [&] {
			if (m_stop.load() || m_paused.load()) loop.quit();
		});
		stopping.start(500);
		if (!maker.start(path)) {
			qCWarning(scanner_log, "the lyrics of %s cannot be heard ahead: %s", qUtf8Printable(path), qUtf8Printable(maker.error()));
			continue;
		}
		loop.exec();
		if (!made) {
			maker.cancel();
			/* Paused: heard again from the start, once it goes on. */
			if (m_paused.load() && !m_stop.load()) {
				std::lock_guard<std::mutex> hold(m_lock);
				m_lyrics.insert(m_lyrics.begin(), path);
			}
			continue;
		}
		/* Judged where there is something else to judge by its vocals; and
		 * written beside it, Whisper's own carrying the voice's own times. */
		snurra_judge_lyrics(path, [this] { return m_stop.load(); });
		snurra_hear_hits(path, [this] { return m_stop.load(); });
		snurra_put_lyrics_beside(path);
		snurra_scans known = snurra_known_scans(path);
		snurra_scan_all().run(path, known, SNURRA_SCAN_QUICK, { QStringLiteral("lyrics") }, [&](const QStringList &names) { keep(path, known, names); }, [this] { return m_stop.load(); });
		qCInfo(scanner_log, "the lyrics of %s heard ahead, %d still to hear", qUtf8Printable(path), lyrics_left());
#endif
	}
}

/*
 * Stems out of date made again (separate.h, sweep): last of all, once
 * nothing in full, ahead or of the lyrics is left, one tune at a time and
 * only while nothing plays. The stale ones go only once the new are kept;
 * failed or given up, they stay as they were.
 */
void snurra_scanner::remaking() {
	yield_to_others();
	snurra_name_thread("snurra remakes");
	/* Asked again this often, as the lanes before it end without a word. */
	constexpr auto LOOK_AGAIN = std::chrono::seconds(5);
	for (;;) {
		remake_t job;
		{
			std::unique_lock<std::mutex> hold(m_lock);
			const auto ready = [this] {
				return !m_paused.load() && !m_remakes.empty() && m_jobs.empty() && m_ahead.empty() && m_lyrics.empty() && m_busy == 0 && m_ahead_busy == 0;
			};
			m_wake.wait_for(hold, LOOK_AGAIN, [&] { return m_stop.load() || ready(); });
			if (m_stop.load()) return;
			if (!ready()) continue;
		}
		if (!quiet()) {
			std::unique_lock<std::mutex> hold(m_lock);
			m_wake.wait_for(hold, LOOK_AGAIN, [this] { return m_stop.load(); });
			continue;
		}
		{
			std::lock_guard<std::mutex> hold(m_lock);
			if (m_remakes.empty()) continue;
			job = m_remakes.front();
			m_remakes.erase(m_remakes.begin());
		}
#ifdef CONFIG_SNURRA_STEMS
		if (!QFileInfo(job.path).isFile()) {
			qCInfo(scanner_log, "%s: gone before its stems were made again; the %d stale left to the next upkeep", qUtf8Printable(job.path), int(job.stale.size()));
			continue;
		}
		/* Made meanwhile, at a press or on a load: only the stale go. */
		const QString now = snurra_separation::kept(job.path);
		if (!now.isEmpty() && !job.stale.contains(now)) {
			qCInfo(scanner_log, "%s: its stems current already, in %s: not separated again", qUtf8Printable(job.path), qUtf8Printable(now));
			snurra_separation::remove_superseded(job.path, job.stale, now);
			continue;
		}
		if (snurra_separation::program().isEmpty()) {
			std::lock_guard<std::mutex> hold(m_lock);
			qCInfo(scanner_log, "no Demucs: the stems of %zu tunes are not made again, and their stale ones kept", m_remakes.size() + 1);
			m_remakes.clear();
			continue;
		}
		snurra_separation separation;
		QEventLoop loop;
		QString kept;
		QObject::connect(&separation, &snurra_separation::finished, &loop, [&](const QString &file) {
			kept = file;
			loop.quit();
		});
		QObject::connect(&separation, &snurra_separation::failed, &loop, [&](const QString &why) {
			qCWarning(scanner_log, "%s: its stems were not made again, the stale kept: %s", qUtf8Printable(job.path), qUtf8Printable(why));
			loop.quit();
		});
		QTimer stopping;
		QObject::connect(&stopping, &QTimer::timeout, &loop, [&] {
			if (m_stop.load() || m_paused.load() || !quiet()) loop.quit();
		});
		stopping.start(500);
		if (!separation.start(job.path)) {
			qCWarning(scanner_log, "%s: its stems cannot be made again: %s", qUtf8Printable(job.path), qUtf8Printable(separation.error()));
			continue;
		}
		loop.exec();
		if (kept.isEmpty()) {
			if (separation.running()) {
				separation.cancel();
				qCInfo(scanner_log, "%s: making its stems again given up (paused, ended or something plays); again from the start later",
				       qUtf8Printable(job.path));
				if (!m_stop.load()) {
					std::lock_guard<std::mutex> hold(m_lock);
					m_remakes.insert(m_remakes.begin(), job);
				}
			}
			continue;
		}
		const qint64 freed = snurra_separation::remove_superseded(job.path, job.stale, kept);
		qCInfo(scanner_log, "%s: its stems made again, kept in %s; %lld bytes of stale ones removed, %d tunes still to make again", qUtf8Printable(job.path),
		       qUtf8Printable(kept), freed, remakes_left());
		emit made(job.path, { QStringLiteral("stems") });
#endif
	}
}
