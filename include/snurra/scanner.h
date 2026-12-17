#ifndef SNURRA_SCANNER_H
#define SNURRA_SCANNER_H

#include <QObject>
#include <QSet>
#include <QStringList>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#include "snurra/scan.h"

/*
 * The scans run in the background (project.md #scans): a thread of its own
 * for the quick ones, so what is looked at fills in at once whatever the
 * slow ones are at, and a few, behind everything else on the machine, for
 * those in full. One for the process. What is made is kept as it is made,
 * and said; quick and full may work on one tune at once, the better kept.
 */
class snurra_scanner : public QObject {
	Q_OBJECT
public:
	static snurra_scanner &shared();
	~snurra_scanner() override;

	/* Quickly, these before any asked before: what is in sight now. Those
	 * with all a quick scan gives are passed over. */
	void glance(const QStringList &paths);
	/* In full, after those asked before: every step not asked_only, or
	 * `wanted` and all they take from (scan.h). */
	void scan(const QStringList &paths, const QStringList &wanted = {});
	/* No more of those in full; what is being made is given up. */
	void stop_scans();
	/* How many are still to be done in full. */
	int left() const;

signals:
	/* `names` of `path` have been made, or made better. From a thread of
	 * the scanner's: connect as any other, and it comes in your own. */
	void made(const QString &path, const QStringList &names);
	/* One done in full, `left` still to do; and 0 left, all. */
	void scanned(const QString &path, int left);

private:
	struct job_t {
		QString path;
		QStringList wanted;
	};
	snurra_scanner();
	void glancing();
	void scanning();
	void keep(const QString &path, const snurra_scans &known, const QStringList &names);

	mutable std::mutex m_lock;
	std::condition_variable m_wake;
	std::vector<QString> m_glances;   /* the last is next */
	QSet<QString> m_glanced;          /* asked this run, so a list shown again is not */
	std::vector<job_t> m_jobs;        /* the first is next */
	int m_busy = 0;
	std::atomic<bool> m_stop{ false };
	std::atomic<uint64_t> m_batch{ 0 };   /* raised by stop_scans */
	std::mutex m_keeping;
	std::vector<std::thread> m_threads;
	bool m_full_started = false, m_quick_started = false;
};

#endif
