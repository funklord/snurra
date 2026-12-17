#include "snurra/scanner.h"

#include <QLoggingCategory>

#include <algorithm>

#ifdef Q_OS_LINUX
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include "snurra/scan_steps.h"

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
	return one;
}

snurra_scanner::snurra_scanner() = default;

snurra_scanner::~snurra_scanner() {
	m_stop.store(true);
	{
		std::lock_guard<std::mutex> hold(m_lock);
		m_glances.clear();
		m_jobs.clear();
	}
	m_wake.notify_all();
	for (std::thread &one : m_threads) one.join();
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
		for (const QString &path : paths) m_jobs.push_back({ path, wanted });
		if (m_jobs.empty()) return;
		if (!m_full_started) {
			m_full_started = true;
			/* A quarter of the cores: the decks, their readers and the
			 * rest of what the person does have the others. */
			const int threads = std::clamp(int(std::thread::hardware_concurrency()) / 4, 1, 6);
			for (int i = 0; i < threads; ++i) m_threads.emplace_back([this] { scanning(); });
		}
		qCInfo(scanner_log, "%d tunes to scan in full (%s)", int(paths.size()), wanted.isEmpty() ? "all but what is asked for by name" : qUtf8Printable(wanted.join(QLatin1Char(' '))));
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

/* Over what is there by now: the other tier's thread may have been at the
 * same tune. */
void snurra_scanner::keep(const QString &path, const snurra_scans &known, const QStringList &names) {
	QStringList news;
	{
		std::lock_guard<std::mutex> hold(m_keeping);
		snurra_scans now = snurra_known_scans(path);
		for (const QString &name : names) {
			const snurra_scanned &made = known.value(name), &was = now.value(name);
			if (!snurra_scan_pipeline::better(made, was) || was.value.value(QLatin1String("hand")).toBool()) continue;
			now.insert(name, made);
			news << name;
		}
		if (!news.isEmpty()) snurra_keep_scans(path, now);
	}
	if (!news.isEmpty()) emit made(path, news);
}

void snurra_scanner::glancing() {
	for (;;) {
		QString path;
		{
			std::unique_lock<std::mutex> hold(m_lock);
			m_wake.wait(hold, [this] { return m_stop.load() || !m_glances.empty(); });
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
		snurra_scan_all().run(path, known, SNURRA_SCAN_QUICK, wanted, [&](const QStringList &names) { keep(path, known, names); }, [this] { return m_stop.load(); });
	}
}

void snurra_scanner::scanning() {
	yield_to_others();
	for (;;) {
		job_t job;
		uint64_t batch = 0;
		{
			std::unique_lock<std::mutex> hold(m_lock);
			m_wake.wait(hold, [this] { return m_stop.load() || !m_jobs.empty(); });
			if (m_stop.load()) return;
			job = m_jobs.front();
			m_jobs.erase(m_jobs.begin());
			++m_busy;
			batch = m_batch.load();
		}
		snurra_scans known = snurra_known_scans(job.path);
		snurra_scan_all().run(job.path, known, SNURRA_SCAN_FULL, job.wanted, [&](const QStringList &names) { keep(job.path, known, names); },
		                      [this, batch] { return m_stop.load() || m_batch.load() != batch; });
		int left = 0;
		{
			std::lock_guard<std::mutex> hold(m_lock);
			--m_busy;
			left = int(m_jobs.size()) + m_busy;
		}
		emit scanned(job.path, left);
	}
}
