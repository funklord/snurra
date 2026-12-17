#include "snurra/sound_ends.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <vector>

#include "snurra/source.h"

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

QStringList snurra_sound_ends::after_in_folder(const QString &path) {
	const QFileInfo file(path);
	if (!file.isFile()) return {};
	QStringList names = file.dir().entryList(QDir::Files);
	names.erase(std::remove_if(names.begin(), names.end(), [](const QString &name) { return !snurra_playable_by_name(name); }), names.end());
	QCollator counting;
	counting.setNumericMode(true);
	counting.setCaseSensitivity(Qt::CaseInsensitive);
	std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) { return counting.compare(a, b) < 0; });
	QStringList after;
	for (const QString &name : names.mid(names.indexOf(file.fileName()) + 1)) after << file.dir().filePath(name);
	return after;
}
