#include "snurra/sound_ends.h"

#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "snurra/name_order.h"
#include "snurra/source.h"

Q_LOGGING_CATEGORY(ends_log, "snurra.next", QtInfoMsg)

namespace {
constexpr int BLOCK = 4096;

bool sounds(const float *frame) { return std::abs(frame[0]) >= snurra_sound_ends::SILENT || std::abs(frame[1]) >= snurra_sound_ends::SILENT; }
}

int64_t snurra_sound_ends::first(snurra_source &source, const std::function<bool()> &stop) {
	std::vector<float> block(2 * BLOCK);
	source.seek(0);
	for (int64_t at = 0;;) {
		if (stop && stop()) return -1;
		const int n = source.read(block.data(), BLOCK);
		if (n <= 0) return -1;
		for (int i = 0; i < n; ++i)
			if (sounds(&block[size_t(2 * i)])) return at + i;
		at += n;
	}
}

int64_t snurra_sound_ends::last(snurra_source &source, int rate, int64_t &length, const std::function<bool()> &stop) {
	std::vector<float> block(2 * BLOCK);
	const int64_t window = 5 * int64_t(rate);
	length = source.length();
	/* The last window to where the data really ends, which may be short of
	 * the length said or past it; then each one before. */
	bool whole = true;
	for (int64_t to = length; to > 0;) {
		const int64_t from = std::max<int64_t>(0, to - window);
		source.seek(from);
		int64_t at = from, found = -1;
		while (whole || at < to) {
			if (stop && stop()) return -1;
			const int n = source.read(block.data(), whole ? BLOCK : int(std::min<int64_t>(BLOCK, to - at)));
			if (n <= 0) break;
			for (int i = 0; i < n; ++i)
				if (sounds(&block[size_t(2 * i)])) found = at + i + 1;
			at += n;
		}
		if (whole && at > from) length = at;
		whole = false;
		if (found >= 0) return found;
		to = from;
	}
	return -1;
}

QStringList snurra_sound_ends::in_folder(const QString &folder) {
	const QDir dir(folder);
	QStringList names = dir.entryList(QDir::Files);
	names.erase(std::remove_if(names.begin(), names.end(), [](const QString &name) { return !snurra_playable_by_name(name); }), names.end());
	snurra_name_order counting;
	std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) { return counting.compare(a, b) < 0; });
	for (QString &name : names) name = dir.filePath(name);
	return names;
}

QStringList snurra_sound_ends::after_in_folder(const QString &path) {
	const QFileInfo file(path);
	if (!file.isFile()) return {};
	const QStringList all = in_folder(file.path());
	return all.mid(all.indexOf(file.filePath()) + 1);
}

namespace {
/* The folders in one, in order; links that lead back up left out. */
QStringList folders_in(const QString &folder) {
	const QDir dir(folder);
	QStringList names;
	const QString here = QFileInfo(folder).canonicalFilePath();
	for (const QFileInfo &one : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
		if (!one.isSymLink() || !(here + QLatin1Char('/')).startsWith(one.canonicalFilePath() + QLatin1Char('/'))) names << one.fileName();
	snurra_name_order counting;
	std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) { return counting.compare(a, b) < 0; });
	for (QString &name : names) name = dir.filePath(name);
	return names;
}

/* Anything to play in `folder` or under it, the first folder of it; a
 * disk's worth of folders with no music looked through and no further. */
constexpr int FOLDERS_MOST = 20000;
QStringList under(const QString &folder, int &left, const std::function<bool()> &stop) {
	if (--left < 0 || (stop && stop())) return {};
	const QStringList here = snurra_sound_ends::in_folder(folder);
	if (!here.isEmpty()) return here;
	for (const QString &one : folders_in(folder))
		if (const QStringList found = under(one, left, stop); !found.isEmpty()) return found;
	return {};
}
}

QStringList snurra_sound_ends::first_in(const QString &root, const std::function<bool()> &stop) {
	int left = FOLDERS_MOST;
	return under(root, left, stop);
}

QStringList snurra_sound_ends::in_next_folder(const QString &folder, const QString &root, const std::function<bool()> &stop) {
	const QString top = QDir::cleanPath(root);
	QString here = QDir::cleanPath(folder);
	if (here != top && !here.startsWith(top == QLatin1String("/") ? top : top + QLatin1Char('/'))) return {};
	int left = FOLDERS_MOST;
	for (const QString &one : folders_in(here))
		if (const QStringList found = under(one, left, stop); !found.isEmpty()) return found;
	while (here != top) {
		const QString over = QFileInfo(here).path();
		const QStringList beside = folders_in(over);
		for (const QString &one : beside.mid(beside.indexOf(here) + 1))
			if (const QStringList found = under(one, left, stop); !found.isEmpty()) return found;
		here = over;
		if (left < 0 || (stop && stop())) break;
	}
	return {};
}

QString snurra_sound_ends::root_for(const QString &path, const QString &music) {
	const QString folder = QFileInfo(path).absolutePath(), within = QDir::cleanPath(music);
	if (!music.isEmpty() && (folder == within || folder.startsWith(within + QLatin1Char('/')))) return within;
	return folder;
}

snurra_sound_ends::next_t snurra_sound_ends::next_after(const QString &now, const QStringList &after, const QString &root, int rate, const std::function<bool()> &stop) {
	QStringList files = after;
	QString folder = QFileInfo(after.isEmpty() ? now : after.last()).absolutePath();
	for (;;) {
		for (const QString &path : std::as_const(files)) {
			if (stop && stop()) return {};
			const std::unique_ptr<snurra_source> file = snurra_open_source(path, rate, 0, stop);
			next_t next;
			next.first = file && !file->stand_in() && file->length() > 0 ? first(*file, stop) : -1;
			if (next.first < 0) {
				qCDebug(ends_log, "passing over %s after %s: it cannot be played, or nothing in it sounds", qUtf8Printable(path), qUtf8Printable(now));
				continue;
			}
			next.path = path;
			next.length = file->length();
			file->seek(next.first);
			next.begins.assign(size_t(2 * (rate / 10)), 0.0f);
			for (int had = 0; had < rate / 10;) {
				const int n = file->read(next.begins.data() + 2 * had, rate / 10 - had);
				if (n <= 0) break;
				had += n;
			}
			return next;
		}
		if (root.isEmpty()) return {};
		files = in_next_folder(folder, root, stop);
		if (files.isEmpty() || (stop && stop())) return {};
		folder = QFileInfo(files.first()).absolutePath();
		qCDebug(ends_log, "after %s, on into %s: %d to play", qUtf8Printable(now), qUtf8Printable(folder), int(files.size()));
	}
}

QThreadPool *snurra_sound_ends::pool() {
	/* Made once and kept: two, a deck's and a window's looking at once. */
	static QThreadPool *made = [] {
		QThreadPool *one = new QThreadPool;
		one->setMaxThreadCount(2);
		one->setObjectName(QStringLiteral("snurra-next"));
		return one;
	}();
	return made;
}
