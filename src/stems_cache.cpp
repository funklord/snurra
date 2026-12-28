#include "snurra/stems_cache.h"

#include "snurra/in_window.h"
#include "snurra/separate.h"
#include "snurra/source.h"
#include "snurra/stems_upkeep.h"

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QLoggingCategory>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QProgressDialog>
#include <QSet>
#include <QThreadPool>

#include <atomic>
#include <memory>

Q_DECLARE_LOGGING_CATEGORY(separate_log)

namespace {
/* One looker at a time, of its own: the global pool's threads may all be
 * scan steps waiting on a separation. */
QThreadPool &lookers() {
	static QThreadPool pool;
	static const bool sized = [] {
		pool.setMaxThreadCount(1);
		return true;
	}();
	(void)sized;
	return pool;
}

QString size_said(qint64 bytes) { return QLocale().formattedDataSize(bytes); }

/* "song" of song.stem.mka, as a lane's title says it. */
QString tune_name(const QString &stems) {
	QString name = QFileInfo(stems).completeBaseName();
	if (name.endsWith(QLatin1String(".stem"))) name.chop(5);
	return name;
}

/* At most this many named in the question itself; all in its details. */
constexpr int NAMED_MOST = 15;

void ask_to_remove(QWidget *parent, const QList<snurra_separation::cached_t> &found) {
	if (found.isEmpty()) {
		snurra_say(parent, QMessageBox::Information, snurra_stems_cache::tr("Remove stems"),
		           snurra_stems_cache::tr("Every stem file in the cache has a tune that answers to it: nothing to remove."),
		           QStringLiteral("snurra-stems-none-unanswered"));
		return;
	}
	qint64 bytes = 0;
	QStringList named, details;
	for (const snurra_separation::cached_t &one : found) {
		bytes += one.bytes;
		if (named.size() < NAMED_MOST) named << tune_name(one.file);
		details << snurra_stems_cache::tr("%1 (%2), made of %3")
		                   .arg(tune_name(one.file), size_said(one.bytes),
		                        one.source.isEmpty() ? snurra_stems_cache::tr("a track not written down") : one.source);
	}
	QString text = snurra_stems_cache::tr("Remove the stems of %n tune(s) no tune here answers to, %1 in all? Making them again takes Demucs minutes "
	                                      "to hours a tune. A tune on a drive or a share not connected now cannot answer, and its stems are among these. Stems "
	                                      "beside the music stay.",
	                                      nullptr, int(found.size()))
	                       .arg(size_said(bytes));
	text += QStringLiteral("\n\n") + named.join(QLatin1Char('\n'));
	if (found.size() > named.size()) text += QLatin1Char('\n') + snurra_stems_cache::tr("and %n more", nullptr, int(found.size() - named.size()));
	QMessageBox *box = new QMessageBox(QMessageBox::Question, snurra_stems_cache::tr("Remove stems"), text, QMessageBox::Yes | QMessageBox::Cancel, parent);
	box->setObjectName(QStringLiteral("snurra-stems-remove-unanswered-ask"));
	box->setDefaultButton(QMessageBox::Cancel);
	box->setDetailedText(details.join(QLatin1Char('\n')));
	box->setAttribute(Qt::WA_DeleteOnClose);
	QPointer<QWidget> owner(parent);
	QObject::connect(box, &QMessageBox::finished, box, [owner, found](int answer) {
		if (answer != QMessageBox::Yes) {
			qCInfo(separate_log, "the stems of %d tunes no tune answers to kept: not removed, as answered", int(found.size()));
			return;
		}
		int removed = 0;
		const qint64 freed = snurra_separation::remove_cached(found, &removed);
		if (owner)
			snurra_say(owner, QMessageBox::Information, snurra_stems_cache::tr("Remove stems"),
			           snurra_stems_cache::tr("%n stem file(s) removed from the cache, %1 freed", nullptr, removed).arg(size_said(freed)),
			           QStringLiteral("snurra-stems-removed"));
	});
	snurra_open(box);
}
}

void snurra_stems_cache::add_menu(QMenu *into, QWidget *parent, const std::function<QStringList()> &tunes) {
	int count = 0;
	const qint64 bytes = snurra_separation::cache_bytes(&count);
	QMenu *menu = into->addMenu(count ? tr("Stems in the cache: %n tune(s), %1", nullptr, count).arg(size_said(bytes)) : tr("Stems in the cache: none"));
	menu->setObjectName(QStringLiteral("snurra-stems-cache"));
	menu->setToolTipsVisible(true);
	QAction *unanswered = menu->addAction(tr("Remove stems no tune here answers to..."));
	unanswered->setObjectName(QStringLiteral("snurra-stems-remove-unanswered"));
	unanswered->setToolTip(tr("Those whose tune is not where it was, nor anywhere in the library or the music folder by another name; you are asked first"));
	unanswered->setEnabled(count > 0);
	QObject::connect(unanswered, &QAction::triggered, parent, [parent, tunes] { remove_unanswered(parent, tunes ? tunes() : QStringList()); });
	QAction *all = menu->addAction(tr("Remove all cached stems..."));
	all->setObjectName(QStringLiteral("snurra-stems-remove-all"));
	all->setToolTip(tr("Every tune's stems in the cache, made again only by Demucs; those beside the music stay. You are asked first"));
	all->setEnabled(count > 0);
	QObject::connect(all, &QAction::triggered, parent, [parent] { remove_all(parent); });
	/* What snurra removed by itself, so a cache that shrank is not a riddle. */
	menu->addSeparator();
	const snurra_stems_upkeep::last_t last = snurra_stems_upkeep::last();
	QAction *swept = menu->addAction(last.at.isValid() ? tr("Last kept up to date %1: %n old stem file(s) removed, %2", nullptr, last.removed)
	                                                             .arg(QLocale().toString(last.at, QLocale::ShortFormat), size_said(last.bytes))
	                                                   : tr("Not yet kept up to date by itself"));
	swept->setObjectName(QStringLiteral("snurra-stems-swept"));
	swept->setToolTip(tr("Once a day, while nothing plays, snurra makes again the stems out of date, and removes the old once the new are kept. Stems whose tune is not found stay"));
	swept->setEnabled(false);
}

void snurra_stems_cache::remove_unanswered(QWidget *parent, const QStringList &tunes) {
	const QString music = snurra_music_folder();
	auto stop = std::make_shared<std::atomic<bool>>(false);
	QProgressDialog *dialog = new QProgressDialog(tr("Looking for stems no tune answers to"), tr("Stop"), 0, 0, parent);
	dialog->setObjectName(QStringLiteral("snurra-stems-looking"));
	dialog->setWindowTitle(tr("Remove stems"));
	dialog->setMinimumDuration(500);
	dialog->setAutoClose(false);
	dialog->setAutoReset(false);
	QObject::connect(dialog, &QProgressDialog::canceled, dialog, [stop] { stop->store(true); });
	const QPointer<QProgressDialog> progress(dialog);
	QPointer<QWidget> owner(parent);
	qCInfo(separate_log, "looking for stems in the cache no tune answers to, as asked: %d tunes of the library and those under %s", int(tunes.size()),
	       qUtf8Printable(music));
	lookers().start([owner, progress, stop, tunes, music] {
		QStringList all = tunes;
		all << tunes_under(music);
		const QList<snurra_separation::cached_t> found = snurra_separation::unanswered(all, [progress, stop](int done, int of) {
			/* Not a call each, where there are thousands. */
			if (done % 25 != 0 && done != of) return !stop->load();
			QMetaObject::invokeMethod(qApp, [progress, done, of] {
				if (!progress) return;
				progress->setMaximum(of);
				progress->setValue(done);
			}, Qt::QueuedConnection);
			return !stop->load();
		});
		QMetaObject::invokeMethod(qApp, [owner, progress, stop, found] {
			const bool stopped = stop->load();
			if (progress) {
				progress->disconnect();
				progress->deleteLater();
			}
			if (stopped || !owner) return;
			ask_to_remove(owner, found);
		}, Qt::QueuedConnection);
	});
}

void snurra_stems_cache::remove_all(QWidget *parent) {
	int count = 0;
	const qint64 bytes = snurra_separation::cache_bytes(&count);
	if (count == 0) {
		snurra_say(parent, QMessageBox::Information, tr("Remove stems"), tr("The cache holds no stems."), QStringLiteral("snurra-stems-none-cached"));
		return;
	}
	QMessageBox *box = new QMessageBox(QMessageBox::Question, tr("Remove stems"),
	                                   tr("Remove all %n stem file(s) in the cache, %1? Making them again takes Demucs minutes to hours a tune. "
	                                      "Stems beside the music stay.",
	                                      nullptr, count)
	                                           .arg(size_said(bytes)),
	                                   QMessageBox::Yes | QMessageBox::Cancel, parent);
	box->setObjectName(QStringLiteral("snurra-stems-remove-all-ask"));
	box->setDefaultButton(QMessageBox::Cancel);
	box->setAttribute(Qt::WA_DeleteOnClose);
	QPointer<QWidget> owner(parent);
	QObject::connect(box, &QMessageBox::finished, box, [owner, count](int answer) {
		if (answer != QMessageBox::Yes) {
			qCInfo(separate_log, "all %d stem files of the cache kept: not removed, as answered", count);
			return;
		}
		int removed = 0;
		const qint64 freed = snurra_separation::remove_all_cached(&removed);
		if (owner)
			snurra_say(owner, QMessageBox::Information, tr("Remove stems"), tr("%n stem file(s) removed from the cache, %1 freed", nullptr, removed).arg(size_said(freed)),
			           QStringLiteral("snurra-stems-removed"));
	});
	snurra_open(box);
}

QStringList snurra_stems_cache::tunes_under(const QString &folder, QStringList *folders) {
	QStringList found;
	if (folder.isEmpty() || !QFileInfo(folder).isDir()) return found;
	QSet<QString> seen;
	QStringList left{ folder };
	while (!left.isEmpty()) {
		const QString dir = left.takeLast();
		const QString real = QFileInfo(dir).canonicalFilePath();
		if (real.isEmpty() || seen.contains(real)) continue;
		seen.insert(real);
		if (folders) *folders << dir;
		/* Hidden ones left out, .snurra-stems among them, as the library's walk. */
		for (const QFileInfo &one : QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable)) {
			if (one.isDir()) left << one.filePath();
			else if (snurra_playable_by_name(one.filePath())) found << one.absoluteFilePath();
		}
	}
	return found;
}
