#include "snurra/stems_upkeep.h"

#include "snurra/app_state.h"
#include "snurra/clock.h"
#include "snurra/engine.h"
#include "snurra/scanner.h"
#include "snurra/separate.h"
#include "snurra/source.h"
#include "snurra/stems_cache.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QPointer>
#include <QSet>
#include <QSettings>
#include <QThreadPool>
#include <QTimer>

#ifdef Q_OS_LINUX
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

Q_DECLARE_LOGGING_CATEGORY(separate_log)

namespace {
const char *const SWEPT_AT = "stems/swept_at";
const char *const SWEPT_REMOVED = "stems/swept_removed";
const char *const SWEPT_BYTES = "stems/swept_bytes";

/* A thread of its own, one: never the global pool's, whose threads may
 * all be scan steps waiting on a separation. */
QThreadPool &sweepers() {
	static QThreadPool pool;
	static const bool sized = [] {
		pool.setMaxThreadCount(1);
		return true;
	}();
	(void)sized;
	return pool;
}
}

snurra_stems_upkeep &snurra_stems_upkeep::shared() {
	static snurra_stems_upkeep *one = new snurra_stems_upkeep;   /* the GUI thread's, for the process */
	static const bool ends = [] {
		/* Stopped and waited for with the application, not after it. */
		qAddPostRoutine([] {
			one->stop();
			sweepers().waitForDone();
		});
		return true;
	}();
	Q_UNUSED(ends);
	return *one;
}

snurra_stems_upkeep::snurra_stems_upkeep() = default;

void snurra_stems_upkeep::start(std::function<QStringList()> tunes) {
	m_tunes = std::move(tunes);
	if (m_timer) return;
	m_timer = new QTimer(this);
	m_timer->setSingleShot(true);
	connect(m_timer, &QTimer::timeout, this, [this] {
		look();
		m_timer->start(LOOK_MS);
	});
	m_timer->start(FIRST_LOOK_MS);
	const last_t was = last();
	qCInfo(separate_log, "the stems' upkeep looks every %d min whether a day has gone since the last (%s)", LOOK_MS / 60000,
	       was.at.isValid() ? qUtf8Printable(was.at.toString(Qt::ISODate)) : "none yet");
}

void snurra_stems_upkeep::set_quiet(std::function<bool()> quiet) {
	std::lock_guard<std::mutex> hold(m_quiet_lock);
	m_quiet = std::move(quiet);
}

bool snurra_stems_upkeep::quiet() const {
	std::function<bool()> asked;
	{
		std::lock_guard<std::mutex> hold(m_quiet_lock);
		asked = m_quiet;
	}
	if (asked) return asked();
	/* Nothing heard going out for ten seconds, as the scanner's lyrics. */
	constexpr int64_t QUIET_US = 10000000;
	const int64_t heard = snurra_heard_last_us();
	return heard == 0 || snurra_clock_us() - heard > QUIET_US;
}

bool snurra_stems_upkeep::may_go() const {
	return !m_stop.load() && quiet() && !snurra_app_at_rest();
}

bool snurra_stems_upkeep::due(const QDateTime &now) {
	const QDateTime at = last().at;
	return !at.isValid() || at.secsTo(now) >= EVERY_SECS || at > now;
}

snurra_stems_upkeep::last_t snurra_stems_upkeep::last() {
	const QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	last_t was;
	was.at = QDateTime::fromString(kept.value(QLatin1String(SWEPT_AT)).toString(), Qt::ISODate);
	was.removed = kept.value(QLatin1String(SWEPT_REMOVED), 0).toInt();
	was.bytes = kept.value(QLatin1String(SWEPT_BYTES), 0).toLongLong();
	return was;
}

void snurra_stems_upkeep::stop() {
	m_stop.store(true);
}

bool snurra_stems_upkeep::look(const QDateTime &now) {
	if (m_running.load()) {
		qCDebug(separate_log, "the stems' upkeep: one is going on already");
		return false;
	}
	if (!due(now)) {
		qCDebug(separate_log, "the stems' upkeep: not due, the last at %s", qUtf8Printable(last().at.toString(Qt::ISODate)));
		return false;
	}
	/* A phone behind or at rest must not spend its processor (app_state.h). */
	if (snurra_app_state::shared().behind() || snurra_app_at_rest()) {
		qCInfo(separate_log, "the stems' upkeep is due, and waits: snurra is behind or at rest");
		return false;
	}
	if (!quiet()) {
		qCInfo(separate_log, "the stems' upkeep is due, and waits: something plays");
		return false;
	}
	const QStringList library = m_tunes ? m_tunes() : QStringList();
	const QString music = snurra_music_folder();
	m_stop.store(false);
	m_running.store(true);
	qCInfo(separate_log, "the stems' upkeep starts, the last %s: %d tunes of the library and those under %s",
	       last().at.isValid() ? qUtf8Printable(last().at.toString(Qt::ISODate)) : "none yet", int(library.size()), qUtf8Printable(music));
	QPointer<snurra_stems_upkeep> self(this);
	sweepers().start([self, this, library, music, now] {
		snurra_name_thread("snurra upkeep");
#ifdef Q_OS_LINUX
		/* Behind everything else on the machine, the decks first. */
		setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 19);
#endif
		QStringList folders;
		QStringList tunes = library;
		if (may_go()) tunes << snurra_stems_cache::tunes_under(music, &folders);
		/* The library's own folders too, wherever they are. */
		QSet<QString> had(folders.cbegin(), folders.cend());
		for (const QString &tune : library) {
			const QString folder = QFileInfo(tune).absolutePath();
			if (had.contains(folder)) continue;
			had.insert(folder);
			folders << folder;
		}
		const snurra_separation::swept_t swept = may_go() ? snurra_separation::sweep(tunes, folders, [this] { return may_go(); })
		                                                  : snurra_separation::swept_t{};
		QMetaObject::invokeMethod(qApp, [self, swept, now] {
			if (!self) return;
			self->m_running.store(false);
			if (!swept.finished) {
				qCInfo(separate_log, "the stems' upkeep stopped before its end, %d removed: tried again at a later look", int(swept.removed.size()));
				emit self->swept(false, int(swept.removed.size()), swept.bytes, 0);
				return;
			}
			QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
			kept.setValue(QLatin1String(SWEPT_AT), now.toString(Qt::ISODate));
			kept.setValue(QLatin1String(SWEPT_REMOVED), int(swept.removed.size()));
			kept.setValue(QLatin1String(SWEPT_BYTES), swept.bytes);
			for (const snurra_separation::swept_t::remake_t &one : swept.remake) snurra_scanner::shared().remake_stems(one.tune, one.stale);
			emit self->swept(true, int(swept.removed.size()), swept.bytes, int(swept.remake.size()));
		}, Qt::QueuedConnection);
	});
	return true;
}
