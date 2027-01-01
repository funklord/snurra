#include "snurra/library.h"
#include "snurra/app_state.h"
#include "snurra/balance.h"
#include "qtkit/qtkit_list.h"
#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_picked.h"
#include "qtkit/qtkit_plain.h"
#include "snurra/name_order.h"
#include "snurra/embed.h"
#include "snurra/in_window.h"
#ifdef CONFIG_SNURRA_LRCLIB
#include "snurra/lrclib.h"
#endif
#include "snurra/names.h"
#include "snurra/tile.h"
#include "snurra/marks.h"
#include "snurra/clock.h"
#include "snurra/controls.h"
#include "snurra/lyrics.h"
#ifdef CONFIG_SNURRA_STEMS
#include "snurra/separate.h"
#endif

#include <QAbstractItemView>
#include <QAbstractProxyModel>
#include <QButtonGroup>
#include <QStyle>
#include <QToolButton>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileSystemWatcher>
#include <QDirIterator>
#include <QDrag>
#include <QScrollBar>
#include "snurra/file_dialog.h"
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QLoggingCategory>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QScopeGuard>
#include <QThreadPool>
#include <QBrush>
#include <QSet>
#include <QElapsedTimer>
#include <QTimer>
#include <QMimeData>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QProgressBar>
#include <QProcess>
#include <QPushButton>
#include <QResizeEvent>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QCollator>
#include <QActionGroup>
#include <QTableWidget>
#include <QStandardItemModel>
#include <QInputDialog>
#include <QIcon>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QJsonObject>
#include <QSaveFile>
#include <QColor>
#include <QStandardPaths>
#include <QTreeView>

#include <algorithm>
#include <optional>
#include <utility>
#include <cmath>
#include <QVBoxLayout>

#include "snurra/beats.h"
#include "snurra/fingerprint.h"
#ifdef CONFIG_SNURRA_KNOWN
#include "snurra/known_tunes.h"
#endif
#include "snurra/scan_export.h"
#include "snurra/scan_steps.h"
#include "snurra/scanner.h"
#include "snurra/scan_badges.h"
#include "snurra/discogs.h"
#include "snurra/genre.h"
#include "snurra/beside.h"
#include "snurra/store.h"
#include "snurra/set_file.h"
#include "snurra/song_list.h"
#include "snurra/song_match.h"
#include "snurra/source.h"
#include "snurra/palette.h"
#include "snurra/motion.h"
#include "snurra/moved.h"

namespace {

/* The browser's: what it listed, and when its list was remade. */
Q_LOGGING_CATEGORY(library_log, "snurra.library", QtInfoMsg)

constexpr int PATH_ROLE = Qt::UserRole + 1;   /* the full path, on the name */
constexpr int KEY_ROLE = Qt::UserRole + 2;    /* the key (beats.h), on the key */
constexpr int TIP_ROLE = Qt::UserRole + 3;    /* the name's tooltip before its marks are said */
constexpr int MARKS_ROLE = Qt::UserRole + 4;  /* the kinds of mark shown, for a test or a sort */
constexpr int FROM_ROLE = Qt::UserRole + 7;   /* a mix's track: where it starts and ends in it, us */
constexpr int TO_ROLE = Qt::UserRole + 8;
constexpr int KIND_ROLE = Qt::UserRole + 6;   /* 2 a film, 1 music, 0 not known */
constexpr int ORDER_ROLE = Qt::UserRole + 9;  /* in a playlist, its place there; none in a folder */
constexpr int GENRE_FILE_ROLE = Qt::UserRole + 10;   /* on the genre: the file's own tag's */
constexpr int GENRE_HAND_ROLE = Qt::UserRole + 11;   /* and the one given by hand, beside it */
constexpr int COLOUR_ROLE = Qt::UserRole + 12;   /* on the colour: its word, kept (beside.h) */
constexpr int BADGES_ROLE = Qt::UserRole + 13;   /* on the scanned: what of it was, and how (scan_badges.h) */
constexpr int TITLE_ROLE = Qt::UserRole + 5;  /* a file's own: its tag's title, "" where untagged; none for a host's */
/* The list's columns. */
/* The newest last: a list's columns as kept (COLUMNS_KEY) stay where they
 * were. */
/* A tune is seldom so long, and a set seldom shorter. */
#ifdef CONFIG_SNURRA_KNOWN
constexpr double SHORTEST_SET_S = 12 * 60;
#endif
enum { NAME, ARTIST, BPM, KEY, FOLDER, CATCHY, RELEASED, ALBUM, GENRE, LENGTH, LIKE, PLAYS, PLAYED, ADDED, RATING, COLOUR, COMMENT, LABEL, REMIXER, BITRATE, TYPE, ENERGY, SCANNED, DISCOGS, COLUMNS };
/* Their names in the settings: library/fields, those chosen, in their
 * order, once the person has chosen. */
constexpr const char *FIELD[COLUMNS] = { "name", "artist", "bpm", "key", "folder", "catchy", "released", "album", "genre", "length", "like", "plays", "played", "added", "rating", "colour", "comment", "label", "remixer", "bitrate", "type", "energy", "scanned", "discogs-genre" };
const QString FIELDS_KEY = QStringLiteral("library/fields");
/* How wide each is made, in the letter M: a key is "12A Dbm". */
constexpr int LETTERS[COLUMNS] = { 20, 12, 4, 7, 12, 6, 7, 12, 8, 4, 7, 4, 8, 8, 5, 6, 16, 10, 10, 5, 4, 5, 14, 12 };
constexpr int LISTED_MOST = 50000;            /* tunes listed */
constexpr int LOOK_AGAIN_MS = 15000;
constexpr int LOOKED_AT_MOST = 200000;        /* files looked at, a disk's worth */

/* The settings file: ~/.config/snurra/snurra.conf. Only a folder chosen
 * is kept; the music folder is followed, not written down. */
const QString FOLDER_KEY = QStringLiteral("library/folder");
/* How the tunes are shown (snurra_library::view_t), once one is chosen:
 * "list", "folders" or "tree". */
const QString VIEW_KEY = QStringLiteral("library/view");
/* The folder a crate kept as the last shown was opened from, so the next
 * start in it has its way back (snurra_library::go_back). */
const QString BEFORE_CRATE_KEY = QStringLiteral("library/before_crate");
/* The columns' widths, once one is dragged (QHeaderView's own state). */
const QString COLUMNS_KEY = QStringLiteral("library/columns");
/* The related tunes' pane, where chosen: "shown" or "hidden"; absent, it
 * follows -- shown for a mouse, hidden for a finger (#related-pane). */
const QString RELATED_KEY = QStringLiteral("library/related");
/* The list's room before the related tunes have any, in lines of its
 * font: its rows first (#related-pane). Under it, the pane goes, and comes
 * back only with RELATED_ROOM + 2, so a height between does not flicker. */
constexpr int RELATED_ROOM = 16;

/* Told of the split's every new height, where the pane is placed again. */
class related_room_watch : public QObject {
public:
	related_room_watch(QObject *parent, std::function<void()> moved) : QObject(parent), m_moved(std::move(moved)) {}
	bool eventFilter(QObject *, QEvent *event) override {
		if (event->type() == QEvent::Resize) m_moved();
		return false;
	}

private:
	std::function<void()> m_moved;
};
/* The list's text size in per cent, where chosen (#browser-zoom): absent,
 * the desktop's is followed (snurra_library::follow_zoom). */
const QString ZOOM_KEY = QStringLiteral("library/zoom");
/* Its steps, a browser's: Ctrl++ and Ctrl+- go to the next. */
constexpr int ZOOM_STEPS[] = { 50, 67, 75, 80, 90, 100, 110, 125, 150, 175, 200 };
/* Listed in it at most: a short list to choose from, not a second library. */
constexpr int RELATED_MOST = 30;
/* A tempo within this of the one it mixes with, or of its half or double:
 * a pitch fader's reach, as the tint's (library_filter::bpm_mixes). */
constexpr double RELATED_TEMPO = 0.06;

/* The catchiness meter's number for a tune (beats.h), its words' part
 * where it has lyrics, and its parts said for the tooltip. */
void catchy_into(snurra_tags &tags, const QString &path, const snurra_beat_grid &grid, const snurra_scans &known) {
	snurra_catchy_parts parts;
	const snurra_balance balance = snurra_balance_known(known);
	tags.catchy = snurra_catchiness(grid, snurra_lyrics_repeat_of(path), &parts, snurra_cached_voice(path), -1, snurra_cached_sung(path), snurra_balance_part(balance));
	if (tags.catchy < 0) return;
	tags.catchy_sure = parts.voice >= 0;
	auto part = [](float value) { return value < 0 ? QStringLiteral("-") : QString::number(qRound(value * 100)); };
	tags.catchy_said = QCoreApplication::translate("snurra_library", "Catchy %1 of 100: comes back %2, its hook %3, its beat %4, in a key %5, its words come back %6, its voice %7, sung %9, its groove %8")
	                           .arg(tags.catchy)
	                           .arg(part(parts.repeat), part(parts.hook), part(parts.pulse), part(parts.tonal), part(parts.words), part(parts.voice), part(parts.groove),
	                                part(parts.sung));
	if (!tags.catchy_sure)
		tags.catchy_said += QCoreApplication::translate("snurra_library", " -- a voice, where it has one, raises it: known once it is separated into stems");
	/* What an engineer would say of its spectrum, where it takes some off. */
	if (const QString amiss = snurra_balance_said(balance); !amiss.isEmpty())
		tags.catchy_said += QCoreApplication::translate("snurra_library", "; its balance %1: %2").arg(part(parts.balance), amiss);
	if (grid.hook_at >= 0 && grid.rate > 0) {
		const int seconds = int(grid.hook_at / grid.rate);
		tags.catchy_said += QCoreApplication::translate("snurra_library", "; the hook first at %1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
	}
}

/* What has been worked out of a tune (scan_steps.h), and which of it only
 * at a glance. */
void scans_into(snurra_tags &tags, const QString &path) {
	const snurra_scans known = snurra_known_scans(path);
	tags.badges = snurra_badges_of(known);
	snurra_beat_grid grid;
	if (snurra_grid_of(known, 48000, grid)) {
		tags.bpm = grid.bpm();
		tags.key = grid.key;
		if (snurra_badge_of(tags.badges, SNURRA_BADGE_CATCHY) != SNURRA_BADGE_REFUSED) catchy_into(tags, path, grid, known);
		tags.guessed |= known.value(QStringLiteral("beats")).tier == SNURRA_SCAN_QUICK ? snurra_tags::BPM : 0;
		tags.guessed |= known.value(QStringLiteral("key")).tier == SNURRA_SCAN_QUICK ? snurra_tags::KEY : 0;
		tags.guessed |= known.value(QStringLiteral("repeats")).tier == SNURRA_SCAN_QUICK ? snurra_tags::CATCHY : 0;
	}
	const snurra_scanned year = known.value(QStringLiteral("year"));
	tags.sounds_like = year.value.value(QLatin1String("year")).toInt();
	tags.sounds_like_spread = year.value.value(QLatin1String("spread")).toInt();
	tags.guessed |= year.tier == SNURRA_SCAN_QUICK ? snurra_tags::LIKE : 0;
	/* The genre heard with it, or its wide kind, where one stood out
	 * (genre.h). And where they move within it, each part from where it
	 * begins. */
	const snurra_sound_parts parts = snurra_sound_parts_of(known);
	tags.genre_heard = parts.genre;
	tags.genre_heard_sure = parts.genre_sure;
	auto when = [](double seconds) {
		const int s = int(seconds);
		return s >= 3600 ? QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'))
		                 : QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
	};
	QStringList years, genres;
	for (const snurra_sound_parts::year_t &part : parts.years) years << snurra_library::tr("%1 from %2").arg(part.year).arg(when(part.from));
	for (const snurra_sound_parts::genre_t &part : parts.genres)
		genres << snurra_library::tr("%1 from %2").arg(part.genre.isEmpty() ? snurra_library::tr("no one genre") : part.genre).arg(when(part.from));
	tags.sounds_like_parts = years.join(QStringLiteral(", "));
	/* How much energy it has (energy.h), 1 to 10, its parts said. */
	const snurra_scanned energy = known.value(QStringLiteral("energy"));
	if (const int level = energy.value.value(QLatin1String("level")).toInt(); level > 0) {
		tags.energy = level;
		tags.guessed |= energy.tier == SNURRA_SCAN_QUICK ? snurra_tags::ENERGY : 0;
		auto part = [&energy](const char *name) { return QString::number(qRound(energy.value.value(QLatin1String(name)).toDouble() * 100)); };
		tags.energy_said = snurra_library::tr("Energy %1 of 10: loud %2, busy %3, its low end's strike %4, bright %5, its pace %6")
		                           .arg(level)
		                           .arg(part("loud"), part("busy"), part("strike"), part("bright"), part("pace"));
		QStringList levels;
		for (const QJsonValue &one : energy.value.value(QLatin1String("parts")).toArray())
			levels << snurra_library::tr("%1 from %2").arg(one.toArray().at(1).toInt()).arg(when(one.toArray().at(0).toDouble()));
		if (!levels.isEmpty()) tags.energy_said += QLatin1Char('\n') + snurra_library::tr("Within it: %1").arg(levels.join(QStringLiteral(", ")));
	}
	tags.genre_heard_parts = genres.join(QStringLiteral(", "));
}

/* A folder's name as shown: Android's storage, /storage/emulated/0,
 * is "Phone" -- its own last part read "0" above the list (the emulator,
 * 2026-12-13). */
QString shown_folder_name(const QString &folder) {
	static const QRegularExpression storage(QStringLiteral("^/storage/emulated/[0-9]+/?$"));
	if (storage.match(folder).hasMatch()) return snurra_library::tr("Phone");
	return QDir(folder).dirName();
}

/*
 * A playlist's name, from its file under the playlists' folder: the path
 * from there without the suffix -- "Friday", or "Gigs/Friday" for one in
 * the folder Gigs (#playlist-folders) -- or empty for a file elsewhere or
 * of another kind.
 */
QString playlist_name_of(const QString &file, const QString &suffix) {
	const QFileInfo info(file);
	if (info.suffix() != suffix) return QString();
	const QString root = QDir::cleanPath(snurra_library::crates_folder()) + QLatin1Char('/');
	const QString whole = QDir::cleanPath(info.absoluteFilePath());
	if (!whole.startsWith(root)) return QString();
	return whole.mid(root.size()).chopped(suffix.size() + 1);
}

/* A smart playlist's file (snurra_library::smart_file): its name, or empty
 * for anything else. */
const QString SMART_SUFFIX = QStringLiteral("snurra-search");
QString smart_name_of(const QString &file) {
	return playlist_name_of(file, SMART_SUFFIX);
}

/* A name a playlist's file may have: nothing that would make it another
 * folder's, or hidden. */
bool fit_for_a_file(const QString &name) {
	return !name.isEmpty() && !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\')) && !name.startsWith(QLatin1Char('.'));
}

/* A playlist's name with its folders: each part one a file may have, so
 * none leads out of the playlists' folder. */
bool fit_for_a_playlist(const QString &name) {
	const QStringList parts = name.split(QLatin1Char('/'));
	return std::all_of(parts.begin(), parts.end(), fit_for_a_file);
}

/* The folder a playlist or a folder of them is in, "" the top; and its
 * last part, the name it is shown by. */
QString folder_part(const QString &name) {
	const qsizetype slash = name.lastIndexOf(QLatin1Char('/'));
	return slash < 0 ? QString() : name.left(slash);
}
QString leaf_part(const QString &name) {
	return name.mid(name.lastIndexOf(QLatin1Char('/')) + 1);
}
QString joined(const QString &folder, const QString &leaf) {
	return folder.isEmpty() ? leaf : folder + QLatin1Char('/') + leaf;
}

/* Every playlist of a kind under the playlists' folder, its folders in
 * its name; as people count, so a folder's are together. */
QStringList playlists_named(const QString &suffix) {
	QStringList names;
	QDirIterator it(snurra_library::crates_folder(), { QStringLiteral("*.") + suffix }, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString name = playlist_name_of(it.next(), suffix);
		if (!name.isEmpty() && fit_for_a_playlist(name)) names << name;
	}
	snurra_name_order counting;
	std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) { return counting.compare(a, b) < 0; });
	return names;
}

/* A row of the list, its name's item first, every column there. */
QList<QStandardItem *> row_of(QStandardItem *name, const QString &artist, const QString &where) {
	QList<QStandardItem *> row{ name };
	/* Its type, as rekordbox's Kind and Serato's: the file's own suffix,
	 * FLAC, MP3, WAV -- what a DJ asks of it, lossless or not, without
	 * opening it. */
	const QString type = QFileInfo(name->data(PATH_ROLE).toString()).suffix().toUpper();
	for (int column = NAME + 1; column < COLUMNS; ++column)
		row << new QStandardItem(column == ARTIST ? artist : column == FOLDER ? where : column == TYPE ? type : QString());
	return row;
}

/* A colour tag (beside.h) by its place from 1: as drawn, and as said. */
QColor colour_of(int place) {
	int count = 0;
	const snurra_colour *all = snurra_colours(count);
	return place > 0 && place <= count ? QColor(QRgb(all[place - 1].rgb)) : QColor();
}
QString colour_name(int place) {
	static const char *const names[] = { QT_TRANSLATE_NOOP("snurra_library", "Pink"), QT_TRANSLATE_NOOP("snurra_library", "Red"),
		                             QT_TRANSLATE_NOOP("snurra_library", "Orange"), QT_TRANSLATE_NOOP("snurra_library", "Yellow"),
		                             QT_TRANSLATE_NOOP("snurra_library", "Green"), QT_TRANSLATE_NOOP("snurra_library", "Aqua"),
		                             QT_TRANSLATE_NOOP("snurra_library", "Blue"), QT_TRANSLATE_NOOP("snurra_library", "Purple") };
	return place > 0 && place <= int(std::size(names)) ? QCoreApplication::translate("snurra_library", names[place - 1]) : QString();
}
QPixmap colour_swatch(int place, int size, double ratio) {
	size = std::max(8, size);
	QPixmap swatch(QSize(size, size) * ratio);
	swatch.setDevicePixelRatio(ratio);
	swatch.fill(Qt::transparent);
	QPainter painter(&swatch);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setPen(Qt::NoPen);
	painter.setBrush(colour_of(place));
	painter.drawRoundedRect(QRectF(0, 0, size, size), size / 4.0, size / 4.0);
	return swatch;
}

/* A moment as the list shows it: the time alone today, else the date. */
QString shown_when(const QDateTime &at) {
	const QDateTime local = at.toLocalTime();
	if (local.date() == QDate::currentDate()) return QLocale().toString(local.time(), QLocale::ShortFormat);
	return QLocale().toString(local.date(), QLocale::ShortFormat);
}

QString default_folder() {
	const QString chosen = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(FOLDER_KEY).toString();
	/* A folder, or a crate (a playlist) or a smart one chosen last. */
	if (!chosen.isEmpty() && (QFileInfo(chosen).isDir() || (QFileInfo(chosen).isFile() && (snurra_is_playlist(chosen) || !smart_name_of(chosen).isEmpty()))))
		return chosen;
	const QString music = snurra_music_folder();
	return QFileInfo(music).isDir() ? music : QDir::homePath();
}

}   // namespace

/* Every word typed found in the tune's folder and name, case aside; in
 * path order as people count, 2 before 10. */
class library_filter : public QSortFilterProxyModel {
public:
	struct term {
		QString text;
		QString folded;    /* text, its case folded, as each row's is (row_seen) */
		int column = -1;   /* -1 anywhere in the row */
		int key = -1;      /* key:~8A's, what mixes with it */
		bool without = false;
		double from = 0, to = 0;   /* a numeric column's range, both ends in it */
	};
	explicit library_filter(QObject *parent) : QSortFilterProxyModel(parent) {
	}
	/*
	 * Each row's words and sort keys kept, made again only where the row
	 * changes. Made afresh for every row each time, one letter typed over
	 * 10,000 tunes took 150 ms to find and 170 ms to sort, on the ml350
	 * under load, and every batch of tags coming in while a search was
	 * shown found every row again, 100 to 200 ms each (project.md
	 * #browser-search).
	 */
	void setSourceModel(QAbstractItemModel *source) override {
		QSortFilterProxyModel::setSourceModel(source);
		m_source = source;
		m_items_model = qobject_cast<const QStandardItemModel *>(source);
		forget_all();
		connect(source, &QAbstractItemModel::rowsAboutToBeInserted, this, [this](const QModelIndex &parent, int first, int last) {
			if (parent.isValid()) return forget(top_row(parent));
			const int count = last - first + 1;
			if (first < 0 || size_t(first) > m_rows.size()) return forget_all();
			m_rows.insert(m_rows.begin() + first, size_t(count), row_seen());
			for (int &row : m_changed)
				if (row >= first) row += count;
		});
		connect(source, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex &parent) {
			if (parent.isValid()) forget(top_row(parent));   /* a mix's tracks, its words */
		});
		connect(source, &QAbstractItemModel::rowsAboutToBeRemoved, this, [this](const QModelIndex &parent, int first, int last) {
			if (parent.isValid()) return forget(top_row(parent));
			if (first < 0 || last < first || size_t(last) >= m_rows.size()) return forget_all();
			m_rows.erase(m_rows.begin() + first, m_rows.begin() + last + 1);
			std::vector<int> kept;
			for (int row : m_changed) {
				if (row < first) kept.push_back(row);
				else if (row > last) kept.push_back(row - (last - first + 1));
			}
			m_changed.swap(kept);
		});
		connect(source, &QAbstractItemModel::rowsRemoved, this, [this](const QModelIndex &parent) {
			if (parent.isValid()) forget(top_row(parent));
		});
		connect(source, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &from, const QModelIndex &to) {
			if (from.parent().isValid()) return forget(top_row(from.parent()));
			for (int row = from.row(); row <= to.row(); ++row) forget(row);
		});
		connect(source, &QAbstractItemModel::rowsMoved, this, [this] { forget_all(); });
		connect(source, &QAbstractItemModel::layoutChanged, this, [this] { forget_all(); });
		connect(source, &QAbstractItemModel::modelReset, this, [this] { forget_all(); });
	}
	/*
	 * What is typed, as Mixxx's and Engine DJ's searches read it: every
	 * word found somewhere in the row, case aside; "two words" in quotes
	 * found as they stand; a word after "-" not there; and a column's
	 * own name before a colon looks in that column alone -- artist:daft,
	 * key:8A (a whole key, so 1A is not 11A), key:~8A (what mixes with
	 * it, the Camelot wheel's way), and by number bpm:124,
	 * bpm:120-128, bpm:>120, released:1990-1999, catchy:>=60, like:<1980,
	 * energy:>=7.
	 * A name before a colon that is no column's is a word like any other.
	 */
	void set_words(const QString &words) {
		m_terms = parse(words);
		refilter_all();
	}
	/* A smart playlist's words (snurra_library::smart), held under what is
	 * typed: a row is shown where both find it. */
	void set_kept(const QString &words) {
		m_kept = parse(words);
		refilter_all();
	}
	/*
	 * The rows changed since the search last looked at them, looked at
	 * again: how many of them now come in or go out. Where none does, the
	 * list is as it was; where some do, refilter() puts them in or out,
	 * the rest found as they were without being looked at again. A tune's
	 * tags coming in was every row looked at again, ten thousand for one.
	 */
	int changed_rows_flipped() {
		if (m_terms.isEmpty() && m_kept.isEmpty()) {
			m_changed.clear();
			return 0;
		}
		if (m_all_changed) {
			qCDebug(library_log, "search: every row changed, all %d looked at again", sourceModel()->rowCount());
			return 1;
		}
		QElapsedTimer took;
		took.start();
		int flipped = 0;
		for (const int row : m_changed) {
			const bool now = accepts(row);
			const bool was = mapFromSource(sourceModel()->index(row, 0)).isValid();
			flipped += now != was;
		}
		qCDebug(library_log, "search: %d changed rows looked at again in %lld ms, %d come in or go out", int(m_changed.size()), qint64(took.elapsed()), flipped);
		m_changed.clear();
		return flipped;
	}
	/* The rows put in or out as they are now found (changed_rows_flipped). */
	void refilter() {
		QElapsedTimer took;
		took.start();
		const qint64 before = m_looked;
		invalidateRowsFilter();
		m_changed.clear();
		m_all_changed = false;
		qCDebug(library_log, "search: refiltered in %lld ms, %lld of %d rows looked at again", qint64(took.elapsed()), m_looked - before, sourceModel()->rowCount());
	}
	/* Rows whose words were matched against the search, since it was made:
	 * what the tests count. */
	qint64 looked() const { return m_looked; }
	QList<term> parse(const QString &words) const {
		QList<term> terms;
		for (QString word : split(words)) {
			term one;
			if (word.size() > 1 && word.startsWith(QLatin1Char('-'))) {
				one.without = true;
				word.remove(0, 1);
			}
			const QString whole = word;
			const qsizetype colon = word.indexOf(QLatin1Char(':'));
			if (colon > 0 && colon + 1 < word.size()) {
				const QString field = word.left(colon).toLower();
				for (int column = 0; column < COLUMNS; ++column)
					if (field == QLatin1String(FIELD[column])) one.column = column;
				if (field == QLatin1String("color")) one.column = COLOUR;   /* as it is spelt elsewhere */
				if (one.column >= 0) {
					word = word.mid(colon + 1);
					/* key:~8A, what mixes with 8A: its key, by name, one of
					 * the 24 the wheel has. */
					if (one.column == KEY && word.size() > 1 && word.startsWith(QLatin1Char('~'))) {
						for (int key = 0; key < 24 && one.key < 0; ++key)
							if (snurra_key_name(key).split(QLatin1Char(' ')).contains(word.mid(1), Qt::CaseInsensitive)) one.key = key;
						if (one.key < 0) qCDebug(library_log, "search: %s names no key, looked for as a word", qUtf8Printable(word));
					}
					if (numeric(one.column) && !(dated(one.column) ? read_when(word, one.from, one.to) : read_range(word, one.from, one.to))) {
						qCDebug(library_log, "search: %s is no number or range for %s, looked for as words", qUtf8Printable(word), FIELD[one.column]);
						one.column = -1;
						word = whole;
					}
				}
			}
			one.text = word;
			one.folded = word.toCaseFolded();
			terms << one;
		}
		return terms;
	}
	/* What mixes with `key` and `bpm` marked in `tint` (set_match). */
	void set_match(int key, double bpm, const QColor &tint, const QString &said) {
		if (key == m_key && bpm == m_bpm && tint == m_tint && said == m_said) return;
		m_key = key;
		m_bpm = bpm;
		m_tint = tint;
		m_said = said;
		if (rowCount() > 0) emit dataChanged(index(0, BPM), index(rowCount() - 1, KEY), { Qt::BackgroundRole, Qt::ToolTipRole });
	}
	/* A key that mixes (snurra_keys_mix); a tempo within 6 %, or of its
	 * half or double -- a pitch fader's reach, and a tune counted in
	 * halves. */
	bool key_mixes(const QModelIndex &at) const {
		const QVariant key = sourceModel()->index(mapToSource(at).row(), KEY).data(KEY_ROLE);
		return m_key >= 0 && key.isValid() && snurra_keys_mix(m_key, key.toInt());
	}
	bool bpm_mixes(const QModelIndex &at) const {
		const double bpm = sourceModel()->index(mapToSource(at).row(), BPM).data().toDouble();
		if (m_bpm <= 0 || bpm <= 0) return false;
		for (double times : { 1.0, 0.5, 2.0 })
			if (std::abs(bpm * times / m_bpm - 1) <= 0.06) return true;
		return false;
	}
	QVariant data(const QModelIndex &at, int role) const override {
		/* When a tune came, said in full only when it is asked for: the
		 * long form of a moment, its zone's name and all, is 74,000
		 * instructions of the locale's, and was made for each tune as its
		 * tags came -- the most of what tagging cost while a letter's
		 * search was being drawn. */
		if (role == Qt::ToolTipRole && at.column() == ADDED) {
			const qint64 ms = QSortFilterProxyModel::data(at, KEY_ROLE).toLongLong();
			if (ms <= 0) return QSortFilterProxyModel::data(at, role);
			return QCoreApplication::translate("snurra_library", "Came into the folder %1")
			        .arg(QLocale().toString(QDateTime::fromMSecsSinceEpoch(ms).toLocalTime(), QLocale::LongFormat));
		}
		if ((role == Qt::BackgroundRole || role == Qt::ToolTipRole) && (at.column() == KEY || at.column() == BPM)) {
			const bool mixes = at.column() == KEY ? key_mixes(at) : bpm_mixes(at);
			if (mixes && role == Qt::BackgroundRole) return m_tint;
			if (mixes) return m_said;
		}
		return QSortFilterProxyModel::data(at, role);
	}

protected:
	bool filterAcceptsRow(int row, const QModelIndex &parent) const override {
		/* A mix's tracks are there where it is, and found by: a tune in
		 * one is found as a tune by itself. */
		if ((m_terms.isEmpty() && m_kept.isEmpty()) || parent.isValid()) return true;
		return accepts(row);
	}
	/* Found by the words, as last looked at where the row has not changed
	 * since; else looked at now, and kept. */
	bool accepts(int row) const {
		row_seen &seen = seen_at(row);
		if (seen.found < 0) {
			seen.found = words_find(row, text_of(row)) ? 1 : 0;
			++m_looked;
		}
		return seen.found > 0;
	}
	bool words_find(int row, const QString &text) const {
		const QModelIndex parent;
		auto finds = [&](const term &one) {
			bool found;
			if (one.column < 0) {
				found = text.contains(one.folded);
			} else {
				const QString value = sourceModel()->index(row, one.column, parent).data().toString();
				if (one.key >= 0) {
					const QVariant key = sourceModel()->index(row, KEY, parent).data(KEY_ROLE);
					found = key.isValid() && snurra_keys_mix(one.key, key.toInt());
				} else if (one.column == KEY) found = value.split(QLatin1Char(' '), Qt::SkipEmptyParts).contains(one.text, Qt::CaseInsensitive);
				else if (!numeric(one.column)) found = value.contains(one.text, Qt::CaseInsensitive);
				else if (one.column == COLOUR) {
					/* By its word, or as it is shown. */
					const QString word = sourceModel()->index(row, COLOUR, parent).data(COLOUR_ROLE).toString();
					found = !word.isEmpty() && (word.compare(one.text, Qt::CaseInsensitive) == 0 || value.compare(one.text, Qt::CaseInsensitive) == 0);
				} else if (one.column == PLAYS || one.column == RATING || one.column == BITRATE || dated(one.column)) {
					/* By the number behind the text: never played is 0
					 * plays, and no moment at all; a rate not known is
					 * none, not 0. */
					const QVariant number = sourceModel()->index(row, one.column, parent).data(KEY_ROLE);
					const double at = number.toDouble();
					found = (one.column == PLAYS || one.column == RATING || at > 0) && at >= one.from && at <= one.to;
				} else {
					/* "64?", a guess, is 64; a date released, its year. */
					bool is_number = false;
					const double number = QString(value).remove(QLatin1Char('?')).left(one.column == RELEASED ? 4 : -1).toDouble(&is_number);
					found = is_number && number >= one.from && number <= one.to;
				}
			}
			return found != one.without;
		};
		for (const term &one : m_kept)
			if (!finds(one)) return false;
		for (const term &one : m_terms)
			if (!finds(one)) return false;
		return true;
	}
	/* By the column clicked, as a DJ's browser sorts: Name and Artist by
	 * their words, BPM by number, Key round the Camelot wheel -- so keys
	 * that mix are side by side -- a tune with none after those with one,
	 * whichever way; Folder -- the first order -- by path. Ties by path. */
	bool lessThan(const QModelIndex &left, const QModelIndex &right) const override {
		/* A mix's tracks as they come in it, whichever way the list is. */
		if (left.parent().isValid()) return (left.row() < right.row()) == (sortOrder() == Qt::AscendingOrder);
		row_seen &a = seen_at(left.row()), &b = seen_at(right.row());
		const int column = left.column();
		/* A playlist as it was made, where the folders' order would be. */
		if (column == FOLDER && a.ordered && b.ordered) return a.order < b.order;
		/* Played, last played and added by their numbers: never played,
		 * none, as a tune with no tempo is. */
		if (column == PLAYS || column == PLAYED || column == ADDED || column == RATING || column == COLOUR || column == BITRATE || column == SCANNED) {
			const QVariant x = left.data(KEY_ROLE), y = right.data(KEY_ROLE);
			const qint64 m = x.toLongLong(), n = y.toLongLong();
			if ((m > 0) != (n > 0)) return (sortOrder() == Qt::AscendingOrder) == (n <= 0);
			if (m != n) return m < n;
		} else if (column == BPM || column == KEY || column == CATCHY || column == RELEASED || column == LENGTH || column == LIKE || column == ENERGY) {
			const QString x = left.data().toString();
			const QString y = right.data().toString();
			if (x.isEmpty() != y.isEmpty()) return (sortOrder() == Qt::AscendingOrder) == y.isEmpty();
			if (column == BPM && x != y) return x.toDouble() < y.toDouble();
			if ((column == RELEASED || column == LIKE) && x != y) return x < y;
			if (column == LENGTH && x != y) return left.data(KEY_ROLE).toLongLong() < right.data(KEY_ROLE).toLongLong();
			if (column == CATCHY || column == ENERGY) {
				const int m = QString(x).remove(QLatin1Char('?')).toInt(), n = QString(y).remove(QLatin1Char('?')).toInt();
				if (m != n) return m < n;
			}
			const int p = snurra_key_order(left.data(KEY_ROLE).isValid() ? left.data(KEY_ROLE).toInt() : -1);
			const int q = snurra_key_order(right.data(KEY_ROLE).isValid() ? right.data(KEY_ROLE).toInt() : -1);
			if (column == KEY && p != q) return p < q;
		} else if (column == NAME || column == ARTIST || column == ALBUM || column == GENRE || column == COMMENT || column == LABEL || column == REMIXER || column == TYPE || column == DISCOGS) {
			const int words = column_key(a, left.row(), column).compare(column_key(b, right.row(), column));
			if (words != 0) return words < 0;
		}
		return a.key.compare(b.key) < 0;
	}

private:
	/* What a row is searched and sorted by, made once until it changes. */
	struct row_seen {
		bool worded = false;
		QString text;          /* every column a word is looked for in, case folded */
		bool keyed = false;    /* its path and place read since it changed */
		QString path;
		snurra_name_key key;   /* the path, ready to be sorted by */
		bool ordered = false;  /* in a playlist, */
		int order = 0;         /* at this place in it */
		signed char found = -1;   /* -1 not looked at under these words since it changed */
		int keyed_column = -1;    /* the column whose words are sorted by, */
		QString column_text;      /* as they read */
		snurra_name_key words;    /* and made ready to be sorted */
		bool column_stale = false;   /* to be read again: the row changed */
	};
	/* A column's words as they are sorted, made once for the column the
	 * list is sorted by: compared afresh at each of the 30,000
	 * comparisons a sort of 10,000 makes, 5 us each, a sort of the names
	 * took 160 ms. */
	const snurra_name_key &column_key(row_seen &seen, int row, int column) const {
		if (seen.keyed_column != column || seen.column_stale) {
			/* A row changed has its words read again, and made ready
			 * again only where they are others: a tag seldom changes
			 * the column sorted by. */
			const QString text = m_source->index(row, column).data().toString();
			if (seen.keyed_column != column || text != seen.column_text) seen.words = m_counting.key(text);
			seen.column_text = text;
			seen.keyed_column = column;
			seen.column_stale = false;
		}
		return seen.words;
	}
	/* The row as it is sorted: its path's key made again only where the
	 * path is another, which a tag never makes it. */
	row_seen &seen_at(int row) const {
		const int rows = m_source->rowCount();
		if (int(m_rows.size()) != rows) {
			qCWarning(library_log, "search: %d rows kept for %d in the list, all made again", int(m_rows.size()), rows);
			m_rows.assign(size_t(rows), row_seen());
			m_changed.clear();
			m_all_changed = true;
		}
		row_seen &seen = m_rows[size_t(row)];
		if (!seen.keyed) {
			const QModelIndex name = m_source->index(row, NAME);
			const QString path = name.data(PATH_ROLE).toString();
			if (path != seen.path || seen.path.isNull()) {
				seen.key = m_counting.key(path);
				seen.path = path;
			}
			const QVariant order = name.data(ORDER_ROLE);
			seen.ordered = order.isValid();
			seen.order = order.toInt();
			seen.keyed = true;
		}
		return seen;
	}
	/* The row as it is searched: its words, made where they changed. */
	const QString &text_of(int row) const {
		row_seen &seen = seen_at(row);
		if (seen.worded) return seen.text;
		/* Straight from the items where the list is of them, not by
		 * index and variant: a column's text is its display. */
		auto column = [&](int at) {
			if (m_items_model)
				if (const QStandardItem *item = m_items_model->item(row, at)) return item->text();
			return sourceModel()->index(row, at).data().toString();
		};
		QString text;
		text.reserve(160);
		text += column(FOLDER);
		text += QLatin1Char('/');
		for (const int at : { NAME, ARTIST, RELEASED, ALBUM, GENRE, LABEL, REMIXER }) {
			text += column(at);
			text += QLatin1Char(' ');
		}
		text += column(COMMENT);
		const QModelIndex mix = sourceModel()->index(row, NAME);
		for (int track = 0; track < sourceModel()->rowCount(mix); ++track) text += QLatin1Char(' ') + sourceModel()->index(track, NAME, mix).data().toString();
		seen.text = text.toCaseFolded();
		seen.worded = true;
		return seen.text;
	}
	/* A row changed: its words made again when next asked for, and looked
	 * at again by the search (changed_rows_flipped). */
	void forget(int row) {
		if (row < 0 || size_t(row) >= m_rows.size()) return;
		row_seen &seen = m_rows[size_t(row)];
		if (seen.found >= 0) m_changed.push_back(row);
		seen.found = -1;
		seen.worded = false;
		seen.text.clear();
		seen.keyed = false;
		seen.column_stale = true;
	}
	void forget_all() {
		m_rows.assign(size_t(sourceModel() ? sourceModel()->rowCount() : 0), row_seen());
		m_changed.clear();
		m_all_changed = true;
	}
	static int top_row(QModelIndex at) {
		while (at.parent().isValid()) at = at.parent();
		return at.row();
	}
	/*
	 * New words: every row looked at again, each by what it has kept, and
	 * the list made afresh, found and sorted at once. Taken out and put
	 * back run by run (invalidateRowsFilter), each run went through all
	 * the rows behind it: the letter "l" over 10,000 tunes, 100 million
	 * instructions of the 190 million its search took, in the proxy alone.
	 */
	void refilter_all() {
		QElapsedTimer took;
		took.start();
		for (row_seen &seen : m_rows) seen.found = -1;
		const qint64 before = m_looked;
		invalidate();
		m_changed.clear();
		m_all_changed = false;
		qCDebug(library_log, "search: made afresh in %lld ms, %lld of %d rows looked at, %d shown", qint64(took.elapsed()), m_looked - before,
		        sourceModel() ? sourceModel()->rowCount() : 0, rowCount());
	}
	mutable std::vector<row_seen> m_rows;   /* by the source's row */
	mutable std::vector<int> m_changed;     /* rows changed since they were looked at */
	mutable bool m_all_changed = true;
	mutable qint64 m_looked = 0;
	const QAbstractItemModel *m_source = nullptr;        /* sourceModel(), at hand */
	const QStandardItemModel *m_items_model = nullptr;   /* the source, where it is one */
	QList<term> m_terms;
	QList<term> m_kept;   /* a smart playlist's */
	static bool numeric(int column) { return column == BPM || column == CATCHY || column == ENERGY || column == RELEASED || column == LIKE || column == PLAYS || column == RATING || column == BITRATE || dated(column); }
	static bool dated(int column) { return column == PLAYED || column == ADDED; }
	/* Words at spaces, a quoted run one word without its quotes. */
	static QStringList split(const QString &words) {
		QStringList out;
		QString word;
		bool quoted = false;
		for (const QChar c : words) {
			if (c == QLatin1Char('"')) quoted = !quoted;
			else if (c.isSpace() && !quoted) {
				if (!word.isEmpty()) out << std::exchange(word, QString());
			} else word += c;
		}
		if (!word.isEmpty()) out << word;
		return out;
	}
	/* "124" -- a tempo shown as 124.0 and the like, so half a beat either
	 * way -- "120-128", ">120", ">=120", "<128", "<=128". */
	static bool read_range(const QString &said, double &from, double &to) {
		bool ok = false;
		auto number = [&ok](const QString &text) { return text.trimmed().toDouble(&ok); };
		const double most = 1e9;
		if (said.startsWith(QLatin1String(">="))) { from = number(said.mid(2)); to = most; }
		else if (said.startsWith(QLatin1String("<="))) { from = -most; to = number(said.mid(2)); }
		else if (said.startsWith(QLatin1Char('>'))) { from = number(said.mid(1)) + 1e-9; to = most; }
		else if (said.startsWith(QLatin1Char('<'))) { from = -most; to = number(said.mid(1)) - 1e-9; }
		else if (const qsizetype dash = said.indexOf(QLatin1Char('-'), 1); dash > 0) {
			from = number(said.left(dash));
			if (!ok) return false;
			to = number(said.mid(dash + 1));
			if (ok && from > to) std::swap(from, to);
		} else {
			const double at = number(said);
			from = at - 0.5;
			to = at + 0.5 - 1e-9;
		}
		return ok;
	}
	/*
	 * A moment's range, in ms since 1970, for played: and added:. An age
	 * -- "30d", "<30d", within the last thirty days; ">30d", longer ago;
	 * d, w, m (30 days) or y (365) -- or a date: "2026-12-24", "2026-12"
	 * or "2026" that day, month or year, and before or after it with <, >,
	 * <=, >=.
	 */
	static bool read_when(const QString &said, double &from, double &to) {
		QString rest = said;
		QString op;
		for (const char *one : { ">=", "<=", ">", "<" })
			if (rest.startsWith(QLatin1String(one))) {
				op = QLatin1String(one);
				rest.remove(0, op.size());
				break;
			}
		const double most = 1e15;
		static const QRegularExpression age(QStringLiteral("^([0-9]+)([dwmy])$"), QRegularExpression::CaseInsensitiveOption);
		static const QRegularExpression date(QStringLiteral("^([0-9]{4})(?:-([0-9]{1,2})(?:-([0-9]{1,2}))?)?$"));
		if (const QRegularExpressionMatch match = age.match(rest); match.hasMatch()) {
			const QChar unit = match.captured(2).at(0).toLower();
			const qint64 days = match.captured(1).toLongLong() * (unit == QLatin1Char('w') ? 7 : unit == QLatin1Char('m') ? 30 : unit == QLatin1Char('y') ? 365 : 1);
			const double then = double(QDateTime::currentMSecsSinceEpoch() - days * 86400000);
			/* Older than the age, or within it. */
			if (op.startsWith(QLatin1Char('>'))) { from = -most; to = then; }
			else { from = then; to = most; }
			return true;
		}
		const QRegularExpressionMatch match = date.match(rest);
		if (!match.hasMatch()) return false;
		const int year = match.captured(1).toInt();
		const int month = match.captured(2).isEmpty() ? 0 : match.captured(2).toInt();
		const int day = match.captured(3).isEmpty() ? 0 : match.captured(3).toInt();
		const QDate first(year, month ? month : 1, day ? day : 1);
		if (!first.isValid()) return false;
		const QDate after = day ? first.addDays(1) : month ? first.addMonths(1) : first.addYears(1);
		const double start = double(first.startOfDay().toMSecsSinceEpoch()), end = double(after.startOfDay().toMSecsSinceEpoch()) - 1;
		if (op == QLatin1String("<")) { from = -most; to = start - 1; }
		else if (op == QLatin1String("<=")) { from = -most; to = end; }
		else if (op == QLatin1String(">")) { from = end + 1; to = most; }
		else if (op == QLatin1String(">=")) { from = start; to = most; }
		else { from = start; to = end; }
		return true;
	}
	int m_key = -1;
	double m_bpm = 0;
	QColor m_tint;
	QString m_said;
	snurra_name_order m_counting;
};

/*
 * The list as one of three (snurra_library::view_mode): every tune in a
 * row, as a DJ's library lists them; or under its folders, entered and
 * left one at a time, as a file manager's; or as a tree of them, opened
 * and closed in place, as Traktor's and rekordbox's. Made over the
 * search's and sort's own rows (library_filter), so a tune is found,
 * sorted, tagged, marked and tinted as it is in the list; its folders
 * are those of the Folder column, a crate's from where they part.
 * Remade whole when the rows change: the library keeps what was open.
 */
class library_folders_model : public QAbstractProxyModel {
public:
	explicit library_folders_model(QObject *parent) : QAbstractProxyModel(parent) {
	}
	/*
	 * Flat, the rows are the source's, one for one, and follow it a change
	 * at a time; under folders the tree is remade, once a change. Remade
	 * for every change, flat too, a phone's library of 3000 tunes was
	 * remade 6014 times as it was listed and tagged -- the list cleared and
	 * scrolled back to the tune chosen each time, under a finger, and the
	 * choice lost at last (the holder, 2026-12-15: "the loading and
	 * selection is slow triggering bugs making the view almost impossible
	 * to use").
	 */
	void setSourceModel(QAbstractItemModel *source) override {
		QAbstractProxyModel::setSourceModel(source);
		connect(source, &QAbstractItemModel::rowsAboutToBeInserted, this, [this](const QModelIndex &parent, int first, int last) {
			if (parent.isValid()) {
				if (m_remaking == 0) beginInsertRows(mapFromSource(parent), first, last);
			} else if (follows()) beginInsertRows(QModelIndex(), first, last);
			else if (!parent.isValid()) begin_remake();
		});
		connect(source, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex &parent) {
			if (parent.isValid()) {
				if (m_remaking == 0) endInsertRows();
			} else if (follows()) endInsertRows();
			else if (!parent.isValid()) end_remake();
		});
		connect(source, &QAbstractItemModel::rowsAboutToBeRemoved, this, [this](const QModelIndex &parent, int first, int last) {
			if (parent.isValid()) {
				if (m_remaking == 0) beginRemoveRows(mapFromSource(parent), first, last);
			} else if (follows()) beginRemoveRows(QModelIndex(), first, last);
			else if (!parent.isValid()) begin_remake();
		});
		connect(source, &QAbstractItemModel::rowsRemoved, this, [this](const QModelIndex &parent) {
			if (parent.isValid()) {
				if (m_remaking == 0) endRemoveRows();
			} else if (follows()) endRemoveRows();
			else if (!parent.isValid()) end_remake();
		});
		connect(source, &QAbstractItemModel::layoutAboutToBeChanged, this, [this] { about_to_relayout(); });
		connect(source, &QAbstractItemModel::layoutChanged, this, [this] { relayout(); });
		connect(source, &QAbstractItemModel::modelAboutToBeReset, this, [this] { begin_remake(); });
		connect(source, &QAbstractItemModel::modelReset, this, [this] { end_remake(); });
		connect(source, &QAbstractItemModel::dataChanged, this,
		        [this](const QModelIndex &from, const QModelIndex &to, const QList<int> &roles) { forward(from, to, roles); });
		begin_remake();
		end_remake();
	}
	/* Flat: every tune a row of its own, no folder. */
	void set_flat(bool flat) {
		if (flat == m_flat) return;
		begin_remake();
		m_flat = flat;
		end_remake();
	}
	bool flat() const { return m_flat; }
	/* Changes to come, many, remade once: under folders, one remaking for
	 * all of them where it would be one each; flat, nothing. */
	void hold() {
		if (m_flat || m_held) return;
		m_held = true;
		begin_remake();
	}
	bool held() const { return m_held || m_remaking > 0; }
	void release() {
		if (!m_held) return;
		m_held = false;
		end_remake();
	}

	/* A folder's place, by its path of names from the top ("a/b"). */
	QModelIndex folder_index(const QString &key) const {
		const node *at = m_root.get();
		if (!key.isEmpty())
			for (const QString &part : key.split(QLatin1Char('/'))) {
				const node *next = nullptr;
				for (const auto &child : at->folders)
					if (child->name == part) next = child.get();
				if (!next) return {};
				at = next;
			}
		return at == m_root.get() ? QModelIndex() : createIndex(at->row, 0, const_cast<node *>(at->parent));
	}
	/* Whether `at` is a track of a mix: a row under a tune, which its
	 * index points to -- the tune's own item, marked by its lowest bit,
	 * which no item's or folder's address has. */
	static bool is_track(const QModelIndex &at) { return at.isValid() && (at.internalId() & 1); }
	/* Whether `at` is a folder, and its path of names ("a/b"). */
	static bool is_folder(const QModelIndex &at) {
		if (is_track(at)) return false;
		const node *parent = static_cast<const node *>(at.internalPointer());
		return at.isValid() && parent && at.row() < int(parent->folders.size());
	}
	static QString folder_key(const QModelIndex &at) {
		if (!is_folder(at)) return {};
		const node *one = static_cast<const node *>(at.internalPointer())->folders[size_t(at.row())].get();
		QStringList parts;
		for (; one && one->parent; one = one->parent) parts.prepend(one->name);
		return parts.join(QLatin1Char('/'));
	}

	QModelIndex index(int row, int column, const QModelIndex &parent = {}) const override {
		if (parent.isValid() && !is_folder(parent)) {
			if (row < 0 || column < 0 || column >= COLUMNS || row >= rowCount(parent.siblingAtColumn(NAME))) return {};
			return createIndex(row, column, quintptr(item_of(mapToSource(parent.siblingAtColumn(NAME)))) | 1);
		}
		if (m_flat) {
			if (parent.isValid() || row < 0 || column < 0 || column >= COLUMNS || !sourceModel() || row >= sourceModel()->rowCount()) return {};
			return createIndex(row, column, m_root.get());
		}
		const node *at = folder_of(parent);
		if (!at || row < 0 || column < 0 || column >= COLUMNS || row >= rows_of(at)) return {};
		return createIndex(row, column, const_cast<node *>(at));
	}
	QModelIndex parent(const QModelIndex &child) const override {
		if (is_track(child)) {
			const QStandardItem *tune = reinterpret_cast<const QStandardItem *>(child.internalId() & ~quintptr(1));
			return mapFromSource(static_cast<const QSortFilterProxyModel *>(sourceModel())->mapFromSource(tune->index()));
		}
		const node *at = child.isValid() ? static_cast<const node *>(child.internalPointer()) : nullptr;
		if (!at || !at->parent) return {};
		return createIndex(at->row, 0, const_cast<node *>(at->parent));
	}
	int rowCount(const QModelIndex &parent = {}) const override {
		if (parent.column() > 0 || is_track(parent)) return 0;
		if (parent.isValid() && !is_folder(parent)) return sourceModel()->rowCount(mapToSource(parent));
		if (m_flat) return parent.isValid() || !sourceModel() ? 0 : sourceModel()->rowCount();
		const node *at = folder_of(parent);
		return at ? rows_of(at) : 0;
	}
	int columnCount(const QModelIndex & = {}) const override { return COLUMNS; }
	bool hasChildren(const QModelIndex &parent = {}) const override { return rowCount(parent) > 0; }
	QModelIndex mapToSource(const QModelIndex &at) const override {
		if (!at.isValid() || is_folder(at)) return {};
		if (is_track(at)) {
			const QStandardItem *tune = reinterpret_cast<const QStandardItem *>(at.internalId() & ~quintptr(1));
			return sourceModel()->index(at.row(), at.column(), static_cast<const QSortFilterProxyModel *>(sourceModel())->mapFromSource(tune->index()));
		}
		if (m_flat) return sourceModel()->index(at.row(), at.column());
		const node *parent = static_cast<const node *>(at.internalPointer());
		const size_t tune = size_t(at.row()) - parent->folders.size();
		return tune < parent->tunes.size() ? sourceModel()->index(parent->tunes[tune], at.column()) : QModelIndex();
	}
	QModelIndex mapFromSource(const QModelIndex &at) const override {
		if (at.isValid() && at.parent().isValid()) return createIndex(at.row(), at.column(), quintptr(item_of(at.parent())) | 1);
		if (m_flat) return at.isValid() && !at.parent().isValid() ? createIndex(at.row(), at.column(), m_root.get()) : QModelIndex();
		if (!at.isValid() || at.row() >= int(m_place.size())) return {};
		const auto &[parent, row] = m_place[size_t(at.row())];
		return parent ? createIndex(row, at.column(), const_cast<node *>(parent)) : QModelIndex();
	}
	QVariant data(const QModelIndex &at, int role) const override {
		if (!is_folder(at)) return QAbstractProxyModel::data(at, role);
		const node *one = static_cast<const node *>(at.internalPointer())->folders[size_t(at.row())].get();
		if (at.column() != NAME) return {};
		if (role == Qt::DisplayRole) return one->name;
		if (role == Qt::DecorationRole) return QApplication::style()->standardIcon(QStyle::SP_DirIcon);
		if (role == Qt::ToolTipRole) return tr_count(one);
		return {};
	}
	Qt::ItemFlags flags(const QModelIndex &at) const override {
		if (is_folder(at)) return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
		return QAbstractProxyModel::flags(at);
	}
	QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
		return sourceModel() ? sourceModel()->headerData(section, orientation, role) : QVariant();
	}
	void sort(int column, Qt::SortOrder order) override {
		if (sourceModel()) sourceModel()->sort(column, order);
	}

private:
	struct node {
		QString name;
		const node *parent = nullptr;
		int row = 0;   /* in its parent */
		std::vector<std::unique_ptr<node>> folders;
		std::vector<int> tunes;   /* the source's rows, in its order */
		int under = 0;            /* tunes in it and below */
	};
	/* The item of the tune at `at`, an index of the source's. */
	const QStandardItem *item_of(const QModelIndex &at) const {
		const QSortFilterProxyModel *rows = static_cast<const QSortFilterProxyModel *>(sourceModel());
		return static_cast<const QStandardItemModel *>(rows->sourceModel())->itemFromIndex(rows->mapToSource(at.siblingAtColumn(NAME)));
	}
	const node *folder_of(const QModelIndex &at) const {
		if (!at.isValid()) return m_root.get();
		if (!is_folder(at)) return nullptr;
		return static_cast<const node *>(at.internalPointer())->folders[size_t(at.row())].get();
	}
	static int rows_of(const node *at) { return int(at->folders.size() + at->tunes.size()); }
	static QString tr_count(const node *one) {
		return QCoreApplication::translate("snurra_library", "%n tune(s)", nullptr, one->under);
	}

	/* Flat, and not in the middle of remaking: changes are followed. */
	bool follows() const { return m_flat && m_remaking == 0; }
	void begin_remake() {
		if (m_remaking++ == 0) beginResetModel();
	}
	void end_remake() {
		if (m_remaking <= 0 || --m_remaking > 0) return;
		remake();
		endResetModel();
	}
	/* Flat, the rows' new places -- a sort -- told by the source's own
	 * indexes, so what is chosen stays chosen; under folders, remade. */
	/*
	 * Under folders a sort moves tunes within their folders and no tune
	 * into another, so the folders stay and each one's tunes are put in
	 * the new order: a re-sort as each batch of tags came was a whole
	 * remaking, a reset of the view, ten thousand tunes 79 times over two
	 * minutes from the start, up to a second of the window each (the
	 * holder, 2026-12-18: "the huge dir loading slowdown when snurra is
	 * started").
	 */
	void about_to_relayout() {
		if (m_remaking > 0) {
			begin_remake();
			return;
		}
		emit layoutAboutToBeChanged();
		m_kept = persistentIndexList();
		m_kept_source.clear();
		/* A folder by its path of names: where the tree is made anew, the
		 * folder its index points to is gone. */
		m_kept_folder.clear();
		for (const QModelIndex &one : std::as_const(m_kept)) {
			const bool folder = is_folder(one);
			m_kept_source << QPersistentModelIndex(folder ? QModelIndex() : mapToSource(one));
			m_kept_folder << (folder ? folder_key(one) : QString());
		}
		m_rows_before.clear();
		if (!m_flat && sourceModel()) {
			const int rows = sourceModel()->rowCount();
			m_rows_before.reserve(rows);
			for (int row = 0; row < rows; ++row) m_rows_before << QPersistentModelIndex(sourceModel()->index(row, NAME));
		}
		m_relaying = true;
	}
	void relayout() {
		if (!m_relaying) {
			end_remake();
			return;
		}
		m_relaying = false;
		if (!m_flat) {
			std::vector<int> moved(m_rows_before.size(), -1);
			bool whole = sourceModel() && int(moved.size()) == sourceModel()->rowCount();
			for (qsizetype row = 0; whole && row < m_rows_before.size(); ++row) whole = (moved[size_t(row)] = m_rows_before[row].row()) >= 0;
			if (whole) {
				reorder(m_root.get(), moved);
			} else {
				qCDebug(library_log, "a sort that lost tunes: the list remade");
				remake();
			}
			m_rows_before.clear();
		}
		QModelIndexList now;
		for (int i = 0; i < m_kept.size(); ++i) {
			const QString &folder = m_kept_folder[i];
			const QModelIndex at = folder.isEmpty() ? mapFromSource(m_kept_source[i]) : folder_index(folder);
			now << (at.isValid() && !folder.isEmpty() ? at.siblingAtColumn(m_kept[i].column()) : at);
		}
		changePersistentIndexList(m_kept, now);
		m_kept.clear();
		m_kept_source.clear();
		m_kept_folder.clear();
		emit layoutChanged();
	}
	/* Each folder's tunes at their rows after a sort, in its order. */
	void reorder(node *at, const std::vector<int> &moved) {
		for (int &tune : at->tunes) tune = moved[size_t(tune)];
		std::sort(at->tunes.begin(), at->tunes.end());
		for (size_t i = 0; i < at->tunes.size(); ++i) m_place[size_t(at->tunes[i])] = { at, int(at->folders.size() + i) };
		for (const auto &folder : at->folders) reorder(folder.get(), moved);
	}

	/* The tree, under folders; flat, nothing but an empty root. */
	void remake() {
		m_root = std::make_unique<node>();
		const int rows = sourceModel() && !m_flat ? sourceModel()->rowCount() : 0;
		m_place.assign(size_t(rows), { nullptr, 0 });
		std::vector<QStringList> parts{ size_t(rows) };
		/* A crate's folders are whole paths: from where they part. */
		int common = -1;
		if (!m_flat)
			for (int row = 0; row < rows; ++row) {
				QString where = QDir::fromNativeSeparators(sourceModel()->index(row, FOLDER).data().toString());
				const bool whole = QDir::isAbsolutePath(where);
				parts[size_t(row)] = where.split(QLatin1Char('/'), Qt::SkipEmptyParts);
				if (!whole) {
					common = 0;
					continue;
				}
				if (common < 0) {
					common = int(parts[size_t(row)].size());
				} else {
					int same = 0;
					const QStringList &first = parts[0];
					while (same < common && same < parts[size_t(row)].size() && same < first.size() && first[same] == parts[size_t(row)][same]) ++same;
					common = same;
				}
			}
		/* Each folder's by name, as a folder may hold hundreds. */
		QHash<const node *, QHash<QString, node *>> named;
		for (int row = 0; row < rows; ++row) {
			node *at = m_root.get();
			if (!m_flat) {
				const QStringList &path = parts[size_t(row)];
				for (int i = std::max(0, common); i < path.size(); ++i) {
					node *&next = named[at][path[i]];
					if (!next) {
						at->folders.push_back(std::make_unique<node>());
						next = at->folders.back().get();
						next->name = path[i];
						next->parent = at;
					}
					at = next;
				}
			}
			at->tunes.push_back(row);
		}
		order(m_root.get());
		qCDebug(library_log, "the list remade %s: %d tunes, %d folders at the top", m_flat ? "flat" : "under folders",
		        sourceModel() ? sourceModel()->rowCount() : 0,
		        int(m_root->folders.size()));
	}
	/* Folders by name as people count, before the tunes; each row's place
	 * kept for mapFromSource. */
	int order(node *at) {
		std::sort(at->folders.begin(), at->folders.end(),
		          [this](const auto &a, const auto &b) { return m_counting.compare(a->name, b->name) < 0; });
		at->under = int(at->tunes.size());
		for (size_t i = 0; i < at->folders.size(); ++i) {
			at->folders[i]->row = int(i);
			at->under += order(at->folders[i].get());
		}
		for (size_t i = 0; i < at->tunes.size(); ++i) m_place[size_t(at->tunes[i])] = { at, int(at->folders.size() + i) };
		return at->under;
	}
	/* Changed rows, told a parent at a time. */
	void forward(const QModelIndex &from, const QModelIndex &to, const QList<int> &roles) {
		if (m_remaking > 0) return;
		if (from.parent().isValid()) {
			emit dataChanged(mapFromSource(from), mapFromSource(to), roles);
			return;
		}
		if (m_flat) {
			emit dataChanged(mapFromSource(from), mapFromSource(to), roles);
			return;
		}
		QHash<const node *, std::pair<int, int>> spans;
		for (int row = from.row(); row <= to.row() && row < int(m_place.size()); ++row) {
			const auto &[parent, at] = m_place[size_t(row)];
			if (!parent) continue;
			auto found = spans.find(parent);
			if (found == spans.end()) spans.insert(parent, { at, at });
			else found.value() = { std::min(found.value().first, at), std::max(found.value().second, at) };
		}
		for (auto it = spans.cbegin(); it != spans.cend(); ++it)
			emit dataChanged(createIndex(it.value().first, from.column(), const_cast<node *>(it.key())),
			                 createIndex(it.value().second, to.column(), const_cast<node *>(it.key())), roles);
	}

	std::unique_ptr<node> m_root = std::make_unique<node>();
	std::vector<std::pair<const node *, int>> m_place;   /* by the source's row */
	bool m_flat = true;
	int m_remaking = 0;   /* begun and not yet ended */
	bool m_held = false;
	QModelIndexList m_kept;                       /* across a sort */
	QList<QPersistentModelIndex> m_kept_source;
	QStringList m_kept_folder;                    /* the folders' of them, by folder_key() */
	QList<QPersistentModelIndex> m_rows_before;   /* each tune, under folders, as a sort begins */
	bool m_relaying = false;
	snurra_name_order m_counting;
};

namespace {

/* The list, whose drags carry the snurra files type and say where they
 * were let go. */
class library_view : public QTreeView {
public:
	library_view(snurra_library *library, QWidget *parent) : QTreeView(parent), m_library(library) {
		connect(this, &QAbstractItemView::doubleClicked, this, [this] { m_doubled = true; });
	}
	/* For a finger: a folder's row pressed and let go. */
	std::function<void(const QModelIndex &folder, quint64 at_ms)> on_tap;

protected:
	/* Into a playlist shown, at the row it is let go on: its own tunes, to
	 * another place in it, or files from elsewhere. */
	void dragEnterEvent(QDragEnterEvent *event) override { offered(event); }
	void dragMoveEvent(QDragMoveEvent *event) override { offered(event); }
	void dragLeaveEvent(QDragLeaveEvent *) override { mark_place(-1); }
	void dropEvent(QDropEvent *event) override {
		mark_place(-1);
		QStringList paths;
		for (const QString &path : snurra_dropped(event->mimeData()))
			if (in_a_playlist(path)) paths << path;
			else qCInfo(library_log, "%s dropped on the playlist %s and left out: a playlist holds files of sound and video", qUtf8Printable(path), qUtf8Printable(m_library->crate()));
		if (m_library->crate().isEmpty() || paths.isEmpty()) return event->ignore();
		const QModelIndex on = indexAt(event->position().toPoint());
		const QModelIndex name = on.siblingAtColumn(0);
		/* Copied, whatever the giver offers: a file manager told "moved"
		 * may delete what it gave (XDND's move). */
		event->setDropAction(Qt::CopyAction);
		event->accept();
		m_library->put_in_crate(m_library->crate(), paths, on.isValid() ? name.data(ORDER_ROLE).toInt() : -1);
	}
	void paintEvent(QPaintEvent *event) override {
		QTreeView::paintEvent(event);
		snurra_paint_list_focus(this);
		if (m_place < 0) return;
		QPainter painter(viewport());
		painter.fillRect(QRect(0, m_place - 1, viewport()->width(), 3), palette().highlight());
	}
	void startDrag(Qt::DropActions) override {
		const QStringList paths = m_library->chosen();
		if (paths.isEmpty()) return;
		QDrag *drag = new QDrag(this);
		QMimeData *mime = snurra_library::mime_for(paths);
		qint64 from = 0, to = -1;
		if (paths.size() == 1 && m_library->current_part(from, to))
			mime->setData(QLatin1String(SNURRA_PART_MIME), QByteArray::number(from) + '\n' + QByteArray::number(to));
		drag->setMimeData(mime);
		const Qt::DropAction done = drag->exec(Qt::CopyAction);
		m_library->dragged_out(paths, done != Qt::IgnoreAction, QCursor::pos());
	}
	/* A mouse's back button out of the folder, as a file manager's. */
	void mousePressEvent(QMouseEvent *event) override {
		if (event->button() == Qt::BackButton && m_library->go_back()) return;
		m_pressed = event->button() == Qt::LeftButton ? row_named(event->position().toPoint()) : QString();
		QTreeView::mousePressEvent(event);
	}
	/*
	 * What was pressed is told by its name: Qt goes by its index, and each
	 * piece of a folder read, or a tune's tags, remakes the list, every
	 * index gone with it -- so on a phone reading ten thousand tunes no
	 * folder opened, the list remade between the two taps (the holder,
	 * 2026-12-17: "it is not possible to select or open some dirs").
	 */
	void mouseDoubleClickEvent(QMouseEvent *event) override {
		const QString name = row_named(event->position().toPoint());
		const bool same = event->button() == Qt::LeftButton && !name.isEmpty() && name == m_pressed;
		m_pressed = name;
		m_doubled = false;
		QTreeView::mouseDoubleClickEvent(event);
		if (!same || m_doubled) return;
		qCDebug(library_log, "the list was remade between two clicks on %s: taken as the double click they are", qUtf8Printable(name));
		const QModelIndex at = indexAt(event->position().toPoint());
		if (at.isValid()) emit doubleClicked(at);
	}
	void mouseReleaseEvent(QMouseEvent *event) override {
		const QString name = event->button() == Qt::LeftButton ? row_named(event->position().toPoint()) : QString();
		QTreeView::mouseReleaseEvent(event);
		const bool same = !name.isEmpty() && name == m_pressed;
		if (event->button() == Qt::LeftButton && on_tap && same) {
			const QModelIndex at = indexAt(event->position().toPoint());
			if (library_folders_model::is_folder(at)) on_tap(at, event->timestamp());
		}
	}
	/* A row by what it is of, the same however often the list is remade. */
	QString row_named(const QPoint &at) const {
		const QModelIndex index = indexAt(at);
		if (!index.isValid()) return {};
		if (library_folders_model::is_folder(index)) return QLatin1Char('/') + library_folders_model::folder_key(index);
		const QModelIndex name = index.siblingAtColumn(0);
		return name.data(PATH_ROLE).toString() + QLatin1Char('\n') + name.data(FROM_ROLE).toString();
	}
	void keyPressEvent(QKeyEvent *event) override {
		if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && currentIndex().isValid()) {
			/* A folder in the tree opens or closes in place. */
			if (m_library->view() == snurra_library::tree_view && library_folders_model::is_folder(currentIndex()))
				setExpanded(currentIndex().siblingAtColumn(0), !isExpanded(currentIndex().siblingAtColumn(0)));
			else
				emit doubleClicked(currentIndex());
			return;
		}
		/* Out of the folder entered, as a file manager's. */
		if (event->key() == Qt::Key_Backspace && m_library->view() == snurra_library::folder_view && m_library->go_back()) return;
		/* Typing goes to the search, from the list too. */
		if (!event->text().isEmpty() && event->text().at(0).isPrint() && event->key() != Qt::Key_Space) {
			if (QLineEdit *search = m_library->findChild<QLineEdit *>()) {
				search->setFocus();
				QCoreApplication::sendEvent(search, event);
				return;
			}
		}
		QTreeView::keyPressEvent(event);
	}

private:
	/*
	 * What a playlist holds: files, which it lists by their names -- not a
	 * link, which made a path of the folder snurra ran in and was written
	 * so (a browser's link dropped on one, Xvfb, 2026-12-24), nor a set.
	 */
	static bool in_a_playlist(const QString &path) { return !snurra_is_url(path) && !snurra_is_set(path) && QFileInfo(path).isFile(); }
	/* A drag with a file or a folder in it; a link alone is refused. */
	static bool offers_files(const QMimeData *mime) {
		if (!snurra_drop_offers(mime)) return false;
		if (mime->hasFormat(QLatin1String(SNURRA_FILES_MIME))) return true;
		for (const QUrl &url : mime->urls())
			if (url.isLocalFile()) return true;
		return false;
	}
	void offered(QDragMoveEvent *event) {
		if (m_library->crate().isEmpty() || !offers_files(event->mimeData())) {
			event->ignore();
			mark_place(-1);
			return;
		}
		event->setDropAction(Qt::CopyAction);
		event->accept();
		const QModelIndex on = indexAt(event->position().toPoint());
		const QModelIndex last = model()->index(model()->rowCount(rootIndex()) - 1, 0, rootIndex());
		mark_place(on.isValid() ? visualRect(on).top() : last.isValid() ? visualRect(last).bottom() : 1);
	}
	void mark_place(int at) {
		if (at == m_place) return;
		m_place = at;
		viewport()->update();
	}
	int m_place = -1;   /* where a drop would go in, a line there; -1 none */
	QString m_pressed;
	bool m_doubled = false;
	snurra_library *m_library;
};

/* The related tunes, dragged as the list's are: the snurra files type,
 * and let go over nothing, a tile of its own. */
class library_related_list : public QTableWidget {
public:
	library_related_list(snurra_library *library, QWidget *parent) : QTableWidget(0, 3, parent), m_library(library) {
	}
	QStringList chosen() const {
		QStringList paths;
		for (const QModelIndex &at : selectionModel()->selectedRows(0)) paths << at.data(Qt::UserRole).toString();
		return paths;
	}

protected:
	void paintEvent(QPaintEvent *event) override {
		QTableWidget::paintEvent(event);
		snurra_paint_list_focus(this);
	}
	void startDrag(Qt::DropActions) override {
		const QStringList paths = chosen();
		if (paths.isEmpty()) return;
		QDrag *drag = new QDrag(this);
		drag->setMimeData(snurra_library::mime_for(paths));
		const Qt::DropAction done = drag->exec(Qt::CopyAction);
		m_library->dragged_out(paths, done != Qt::IgnoreAction, QCursor::pos());
	}

private:
	snurra_library *m_library;
};

/* Its least height none, so the library asks no more room of a deck
 * view than it did; at first some nine lines, the title and a few
 * tunes, the list keeping the rest. Ignored as a size policy, a
 * splitter gave it nothing at all, its title cut in half (Xvfb). */
class library_related_pane : public QWidget {
public:
	using QWidget::QWidget;
	QSize minimumSizeHint() const override { return QSize(0, 0); }
	QSize sizeHint() const override { return QSize(QWidget::sizeHint().width(), fontMetrics().height() * 9); }
};

}   // namespace

QString snurra_library::usual_folder() { return default_folder(); }

snurra_library::snurra_library(const QString &folder, QWidget *parent) : QWidget(parent) {
	setWindowTitle(tr("snurra -- music"));
	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Search"));
	/* What a screen reader calls it: Qt reads no placeholder. */
	m_search->setAccessibleName(tr("Search the music"));
	m_search->setToolTip(tr("Every word found in a tune's name, artist, folder, album, genre or year. \"Two words\" in quotes as they stand, "
	                        "-word without it, and in one column: artist:name, key:8A, key:~8A for what mixes with it, bpm:124, bpm:120-128, bpm:>120, released:1990-1999, catchy:>=60, "
	                        "plays:>3, played:<30d (within 30 days), -played:<1y, added:<2w, added:2026-12, rating:>=4, colour:red, comment:word, label:name, remixer:name, bitrate:>256, type:flac, energy:>=7, energy:5-8, discogs-genre:house"));
	m_search->setClearButtonEnabled(true);
	QPushButton *choose = new QPushButton(tr("Folder..."), this);
	m_model = new QStandardItemModel(0, COLUMNS, this);
	m_model->setHorizontalHeaderLabels({ tr("Name"), tr("Artist"), tr("BPM"), tr("Key"), tr("Folder"), tr("Catchy"), tr("Released"), tr("Album"), tr("Genre"), tr("Length"), tr("Sounds like"), tr("Plays"), tr("Last played"), tr("Added"), tr("Rating"), tr("Colour"),
	                                    tr("Comment"), tr("Label"), tr("Remixer"), tr("Bitrate"), tr("Type"), tr("Energy"), tr("Scanned"), tr("Discogs genre") });
	/* What has come into the folder meanwhile: looked for while the list is
	 * in sight, and at once when its window is come back to (event). */
	QTimer *again = new QTimer(this);
	again->setInterval(LOOK_AGAIN_MS);
	connect(again, &QTimer::timeout, this, [this] {
		if (isVisible() && !snurra_app_state::shared().behind()) look_again();
	});
	again->start();
	/* And only while something moves (motion.h): a file come in while
	 * nobody touches the screen is listed at the next touch, looked for
	 * then if the last look is as old as a tick, or as the window is come
	 * back to. Not before a first look: woken just after a folder of
	 * 10000 was listed, the list was read whole again under the first
	 * letter typed into the search (a_letter_typed_over_ten_thousand_
	 * tunes_is_quick, 2.8 to 6.3 s). */
	snurra_motion::shared().follow(again);
	connect(&snurra_motion::shared(), &snurra_motion::still_changed, this, [this](bool still) {
		if (still || !isVisible() || snurra_app_state::shared().behind()) return;
		if (!m_looked.isValid() || m_looked.elapsed() < LOOK_AGAIN_MS) return;
		qCDebug(library_log, "woken %lld ms after the last look: the folder looked at again", qint64(m_looked.elapsed()));
		look_again();
	});
	/* Marks another process made -- a tile counting its track as played
	 * -- shown when the file changes: told by the system, where it was
	 * looked at every two seconds (motion.h). Its folder is watched too,
	 * as QSettings writes a new file in its place. */
	QFileSystemWatcher *marks = new QFileSystemWatcher(this);
	const QString marks_file = snurra_marks_file(), marks_folder = QFileInfo(marks_file).absolutePath();
	QDir().mkpath(marks_folder);
	auto marks_changed = [this, marks, marks_file] {
		if (QFileInfo::exists(marks_file) && !marks->files().contains(marks_file)) marks->addPath(marks_file);
		if (QFileInfo(marks_file).lastModified() != m_marks_seen) show_marks();
	};
	connect(marks, &QFileSystemWatcher::fileChanged, this, marks_changed);
	connect(marks, &QFileSystemWatcher::directoryChanged, this, marks_changed);
	if (QFileInfo::exists(marks_file)) marks->addPath(marks_file);
	if (!marks->addPath(marks_folder)) {
		qCWarning(library_log, "the marks' folder %s cannot be watched: they are looked at every two seconds", qPrintable(marks_folder));
		QTimer *look = new QTimer(this);
		look->setInterval(2000);
		connect(look, &QTimer::timeout, this, marks_changed);
		look->start();
	}
	/* What the scanner makes, shown as it is made. */
	connect(&snurra_scanner::shared(), &snurra_scanner::made, this, [this](const QString &path) {
		if (!m_items.contains(path)) return;
		snurra_tags tags;
		scans_into(tags, path);
		/* What the scans made says nothing of the file's genre or the one
		 * given by hand: those the row has, kept, not blanked. */
		if (QStandardItem *name = m_items.value(path))
			if (QStandardItem *genre = m_model->item(name->row(), GENRE)) {
				tags.genre = genre->data(GENRE_FILE_ROLE).toString();
				tags.genre_by_hand = genre->data(GENRE_HAND_ROLE).toString();
			}
		/* Nor of the person's stars and colour. */
		if (QStandardItem *name = m_items.value(path)) {
			if (QStandardItem *stars = m_model->item(name->row(), RATING)) tags.rating = stars->data(KEY_ROLE).toInt();
			if (QStandardItem *colour = m_model->item(name->row(), COLOUR)) tags.colour = colour->data(COLOUR_ROLE).toString();
		}
		tagged({ { path, tags } });
	});
	connect(&snurra_scanner::shared(), &snurra_scanner::scanned, this, &snurra_library::tune_scanned);
	QTimer *glances = new QTimer(this);
	glances->setInterval(700);
	connect(glances, &QTimer::timeout, this, &snurra_library::glance_at_rows);
	glances->start();
	/* The rows in sight change as the list is scrolled or filled, or a
	 * scan says what it found: only while something moves (motion.h). The
	 * list moves while it is being read, and what the scanner makes wakes
	 * it as it is shown. */
	snurra_motion::shared().follow(glances);
	snurra_motion::shared().moves_while(this, [this] { return m_filling || m_scanning; });
	connect(&snurra_scanner::shared(), &snurra_scanner::scanned, this, [] { snurra_motion::shared().wake("a tune scanned"); });
	m_filter = new library_filter(this);
	/* Sorted when asked, never by a row changing (sort_now). */
	m_filter->setDynamicSortFilter(false);
	m_filter->setSourceModel(m_model);
	m_folders = new library_folders_model(this);
	m_folders->setSourceModel(m_filter);
	m_resort = new QTimer(this);
	m_resort->setSingleShot(true);
	m_resort->setInterval(1500);
	connect(m_resort, &QTimer::timeout, this, [this] {
		if (!std::exchange(m_resort_wanted, false) || !m_filling) return;
		qCDebug(library_log, "tags came while filling: %d tunes sorted again", int(m_model->rowCount()));
		sort_now();
	});
	m_view = new library_view(this, this);
	m_view->setAccessibleName(tr("Music"));
	m_view->header()->setAccessibleName(tr("Columns: a click sorts by one"));
	m_indentation = m_view->indentation();
	/* Before the view has the model: its own slot, first, forgets what it
	 * shows, and there was no row at the top to ask for. */
	connect(m_folders, &QAbstractItemModel::modelAboutToBeReset, this, &snurra_library::take_anchor);
	m_view->setModel(m_folders);
	m_view->setItemDelegateForColumn(SCANNED, new snurra_badge_delegate(this, BADGES_ROLE, PATH_ROLE));
	connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &snurra_library::reader_chose);
	connect(m_view->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &now) {
		QTimer::singleShot(0, this, [this, row = QPersistentModelIndex(now.siblingAtColumn(NAME))] { m_current_settled = row; });
	});
	/* Remade as the rows change: what was open, entered and chosen kept. */
	connect(m_folders, &QAbstractItemModel::modelAboutToBeReset, this, [this] {
		const QModelIndex at = m_view->currentIndex();
		m_keep_current = !at.isValid() ? QString()
		                 : library_folders_model::is_folder(at) ? QStringLiteral("/") + library_folders_model::folder_key(at)
		                                                        : at.siblingAtColumn(NAME).data(PATH_ROLE).toString();
		m_keep_chosen = chosen();
		m_keep_scrolled = m_view->verticalScrollBar()->value();
	});
	/* Flat, rows come one at a time: held once for all of a batch. */
	auto held = [this] {
		if (!m_anchor.isEmpty()) return;
		take_anchor();
		if (!m_anchor.isEmpty()) QTimer::singleShot(0, this, [this] { hold_anchor(); });
	};
	connect(m_folders, &QAbstractItemModel::rowsAboutToBeInserted, this, held);
	connect(m_folders, &QAbstractItemModel::rowsAboutToBeRemoved, this, held);
	connect(m_folders, &QAbstractItemModel::layoutAboutToBeChanged, this, held);   /* put in order anew, as their titles come */
	/* Where it was scrolled, not back to the tune chosen: a batch of
	 * tunes found or tagged scrolled the list from under a finger. */
	connect(m_folders, &QAbstractItemModel::modelReset, this, [this] {
		show_open(false);
		m_view->doItemsLayout();
		m_view->verticalScrollBar()->setValue(m_keep_scrolled);
		hold_anchor();
	});
	connect(m_view, &QTreeView::expanded, this, [this](const QModelIndex &at) {
		/* A mix, by its path: opened again after a remake, as a folder. */
		const QString key = library_folders_model::is_folder(at) ? library_folders_model::folder_key(at) : QString();
		const QString mix = key.isEmpty() ? at.data(PATH_ROLE).toString() : QString();
		if (!mix.isEmpty() && !m_opened_mixes.contains(mix)) m_opened_mixes << mix;
		if (!key.isEmpty() && !m_opened.contains(key)) m_opened << key;
	});
	connect(m_view, &QTreeView::collapsed, this, [this](const QModelIndex &at) {
		if (library_folders_model::is_folder(at)) m_opened.removeAll(library_folders_model::folder_key(at));
		else m_opened_mixes.removeAll(at.data(PATH_ROLE).toString());
	});
	m_view->setRootIsDecorated(false);
	m_view->setUniformRowHeights(true);
	/* Two rows at least, not Qt's default: in the deck view the decks
	 * above are what must not be squeezed, and the list gives way first
	 * -- with three, the deck view asked 726 high, more than a 1366 x 768
	 * laptop has under its panel and the window's title. */
	m_view->setMinimumHeight(fontMetrics().height() * 3);
	m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_view->setDragEnabled(true);
	m_view->setSortingEnabled(true);
	m_view->sortByColumn(FOLDER, Qt::AscendingOrder);   /* the folders' order first */
	m_view->setDragDropMode(QAbstractItemView::DragOnly);
	for (const int by : { -1, 1 }) {
		QShortcut *move = new QShortcut(QKeySequence(Qt::ALT | (by < 0 ? Qt::Key_Up : Qt::Key_Down)), m_view, nullptr, nullptr, Qt::WidgetShortcut);
		connect(move, &QShortcut::activated, this, [this, by] { move_in_crate(chosen(), by); });
	}
	/* The list's text size, as a browser's: anywhere in the library. */
	for (const auto &[keys, steps] : { std::pair{ QKeySequence(Qt::CTRL | Qt::Key_Plus), 1 }, std::pair{ QKeySequence(Qt::CTRL | Qt::Key_Equal), 1 },
	                                   std::pair{ QKeySequence(Qt::CTRL | Qt::Key_Minus), -1 }, std::pair{ QKeySequence(Qt::CTRL | Qt::Key_0), 0 } }) {
		QShortcut *key = new QShortcut(keys, this);
		key->setContext(Qt::WidgetWithChildrenShortcut);
		connect(key, &QShortcut::activated, this, [this, steps] {
			if (steps == 0) follow_zoom();
			else zoom_by(steps);
		});
	}
	/* Into the preparation list, Serato's Ctrl+P. */
	{
		QShortcut *key = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_P), m_view, nullptr, nullptr, Qt::WidgetShortcut);
		connect(key, &QShortcut::activated, this, [this] { prepare(chosen()); });
	}
	/* Stars and colours by the keys, on the tunes chosen: Alt+0 to Alt+5,
	 * Ctrl+Alt+0 to Ctrl+Alt+8, as rekordbox's Ctrl+0 to 5 -- Ctrl and a
	 * digit being the views' here. */
	for (int stars = 0; stars <= 5; ++stars) {
		QShortcut *key = new QShortcut(QKeySequence(Qt::ALT | Qt::Key(Qt::Key_0 + stars)), m_view, nullptr, nullptr, Qt::WidgetShortcut);
		connect(key, &QShortcut::activated, this, [this, stars] { set_rating(chosen(), stars); });
	}
	{
		int count = 0;
		const snurra_colour *all = snurra_colours(count);
		for (int at = 0; at <= count; ++at) {
			QShortcut *key = new QShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key(Qt::Key_0 + at)), m_view, nullptr, nullptr, Qt::WidgetShortcut);
			const QString word = at > 0 ? QLatin1String(all[at - 1].word) : QString();
			connect(key, &QShortcut::activated, this, [this, word] { set_colour(chosen(), word); });
		}
	}
	/* A right-click on the chosen tunes: their played mark, by hand. */
	m_view->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_view, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
		const QStringList paths = chosen();
		if (paths.isEmpty()) {
			/* Nothing chosen: the order alone. */
			QMenu menu(this);
			add_sort_menu(&menu);
			snurra_exec_menu(&menu, this, m_view->viewport()->mapToGlobal(at));
			return;
		}
		bool all_played = true;
		for (const QString &path : paths) all_played = all_played && snurra_played_lately(snurra_played_at(path));
		QMenu menu(this);
		/* Rows a finger can hit, as the "more" menu's: Qt's were some
		 * 27 dp high on the emulator. */
		if (m_touch) menu.setStyleSheet(QStringLiteral("QMenu::item { padding: 10px 24px; }"));
		QAction *played = menu.addAction(tr("Played"));
		played->setObjectName(QStringLiteral("snurra-mark-played"));
		played->setCheckable(true);
		played->setChecked(all_played);
		played->setToolTip(tr("Marked as played tonight: a check before the name"));
		connect(played, &QAction::toggled, this, [this, paths](bool on) { mark_played(paths, on); });
		/* Their genre by hand, from the families and their subgenres
		 * (genre.h), or as typed; or the file's own again. */
		QMenu *genres = menu.addMenu(tr("Genre"));
		genres->setObjectName(QStringLiteral("snurra-set-genre"));
		QMap<QString, QMenu *> families;
		for (const snurra_genre &one : snurra_genres()) {
			const QString family = QString::fromLatin1(one.family), name = QString::fromLatin1(one.name);
			QMenu *under = families.value(family);
			if (!under) {
				under = genres->addMenu(qtkit_plain_caption(family));
				families.insert(family, under);
			}
			/* "R&B" as written: Qt took its "&" for a key. */
			connect(under->addAction(qtkit_plain_caption(name)), &QAction::triggered, this, [this, paths, name] { set_genre(paths, name); });
		}
		genres->addSeparator();
		connect(genres->addAction(tr("Other...")), &QAction::triggered, this, [this, paths] {
			snurra_ask_line(this, tr("Genre"), tr("The genre:"), QString(), [this, paths](const QString &name) {
				if (!name.trimmed().isEmpty()) set_genre(paths, name.trimmed());
			});
		});
		QAction *own = genres->addAction(tr("Not by hand"));
		own->setObjectName(QStringLiteral("snurra-genre-as-file"));
		connect(own, &QAction::triggered, this, [this, paths] { set_genre(paths, QString()); });
		/* What was scanned of it, as the badges say: here for a finger, and
		 * where their column has no room. */
		if (paths.size() == 1 && QFileInfo(paths.first()).isFile()) {
			QMenu *scanned = menu.addMenu(tr("Scanned"));
			scanned->setObjectName(QStringLiteral("snurra-scanned"));
			const snurra_scans known = snurra_known_scans(paths.first());
			for (int badge = 0; badge < SNURRA_BADGES; ++badge) snurra_fill_badge_menu(scanned->addMenu(qtkit_plain_caption(snurra_badge_said(badge, known))), paths.first(), badge, known);
		}
		/* Their stars and colour, the one they all have ticked. */
		int stars_now = -1, colour_now = -1;
		for (const QString &path : paths)
			if (const QStandardItem *item = m_items.value(path)) {
				const int stars = m_model->item(item->row(), RATING)->data(KEY_ROLE).toInt();
				const int colour = m_model->item(item->row(), COLOUR)->data(KEY_ROLE).toInt();
				stars_now = stars_now == -1 || stars_now == stars ? stars : -2;
				colour_now = colour_now == -1 || colour_now == colour ? colour : -2;
			}
		QMenu *rating = menu.addMenu(tr("Rating"));
		rating->setObjectName(QStringLiteral("snurra-set-rating"));
		for (int stars = 5; stars >= 0; --stars) {
			QAction *one = rating->addAction(stars > 0 ? QString(stars, QChar(0x2605)) + QString(5 - stars, QChar(0x2606)) : tr("None"));
			one->setObjectName(QStringLiteral("snurra-rating-%1").arg(stars));
			one->setShortcut(QKeySequence(Qt::ALT | Qt::Key(Qt::Key_0 + stars)));
			one->setCheckable(true);
			one->setChecked(stars_now == stars);
			connect(one, &QAction::triggered, this, [this, paths, stars] { set_rating(paths, stars); });
		}
		QMenu *colours = menu.addMenu(tr("Colour"));
		colours->setObjectName(QStringLiteral("snurra-set-colour"));
		int count = 0;
		const snurra_colour *all = snurra_colours(count);
		for (int place = 0; place <= count; ++place) {
			const int at = place == count ? 0 : place + 1;   /* None last */
			if (at == 0) colours->addSeparator();
			QAction *one = colours->addAction(at > 0 ? colour_name(at) : tr("None"));
			one->setObjectName(QStringLiteral("snurra-colour-%1").arg(at > 0 ? QLatin1String(all[at - 1].word) : QLatin1String("none")));
			if (at > 0) one->setIcon(QIcon(colour_swatch(at, fontMetrics().height(), devicePixelRatioF())));
			one->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key(Qt::Key_0 + at)));
			one->setCheckable(true);
			one->setChecked(colour_now == at);
			const QString word = at > 0 ? QLatin1String(all[at - 1].word) : QString();
			connect(one, &QAction::triggered, this, [this, paths, word] { set_colour(paths, word); });
		}
		/* Into the preparation list, ticked where they all are in it, and
		 * out of it again. */
		{
			const QStringList prepared = QFileInfo(crate_file(prepare_crate())).isFile() ? snurra_playlist(crate_file(prepare_crate()), 100000) : QStringList();
			bool all_prepared = true;
			for (const QString &path : paths) all_prepared = all_prepared && prepared.contains(QFileInfo(path).absoluteFilePath());
			QAction *prepare_line = menu.addAction(tr("Prepare"));
			prepare_line->setObjectName(QStringLiteral("snurra-prepare"));
			prepare_line->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_P));
			prepare_line->setToolTip(tr("In the preparation list, the tunes meant for the set: Playlists, Prepare"));
			prepare_line->setCheckable(true);
			prepare_line->setChecked(all_prepared);
			connect(prepare_line, &QAction::toggled, this, [this, paths](bool on) {
				if (on) prepare(paths);
				else remove_from_crate(prepare_crate(), paths);
			});
		}
		/* Into a crate, or out of the one shown. */
		QMenu *into = menu.addMenu(tr("Add to playlist"));
		into->setObjectName(QStringLiteral("snurra-add-to-crate"));
		/* Named by a person: "Rock & Roll" as written (qtkit_plain.h), in
		 * their folders. The preparation list has its own line, above. */
		fill_add_to(into, QString(), paths);
		if (!into->isEmpty()) into->addSeparator();
		connect(into->addAction(tr("New playlist...")), &QAction::triggered, this, [this, paths] {
			snurra_ask_line(this, tr("New playlist"), tr("Its name:"), QString(), [this, paths](const QString &name) {
				if (!name.trimmed().isEmpty() && !add_to_crate(name, paths))
					set_status(tr("No playlist called %1 could be made in %2").arg(name, QDir::toNativeSeparators(crates_folder())));
			});
		});
		if (!crate().isEmpty()) {
			QAction *out = menu.addAction(tr("Take out of %1").arg(crate()));
			out->setObjectName(QStringLiteral("snurra-out-of-crate"));
			connect(out, &QAction::triggered, this, [this, paths] { remove_from_crate(crate(), paths); });
			for (const int by : { -1, 1 }) {
				QAction *move = menu.addAction(by < 0 ? tr("Move up\tAlt+Up") : tr("Move down\tAlt+Down"));
				move->setObjectName(by < 0 ? QStringLiteral("snurra-move-up") : QStringLiteral("snurra-move-down"));
				connect(move, &QAction::triggered, this, [this, paths, by] { move_in_crate(paths, by); });
			}
		}
		QMenu *write = menu.addMenu(tr("Write for other programs"));
		write->setObjectName(QStringLiteral("snurra-export"));
		write->setToolTip(tr("What the full scans found -- tempo, beats, key, cues, the year and how catchy -- into a file"));
		connect(write->addAction(tr("rekordbox XML...")), &QAction::triggered, this, [this, paths] { write_scans(paths, true); });
		connect(write->addAction(tr("JSON, all of it...")), &QAction::triggered, this, [this, paths] { write_scans(paths, false); });
#ifdef CONFIG_SNURRA_KNOWN
		/* Any: a set, or a part of a tune, an edit, a recording. */
		QStringList sets;
		for (const QString &path : paths)
			if (m_items.contains(path)) sets << path;
		if (!sets.isEmpty() && !finding_tunes()) {
			QAction *hunt = menu.addAction(tr("Find my tunes in it"));
			hunt->setObjectName(QStringLiteral("snurra-find-tunes-in"));
			hunt->setToolTip(tr("Listened through for the other tunes you have scanned, whole or in part: a set, an edit, a recording. Those found become its tracklist, where it has none; a single one is only said below"));
			connect(hunt, &QAction::triggered, this, [this, sets] { find_tunes_in(sets); });
		} else if (finding_tunes()) {
			connect(menu.addAction(tr("Stop looking for my tunes")), &QAction::triggered, this, [this] { stop_finding_tunes(); });
		}
#endif
		if (on_menu) on_menu(menu, paths);
		menu.addSeparator();
		add_sort_menu(&menu);
		add_ahead_menu(&menu);
		snurra_add_names_menu(&menu);
		snurra_exec_menu(&menu, this, m_view->viewport()->mapToGlobal(at));
	});
	/*
	 * Every column's width the person's to drag (the holder, 2026-12-12:
	 * the Name column was Qt's Stretch, which no one can drag, so its
	 * border with Artist would not move, and a width set was put back at
	 * the next resize). Until one is dragged they are fitted to the list
	 * -- the name the room the others leave, as names were cut to a
	 * dozen letters beside an empty folder (2026-11-13) -- and the last
	 * shown takes up what is over. Once dragged, the widths are kept, for
	 * the next start too, until "Fit columns" on the header.
	 */
	QHeaderView *header = m_view->header();
	header->setStretchLastSection(true);
	/* And its place, but the name's, which comes first. */
	header->setSectionsMovable(true);
	header->setFirstSectionMovable(false);
	for (int column = 0; column < COLUMNS; ++column) header->setSectionResizeMode(column, QHeaderView::Interactive);
	header->setMinimumSectionSize(fontMetrics().horizontalAdvance(QLatin1Char('M')) * 2);
	const QByteArray widths = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(COLUMNS_KEY).toByteArray();
	if (!widths.isEmpty() && header->restoreState(widths)) {
		m_columns_set = true;
		m_narrow = header->isSectionHidden(FOLDER);
	}
	for (const QString &field : QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(FIELDS_KEY).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts))
		for (int column = 0; column < COLUMNS; ++column)
			if (field == QLatin1String(FIELD[column]) && !m_fields.contains(column)) m_fields << column;
	place_fields();
	connect(header, &QHeaderView::sectionMoved, this, [this] {
		if (m_fitting || !m_header_held) return;
		choose_fields(fields_shown());
	});
	header->viewport()->installEventFilter(this);
	connect(header, &QHeaderView::sectionResized, this, [this] {
		if (!m_header_held || m_fitting) return;
		m_columns_set = true;
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(COLUMNS_KEY, m_view->header()->saveState());
	});
	header->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(header, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
		QMenu menu(this);
		QAction *fit = menu.addAction(tr("Fit columns"));
		fit->setObjectName(QStringLiteral("snurra-fit-columns"));
		fit->setToolTip(tr("The widths fitted to the list again, as they were before any was dragged"));
		fit->setEnabled(m_columns_set);
		connect(fit, &QAction::triggered, this, &snurra_library::fit_columns_again);
		/* Which there are, the name always; moved by dragging. */
		menu.addSeparator();
		for (int column = NAME + 1; column < COLUMNS; ++column) {
			QAction *field = menu.addAction(m_model->headerData(column, Qt::Horizontal).toString());
			field->setObjectName(QStringLiteral("snurra-field-%1").arg(QLatin1String(FIELD[column])));
			field->setCheckable(true);
			field->setChecked(!m_view->header()->isSectionHidden(column));
			connect(field, &QAction::toggled, this, [this, column](bool on) {
				QList<int> shown = fields_shown();
				if (on) shown << column;
				else shown.removeAll(column);
				choose_fields(shown);
			});
		}
		menu.addSeparator();
		QAction *usual = menu.addAction(tr("The usual columns"));
		usual->setObjectName(QStringLiteral("snurra-fields-usual"));
		usual->setEnabled(!m_fields.isEmpty());
		connect(usual, &QAction::triggered, this, [this] { choose_fields({}); });
		menu.addSeparator();
		add_sort_menu(&menu);
		/* And here, where "More" is folded away: a wide window has none. */
		menu.addSeparator();
		add_related_menu(&menu);
		add_zoom_menu(&menu);
		snurra_exec_menu(&menu, this, m_view->header()->viewport()->mapToGlobal(at));
	});
	fit_columns();
	/* Fitted to the list's own width as it changes: at the browser's
	 * resize the list has not been laid out yet, so a browser that was
	 * narrow while the deck view first laid itself out kept the narrow
	 * columns at full width, Folder hidden (Traktor's layout, 1400 px,
	 * 2026-12-08). */
	m_view->viewport()->installEventFilter(this);
	/* Over the list's first pixels, so nothing moves as it comes and goes. */
	m_loading = new QProgressBar(m_view);
	m_loading->setObjectName(QStringLiteral("snurra-library-loading"));
	m_loading->setAccessibleName(tr("How much of the list is read"));
	m_loading->setTextVisible(false);
	m_loading->setAttribute(Qt::WA_TransparentForMouseEvents);
	m_loading->hide();
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("snurra-library-status"));
	/* Owing no width: a long folder's line otherwise set the window's least
	 * width, wider than a phone (seen 2026-11-13). Clipped rather than
	 * wrapped, its whole text in the tooltip: a wrapped label is laid out
	 * height for width, which put the whole deck view on Qt's
	 * height-for-width path, where the browser kept its share while the
	 * decks above went under their least height -- the mixer's knobs over
	 * their labels at 768 px (the audit, 2026-12-08). */
	m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	m_status->setMinimumWidth(1);
	snurra_mute(m_status);

	QHBoxLayout *top = new QHBoxLayout;
	top->addWidget(m_search, 1);
	top->addWidget(choose);
	m_find = new QPushButton(tr("Scan"), this);
	m_find->setObjectName(QStringLiteral("snurra-find-tempos"));
	m_find->setToolTip(tr("Hear every tune listed in full, where that is not done yet: its BPM, key, cues, how catchy it is and the year it sounds like; kept for next time. What is in sight is filled in at a glance meanwhile, dimmed"));
	top->addWidget(m_find);
	connect(m_find, &QPushButton::clicked, this, &snurra_library::find_tempos);
	m_identify = new QPushButton(tr("Identify"), this);
	m_identify->setObjectName(QStringLiteral("snurra-identify"));
	m_identify->setToolTip(tr("Ask AcoustID who the chosen tunes are -- their fingerprints are sent there; "
	                          "names shown and kept, no file renamed"));
	top->addWidget(m_identify);
	/* Names shown another way (names.h): a file's own again, by its
	 * tag's title where it has one; a host's as the host gave it. */
	connect(&snurra_names::changes(), &snurra_names::changed, this, [this] {
		for (QStandardItem *name : std::as_const(m_items)) {
			const QVariant title = name->data(TITLE_ROLE);
			if (!title.isValid()) continue;
			const QString path = name->data(PATH_ROLE).toString();
			name->setText(title.toString().isEmpty() ? snurra_shown_name(path) : snurra_shown_title(path, title.toString()));
		}
	});
	m_network = new QNetworkAccessManager(this);
	/* A server that takes the request and never answers would hold it
	 * for ever: no request from this manager goes without a bound. */
	m_network->setTransferTimeout(20000);
	connect(m_identify, &QPushButton::clicked, this, [this] { identify(chosen()); });
#ifdef CONFIG_SNURRA_LRCLIB
	m_lyrics = new QPushButton(tr("Lyrics"), this);
	m_lyrics->setObjectName(QStringLiteral("snurra-fetch-lyrics"));
	m_lyrics->setToolTip(tr("Fetch the chosen tunes' lyrics from LRCLIB.net, which is told their artist and title; kept for next time, no file changed"));
	top->addWidget(m_lyrics);
	connect(m_lyrics, &QPushButton::clicked, this, [this] {
		snurra_lrclib &online = snurra_lrclib::shared();
		if (online.going()) return online.stop();
		QStringList paths = chosen();
		if (paths.isEmpty() && !current().isEmpty()) paths << current();
		if (paths.isEmpty()) return set_status(tr("Choose a tune in the list, to fetch its lyrics"));
		online.fetch(paths);
	});
	/* One press asks for many, and another stops it. */
	connect(&snurra_lrclib::shared(), &snurra_lrclib::asking, this, [this](const QString &track, const QString &said) {
		m_lyrics->setText(snurra_lrclib::shared().going() ? tr("Stop") : tr("Lyrics"));
		if (!said.isEmpty()) set_status(tr("%1: %2").arg(snurra_title_of(track), said));
		show_loading();
	});
	connect(&snurra_lrclib::shared(), &snurra_lrclib::told, this, [this](const QString &, const QString &said) { set_status(said); });
	connect(&snurra_lrclib::shared(), &snurra_lrclib::finished, this, [this] {
		m_lyrics->setText(tr("Lyrics"));
		show_loading();
	});
#endif
	/* These three behind one where there is no room for them
	 * (fold_buttons). */
	m_folder_button = choose;
	m_more = new QPushButton(tr("More"), this);
	m_more->setObjectName(QStringLiteral("snurra-library-more"));
	QMenu *more = new QMenu(m_more);
	connect(more, &QMenu::aboutToShow, this, [this, more] {
		more->clear();
		/* Rows a finger can hit, only where there is one: under a mouse,
		 * folded by a narrow window, they were twice the height of every
		 * other menu (a 640 px library on the desktop, 2026-12-24). */
		more->setStyleSheet(m_touch ? QStringLiteral("QMenu::item { padding: 10px 24px; }") : QString());
		qCDebug(library_log, "\"More\" opened, its rows %s", m_touch ? "a finger's height" : "a mouse's");
		/* The views, where their buttons are folded away: the one shown
		 * ticked. */
		if (m_view_button[0] && !m_view_button[0]->isVisible()) {
			for (QToolButton *one : m_view_button) {
				QAction *line = more->addAction(one->text());
				line->setObjectName(one->objectName() + QStringLiteral("-line"));
				line->setCheckable(true);
				line->setChecked(one->isChecked());
				connect(line, &QAction::triggered, one, &QToolButton::click);
			}
			more->addSeparator();
		}
		/* The crates, where they too were folded. */
		if (m_crates && m_crates->isHidden()) {
			more->addMenu(m_crates->findChild<QMenu *>())->setObjectName(QStringLiteral("snurra-crates-line"));
			more->addSeparator();
		}
		for (QPushButton *one : { m_folder_button, m_find, m_identify, m_lyrics }) {
			if (!one) continue;
			if (one == m_identify && !snurra_fingerprints_available()) continue;
			QAction *line = more->addAction(one->text());
			line->setObjectName(one->objectName() + QStringLiteral("-line"));
			line->setEnabled(one->isEnabled());
			connect(line, &QAction::triggered, one, &QPushButton::click);
		}
		more->addSeparator();
		add_related_menu(more);
		add_zoom_menu(more);
		if (on_more) {
			more->addSeparator();
			on_more(*more);
		}
	});
	snurra_attach_menu(m_more, more);
	top->addWidget(m_more);
	fold_buttons();
	/* The three ways to show them, before the search. */
	QButtonGroup *views = new QButtonGroup(this);
	const struct {
		view_t view;
		const char *text;
		const char *name;
		const char *tip;
	} kinds[] = {
		{ list_view, QT_TR_NOOP("List"), "snurra-view-list", QT_TR_NOOP("Every tune in a row of its own (Ctrl+1)") },
		{ folder_view, QT_TR_NOOP("Folders"), "snurra-view-folders",
		  QT_TR_NOOP("A folder at a time: double-click one to go in, Backspace or the arrow to come out (Ctrl+2)") },
		{ tree_view, QT_TR_NOOP("Tree"), "snurra-view-tree", QT_TR_NOOP("The folders as a tree, each opened in place (Ctrl+3)") },
	};
	for (const auto &kind : kinds) {
		QToolButton *one = new QToolButton(this);
		one->setText(tr(kind.text));
		one->setObjectName(QLatin1String(kind.name));
		one->setToolTip(tr(kind.tip));
		one->setCheckable(true);
		one->setAutoRaise(true);
		views->addButton(one, int(kind.view));
		top->insertWidget(int(kind.view), one);
		m_view_button[kind.view] = one;
		QShortcut *key = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key(Qt::Key_1 + int(kind.view))), this);
		key->setContext(Qt::WidgetWithChildrenShortcut);
		const view_t view = kind.view;
		connect(key, &QShortcut::activated, this, [this, view] { set_view(view, true); });
	}
	connect(views, &QButtonGroup::idClicked, this, [this](int id) { set_view(view_t(id), true); });
	fold_buttons();

	/* folder_view's way out, and where it is. */
	m_folder_bar = new QWidget(this);
	m_folder_bar->setObjectName(QStringLiteral("snurra-folder-bar"));
	QHBoxLayout *bar = new QHBoxLayout(m_folder_bar);
	bar->setContentsMargins(0, 0, 0, 0);
	/* A button that reads as one, its word beside the parent-folder
	 * icon: a small flat arrow was not seen as the way back (the holder,
	 * 2026-12-13: "the folder view has no back entry/button?"). */
	m_up = new QToolButton(m_folder_bar);
	m_up->setObjectName(QStringLiteral("snurra-folder-up"));
	m_up->setIcon(style()->standardIcon(QStyle::SP_FileDialogToParent));
	m_up->setText(tr("Up"));
	m_up->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_up->setAccessibleName(tr("Out of this folder"));
	m_up->setToolTip(tr("Out of this folder, or this playlist (Backspace, or Back)"));
	connect(m_up, &QToolButton::clicked, this, &snurra_library::go_back);
	m_where = new QLabel(m_folder_bar);
	m_where->setObjectName(QStringLiteral("snurra-folder-where"));
	m_where->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	bar->addWidget(m_up);
	bar->addWidget(m_where, 1);
	m_folder_bar->hide();
	/* Under the list, the tunes that mix with the one chosen
	 * (#related-pane), the height between them dragged. */
	m_split = new QSplitter(Qt::Vertical, this);
	m_split->setObjectName(QStringLiteral("snurra-library-split"));
	m_split->setChildrenCollapsible(false);
	m_split->addWidget(m_view);
	m_related = new library_related_pane(m_split);
	m_related->setObjectName(QStringLiteral("snurra-library-related"));
	{
		QVBoxLayout *pane = new QVBoxLayout(m_related);
		pane->setSizeConstraint(QLayout::SetNoConstraint);
		pane->setContentsMargins(0, 0, 0, 0);
		pane->setSpacing(2);
		m_related_title = new QLabel(m_related);
		m_related_title->setObjectName(QStringLiteral("snurra-related-title"));
		m_related_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		m_related_list = new library_related_list(this, m_related);
		m_related_list->setObjectName(QStringLiteral("snurra-related-list"));
		m_related_list->setAccessibleName(tr("Related tunes"));
		m_related_list->horizontalHeader()->setAccessibleName(tr("Columns of the related tunes"));
		m_related_list->setHorizontalHeaderLabels({ tr("Name"), tr("BPM"), tr("Key") });
		m_related_list->verticalHeader()->hide();
		m_related_list->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);   /* as the list's */
		m_related_list->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
		for (int at : { 1, 2 }) m_related_list->horizontalHeader()->setSectionResizeMode(at, QHeaderView::ResizeToContents);
		m_related_list->setShowGrid(false);
		/* Tab goes on past it, as past the list; the arrows go along it. */
		m_related_list->setTabKeyNavigation(false);
		m_related_list->setWordWrap(false);
		m_related_list->setSelectionBehavior(QAbstractItemView::SelectRows);
		m_related_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
		m_related_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
		m_related_list->setDragEnabled(true);
		m_related_list->setDragDropMode(QAbstractItemView::DragOnly);
		m_related_list->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
		m_related_list->setContextMenuPolicy(Qt::CustomContextMenu);
		pane->addWidget(m_related_title);
		pane->addWidget(m_related_list, 1);
	}
	m_split->addWidget(m_related);
	m_split->setStretchFactor(0, 1);
	m_split->setStretchFactor(1, 0);
	m_split->installEventFilter(new related_room_watch(m_split, [this] { place_related(); }));
	m_split->handle(1)->setAccessibleName(tr("Between the list and the related tunes, dragged"));
	/* Asked to play as the list's are: the deck view loads a deck. */
	connect(m_related_list, &QAbstractItemView::activated, this, [this](const QModelIndex &at) {
		const QString path = at.siblingAtColumn(0).data(Qt::UserRole).toString();
		qCDebug(library_log, "%s asked to play from the related tunes", qUtf8Printable(path));
		if (!path.isEmpty()) emit play_requested(path);
	});
	connect(m_related_list, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
		QMenu menu(this);
		QAction *search = menu.addAction(tr("Search for these"));
		search->setObjectName(QStringLiteral("snurra-related-search"));
		search->setToolTip(tr("Their key and tempo as the search's words, to narrow further or keep as a smart playlist"));
		search->setEnabled(!m_related_words.isEmpty());
		connect(search, &QAction::triggered, this, [this] { m_search->setText(m_related_words); });
		menu.addSeparator();
		add_related_menu(&menu);
		snurra_exec_menu(&menu, this, m_related_list->viewport()->mapToGlobal(at));
	});
	m_related_timer = new QTimer(this);
	m_related_timer->setSingleShot(true);
	m_related_timer->setInterval(150);
	connect(m_related_timer, &QTimer::timeout, this, &snurra_library::relate);
	connect(m_view->selectionModel(), &QItemSelectionModel::currentChanged, this, &snurra_library::relate_soon);
	connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &snurra_library::relate_soon);
	connect(m_model, &QAbstractItemModel::dataChanged, this, &snurra_library::relate_soon);
	connect(m_model, &QAbstractItemModel::rowsInserted, this, &snurra_library::relate_soon);
	connect(m_model, &QAbstractItemModel::rowsRemoved, this, &snurra_library::relate_soon);
	connect(m_model, &QAbstractItemModel::modelReset, this, &snurra_library::relate_soon);
	{
		const QString kept = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(RELATED_KEY).toString();
		m_related_choice = kept == QLatin1String("shown") ? related_on : kept == QLatin1String("hidden") ? related_off : related_follow;
	}
	QVBoxLayout *column = new QVBoxLayout(this);
	column->addLayout(top);
	column->addWidget(m_folder_bar);
	column->addWidget(m_split, 1);
	column->addWidget(m_status);
	place_related();
	resize(640, 420);
	set_margins();

	connect(m_search, &QLineEdit::textChanged, this, &snurra_library::set_search);
	/* The search's own menu, and the words kept as a smart playlist. */
	m_search->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_search, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
		QMenu *menu = m_search->createStandardContextMenu();
		menu->setAttribute(Qt::WA_DeleteOnClose);
		menu->addSeparator();
		QAction *keep = menu->addAction(tr("Keep this search as a playlist..."));
		keep->setObjectName(QStringLiteral("snurra-keep-search-line"));
		keep->setEnabled(!m_search->text().trimmed().isEmpty());
		connect(keep, &QAction::triggered, this, &snurra_library::ask_keep_search);
		snurra_popup_menu(menu, m_search, m_search->mapToGlobal(at));
	});
	/* Down from the search into the list, as a file manager's and a
	 * browser's address bar have it: the search has the focus from the
	 * start, and the arrows did nothing there. qtkit's, where it was this
	 * list's own (qtkit 8668e03); Enter there still plays the first
	 * found, below. */
	qtkit_find_by_keys(m_search, m_view);
	/* Enter in the search plays what is first listed. */
	connect(m_search, &QLineEdit::returnPressed, this, [this] {
		const QString first = shown().value(0);
		if (!first.isEmpty()) emit play_requested(first);
	});
	/* A double-click, not `activated`: some styles activate on one click,
	 * and a click is for choosing what to drag. Enter is the view's own.
	 * A folder is entered (the tree opens it itself). */
	connect(m_view, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &index) {
		if (library_folders_model::is_folder(index)) {
			if (m_touch) return;   /* one tap has opened it (set_touch) */
			if (m_view_mode == folder_view) enter_folder(library_folders_model::folder_key(index));
			else m_view->setExpanded(index.siblingAtColumn(NAME), !m_view->isExpanded(index.siblingAtColumn(NAME)));
			return;
		}
		/* A track of a mix: that stretch of it alone. */
		if (library_folders_model::is_track(index)) {
			const QModelIndex track = index.siblingAtColumn(NAME);
			emit track_requested(track.data(PATH_ROLE).toString(), track.data(FROM_ROLE).toLongLong(), track.data(TO_ROLE).toLongLong());
			return;
		}
		const QString path = index.siblingAtColumn(NAME).data(PATH_ROLE).toString();
		if (!path.isEmpty()) emit play_requested(path);
	});
	connect(choose, &QPushButton::clicked, this, [this] {
		const QString chosen = snurra_existing_folder(this, tr("Music folder"), crate().isEmpty() ? m_folder : m_last_folder);
		if (!chosen.isEmpty()) set_folder(chosen, true);
	});
	/* The crates, one chosen in place of the folder, and back. */
	QPushButton *crates_button = new QPushButton(tr("Playlists"), this);
	crates_button->setObjectName(QStringLiteral("snurra-crates"));
	crates_button->setToolTip(tr("Lists of tunes made by hand, in the order you give them, kept in %1; right-click tunes to add them, drag them in the list to move them. "
	                                     "And searches kept by name, their tunes found again each time")
	                                  .arg(QDir::toNativeSeparators(crates_folder())));
	QMenu *crates_menu = new QMenu(crates_button);
	snurra_attach_menu(crates_button, crates_menu);
	connect(crates_menu, &QMenu::aboutToShow, this, [this, crates_menu] {
		crates_menu->clear();
		/* The folders' menus of the last time too: clear() takes only the
		 * lines, and each opening would leave another set behind. */
		qDeleteAll(crates_menu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
		if ((!crate().isEmpty() || !m_smart.isEmpty()) && !m_last_folder.isEmpty())
			connect(crates_menu->addAction(tr("Back to %1").arg(qtkit_plain_caption(shown_folder_name(m_last_folder)))), &QAction::triggered, this,
			        [this] { set_folder(m_last_folder, true); });
		/* The preparation list first, always there: made empty when first
		 * shown, its count beside it. */
		{
			const QString file = crate_file(prepare_crate());
			const int count = QFileInfo(file).isFile() ? int(snurra_playlist(file, 100000).size()) : 0;
			QAction *prepare_line = crates_menu->addAction(count > 0 ? tr("Prepare (%1)").arg(count) : tr("Prepare"));
			prepare_line->setObjectName(QStringLiteral("snurra-prepare-line"));
			prepare_line->setToolTip(tr("The tunes meant for the set, put in by Ctrl+P or Prepare on a right-click; those played stay, marked, until taken out"));
			prepare_line->setCheckable(true);
			prepare_line->setChecked(crate() == prepare_crate());
			connect(prepare_line, &QAction::triggered, this, [this, file] {
				if (!QFileInfo(file).isFile() && !add_to_crate(prepare_crate(), {})) {
					set_status(tr("The preparation list could not be written in %1").arg(QDir::toNativeSeparators(crates_folder())));
					return;
				}
				set_folder(file, true);
			});
			if (crate() == prepare_crate()) {
				int played = 0;
				for (const QString &path : snurra_playlist(file, 100000)) played += snurra_played_lately(snurra_played_at(path)) ? 1 : 0;
				QAction *out = crates_menu->addAction(tr("Take out those played (%1)").arg(played));
				out->setObjectName(QStringLiteral("snurra-take-out-played"));
				out->setToolTip(tr("Those played tonight taken out of the preparation list, the rest left in their order"));
				out->setEnabled(played > 0);
				connect(out, &QAction::triggered, this, [this] { take_out_played(prepare_crate()); });
			}
			crates_menu->addSeparator();
		}
		/* The person's, their folders as menus of their own. */
		fill_playlists(crates_menu, QString());
		const QStringList smarts = smart_playlists();
		QStringList own = crates();
		own.removeAll(prepare_crate());
		crates_menu->setToolTipsVisible(true);
		/* Where the playlists would be, above the line: under "New
		 * playlist..." it read as a word on that. */
		if (own.isEmpty() && smarts.isEmpty() && playlist_folders().isEmpty()) {
			QAction *none = crates_menu->addAction(m_touch ? tr("None yet: hold a tune, Add to playlist") : tr("None yet: right-click tunes, Add to playlist"));
			none->setObjectName(QStringLiteral("snurra-crates-none"));
			none->setEnabled(false);
		}
		crates_menu->addSeparator();
		connect(crates_menu->addAction(tr("New playlist...")), &QAction::triggered, this, [this] {
			snurra_ask_line(this, tr("New playlist"), tr("Its name:"), QString(), [this](const QString &name) {
				/* Opened, empty: what is dragged or added goes in. */
				if (name.trimmed().isEmpty()) return;
				if (add_to_crate(name, {})) set_folder(crate_file(name.trimmed()), true);
				else set_status(tr("No playlist called %1 could be made in %2").arg(name, QDir::toNativeSeparators(crates_folder())));
			});
		});
		QAction *new_folder = crates_menu->addAction(tr("New folder..."));
		new_folder->setObjectName(QStringLiteral("snurra-new-playlist-folder"));
		new_folder->setToolTip(tr("A folder to keep playlists in, as a crate of crates"));
		connect(new_folder, &QAction::triggered, this, [this] {
			snurra_ask_line(this, tr("New folder"), tr("Its name:"), QString(), [this](const QString &name) {
				if (!name.trimmed().isEmpty() && !make_playlist_folder(name.trimmed()))
					set_status(tr("No folder called %1 could be made in %2").arg(name.trimmed(), QDir::toNativeSeparators(crates_folder())));
			});
		});
		QAction *songs = crates_menu->addAction(tr("From a list of songs..."));
		songs->setObjectName(QStringLiteral("snurra-songs-from-list"));
		songs->setToolTip(tr("Which songs of a list you have, by name: Shazam's CSV, a playlist from elsewhere, or a text of \"Artist - Title\" lines -- and a playlist of them"));
		connect(songs, &QAction::triggered, this, [this] {
			const QString file = snurra_open_file_name(this, tr("A list of songs"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
			                                           tr("Lists of songs (*.csv *.txt *.tsv *.m3u *.m3u8);;All files (*)"));
			if (!file.isEmpty()) look_for_songs(file);
		});
		QAction *keep = crates_menu->addAction(tr("Keep this search as a playlist..."));
		keep->setObjectName(QStringLiteral("snurra-keep-search"));
		keep->setToolTip(tr("A smart playlist: the words in the search kept by a name, its tunes found again in the library each time it is shown"));
		keep->setEnabled(!m_search->text().trimmed().isEmpty());
		connect(keep, &QAction::triggered, this, &snurra_library::ask_keep_search);
		/* The one shown, renamed or removed. */
		const QString shown = !m_smart.isEmpty() ? m_smart : crate();
		if (!shown.isEmpty()) {
			crates_menu->addSeparator();
			if (!m_smart.isEmpty()) {
				QAction *edit = crates_menu->addAction(tr("Change the search of %1...").arg(qtkit_plain_caption(shown)));
				edit->setObjectName(QStringLiteral("snurra-edit-search"));
				connect(edit, &QAction::triggered, this, [this, shown] {
					snurra_ask_line(this, tr("The search of %1").arg(shown), tr("Its words:"), smart_search(shown), [this, shown](const QString &words) {
						if (!words.trimmed().isEmpty()) keep_search(shown, words);
					});
				});
			}
			/* Into a folder, or out of one to the top. */
			if (shown != prepare_crate() && (!playlist_folders().isEmpty() || !folder_part(shown).isEmpty())) {
				QMenu *move = crates_menu->addMenu(tr("Move %1 to").arg(qtkit_plain_caption(leaf_part(shown))));
				move->setObjectName(QStringLiteral("snurra-move-playlist"));
				QStringList places = playlist_folders();
				places.prepend(QString());
				for (const QString &place : places) {
					if (place == folder_part(shown)) continue;
					QAction *one = move->addAction(place.isEmpty() ? tr("The top") : qtkit_plain_caption(QString(place).replace(QLatin1Char('/'), QStringLiteral(" / "))));
					one->setObjectName(QStringLiteral("snurra-move-playlist-to-") + place);
					connect(one, &QAction::triggered, this, [this, shown, place] {
						if (!move_playlist(shown, place)) set_status(tr("%1 could not be moved: one there has its name").arg(leaf_part(shown)));
					});
				}
			}
			/* Written for others: the night's history as a tracklist to
			 * post, with its times, and any playlist so. */
			if (m_smart.isEmpty()) {
				QMenu *write = crates_menu->addMenu(tr("Write %1 as a tracklist").arg(qtkit_plain_caption(leaf_part(shown))));
				write->setObjectName(QStringLiteral("snurra-write-tracklist"));
				write->setToolTipsVisible(true);
				const struct {
					tracklist_t kind;
					const char *text, *object, *tip;
				} kinds[] = {
					{ tracklist_text, QT_TR_NOOP("Text, with the times..."), "snurra-tracklist-text", QT_TR_NOOP("A line a tune: when it started, from the first, its artist and title -- to post") },
					{ tracklist_csv, QT_TR_NOOP("CSV, for a spreadsheet..."), "snurra-tracklist-csv", QT_TR_NOOP("Number, time started, from the start, artist, title and file") },
					{ tracklist_m3u8, QT_TR_NOOP("Playlist (.m3u8)..."), "snurra-tracklist-m3u8", QT_TR_NOOP("For other programs, its names and times kept") },
				};
				for (const auto &one : kinds) {
					QAction *line = write->addAction(tr(one.text));
					line->setObjectName(QLatin1String(one.object));
					line->setToolTip(tr(one.tip));
					const tracklist_t kind = one.kind;
					connect(line, &QAction::triggered, this, [this, shown, kind] { ask_write_tracklist(shown, kind); });
				}
			}
			QAction *rename = crates_menu->addAction(tr("Rename %1...").arg(qtkit_plain_caption(leaf_part(shown))));
			rename->setObjectName(QStringLiteral("snurra-rename-playlist"));
			connect(rename, &QAction::triggered, this, [this, shown] { ask_rename_playlist(shown); });
			QAction *remove = crates_menu->addAction(tr("Remove %1...").arg(qtkit_plain_caption(leaf_part(shown))));
			remove->setObjectName(QStringLiteral("snurra-remove-playlist"));
			connect(remove, &QAction::triggered, this, [this, shown] { ask_remove_playlist(shown); });
		}
	});
	top->insertWidget(top->indexOf(choose) + 1, crates_button);
	crates_menu->setTitle(crates_button->text());
	m_crates = crates_button;
	fold_buttons();
	tab_in_order();

	on_dropped_nowhere = [](const QStringList &paths, const QPoint &) {
		/* A new snurra opens where the pointer is (main.cpp), so there. */
		QProcess::startDetached(QCoreApplication::applicationFilePath(), paths);
	};
#ifndef Q_OS_ANDROID
	/* Typing finds; on a phone the focus would raise the keyboard over
	 * half the screen before anything is asked. */
	m_search->setFocus();
#endif
	{
		bool number = false;
		const int kept_zoom = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(ZOOM_KEY).toInt(&number);
		if (number && kept_zoom >= ZOOM_STEPS[0] && kept_zoom <= ZOOM_STEPS[std::size(ZOOM_STEPS) - 1]) {
			m_zoom = kept_zoom;
			m_zoom_chosen = true;
			apply_zoom();
		}
	}
	const QString kept_view = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(VIEW_KEY).toString();
	set_view(kept_view == QLatin1String("folders") ? folder_view : kept_view == QLatin1String("tree") ? tree_view : list_view);
	set_folder(folder.isEmpty() ? default_folder() : folder);
}

void snurra_library::set_view(view_t view, bool remember) {
	if (remember)
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra"))
		        .setValue(VIEW_KEY, view == folder_view ? QStringLiteral("folders") : view == tree_view ? QStringLiteral("tree") : QStringLiteral("list"));
	m_view_button[view]->setChecked(true);
	if (view == m_view_mode && m_folders->flat() == (view == list_view)) return;
	/* The tune chosen stays chosen, and in a folder entered, its own. */
	const QString was = current();
	m_view_mode = view;
	m_view->setRootIsDecorated(view == tree_view || m_mixes);
	m_view->setItemsExpandable(view == tree_view || m_mixes);
	m_view->setExpandsOnDoubleClick(false);   /* a double click on a mix loads it */
	m_folders->set_flat(view == list_view);   /* remade: show_open() */
	if (view == folder_view && !was.isEmpty() && m_items.contains(was)) {
		/* Into the folder the chosen tune is in. */
		const QModelIndex tune = m_folders->mapFromSource(m_filter->mapFromSource(m_items.value(was)->index()));
		QStringList names;
		for (QModelIndex up = tune.parent(); up.isValid(); up = up.parent()) names.prepend(up.data().toString());
		m_open = names.join(QLatin1Char('/'));
	}
	m_keep_current = was;
	show_open();
	say();
}

/* The folder entered, the tree's folders opened, the row chosen: as they
 * were before the rows were remade, as far as they are still there. */
void snurra_library::show_open(bool reveal) {
	if (!m_folder_bar) return;   /* still being made */
	if (m_view_mode == folder_view) {
		QModelIndex root = m_folders->folder_index(m_open);
		/* Gone -- a search leaving nothing in it: the nearest still there. */
		while (!m_open.isEmpty() && !root.isValid()) {
			m_open = m_open.contains(QLatin1Char('/')) ? m_open.section(QLatin1Char('/'), 0, -2) : QString();
			root = m_folders->folder_index(m_open);
		}
		m_view->setRootIndex(root);
	} else {
		m_view->setRootIndex(QModelIndex());
	}
	if (m_view_mode == tree_view) {
		const QStringList opened = m_opened;
		for (const QString &key : opened) m_view->expand(m_folders->folder_index(key));
	}
	for (const QString &path : QStringList(m_opened_mixes))
		if (QStandardItem *mix = m_items.value(path)) m_view->expand(m_folders->mapFromSource(m_filter->mapFromSource(mix->index())));
	show_where();
	QModelIndex keep;
	/* A tune first: its path starts with "/" as a folder's mark does, and
	 * was taken for a folder -- the tune chosen lost at every remaking. */
	if (QStandardItem *item = m_items.value(m_keep_current)) keep = m_folders->mapFromSource(m_filter->mapFromSource(item->index()));
	else if (m_keep_current.startsWith(QLatin1Char('/'))) keep = m_folders->folder_index(m_keep_current.mid(1));
	if (keep.isValid() && (m_view_mode != folder_view || keep.parent() == m_view->rootIndex())) {
		m_view->selectionModel()->setCurrentIndex(keep, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
		/* The others chosen with it, as they were. */
		for (const QString &path : std::as_const(m_keep_chosen))
			if (QStandardItem *item = m_items.value(path); item && path != m_keep_current) {
				const QModelIndex one = m_folders->mapFromSource(m_filter->mapFromSource(item->index()));
				if (one.isValid() && (m_view_mode != folder_view || one.parent() == m_view->rootIndex()))
					m_view->selectionModel()->select(one, QItemSelectionModel::Select | QItemSelectionModel::Rows);
			}
		if (reveal) m_view->scrollTo(keep);
	}
	m_keep_chosen.clear();
}

/* The line over the list: the way up, and where it is. */
void snurra_library::show_where() {
	if (!m_folder_bar) return;   /* still being made */
	const bool listed = !crate().isEmpty() || !m_smart.isEmpty();
	m_up->setEnabled(!m_open.isEmpty() || (listed && !m_last_folder.isEmpty()));
	/* At the top there is nowhere up to go, and a phone's list has better
	 * use for the line. */
	m_folder_bar->setVisible((m_view_mode == folder_view || listed) && (!m_touch || m_up->isEnabled()));
	/* A smart playlist with its words: what it holds is what they say. */
	/* A playlist in a folder under the folder's name, as a path is. */
	const QString top = !m_smart.isEmpty() ? tr("%1: %2").arg(QString(m_smart).replace(QLatin1Char('/'), QStringLiteral(" / ")), smart_search(m_smart))
	                    : crate().isEmpty() ? shown_folder_name(m_folder)
	                                        : QString(crate()).replace(QLatin1Char('/'), QStringLiteral(" / "));
	m_where->setText(m_open.isEmpty() ? top : top + QStringLiteral(" / ") + QString(m_open).replace(QLatin1Char('/'), QStringLiteral(" / ")));
	m_where->setToolTip(m_where->text());
}

void snurra_library::enter_folder(const QString &names) {
	if (m_view_mode != folder_view || !m_folders->folder_index(names).isValid()) return;
	m_keep_current.clear();
	m_open = names;
	show_open();
	/* The first row chosen, so the keys go on from there. */
	if (m_folders->rowCount(m_view->rootIndex()) > 0) {
		const QModelIndex first = m_folders->index(0, NAME, m_view->rootIndex());
		m_view->selectionModel()->setCurrentIndex(first, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
	}
	say();
}

bool snurra_library::show_tune(const QString &path) {
	QStandardItem *item = m_items.value(path);
	auto shown = [&] { return item ? m_folders->mapFromSource(m_filter->mapFromSource(item->index())) : QModelIndex(); };
	if (item && !shown().isValid()) {
		set_search(QString());
		item = m_items.value(path);
	}
	const QModelIndex at = shown();
	if (!at.isValid()) {
		qCInfo(library_log, "%s is asked for and is not in the list", qUtf8Printable(path));
		set_status(tr("%1 is not in the list shown here").arg(snurra_title_of(path)));
		return false;
	}
	if (m_view_mode == folder_view) m_open = at.parent().isValid() ? library_folders_model::folder_key(at.parent()) : QString();
	m_keep_current = path;
	show_open();
	say();
	return true;
}

bool snurra_library::go_back() {
	if (!isVisible()) return false;
	if (m_view_mode == folder_view && !m_open.isEmpty()) {
		leave_folder();
		return true;
	}
	/* A crate's top: back to the folder it was opened from, as its menu's
	 * "Back to" -- a greyed Up there left the crate looking like a dead
	 * end (2026-12-13). */
	if ((!crate().isEmpty() || !m_smart.isEmpty()) && !m_last_folder.isEmpty()) {
		set_folder(m_last_folder, true);
		return true;
	}
	return false;
}

void snurra_library::leave_folder() {
	if (m_view_mode != folder_view || m_open.isEmpty()) return;
	/* Back out onto the folder come out of, chosen. */
	m_keep_current = QStringLiteral("/") + m_open;
	m_open = m_open.contains(QLatin1Char('/')) ? m_open.section(QLatin1Char('/'), 0, -2) : QString();
	show_open();
	say();
}

void snurra_library::add_under_list(QWidget *widget) {
	QBoxLayout *column = qobject_cast<QBoxLayout *>(layout());
	if (column) column->insertWidget(column->indexOf(m_status), widget);
}

snurra_library::~snurra_library() {
#ifdef CONFIG_SNURRA_KNOWN
	stop_finding_tunes();
#endif
	stop_identify();
	stop_lookup();
	stop_tempos();
	stop_scan();
	/* Its widgets go while it is whole: left to QWidget's destructor, they
	 * went after this one's members, and what they said as they went -- a
	 * header's section resized -- ran this one's slots and event filters
	 * on what was by then a QWidget alone (UBSan, 2026-12-21). And first
	 * nothing of theirs reaches it at all: deleted, the list's events as
	 * it went still came to the filter, which asked the half-gone list. */
	if (m_view) {
		m_view->viewport()->removeEventFilter(this);
		m_view->header()->viewport()->removeEventFilter(this);
		m_view->header()->disconnect(this);
		if (m_view->selectionModel()) m_view->selectionModel()->disconnect(this);
		m_view->disconnect(this);
	}
	if (m_search) {
		m_search->removeEventFilter(this);
		m_search->disconnect(this);
	}
	if (m_related_timer) m_related_timer->stop();
	for (QWidget *child : findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) delete child;
	m_view = nullptr;
	m_related = nullptr;
	m_related_list = nullptr;
	m_related_title = nullptr;
	m_search = nullptr;
}

void snurra_library::set_folder(const QString &asked, bool remember) {
	/* A smart playlist: its words over the library's folder, the one come
	 * from -- not kept in its file, so a folder chosen later is the one
	 * it finds its tunes in. */
	const QString smart = smart_name_of(asked);
	QString folder = asked;
	if (!smart.isEmpty()) {
		if (!QFileInfo(m_last_folder).isDir()) {
			const QString before = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(BEFORE_CRATE_KEY).toString();
			const QString music = snurra_music_folder();
			m_last_folder = QFileInfo(before).isDir() ? before : QFileInfo(music).isDir() ? music : QDir::homePath();
		}
		folder = m_last_folder;
	}
	const bool same = QDir(folder).absolutePath() == m_folder && QFileInfo(m_folder).isDir() && !m_scanning && m_model->rowCount() > 0;
	const bool smart_changed = smart != m_smart;
	m_smart = smart;
	if (!smart.isEmpty())
		qCInfo(library_log, "smart playlist %s shown over %s, its search \"%s\"%s", qUtf8Printable(smart), qUtf8Printable(folder), qUtf8Printable(smart_search(smart)),
		       same ? ", the folder's list kept" : "");
	else if (smart_changed)
		qCInfo(library_log, "smart playlist taken away: %s shown whole%s", qUtf8Printable(folder), same ? ", its list kept" : "");
	if (remember) {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.setValue(FOLDER_KEY, smart.isEmpty() ? QDir(folder).absolutePath() : smart_file(smart));
		if (!smart.isEmpty() || !QFileInfo(folder).isDir()) kept.setValue(BEFORE_CRATE_KEY, m_last_folder);
	}
	/* The folder listed already, a smart playlist shown over it or taken
	 * away: only filtered again, not read again. */
	if (same && (smart_changed || !smart.isEmpty())) {
		m_folders->hold();
		m_filter->set_kept(smart_search(smart));
		sort_now();
		m_folders->release();
		show_open();
		say();
		return;
	}
	stop_tempos();
	stop_scan();
	/* Another top folder: from its top, nothing open. */
	if (QDir(folder).absolutePath() != m_folder) {
		m_open.clear();
		m_opened.clear();
	}
	m_folder = QDir(folder).absolutePath();
	if (QFileInfo(m_folder).isDir()) {
		m_last_folder = m_folder;
	} else if (m_last_folder.isEmpty()) {
		/* Started in a crate: the folder it was opened from, else the
		 * music folder -- without one the crate had no way back, its
		 * menu no "Back to" and Up greyed (seen 2026-12-13). */
		const QString before = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(BEFORE_CRATE_KEY).toString();
		const QString music = snurra_music_folder();
		m_last_folder = QFileInfo(before).isDir() ? before : QFileInfo(music).isDir() ? music : QDir::homePath();
	}
	/* A playlist is a list, in its own order, whichever way the folders
	 * are shown: they as they were once out of it. */
	const bool list = !crate().isEmpty();
	m_view->viewport()->setAcceptDrops(list);
	if (list && m_view_before < 0) {
		m_view_before = m_view_mode;
		set_view(list_view);
		m_view->sortByColumn(FOLDER, Qt::AscendingOrder);
	} else if (!list && m_view_before >= 0) {
		const view_t before = view_t(m_view_before);
		m_view_before = -1;
		set_view(before);
	}
	m_model->removeRows(0, m_model->rowCount());
	m_items.clear();
	m_filter->set_kept(smart_search(smart));
	for (const std::vector<snurra_library_entry> &entries : std::as_const(m_entries)) add_entries(entries);
	scan();
	/* Its name over the list from the start: no remaking of the rows
	 * shows it where they only come in (a smart playlist started in had
	 * no way up). */
	show_where();
	emit folder_changed(m_folder);
}

QString snurra_library::crates_folder() {
	return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/snurra/crates");
}

QStringList snurra_library::crates() {
	return playlists_named(QStringLiteral("m3u8"));
}

QString snurra_library::crate_file(const QString &name) {
	return crates_folder() + QLatin1Char('/') + name + QStringLiteral(".m3u8");
}

QString snurra_library::crate() const {
	return QFileInfo(m_folder).isFile() ? playlist_name_of(m_folder, QStringLiteral("m3u8")) : QString();
}

QStringList snurra_library::smart_playlists() {
	return playlists_named(SMART_SUFFIX);
}

QString snurra_library::smart_file(const QString &name) {
	return crates_folder() + QLatin1Char('/') + name + QLatin1Char('.') + SMART_SUFFIX;
}

/*
 * A smart playlist's file: {"snurra_search": 1, "search": "..."}, JSON so
 * that more -- a sort, a most to list -- can come under its own words, and
 * a reader passes over what it does not know. No folder: the library's is
 * followed (set_folder).
 */
QString snurra_library::smart_search(const QString &name) {
	if (name.isEmpty()) return QString();
	QFile in(smart_file(name));
	if (!in.open(QIODevice::ReadOnly) || in.size() > 65536) return QString();
	return QJsonDocument::fromJson(in.readAll()).object().value(QLatin1String("search")).toString();
}

bool snurra_library::keep_search(const QString &asked, const QString &search) {
	const QString name = asked.trimmed();
	if (!fit_for_a_playlist(name) || search.trimmed().isEmpty() || QFileInfo(crate_file(name)).exists()) {
		qCInfo(library_log, "search \"%s\" not kept as \"%s\": %s", qUtf8Printable(search), qUtf8Printable(name),
		       !fit_for_a_playlist(name) ? "no name a file can have" : search.trimmed().isEmpty() ? "nothing searched" : "a playlist has the name");
		return false;
	}
	QDir().mkpath(QFileInfo(smart_file(name)).absolutePath());
	QSaveFile out(smart_file(name));
	const QByteArray bytes = QJsonDocument(QJsonObject{ { "snurra_search", 1 }, { "search", search.trimmed() } }).toJson();
	if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
		qCWarning(library_log, "smart playlist %s could not be written in %s: %s", qUtf8Printable(name), qUtf8Printable(crates_folder()), qUtf8Printable(out.errorString()));
		return false;
	}
	qCInfo(library_log, "search \"%s\" kept as the smart playlist %s", qUtf8Printable(search.trimmed()), qUtf8Printable(name));
	if (m_smart == name) set_folder(smart_file(name));
	emit playlists_changed();
	return true;
}

bool snurra_library::rename_playlist(const QString &name, const QString &asked) {
	/* A new name, in the folder it is in. */
	const QString to = fit_for_a_file(asked.trimmed()) ? joined(folder_part(name), asked.trimmed()) : QString();
	const bool smart = QFileInfo(smart_file(name)).isFile();
	const QString from = smart ? smart_file(name) : crate_file(name);
	const QString into = smart ? smart_file(to) : crate_file(to);
	if (!QFileInfo(from).isFile() || to.isEmpty() || to == name || QFileInfo(crate_file(to)).exists() || QFileInfo(smart_file(to)).exists()) {
		qCInfo(library_log, "playlist %s not renamed %s: %s", qUtf8Printable(name), qUtf8Printable(to),
		       !QFileInfo(from).isFile() ? "there is none so called" : to.isEmpty() ? "no name a file can have" : "the name is taken");
		return false;
	}
	if (!QFile::rename(from, into)) {
		qCWarning(library_log, "playlist %s could not be renamed %s in %s", qUtf8Printable(name), qUtf8Printable(to), qUtf8Printable(crates_folder()));
		return false;
	}
	qCInfo(library_log, "%s %s renamed %s", smart ? "smart playlist" : "playlist", qUtf8Printable(name), qUtf8Printable(to));
	/* Shown, or the one to start with: the new name's. A playlist shown
	 * was asked for by crate(), which the file renamed no longer answers,
	 * so it stayed shown under its old name (2026-12-25). */
	playlists_moved(QDir::cleanPath(from), QDir::cleanPath(into));
	emit playlists_changed();
	return true;
}

bool snurra_library::remove_playlist(const QString &name) {
	const bool smart = QFileInfo(smart_file(name)).isFile();
	const QString file = smart ? smart_file(name) : crate_file(name);
	if (name.isEmpty() || !QFileInfo(file).isFile() || !QFile::remove(file)) {
		qCInfo(library_log, "playlist %s not removed: %s", qUtf8Printable(name), QFileInfo(file).isFile() ? "its file could not be removed" : "there is none so called");
		return false;
	}
	qCInfo(library_log, "%s %s removed", smart ? "smart playlist" : "playlist", qUtf8Printable(name));
	if ((smart && m_smart == name) || (!smart && crate() == name)) set_folder(m_last_folder, true);
	emit playlists_changed();
	return true;
}

QStringList snurra_library::playlist_folders() {
	QStringList names;
	const QString root = QDir::cleanPath(crates_folder()) + QLatin1Char('/');
	QDirIterator it(crates_folder(), QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString name = QDir::cleanPath(it.next()).mid(root.size());
		if (fit_for_a_playlist(name)) names << name;
	}
	snurra_name_order counting;
	std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) { return counting.compare(a, b) < 0; });
	return names;
}

bool snurra_library::make_playlist_folder(const QString &asked) {
	const QString name = asked.trimmed();
	const QString path = crates_folder() + QLatin1Char('/') + name;
	if (!fit_for_a_playlist(name) || QFileInfo::exists(path) || !QDir().mkpath(path)) {
		qCInfo(library_log, "no folder of playlists %s made in %s: %s", qUtf8Printable(name), qUtf8Printable(crates_folder()),
		       !fit_for_a_playlist(name) ? "no name a folder can have" : QFileInfo::exists(path) ? "it is there already" : "the folder could not be made");
		return false;
	}
	qCInfo(library_log, "folder of playlists %s made", qUtf8Printable(name));
	emit playlists_changed();
	return true;
}

void snurra_library::playlists_moved(const QString &from, const QString &to) {
	const auto moved = [&](const QString &path) -> QString {
		const QString clean = QDir::cleanPath(path);
		if (clean == from) return to;
		if (clean.startsWith(from + QLatin1Char('/'))) return to + clean.mid(from.size());
		return QString();
	};
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (const QString now = moved(kept.value(FOLDER_KEY).toString()); !now.isEmpty()) {
		qCDebug(library_log, "the playlist to start in moved with it, to %s", qUtf8Printable(now));
		kept.setValue(FOLDER_KEY, now);
	}
	/* By its name, not crate(): the file is no longer where it was. */
	const QString shown = !m_smart.isEmpty() ? smart_file(m_smart) : !playlist_name_of(m_folder, QStringLiteral("m3u8")).isEmpty() ? m_folder : QString();
	if (const QString now = shown.isEmpty() ? QString() : moved(shown); !now.isEmpty()) set_folder(now);
}

bool snurra_library::rename_playlist_folder(const QString &name, const QString &asked) {
	const QString to = joined(folder_part(name), asked.trimmed());
	const QString from_path = QDir::cleanPath(crates_folder() + QLatin1Char('/') + name);
	const QString to_path = QDir::cleanPath(crates_folder() + QLatin1Char('/') + to);
	if (name.isEmpty() || !fit_for_a_playlist(name) || !QFileInfo(from_path).isDir() || !fit_for_a_file(asked.trimmed()) || QFileInfo::exists(to_path)
	    || !QDir().rename(from_path, to_path)) {
		qCInfo(library_log, "folder of playlists %s not renamed %s: %s", qUtf8Printable(name), qUtf8Printable(asked.trimmed()),
		       !QFileInfo(from_path).isDir() ? "there is none so called"
		       : !fit_for_a_file(asked.trimmed()) ? "no name a folder can have"
		       : QFileInfo::exists(to_path)       ? "the name is taken"
		                                          : "it could not be renamed");
		return false;
	}
	qCInfo(library_log, "folder of playlists %s renamed %s", qUtf8Printable(name), qUtf8Printable(to));
	playlists_moved(from_path, to_path);
	emit playlists_changed();
	return true;
}

bool snurra_library::remove_playlist_folder(const QString &name) {
	const QString path = QDir::cleanPath(crates_folder() + QLatin1Char('/') + name);
	const QString above = QFileInfo(path).absolutePath();
	if (name.isEmpty() || !fit_for_a_playlist(name) || !QFileInfo(path).isDir()) {
		qCInfo(library_log, "folder of playlists %s not removed: there is none so called", qUtf8Printable(name));
		return false;
	}
	/* What is in it goes up a folder, none written over: refused whole
	 * where a name there is taken, so nothing is half moved. */
	const QFileInfoList inside = QDir(path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
	for (const QFileInfo &one : inside)
		if (QFileInfo::exists(above + QLatin1Char('/') + one.fileName())) {
			qCInfo(library_log, "folder of playlists %s not removed: %s is in the folder above it already", qUtf8Printable(name), qUtf8Printable(one.fileName()));
			return false;
		}
	for (const QFileInfo &one : inside) {
		const QString to = above + QLatin1Char('/') + one.fileName();
		if (!QDir().rename(one.absoluteFilePath(), to)) {
			qCWarning(library_log, "%s could not be moved out of the folder of playlists %s", qUtf8Printable(one.fileName()), qUtf8Printable(name));
			return false;
		}
		playlists_moved(QDir::cleanPath(one.absoluteFilePath()), QDir::cleanPath(to));
	}
	if (!QDir().rmdir(path)) {
		qCWarning(library_log, "the folder of playlists %s was emptied and could not be removed", qUtf8Printable(name));
		return false;
	}
	qCInfo(library_log, "folder of playlists %s removed, its %d lists and folders moved up a folder", qUtf8Printable(name), int(inside.size()));
	emit playlists_changed();
	return true;
}

bool snurra_library::move_playlist(const QString &name, const QString &folder) {
	const bool smart = QFileInfo(smart_file(name)).isFile();
	const QString from = smart ? smart_file(name) : crate_file(name);
	const QString to_name = joined(folder, leaf_part(name));
	const QString to = smart ? smart_file(to_name) : crate_file(to_name);
	if (!QFileInfo(from).isFile() || (!folder.isEmpty() && (!fit_for_a_playlist(folder) || !QFileInfo(crates_folder() + QLatin1Char('/') + folder).isDir()))
	    || QFileInfo::exists(crate_file(to_name)) || QFileInfo::exists(smart_file(to_name)) || !QFile::rename(from, to)) {
		qCInfo(library_log, "playlist %s not moved into %s: %s", qUtf8Printable(name), folder.isEmpty() ? "the top" : qUtf8Printable(folder),
		       !QFileInfo(from).isFile() ? "there is none so called"
		       : QFileInfo::exists(crate_file(to_name)) || QFileInfo::exists(smart_file(to_name)) ? "one there has its name"
		                                                                                         : "no such folder, or it could not be moved");
		return false;
	}
	qCInfo(library_log, "playlist %s moved into %s", qUtf8Printable(name), folder.isEmpty() ? "the top" : qUtf8Printable(folder));
	playlists_moved(QDir::cleanPath(from), QDir::cleanPath(to));
	emit playlists_changed();
	return true;
}

void snurra_library::fill_playlists(QMenu *menu, const QString &folder) {
	const QString here = folder.isEmpty() ? QString() : folder + QLatin1Char('/');
	auto in_here = [&](const QString &name) { return name.startsWith(here) && !name.mid(here.size()).contains(QLatin1Char('/')); };
	for (const QString &under : playlist_folders()) {
		if (!in_here(under)) continue;
		QMenu *sub = menu->addMenu(qtkit_plain_caption(leaf_part(under)));
		sub->setObjectName(QStringLiteral("snurra-playlist-folder-") + under);
		sub->setToolTipsVisible(true);
		/* A folder's sign, so a folder reads as one beside the lists. */
		sub->setIcon(style()->standardIcon(QStyle::SP_DirIcon));
		fill_playlists(sub, under);
		if (!sub->isEmpty()) sub->addSeparator();
		QAction *make = sub->addAction(tr("New playlist here..."));
		make->setObjectName(QStringLiteral("snurra-new-playlist-in-") + under);
		connect(make, &QAction::triggered, this, [this, under] {
			snurra_ask_line(this, tr("New playlist in %1").arg(leaf_part(under)), tr("Its name:"), QString(), [this, under](const QString &name) {
				if (!fit_for_a_file(name.trimmed())) return;
				const QString whole = joined(under, name.trimmed());
				if (add_to_crate(whole, {})) set_folder(crate_file(whole), true);
				else set_status(tr("No playlist called %1 could be made in %2").arg(name.trimmed(), leaf_part(under)));
			});
		});
		QAction *inner = sub->addAction(tr("New folder here..."));
		inner->setObjectName(QStringLiteral("snurra-new-folder-in-") + under);
		connect(inner, &QAction::triggered, this, [this, under] {
			snurra_ask_line(this, tr("New folder in %1").arg(leaf_part(under)), tr("Its name:"), QString(), [this, under](const QString &name) {
				if (fit_for_a_file(name.trimmed()) && !make_playlist_folder(joined(under, name.trimmed())))
					set_status(tr("No folder called %1 could be made in %2").arg(name.trimmed(), leaf_part(under)));
			});
		});
		QAction *rename = sub->addAction(tr("Rename the folder %1...").arg(qtkit_plain_caption(leaf_part(under))));
		rename->setObjectName(QStringLiteral("snurra-rename-folder-") + under);
		connect(rename, &QAction::triggered, this, [this, under] {
			snurra_ask_line(this, tr("Rename %1").arg(leaf_part(under)), tr("Its new name:"), leaf_part(under), [this, under](const QString &to) {
				if (to.trimmed().isEmpty() || to.trimmed() == leaf_part(under)) return;
				if (!rename_playlist_folder(under, to)) set_status(tr("%1 could not be renamed %2: the name is taken, or no folder can have it").arg(leaf_part(under), to.trimmed()));
			});
		});
		QAction *remove = sub->addAction(tr("Remove the folder %1...").arg(qtkit_plain_caption(leaf_part(under))));
		remove->setObjectName(QStringLiteral("snurra-remove-folder-") + under);
		connect(remove, &QAction::triggered, this, [this, under] {
			QMessageBox *box = new QMessageBox(QMessageBox::Question, tr("Remove %1").arg(leaf_part(under)),
			                                   tr("Remove the folder %1? The playlists in it go up into the folder above, none lost.").arg(leaf_part(under)),
			                                   QMessageBox::Yes | QMessageBox::Cancel, this);
			box->setObjectName(QStringLiteral("snurra-remove-playlist-folder"));
			box->setAttribute(Qt::WA_DeleteOnClose);
			connect(box, &QMessageBox::finished, this, [this, under](int answer) {
				if (answer == QMessageBox::Yes && !remove_playlist_folder(under))
					set_status(tr("The folder %1 could not be removed: a name in it is taken in the folder above").arg(leaf_part(under)));
			});
			snurra_open(box);
		});
	}
	/* The names a person gave, as written: Qt read "Rock & Roll" as
	 * "Rock  Roll" with a key under the space. */
	for (const QString &name : crates()) {
		if (name == prepare_crate() || !in_here(name)) continue;
		QAction *one = menu->addAction(qtkit_plain_caption(leaf_part(name)));
		one->setObjectName(QStringLiteral("snurra-playlist-") + name);
		one->setCheckable(true);
		one->setChecked(crate() == name);
		connect(one, &QAction::triggered, this, [this, name] { set_folder(crate_file(name), true); });
	}
	/* The smart ones after them, each its search in its tooltip and a
	 * word saying what it is: a list of names alone did not tell the two
	 * apart. */
	bool lined = false;
	for (const QString &name : smart_playlists()) {
		if (!in_here(name)) continue;
		if (!lined && !menu->isEmpty()) menu->addSeparator();
		lined = true;
		QAction *one = menu->addAction(tr("%1 (search)").arg(qtkit_plain_caption(leaf_part(name))));
		one->setObjectName(QStringLiteral("snurra-smart-") + name);
		one->setToolTip(smart_search(name));
		one->setCheckable(true);
		one->setChecked(m_smart == name);
		connect(one, &QAction::triggered, this, [this, name] { set_folder(smart_file(name), true); });
	}
}

void snurra_library::fill_add_to(QMenu *menu, const QString &folder, const QStringList &paths) {
	const QString here = folder.isEmpty() ? QString() : folder + QLatin1Char('/');
	auto in_here = [&](const QString &name) { return name.startsWith(here) && !name.mid(here.size()).contains(QLatin1Char('/')); };
	for (const QString &under : playlist_folders()) {
		if (!in_here(under)) continue;
		QMenu *sub = menu->addMenu(style()->standardIcon(QStyle::SP_DirIcon), qtkit_plain_caption(leaf_part(under)));
		sub->setObjectName(QStringLiteral("snurra-add-to-folder-") + under);
		fill_add_to(sub, under, paths);
		if (sub->isEmpty()) sub->setEnabled(false);
	}
	for (const QString &name : crates())
		if (name != prepare_crate() && in_here(name))
			connect(menu->addAction(qtkit_plain_caption(leaf_part(name))), &QAction::triggered, this, [this, name, paths] { add_to_crate(name, paths); });
}

void snurra_library::ask_keep_search() {
	const QString search = m_search->text().trimmed();
	if (search.isEmpty()) return set_status(tr("Search first: the words typed are what a smart playlist keeps"));
	snurra_ask_line(this, tr("Keep this search as a playlist"), tr("Its name:"), QString(), [this, search](const QString &name) {
		if (name.trimmed().isEmpty()) return;
		if (!keep_search(name, search)) {
			set_status(tr("No smart playlist called %1 could be made in %2").arg(name.trimmed(), QDir::toNativeSeparators(crates_folder())));
			return;
		}
		/* Shown, its words its own now: the search left empty to narrow it. */
		m_search->clear();
		set_folder(smart_file(name.trimmed()), true);
	});
}

void snurra_library::ask_rename_playlist(const QString &name) {
	snurra_ask_line(this, tr("Rename %1").arg(leaf_part(name)), tr("Its new name:"), leaf_part(name), [this, name](const QString &to) {
		if (to.trimmed().isEmpty() || to.trimmed() == leaf_part(name)) return;
		if (!rename_playlist(name, to)) set_status(tr("%1 could not be renamed %2: the name is taken, or no file can have it").arg(name, to.trimmed()));
	});
}

void snurra_library::ask_remove_playlist(const QString &name) {
	QMessageBox *box = new QMessageBox(QMessageBox::Question, tr("Remove %1").arg(name),
	                                   QFileInfo(smart_file(name)).isFile() ? tr("Remove the smart playlist %1? Its tunes stay where they are.").arg(name)
	                                                                        : tr("Remove the playlist %1? Its tunes stay where they are; the list of them goes.").arg(name),
	                                   QMessageBox::Yes | QMessageBox::Cancel, this);
	box->setObjectName(QStringLiteral("snurra-remove-playlist"));
	box->setAttribute(Qt::WA_DeleteOnClose);
	connect(box, &QMessageBox::finished, this, [this, name](int answer) {
		if (answer == QMessageBox::Yes) remove_playlist(name);
	});
	snurra_open(box);
}

namespace {
/*
 * When a tune of a playlist started, written before it as HLS writes a
 * segment's wall-clock time -- the one standard line for "this began at"
 * in an .m3u8, which other players pass over as they pass over any line
 * that begins with #. The history's, so a tracklist can say the times
 * (#history-export).
 */
const QByteArray STARTED_TAG = "#EXT-X-PROGRAM-DATE-TIME:";

QHash<QString, QDateTime> crate_times(const QString &file) {
	QHash<QString, QDateTime> times;
	QFile in(file);
	if (!in.open(QIODevice::ReadOnly) || in.size() > (qint64(64) << 20)) return times;
	const QDir beside = QFileInfo(file).absoluteDir();
	QDateTime at;
	for (const QByteArray &raw : in.readAll().split('\n')) {
		const QByteArray line = raw.trimmed();
		if (line.startsWith(STARTED_TAG)) at = QDateTime::fromString(QString::fromUtf8(line.mid(STARTED_TAG.size())), Qt::ISODateWithMs);
		else if (!line.isEmpty() && !line.startsWith('#')) {
			if (at.isValid()) times.insert(snurra_moved_to(QDir::cleanPath(beside.absoluteFilePath(QString::fromUtf8(line)))), at);
			at = QDateTime();
		}
	}
	return times;
}

/* A crate's lines written whole, through a file beside it renamed over
 * it, so a crash leaves the old one; the times it kept kept, and `more`
 * put with theirs. */
bool write_crate(const QString &file, const QStringList &paths, const QHash<QString, QDateTime> &more = {}) {
	QHash<QString, QDateTime> times = crate_times(file);
	times.insert(more);
	QDir().mkpath(QFileInfo(file).absolutePath());
	QSaveFile out(file);
	if (!out.open(QIODevice::WriteOnly)) return false;
	QByteArray text = "#EXTM3U\n";
	for (const QString &path : paths) {
		if (const QDateTime at = times.value(QDir::cleanPath(path)); at.isValid())
			text += STARTED_TAG + at.toOffsetFromUtc(at.offsetFromUtc()).toString(Qt::ISODate).toUtf8() + '\n';
		text += path.toUtf8() + '\n';
	}
	out.write(text);
	return out.commit();
}


/* `paths` at the end of the crate `name`, those there already left where
 * they are; false for a name that is not a file's of the crates' folder.
 * `at` valid, when they started, kept with those new to it. */
bool append_to_crate(const QString &name, const QStringList &paths, const QDateTime &at = QDateTime()) {
	/* A name is a file's, and not a smart playlist's already. */
	if (!fit_for_a_playlist(name) || QFileInfo(snurra_library::smart_file(name)).exists()) return false;
	const QString file = snurra_library::crate_file(name);
	QStringList kept = QFileInfo(file).isFile() ? snurra_playlist(file, 100000) : QStringList();
	QHash<QString, QDateTime> times;
	for (const QString &path : paths) {
		const QString whole = QFileInfo(path).absoluteFilePath();
		if (kept.contains(whole)) continue;
		kept << whole;
		if (at.isValid()) times.insert(QDir::cleanPath(whole), at);
	}
	return write_crate(file, kept, times);
}
}

bool snurra_library::add_to_crate(const QString &name, const QStringList &paths) {
	const QString trimmed = name.trimmed();
	const bool made = !QFileInfo(crate_file(trimmed)).isFile();
	if (!append_to_crate(trimmed, paths)) return false;
	if (crate() == trimmed) set_folder(crate_file(trimmed));
	if (made) emit playlists_changed();
	return true;
}

namespace {
/* A night is the evening's it began on: past midnight still that one. */
QString evening_of(const QDateTime &at) { return at.addSecs(-6 * 3600).date().toString(Qt::ISODate); }
}

QString snurra_library::history_crate(const QDateTime &at) {
	return QStringLiteral("History ") + evening_of(at);
}

bool snurra_library::add_to_history(const QString &path, const QDateTime &started) {
	const QDateTime at = started.isValid() ? started : QDateTime::currentDateTime();
	return QFileInfo(path).isFile() && append_to_crate(history_crate(QDateTime::currentDateTime()), { path }, at);
}

QString snurra_library::heard_crate(const QDateTime &at) {
	return QStringLiteral("Heard ") + evening_of(at);
}

bool snurra_library::add_to_heard(const QString &path, const QDateTime &started) {
	return QFileInfo(path).isFile() && append_to_crate(heard_crate(started), { path }, started);
}

QHash<QString, QDateTime> snurra_library::started_times(const QString &name) {
	return crate_times(crate_file(name));
}

/* A word of its own, untranslated, as the history's: the file is the same
 * whatever language snurra speaks, so a list prepared on one machine is
 * the one found on another. Shown as tr("Prepare"). */
QString snurra_library::prepare_crate() {
	return QStringLiteral("Prepare");
}

bool snurra_library::prepare(const QStringList &paths) {
	if (paths.isEmpty()) return false;
	if (!add_to_crate(prepare_crate(), paths)) {
		qCWarning(library_log, "%d tunes could not be put in the preparation list in %s", int(paths.size()), qUtf8Printable(crates_folder()));
		set_status(tr("The preparation list could not be written in %1").arg(QDir::toNativeSeparators(crates_folder())));
		return false;
	}
	qCInfo(library_log, "%d tunes put in the preparation list, at its end where not in it already", int(paths.size()));
	set_status(tr("%n tune(s) put in Prepare", nullptr, int(paths.size())));
	return true;
}

int snurra_library::take_out_played(const QString &name) {
	const QString file = crate_file(name);
	if (!QFileInfo(file).isFile()) return 0;
	QStringList played;
	for (const QString &path : snurra_playlist(file, 100000))
		if (snurra_played_lately(snurra_played_at(path))) played << path;
	if (played.isEmpty() || !remove_from_crate(name, played)) {
		qCInfo(library_log, "nothing taken out of the playlist %s: %s", qUtf8Printable(name), played.isEmpty() ? "none of it played tonight" : "it could not be written");
		return 0;
	}
	qCInfo(library_log, "%d played tonight taken out of the playlist %s", int(played.size()), qUtf8Printable(name));
	set_status(tr("%n played taken out of %1", nullptr, int(played.size())).arg(name == prepare_crate() ? tr("Prepare") : name));
	return int(played.size());
}

bool snurra_library::put_in_crate(const QString &name, const QStringList &paths, int at) {
	const QString file = crate_file(name);
	if (paths.isEmpty() || !QFileInfo(file).isFile()) return false;
	const QStringList was = snurra_playlist(file, 100000);
	QStringList put, kept;
	for (const QString &path : paths)
		if (const QString whole = QFileInfo(path).absoluteFilePath(); !put.contains(whole)) put << whole;
	int place = 0;
	for (int i = 0; i < was.size(); ++i) {
		if (i == at) place = int(kept.size());
		if (!put.contains(was.at(i))) kept << was.at(i);
	}
	if (at < 0 || at >= was.size()) place = int(kept.size());
	for (int i = 0; i < put.size(); ++i) kept.insert(place + i, put.at(i));
	if (kept == was) return true;
	if (!write_crate(file, kept)) {
		set_status(tr("The playlist %1 could not be written in %2").arg(name, QDir::toNativeSeparators(crates_folder())));
		return false;
	}
	qCInfo(library_log, "playlist %s: %d put at %d, %d in it", qUtf8Printable(name), int(put.size()), place, int(kept.size()));
	if (crate() != name) return true;
	if (kept.size() != was.size()) {
		set_folder(file);
		return true;
	}
	/* The same ones in another order: moved where they stand. */
	for (int i = 0; i < kept.size(); ++i)
		if (QStandardItem *item = m_items.value(kept.at(i))) item->setData(i, ORDER_ROLE);
	m_seen_folders.insert(m_folder, QFileInfo(m_folder).lastModified().toMSecsSinceEpoch());
	m_filter->sort(m_filter->sortColumn() < 0 ? FOLDER : m_filter->sortColumn(), m_filter->sortOrder());
	return true;
}

void snurra_library::move_in_crate(const QStringList &paths, int by) {
	if (crate().isEmpty() || paths.isEmpty()) return;
	const QStringList now = snurra_playlist(m_folder, 100000);
	int first = int(now.size()), last = -1;
	for (const QString &path : paths) {
		const int at = int(now.indexOf(QFileInfo(path).absoluteFilePath()));
		if (at < 0) continue;
		first = std::min(first, at);
		last = std::max(last, at);
	}
	if (last < 0 || (by < 0 && first == 0) || (by > 0 && last + 1 >= now.size())) return;
	put_in_crate(crate(), paths, by < 0 ? first - 1 : last + 2);
}

bool snurra_library::remove_from_crate(const QString &name, const QStringList &paths) {
	const QString file = crate_file(name);
	if (!QFileInfo(file).isFile()) return false;
	QStringList kept = snurra_playlist(file, 100000);
	for (const QString &path : paths) kept.removeAll(QFileInfo(path).absoluteFilePath());
	if (!write_crate(file, kept)) return false;
	if (crate() == name) set_folder(file);
	return true;
}

void snurra_library::set_entries(const QString &source, const std::vector<snurra_library_entry> &entries) {
	/* Told whole each time something comes or goes, and most of it as it
	 * was: those rows stand, with what is chosen among them. Each taken out
	 * and put back, its kept scans read from the disk again, cost more
	 * with every one that came. */
	QHash<QString, const snurra_library_entry *> wanted;
	for (const snurra_library_entry &entry : entries) wanted.insert(entry.name, &entry);
	const std::vector<snurra_library_entry> before = m_entries.value(source);
	std::vector<snurra_library_entry> come;
	QSet<QString> stands;
	int gone = 0;
	m_folders->hold();
	for (const snurra_library_entry &old : before) {
		const snurra_library_entry *now = wanted.value(old.name);
		if (now && now->title == old.title && now->artist == old.artist && now->where == old.where && m_items.contains(old.name)) {
			stands.insert(old.name);
			continue;
		}
		if (QStandardItem *item = m_items.take(old.name)) m_model->removeRow(item->row());
		++gone;
	}
	for (const snurra_library_entry &entry : entries)
		if (!stands.contains(entry.name)) come.push_back(entry);
	m_entries.insert(source, entries);
	if (!come.empty()) add_entries(come);
	m_folders->release();
	qCDebug(library_log, "%s told again: %d tunes stand, %d gone or changed, %d put in", qUtf8Printable(source), int(stands.size()), gone, int(come.size()));
	say();
}

void snurra_library::add_entries(const std::vector<snurra_library_entry> &entries) {
	m_filter->setDynamicSortFilter(false);
	m_folders->hold();
	const auto marks = snurra_marks_by_key();
	for (const snurra_library_entry &entry : entries) {
		if (m_items.contains(entry.name)) continue;
		QStandardItem *name = new QStandardItem(entry.title.isEmpty() ? entry.name : entry.title);
		name->setData(entry.name, PATH_ROLE);
		name->setData(entry.title, TIP_ROLE);
		name->setToolTip(entry.title);
		m_items.insert(entry.name, name);
		m_model->appendRow(row_of(name, entry.artist, entry.where));
		show_marks_of(name, marks);
	}
	/* Their tempo and key where kept (beats.h) -- a host's lasting names
	 * are kept by the name -- as the folder's are: nothing is analysed. */
	std::vector<std::pair<QString, snurra_tags>> told;
	for (const snurra_library_entry &entry : entries) {
		snurra_tags tags;
		scans_into(tags, entry.name);
		if (tags.bpm <= 0 && tags.key < 0) continue;
		told.emplace_back(entry.name, tags);
	}
	if (!told.empty()) tagged(told);
	if (m_filter->sortColumn() < 0) m_filter->sort(FOLDER, m_filter->sortOrder());
	m_folders->release();
}

void snurra_library::set_search(const QString &words) {
	/* The words put in the box come back here, and are searched for there:
	 * searched for here as well, every letter was found and sorted twice. */
	if (m_search->text() != words) {
		const int before = m_searches;
		m_search->setText(words);
		if (m_searches != before) return;
	}
	++m_searches;
	/* The rows remade once for the search, not once for each run of rows
	 * it takes out: a letter typed over 10700 tunes held the window for
	 * 30 s under folders (the holder, 2026-12-16: "text searching can
	 * freeze the whole UI"). */
	m_folders->hold();
	m_filter->set_words(words);
	/* What the search lets back comes back in the list's order: made
	 * afresh, found and sorted at once (library_filter::refilter_all),
	 * where the list has an order; else put in the folders'. */
	if (m_filter->sortColumn() < 0) sort_now();
	else if (!m_folders->held()) hold_anchor();
	m_folders->release();
	say();
}

qint64 snurra_library::rows_searched() const {
	return m_filter->looked();
}

QStringList snurra_library::shown() const {
	QStringList paths;
	if (m_view_mode == list_view) {
		for (int row = 0; row < m_filter->rowCount(); ++row) paths << m_filter->index(row, 0).data(PATH_ROLE).toString();
		return paths;
	}
	/* The folder entered's own; or the tree's, every one, in its order. */
	std::function<void(const QModelIndex &)> walk = [&](const QModelIndex &parent) {
		for (int row = 0; row < m_folders->rowCount(parent); ++row) {
			const QModelIndex at = m_folders->index(row, NAME, parent);
			if (!library_folders_model::is_folder(at)) paths << at.data(PATH_ROLE).toString();
			else if (m_view_mode == tree_view) walk(at);
		}
	};
	walk(m_view->rootIndex());
	return paths;
}

QMimeData *snurra_library::mime_for(const QStringList &paths) {
	QMimeData *mime = new QMimeData;
	mime->setData(QLatin1String(SNURRA_FILES_MIME), paths.join(QLatin1Char('\n')).toUtf8());
	return mime;
}

void snurra_library::dragged_out(const QStringList &paths, bool taken, const QPoint &global) {
	/* Let go over one of this process's windows -- the library itself --
	 * is no drop at all, not a place. */
	if (taken || QApplication::widgetAt(global) || !on_dropped_nowhere) return;
	on_dropped_nowhere(paths, global);
}

namespace {
/* All there is to say of a tune beside its name: its own tags, and what is
 * kept of it. False where that is nothing. */
bool tags_of(const QString &path, snurra_tags &tags) {
	/* As read before where the file is as it was (store.h): each one
	 * opened at every start was the most of a large library's loading. */
	if (!snurra_stored_tags(path, tags)) {
		tags = snurra_read_tags(path);
		snurra_store_tags(path, tags);
	}
	/* The tempo where a deck has found it before (beats.h's cache):
	 * nothing is analysed for the list. */
	scans_into(tags, path);
	/* AcoustID's name, where it was asked before (fingerprint.h). */
	if (snurra_identity known; snurra_cached_identity(path, known)) {
		tags.title = known.title;
		tags.artist = known.artist;
	}
	tags.genre_by_hand = snurra_read_genre_beside(path);
	const snurra_discogs_said discogs = snurra_discogs_beside(path);
	tags.rating = snurra_read_rating_beside(path);
	tags.colour = snurra_read_colour_beside(path);
	/* When it came into the folder: its birth where the file system keeps
	 * one, else its last change -- for a folder that is the library, there
	 * being no import, what "added" can mean. */
	const QFileInfo file(path);
	const QDateTime born = file.birthTime().isValid() ? file.birthTime() : file.lastModified();
	tags.added_ms = born.isValid() ? born.toMSecsSinceEpoch() : 0;
	if (const qint64 came = snurra_read_added_beside(path); came > 0) tags.added_ms = came;
	const bool told_kind = tags.video >= 0 && (tags.video == 1) != snurra_video_by_name(path);
	return told_kind || !tags.title.isEmpty() || !tags.artist.isEmpty() || !tags.released.isEmpty() || !tags.album.isEmpty() || !tags.genre.isEmpty() || !tags.comment.isEmpty() || !tags.label.isEmpty() || !tags.remixer.isEmpty() || tags.bitrate_kbps > 0 || tags.length_us > 0 || tags.chapters.size() > 1 || tags.bpm > 0 || tags.key >= 0 || tags.sounds_like > 0 || discogs.by != snurra_discogs_said::NONE;
}

qint64 changed_at(const QString &path) {
	const QDateTime at = QFileInfo(path).lastModified();
	return at.isValid() ? at.toMSecsSinceEpoch() : -1;
}
}

/*
 * A playlist as a tracklist (#history-export): each tune's time started,
 * where kept, by the clock and from the first, its artist and title as
 * the list shows them -- its tags, AcoustID's name -- else its file's
 * name. Text to post, a line a tune; CSV (RFC 4180) for a spreadsheet;
 * an .m3u8 that keeps the times, its names in #EXTINF for players.
 */
bool snurra_library::write_tracklist(const QString &name, const QString &file, tracklist_t kind) {
	const QString list = crate_file(name);
	if (!QFileInfo(list).isFile()) {
		qCInfo(library_log, "no tracklist of %s written: there is no playlist so called", qUtf8Printable(name));
		return false;
	}
	const QStringList paths = snurra_playlist(list, 100000);
	const QHash<QString, QDateTime> times = crate_times(list);
	QDateTime first;
	for (const QString &path : paths)
		if (const QDateTime at = times.value(QDir::cleanPath(path)); at.isValid() && (!first.isValid() || at < first)) first = at;
	auto clock = [](qint64 s) {
		return s >= 3600 ? QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'))
		                 : QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
	};
	auto quoted = [](const QString &field) {
		if (!field.contains(QLatin1Char(',')) && !field.contains(QLatin1Char('"')) && !field.contains(QLatin1Char('\n'))) return field;
		return QLatin1Char('"') + QString(field).replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
	};
	QString text;
	if (kind == tracklist_text) text = leaf_part(name) + QLatin1Char('\n');
	else if (kind == tracklist_csv) text = QStringLiteral("Number,Started,From the start,Artist,Title,File\r\n");
	else text = QStringLiteral("#EXTM3U\n");
	int number = 0, timed = 0;
	for (const QString &path : paths) {
		snurra_tags tags;
		tags_of(path, tags);
		const QString title = tags.title.isEmpty() ? snurra_shown_name(path) : tags.title;
		const QString said = tags.artist.isEmpty() ? title : tags.artist + QStringLiteral(" - ") + title;
		const QDateTime at = times.value(QDir::cleanPath(path));
		timed += at.isValid() ? 1 : 0;
		const QString started = at.isValid() ? at.toString(QStringLiteral("HH:mm:ss")) : QString();
		const QString from = at.isValid() && first.isValid() ? clock(first.secsTo(at)) : QString();
		++number;
		if (kind == tracklist_text) {
			text += at.isValid() ? QStringLiteral("%1  %2  %3\n").arg(started, from, said) : QStringLiteral("%1. %2\n").arg(number).arg(said);
		} else if (kind == tracklist_csv) {
			const QString stamp = at.isValid() ? at.toOffsetFromUtc(at.offsetFromUtc()).toString(Qt::ISODate) : QString();
			text += QStringList{ QString::number(number), stamp, from, quoted(tags.artist), quoted(title), quoted(path) }.join(QLatin1Char(',')) + QStringLiteral("\r\n");
		} else {
			text += QStringLiteral("#EXTINF:%1,%2\n").arg(tags.length_us > 0 ? (tags.length_us + 500000) / 1000000 : -1).arg(said);
			if (at.isValid()) text += QString::fromUtf8(STARTED_TAG) + at.toOffsetFromUtc(at.offsetFromUtc()).toString(Qt::ISODate) + QLatin1Char('\n');
			text += path + QLatin1Char('\n');
		}
	}
	QSaveFile out(file);
	const QByteArray bytes = text.toUtf8();
	if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
		qCWarning(library_log, "the tracklist of %s could not be written to %s: %s", qUtf8Printable(name), qUtf8Printable(file), qUtf8Printable(out.errorString()));
		return false;
	}
	qCInfo(library_log, "the tracklist of %s written to %s as %s: %d tunes, %d with the time they started", qUtf8Printable(name), qUtf8Printable(file),
	       kind == tracklist_text ? "text" : kind == tracklist_csv ? "CSV" : "an m3u8", number, timed);
	return true;
}

void snurra_library::stop_lookup() {
	m_lookup_stop = true;
	if (m_lookup.joinable()) m_lookup.join();
}

bool snurra_library::look_for_songs(const QString &file) {
	QString why;
	int passed = 0;
	const QList<snurra_song> songs = snurra_read_songs(file, &why, &passed);
	if (songs.isEmpty()) {
		set_status(tr("No songs in %1: %2").arg(QFileInfo(file).fileName(), why));
		return false;
	}
	/* In the folder, also while a playlist is shown. */
	const bool in_folder = crate().isEmpty();
	if (in_folder && m_scanning) {
		set_status(tr("The library is still being read: ask again in a moment"));
		return false;
	}
	stop_lookup();
	m_lookup_stop = false;
	const QString folder = in_folder ? m_folder : m_last_folder;
	const QStringList listed = m_items.keys();
	set_status(passed > 0 ? tr("Looking for %1 songs by name ... (%2 lines passed over)").arg(songs.size()).arg(passed) : tr("Looking for %1 songs by name ...").arg(songs.size()));
	QPointer<snurra_library> self(this);
	m_lookup = std::thread([this, self, songs, folder, listed, in_folder, file] {
		snurra_name_thread("snurra songs");
		QElapsedTimer took;
		took.start();
		const auto stop = [this] { return m_lookup_stop.load(std::memory_order_relaxed); };
		QStringList paths = listed;
		if (QStringList kept; !in_folder) {
			QHash<QString, qint64> folders;
			if (snurra_stored_listing(folder, kept, folders)) paths = kept;
			else qCInfo(library_log, "%s was never read: the songs are looked for in the playlist shown", qUtf8Printable(folder));
		}
		const QHash<QString, snurra_tags> rows = snurra_stored_rows(folder);
		QList<snurra_song_file> files;
		for (const QString &path : std::as_const(paths)) {
			if (stop()) return;
			if (!QDir::isAbsolutePath(path)) continue;   /* a host's, no file here */
			snurra_tags tags;
			if (const auto row = rows.constFind(path); row != rows.constEnd()) tags = row.value();
			else tags_of(path, tags);
			files << snurra_song_file{ path, tags.artist, tags.title };
		}
		const snurra_song_matcher matcher(files, stop);
		std::vector<snurra_song_list::row_t> found;
		int counts[4] = {};
		for (const snurra_song &song : songs) {
			if (stop()) return;
			found.push_back({ song, matcher.find(song) });
			++counts[found.back().answer.have];
		}
		qCInfo(library_log, "%d songs of %s looked for among %d files in %lld ms: %d here, %d in another version, %d not sure", int(songs.size()), qUtf8Printable(file),
		       int(files.size()), (long long)took.elapsed(), counts[snurra_song_answer::held], counts[snurra_song_answer::other_version], counts[snurra_song_answer::unsure]);
		QMetaObject::invokeMethod(this, [self, found, file, here = counts[snurra_song_answer::held]] {
			if (!self) return;
			self->set_status(tr("%1 of %2 songs are here").arg(here).arg(found.size()));
			auto *shown = new snurra_song_list(QFileInfo(file).completeBaseName(), found, self);
			shown->setAttribute(Qt::WA_DeleteOnClose);
			connect(shown, &snurra_song_list::playlist_wanted, self, [self](const QString &name, const QStringList &files) {
				/* One of its own, not added to another of that name. */
				QString own = name;
				for (int i = 2; QFileInfo::exists(crate_file(own)) || QFileInfo::exists(smart_file(own)); ++i) own = QStringLiteral("%1 %2").arg(name).arg(i);
				if (self->add_to_crate(own, files)) self->set_folder(crate_file(own), true);
				else self->set_status(tr("No playlist called %1 could be made in %2").arg(own, QDir::toNativeSeparators(crates_folder())));
			});
			snurra_open(shown);
		});
	});
	return true;
}

void snurra_library::ask_write_tracklist(const QString &name, tracklist_t kind) {
	const char *suffix = kind == tracklist_text ? "txt" : kind == tracklist_csv ? "csv" : "m3u8";
	const QString kinds = kind == tracklist_text ? tr("Text (*.txt)") : kind == tracklist_csv ? tr("CSV (*.csv)") : tr("Playlist (*.m3u8)");
	const QString start = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QLatin1Char('/') + leaf_part(name) + QLatin1Char('.') + QLatin1String(suffix);
	const QString file = snurra_save_file_name(this, tr("The tracklist of %1").arg(leaf_part(name)), start, kinds);
	if (file.isEmpty()) return;
	if (write_tracklist(name, file, kind)) set_status(tr("The tracklist of %1 written to %2").arg(leaf_part(name), QDir::toNativeSeparators(file)));
	else set_status(tr("The tracklist of %1 could not be written to %2").arg(leaf_part(name), QDir::toNativeSeparators(file)));
}

/* On a thread of its own, handed over in pieces: a large library lists as
 * it is found rather than after it all has been. */
void snurra_library::scan() {
	m_scanning = true;
	m_stop = false;
	set_loading(0, 0);
	say();
	const QString folder = m_folder;
	const int generation = ++m_generation;
	QPointer<snurra_library> self(this);
	m_filling = true;
	m_thread = std::thread([this, folder, self, generation] {
		snurra_name_thread("snurra listing");
		/* Read before: shown at once as it was, its tags with it, so the
		 * list is sorted once and nothing moves; then each file is looked
		 * at by its size and time, and only what changed read again, in
		 * its place; what came or went in a folder is look_again's, by
		 * the folders' times (the holder, 2026-12-18: "some sort of cache
		 * and heuristic and background updater. It should not move or
		 * jump around if a file is updated"). */
		const auto told_loading = [this, self, generation](int done, int total) {
			QMetaObject::invokeMethod(this, [self, generation, done, total] {
				if (self && self->m_generation == generation && self->m_filling) self->set_loading(done, total);
			});
		};
		QStringList kept;
		QHash<QString, qint64> kept_folders;
		if (!snurra_is_playlist(folder) && snurra_stored_listing(folder, kept, kept_folders)) {
			if (kept.size() > LISTED_MOST) kept = kept.mid(0, LISTED_MOST);
			QElapsedTimer took;
			took.start();
			const QHash<QString, snurra_tags> rows = snurra_stored_rows(folder);
			QStringList piece;
			std::vector<std::pair<QString, snurra_tags>> told;
			for (const QString &path : std::as_const(kept)) {
				if (snurra_is_playlist(path)) continue;   /* listed as a tune before 0.43-002 */
				piece << path;
				if (const auto row = rows.constFind(path); row != rows.constEnd()) told.emplace_back(path, row.value());
			}
			/* All of them known: nothing more to wait for, and what is looked
			 * at again is put right in its place. */
			const bool whole = told.size() == size_t(piece.size());
			QMetaObject::invokeMethod(this, [self, piece, told, generation, kept_folders, whole] {
				if (!self || self->m_generation != generation) return;
				self->m_seen_folders = kept_folders;
				self->found(piece, true);
				if (!told.empty()) self->tagged(told);
				if (whole) self->filled();
			});
			qCInfo(library_log, "%d tunes of %s shown as kept, %d of them with all known of them, in %lld ms; each looked at again behind them", int(piece.size()),
			       qUtf8Printable(folder), int(told.size()), (long long)took.elapsed());
			/* Each as it is now: what differs, told. */
			told.clear();
			auto hand = [&] {
				if (told.empty()) return;
				QMetaObject::invokeMethod(this, [self, told, generation] {
					if (self && self->m_generation == generation) self->tagged(told);
				});
				snurra_store_rows(told);
				told.clear();
			};
			/* Gone and come back between two looks, it is in the listing and
			 * yet one the store has lost to where it was meanwhile. */
			snurra_find_moved(piece);
			int changed = 0, read = 0;
			for (const QString &path : std::as_const(piece)) {
				if (m_stop.load(std::memory_order_relaxed)) {
					snurra_store_rows(told);
					return;
				}
				if (!whole && read++ % 100 == 0) told_loading(read, int(piece.size()));
				if (snurra_store_stamp(path).isEmpty()) continue;   /* gone is look_again's */
				snurra_tags tags;
				tags_of(path, tags);
				if (const auto row = rows.constFind(path); row != rows.constEnd() && snurra_same_row(row.value(), tags)) continue;
				++changed;
				told.emplace_back(path, tags);
				if (told.size() >= 200) hand();
			}
			hand();
			if (!whole) {
				QMetaObject::invokeMethod(this, [self, generation] {
					if (self && self->m_generation == generation) self->filled();
				});
			}
			qCInfo(library_log, "%d of %d tunes of %s had changed since kept, read again in place", changed, int(kept.size()), qUtf8Printable(folder));
			QMetaObject::invokeMethod(this, [self, generation] {
				if (self && self->m_generation == generation) self->look_again();
			});
			return;
		}
		QStringList piece;
		QStringList all;
		int listed = 0;
		int looked_at = 0;
		/* A crate (a playlist) its entries, those still there; a folder
		 * everything under it. */
		const bool crate = QFileInfo(folder).isFile() && snurra_is_playlist(folder);
		const QStringList named = crate ? snurra_playlist(folder, LISTED_MOST) : QStringList();
		/* Each folder as it was before it was read, so what comes into it
		 * later is seen (look_again). */
		QHash<QString, qint64> folders{ { folder, changed_at(folder) } };
		QDirIterator it(crate ? QString() : folder, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
		                QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
		auto more = [&] { return crate ? looked_at < int(named.size()) : it.hasNext(); };
		while (more() && !m_stop.load(std::memory_order_relaxed) && looked_at++ < LOOKED_AT_MOST && listed < LISTED_MOST) {
			const QString path = crate ? named.at(looked_at - 1) : it.next();
			if (!crate && it.fileInfo().isDir()) {
				folders.insert(path, changed_at(path));
				continue;
			}
			if (!snurra_playable_by_name(path) || (crate && !QFileInfo(path).isFile())) continue;
			piece << path;
			all << path;
			++listed;
			if (piece.size() >= 500) {
				QMetaObject::invokeMethod(this, [self, piece, generation] {
					if (self && self->m_generation == generation) self->found(piece, false);
				});
				piece.clear();
			}
		}
		/* Joined by stop_scan() before the folder changes, but what it
		 * queued is still to come: a folder chosen while the first was
		 * listed showed both (the_dj_player_loads_two_decks_..., under a
		 * load of 25, 2026-11-21). */
		QMetaObject::invokeMethod(this, [self, piece, generation, folders] {
			if (!self || self->m_generation != generation) return;
			self->m_seen_folders = folders;
			self->found(piece, true);
		});
		/* Then each file's own tags, as they are read: the list is there at
		 * once, the names and artists come after it. */
		snurra_find_moved(all);
		std::vector<std::pair<QString, snurra_tags>> told;
		int read = 0;
		for (const QString &path : all) {
			if (m_stop.load(std::memory_order_relaxed)) return;
			if (read++ % 20 == 0) told_loading(read, int(all.size()));
			snurra_tags tags;
			tags_of(path, tags);
			told.emplace_back(path, tags);
			if (told.size() >= 200) {
				QMetaObject::invokeMethod(this, [self, told, generation] {
					if (self && self->m_generation == generation) self->tagged(told);
				});
				snurra_store_rows(told);
				told.clear();
			}
		}
		if (!told.empty()) {
			snurra_store_rows(told);
			QMetaObject::invokeMethod(this, [self, told, generation] {
				if (self && self->m_generation == generation) self->tagged(told);
			});
		}
		/* Kept for the next time, and sorted once all is in. */
		if (!crate && !m_stop.load(std::memory_order_relaxed)) snurra_store_listing(folder, all, folders);
		QMetaObject::invokeMethod(this, [self, generation] {
			if (self && self->m_generation == generation) self->filled();
		});
	});
}

/* A folder's filling over: sorted once, and from now on a row that
 * changes stays where it is. */
void snurra_library::filled() {
	m_filling = false;
	show_loading();
	sort_now();
}

void snurra_library::sort_now() {
	const int column = m_filter->sortColumn() < 0 ? FOLDER : m_filter->sortColumn();
	qCDebug(library_log, "%d tunes sorted by column %d", int(m_model->rowCount()), column);
	m_filter->sort(column, m_filter->sortOrder());
	/* At once, before anything is drawn: put off to the event loop, the
	 * list was seen where it had moved to, and what came next measured
	 * from there (the holder, 2026-12-20: "browser keeps losing its
	 * position"). */
	if (!m_folders->held()) hold_anchor();
}

/*
 * What has come and gone under the folder since it was read (the holder,
 * 2026-12-16: "have to load a dir to detect new music added"): the time
 * each folder was last changed looked at again, and only those that were
 * read anew. Looked at rather than waited to be told: a folder on a NAS
 * tells nobody of what another computer put there. On a thread of its own,
 * beside the one still reading tags.
 */
void snurra_library::look_again() {
	if (m_scanning || m_looking || m_seen_folders.isEmpty()) return;
	if (m_looker.joinable()) m_looker.join();   /* ended: m_looking is off */
	m_looking = true;
	m_looked.restart();
	m_look_stop = false;
	const QString folder = m_folder;
	const int generation = m_generation;
	const QHash<QString, qint64> seen = m_seen_folders;
	const bool crate = !this->crate().isEmpty() || snurra_is_playlist(folder);
	QStringList all;
	all.reserve(m_items.size());
	for (auto one = m_items.cbegin(); one != m_items.cend(); ++one)
		if (one.value()->data(TITLE_ROLE).isValid()) all << one.key();   /* not a host's */
	QPointer<snurra_library> self(this);
	m_looker = std::thread([this, self, folder, generation, seen, all, crate] {
		snurra_name_thread("snurra looks");
		QHash<QString, QStringList> listed;   /* by folder, what is listed of it */
		for (const QString &path : all) listed[crate ? folder : path.section(QLatin1Char('/'), 0, -2)] << path;
		QHash<QString, qint64> now = seen;
		QStringList come, gone;
		auto hand_over = [&] {
			QMetaObject::invokeMethod(this, [self, generation, now, come, gone] {
				if (self && self->m_generation == generation) self->changed_under(now, come, gone);
			});
		};
		/* Last of all, the tags read too: until then no other is begun,
		 * which would wait for this one. */
		auto ended = qScopeGuard([&] {
			QMetaObject::invokeMethod(this, [self, generation] {
				if (self && self->m_generation == generation) self->m_looking = false;
			});
		});
		const qint64 top = changed_at(folder);
		/* The whole of it gone -- a disk taken out, a NAS asleep -- is not
		 * every tune deleted: left as it is until it is back. */
		if (top < 0) {
			hand_over();
			return;
		}
		if (crate) {
			if (top != seen.value(folder)) {
				now.insert(folder, top);
				const QStringList named = snurra_playlist(folder, LISTED_MOST);
				const QSet<QString> was(listed.value(folder).begin(), listed.value(folder).end()), is(named.begin(), named.end());
				for (const QString &path : named)
					if (!was.contains(path) && snurra_playable_by_name(path) && QFileInfo(path).isFile()) come << path;
				for (const QString &path : was)
					if (!is.contains(path)) gone << path;
			}
		} else {
			QStringList changed;
			for (auto one = seen.cbegin(); one != seen.cend() && !m_look_stop; ++one) {
				const qint64 at = one.key() == folder ? top : changed_at(one.key());
				/* A link whose far end cannot be reached now -- a disk not
				 * plugged in, a share not mounted -- is kept as it was, as
				 * the top folder is: gone, nothing would read it again when
				 * it came back. */
				if (at < 0 && QFileInfo(one.key()).isSymLink()) {
					qCInfo(library_log, "%s is a link that leads nowhere now: its tunes are kept", qUtf8Printable(one.key()));
					continue;
				}
				if (at < 0) {
					now.remove(one.key());
					gone << listed.value(one.key());
				} else if (at != one.value()) {
					now.insert(one.key(), at);
					changed << one.key();
				}
			}
			/* Each read, and the folders new in it after it. */
			for (int i = 0; i < changed.size() && i < LOOKED_AT_MOST && !m_look_stop; ++i) {
				const QString where = changed.at(i);
				const QStringList before = listed.value(where);
				const QSet<QString> was(before.begin(), before.end());
				QSet<QString> is;
				/* One at a time, and nothing asked of a file that is no tune:
				 * all of them at once, a phone's thousands of photos held up
				 * the closing of the program, which waits for this thread, by
				 * more than 20 s (the Fold3, 2026-12-19). */
				QDirIterator in(where, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
				while (in.hasNext()) {
					if (m_look_stop) return;
					in.next();
					const QFileInfo one = in.fileInfo();
					const QString path = where + QLatin1Char('/') + one.fileName();
					if (one.isDir()) {
						/* A link back up to a folder it is in would have no end. */
						if (!now.contains(path) && !(one.isSymLink() && where.startsWith(one.canonicalFilePath()))) {
							now.insert(path, changed_at(path));
							changed << path;
						}
						continue;
					}
					if (!snurra_playable_by_name(path) || !one.isReadable()) continue;
					is.insert(path);
					/* Still being written, perhaps: told again next time, for
					 * its tags when they are there. */
					const bool fresh = one.lastModified().msecsTo(QDateTime::currentDateTime()) < 20000;
					if (fresh) now.insert(where, 0);
					if (!was.contains(path) || fresh) come << path;
				}
				for (const QString &path : before)
					if (!is.contains(path)) gone << path;
			}
		}
		hand_over();
		if (!come.isEmpty()) snurra_find_moved(come);
		std::vector<std::pair<QString, snurra_tags>> told;
		for (const QString &path : std::as_const(come)) {
			if (m_look_stop) return;
			snurra_tags tags;
			if (tags_of(path, tags)) told.emplace_back(path, tags);
		}
		if (!told.empty())
			QMetaObject::invokeMethod(this, [self, told, generation] {
				if (self && self->m_generation == generation) self->tagged(told);
			});
	});
}

/* What is listed now, kept as the folder's listing (store.h). */
void snurra_library::keep_listing() {
	if (!crate().isEmpty() || snurra_is_playlist(m_folder) || m_scanning) return;
	QStringList paths;
	paths.reserve(m_items.size());
	for (auto one = m_items.cbegin(); one != m_items.cend(); ++one)
		if (one.value()->data(TITLE_ROLE).isValid()) paths << one.key();   /* not a host's */
	snurra_store_listing(m_folder, paths, m_seen_folders);
}

void snurra_library::changed_under(const QHash<QString, qint64> &folders, const QStringList &come, const QStringList &gone) {
	m_seen_folders = folders;
	QStringList new_ones;
	for (const QString &path : come)
		if (!m_items.contains(path) && !new_ones.contains(path) && m_model->rowCount() + new_ones.size() < LISTED_MOST) new_ones << path;
	if (new_ones.isEmpty() && gone.isEmpty()) return;
	qCDebug(library_log, "%d tunes have come and %d gone under %s", int(new_ones.size()), int(gone.size()), qUtf8Printable(m_folder));
	m_folders->hold();
	for (const QString &path : gone)
		if (QStandardItem *item = m_items.take(path)) m_model->removeRow(item->row());
	m_folders->release();
	/* New ones at the end, until the list is next sorted: nothing on
	 * screen moves for them. */
	if (!new_ones.isEmpty()) found(new_ones, false);
	else say();
	keep_listing();
}

/* A file's title in place of its name where it has one, and its artist:
 * shown only -- no file is renamed, and an untagged file keeps its name,
 * a YouTube ID and all (the holder, 2026-11-13). */
void snurra_library::tagged(const std::vector<std::pair<QString, snurra_tags>> &told) {
	/* Sorted again only while a folder is first filled, its names coming
	 * in; after that a row changed stays where it is. */
	const bool dynamic = m_filling;
	/* No folder moves for a tag: the folders are kept, and a sort puts
	 * each one's tunes in order (library_folders_model::relayout). Held,
	 * each batch was the whole list remade. */
	QHash<QString, QMap<QString, QString>> marks;
	for (const auto &[path, tags] : told) {
		QStandardItem *name = m_items.value(path);
		if (!name) continue;
		/* The row told changed once, whole, not an item at a time: the
		 * list looked for each item changed among all the rows it shows,
		 * some twenty items a row, and a batch of 200 tunes tagged took
		 * twice as long (project.md #browser-search). */
		std::optional<QSignalBlocker> quiet(std::in_place, m_model);
		if (!tags.title.isEmpty()) {
			name->setText(snurra_shown_title(path, tags.title));
			if (name->data(TITLE_ROLE).isValid()) name->setData(tags.title, TITLE_ROLE);
		}
		/* What it holds, where its name said otherwise. */
		if (const int kind = tags.video < 0 ? 0 : tags.video + 1; kind > 0 && kind != name->data(KIND_ROLE).toInt()) {
			name->setData(kind, KIND_ROLE);
			name->setData(QVariant(), MARKS_ROLE);
			if (marks.isEmpty()) marks = snurra_marks_by_key();
			show_marks_of(name, marks);
		}
		if (QStandardItem *artist = m_model->item(name->row(), ARTIST); artist && !tags.artist.isEmpty()) artist->setText(tags.artist);
		/* A mix's tracks, a row each under it: two at the least. */
		if (tags.chapters.size() > 1 && name->rowCount() == 0) {
			QList<QStandardItem *> tracks;
			for (size_t i = 0; i < tags.chapters.size(); ++i) {
				const qint64 from = tags.chapters[i].start_us, to = i + 1 < tags.chapters.size() ? tags.chapters[i + 1].start_us : tags.length_us;
				const QString title = tags.chapters[i].title;
				QStandardItem *track = new QStandardItem(QStringLiteral("%1. %2").arg(i + 1).arg(title.isEmpty() ? tr("untitled") : title));
				track->setData(path, PATH_ROLE);
				track->setData(from, FROM_ROLE);
				track->setData(to > from ? to : -1, TO_ROLE);
				track->setToolTip(snurra_chapter_said(int(i), title, double(from) / 1e6, double(std::max(from, to)) / 1e6));
				tracks << track;
			}
			quiet.reset();   /* rows come: told as they come */
			name->appendRows(tracks);
			quiet.emplace(m_model);
			if (!m_mixes) {
				m_mixes = true;
				m_view->setRootIsDecorated(true);
				m_view->setItemsExpandable(true);
			}
		}
		if (QStandardItem *released = m_model->item(name->row(), RELEASED); released && !tags.released.isEmpty()) released->setText(tags.released);
		if (QStandardItem *album = m_model->item(name->row(), ALBUM); album && !tags.album.isEmpty()) album->setText(tags.album);
		/* A comment on one line, whole in its tooltip: some carry a
		 * paragraph, or a shop's address. */
		if (QStandardItem *comment = m_model->item(name->row(), COMMENT); comment && !tags.comment.isEmpty()) {
			comment->setText(QString(tags.comment).replace(QLatin1Char('\n'), QLatin1Char(' ')).simplified());
			comment->setToolTip(tags.comment);
		}
		if (QStandardItem *label = m_model->item(name->row(), LABEL); label && !tags.label.isEmpty()) label->setText(tags.label);
		if (QStandardItem *remixer = m_model->item(name->row(), REMIXER); remixer && !tags.remixer.isEmpty()) remixer->setText(tags.remixer);
		if (QStandardItem *rate = m_model->item(name->row(), BITRATE); rate && tags.bitrate_kbps > 0 && rate->data(KEY_ROLE).toInt() != tags.bitrate_kbps) {
			rate->setText(QString::number(tags.bitrate_kbps));
			rate->setData(tags.bitrate_kbps, KEY_ROLE);
			rate->setToolTip(tr("%1 kbit/s").arg(tags.bitrate_kbps));
		}
		/* Given by hand, else what Discogs says of it where it was found on
		 * its artist's own release (discogs.h), else the file's own tag,
		 * which may well be wrong: its tooltip says whose word it is. The
		 * genre heard is only told, in the tooltip: on the holder's tunes it
		 * named 47 of 255 and agreed with the tag for 33, and its mistakes
		 * were plain ones (project.md #genre) -- not shown as an answer until
		 * it is good. */
		const snurra_discogs_said discogs = snurra_discogs_of(path);
		if (QStandardItem *genre = m_model->item(name->row(), GENRE); genre && (discogs.by != snurra_discogs_said::NONE || !tags.genre.isEmpty() || !tags.genre_by_hand.isEmpty() || !tags.genre_heard.isEmpty() || !tags.genre_heard_parts.isEmpty() || !genre->text().isEmpty())) {
			const bool known = discogs.by == snurra_discogs_said::OWN && !discogs.genre.isEmpty();
			genre->setText(!tags.genre_by_hand.isEmpty() ? tags.genre_by_hand : known ? discogs.genre : tags.genre);
			genre->setData(tags.genre, GENRE_FILE_ROLE);
			genre->setData(tags.genre_by_hand, GENRE_HAND_ROLE);
			QStringList said;
			if (!tags.genre_by_hand.isEmpty()) said << (tags.genre.isEmpty() ? tr("Given by hand") : tr("Given by hand; the file says %1").arg(tags.genre));
			else if (!known && !tags.genre.isEmpty()) said << tr("The file's own tag");
			if (discogs.by != snurra_discogs_said::NONE) {
				const QString shares = discogs.shares.isEmpty() ? discogs.genre : discogs.shares;
				said << (discogs.by == snurra_discogs_said::OWN ? tr("Discogs, on its artist's releases: %1") : discogs.by == snurra_discogs_said::OTHER ? tr("Discogs, of another version: %1") : tr("Discogs, of compilations it is on: %1")).arg(shares);
				if (discogs.year > 0) said << tr("First released %1").arg(discogs.year);
			}
			if (!tags.genre_heard.isEmpty())
				said << tr("Sounds like %1 (%2 over the next; a guess, still being taught)").arg(tags.genre_heard).arg(tags.genre_heard_sure, 0, 'f', 2);
			if (!tags.genre_heard_parts.isEmpty()) said << tr("Within it: %1").arg(tags.genre_heard_parts);
			genre->setToolTip(said.join(QLatin1Char('\n')));
		}
		/* What Discogs says and nothing else, whoever else has said what: to
		 * be held against the Genre column, and against another source. One
		 * not of the artist's own release says so. */
		if (QStandardItem *field = m_model->item(name->row(), DISCOGS); field && (discogs.by != snurra_discogs_said::NONE || !field->text().isEmpty())) {
			const QString as = discogs.by == snurra_discogs_said::OTHER ? tr("%1 (another version)") : discogs.by == snurra_discogs_said::COMPILED ? tr("%1 (compilation)") : QStringLiteral("%1");
			/* And what else it may as well be: speed garage and house are
			 * one record's label apart. */
			const QString genre = discogs.unsure.isEmpty() ? discogs.genre : tr("%1, or %2").arg(discogs.genre, discogs.unsure.join(QStringLiteral(", ")));
			field->setText(discogs.genre.isEmpty() ? QString() : as.arg(genre));
			field->setToolTip(discogs.year > 0 ? tr("%1\nFirst released %2").arg(discogs.shares).arg(discogs.year) : discogs.shares);
		}
		/* The person's: stars filled and not, and the colour as a swatch,
		 * its word beside it, before the name too (show_marks_of). */
		if (QStandardItem *stars = m_model->item(name->row(), RATING); stars && stars->data(KEY_ROLE).toInt() != tags.rating) {
			stars->setText(tags.rating > 0 ? QString(tags.rating, QChar(0x2605)) + QString(5 - tags.rating, QChar(0x2606)) : QString());
			stars->setData(tags.rating, KEY_ROLE);
			stars->setToolTip(tags.rating > 0 ? tr("%n star(s) of 5, given by hand: Alt+0 to Alt+5", nullptr, tags.rating) : QString());
			stars->setData(int(Qt::AlignLeft | Qt::AlignVCenter), Qt::TextAlignmentRole);
		}
		if (QStandardItem *colour = m_model->item(name->row(), COLOUR); colour && colour->data(COLOUR_ROLE).toString() != tags.colour) {
			const int place = snurra_colour_place(tags.colour);
			colour->setText(place > 0 ? colour_name(place) : QString());
			colour->setData(tags.colour, COLOUR_ROLE);
			colour->setData(place, KEY_ROLE);
			colour->setData(place > 0 ? QVariant(colour_swatch(place, fontMetrics().height() * 2 / 3, devicePixelRatioF())) : QVariant(), Qt::DecorationRole);
			name->setData(QVariant(), MARKS_ROLE);   /* its sign drawn again */
			if (marks.isEmpty()) marks = snurra_marks_by_key();
			show_marks_of(name, marks);
		}
		if (QStandardItem *added = m_model->item(name->row(), ADDED); added && tags.added_ms > 0 && added->data(KEY_ROLE).toLongLong() != tags.added_ms) {
			const QDateTime at = QDateTime::fromMSecsSinceEpoch(tags.added_ms);
			added->setText(shown_when(at));
			added->setData(tags.added_ms, KEY_ROLE);
			/* Its tooltip said when asked for (library_filter::data). */
		}
		if (QStandardItem *length = m_model->item(name->row(), LENGTH); length && tags.length_us > 0) {
			const qint64 s = (tags.length_us + 500000) / 1000000;
			length->setText(s >= 3600 ? QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'))
			                          : QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0')));
			length->setData(s, KEY_ROLE);
		}
		/* What a glance said, dimmed until all of the tune has been heard. */
		auto guess = [this](QStandardItem *item, bool guessed) {
			item->setData(guessed ? QVariant(QBrush(palette().color(QPalette::Disabled, QPalette::Text))) : QVariant(), Qt::ForegroundRole);
			if (item->column() != CATCHY && item->column() != ENERGY) item->setToolTip(guessed ? tr("Heard at a glance; scanned in full, it takes the place of this") : QString());
		};
		/* Said to be wrong, it is not shown (scan_badges.h). */
		for (const auto &[column, badge] : { std::pair(BPM, SNURRA_BADGE_BEATS), std::pair(KEY, SNURRA_BADGE_KEY), std::pair(LIKE, SNURRA_BADGE_YEAR),
			                             std::pair(CATCHY, SNURRA_BADGE_CATCHY), std::pair(ENERGY, SNURRA_BADGE_ENERGY) })
			if (QStandardItem *cell = m_model->item(name->row(), column); cell && !cell->text().isEmpty() && snurra_badge_of(tags.badges, badge) == SNURRA_BADGE_REFUSED) {
				cell->setText(QString());
				cell->setToolTip(QString());
				cell->setData(QVariant(), KEY_ROLE);
			}
		if (QStandardItem *scanned = m_model->item(name->row(), SCANNED); scanned && scanned->data(BADGES_ROLE) != QVariant(tags.badges)) {
			scanned->setData(tags.badges, BADGES_ROLE);
			scanned->setData(snurra_badges_found(tags.badges), KEY_ROLE);
		}
		if (QStandardItem *bpm = m_model->item(name->row(), BPM); bpm && tags.bpm > 0) {
			bpm->setText(QString::number(tags.bpm, 'f', 1));
			guess(bpm, tags.guessed & snurra_tags::BPM);
		}
		if (QStandardItem *like = m_model->item(name->row(), LIKE); like && tags.sounds_like > 0) {
			like->setText(QString::number(tags.sounds_like));
			guess(like, tags.guessed & snurra_tags::LIKE);
			like->setToolTip(tr("Sounds like music of %1, give or take %2 years%3").arg(tags.sounds_like).arg(tags.sounds_like_spread)
			                         .arg(tags.guessed & snurra_tags::LIKE ? tr("; heard at a glance") : QString())
			                 + (tags.sounds_like_parts.isEmpty() ? QString() : QLatin1Char('\n') + tr("Within it: %1").arg(tags.sounds_like_parts)));
		}
		if (QStandardItem *catchy = m_model->item(name->row(), CATCHY); catchy && tags.catchy >= 0) {
			/* Without its voice a guess, and told so: "Get Up, Stand Up"
			 * 40 without, 64 with. */
			catchy->setText(QString::number(tags.catchy) + (tags.catchy_sure ? QString() : QStringLiteral("?")));
			catchy->setToolTip(tags.catchy_said);
			guess(catchy, tags.guessed & snurra_tags::CATCHY);
		}
		if (QStandardItem *energy = m_model->item(name->row(), ENERGY); energy && tags.energy > 0) {
			energy->setText(QString::number(tags.energy));
			guess(energy, tags.guessed & snurra_tags::ENERGY);
			energy->setToolTip(tags.energy_said + (tags.guessed & snurra_tags::ENERGY ? tr("; heard at a glance") : QString()));
		}
		if (QStandardItem *key = m_model->item(name->row(), KEY); key && tags.key >= 0) {
			key->setText(snurra_key_name(tags.key));
			key->setData(tags.key, KEY_ROLE);
			guess(key, tags.guessed & snurra_tags::KEY);
		}
		quiet.reset();
		emit m_model->dataChanged(m_model->index(name->row(), 0), m_model->index(name->row(), COLUMNS - 1));
	}
	/* An artist's name now there is searched by (filterAcceptsRow). */
	/* Held while it filters again, as a search typed is: under folders each
	 * run of rows in or out was a remaking of its own, the 30 s a search once
	 * took, through a second door. */
	/* And a smart playlist's words: a row is listed before its tags come,
	 * and one it would show was left out until something was typed -- a
	 * list started in "rating:>=3" said 0 of 6. */
	if (!m_search->text().trimmed().isEmpty() || !m_smart.isEmpty()) {
		/* Not let go here where a caller holds it: a hold is not counted. */
		/* Only the rows changed looked at again, and the list touched only
		 * where one of them comes in or goes out: each batch of tags was
		 * every row looked at again, 100 to 200 ms of ten thousand,
		 * several times a second as a folder is read. */
		if (m_filter->changed_rows_flipped() > 0) {
			const bool holding = !m_folders->held();
			if (holding) m_folders->hold();
			m_filter->refilter();
			if (holding) m_folders->release();
		}
	}
	/* Sorted again a second and a half after tags begin to come, and so
	 * at most that often, not after each batch: ten thousand names compared as people count, a batch every
	 * few hundred milliseconds as a big folder is read, held the window
	 * up and moved the list under a finger. */
	if (dynamic) {
		m_resort_wanted = true;
		if (!m_resort->isActive()) m_resort->start();
	}
}

void snurra_library::find_tempos() {
	if (m_finding) return;
	/* What is there in full already is passed over tune by tune, where it is
	 * quick to tell (snurra_scan_pipeline::fresh); here, what is plainly so. */
	QStringList wanted;
	for (int row = 0; row < m_model->rowCount(); ++row) {
		const auto lacks = [&](int column) {
			const QStandardItem *item = m_model->item(row, column);
			return item->text().isEmpty() || item->data(Qt::ForegroundRole).isValid();
		};
		if (lacks(BPM) || lacks(KEY) || lacks(CATCHY) || lacks(LIKE) || lacks(ENERGY)) wanted << m_model->item(row, NAME)->data(PATH_ROLE).toString();
	}
	if (wanted.isEmpty()) {
		set_status(tr("Every tune listed has its tempo and key"));
		return;
	}
	set_status(tr("Scanning %n tune(s) in full ...", nullptr, int(wanted.size())));
	m_finding = true;
	m_found = 0;
	m_asked = int(wanted.size());
	m_wanted = QSet<QString>(wanted.begin(), wanted.end());
	m_find->setEnabled(false);
	show_loading();
	snurra_scanner::shared().scan(wanted);
}

/* One more of those asked for, done: from the scanner, in this thread. */
void snurra_library::tune_scanned(const QString &path) {
	if (!m_finding || !m_wanted.remove(path)) return;
	if (QStandardItem *item = m_items.value(path); item && (!m_model->item(item->row(), BPM)->text().isEmpty() || !m_model->item(item->row(), KEY)->text().isEmpty())) ++m_found;
	show_loading();
	if (!m_wanted.isEmpty()) {
		set_status(tr("Scanning in full: %1 of %2 done").arg(m_asked - m_wanted.size()).arg(m_asked));
		return;
	}
	m_finding = false;
	m_find->setEnabled(true);
	set_status(tr("A tempo or key found for %1 of %n tune(s)", nullptr, m_asked).arg(m_found));
}

/* The rows in sight that nothing is known of, glanced at: so a library
 * never scanned fills in under the eye, and a phone hears what is looked
 * at and not ten thousand tunes. */
void snurra_library::glance_at_rows() {
	if (!isVisible() || !snurra_scanner::quick_on()) return;
	QStringList unknown;
	for (QModelIndex at = m_view->indexAt(QPoint(4, 4)); at.isValid(); at = m_view->indexBelow(at)) {
		if (m_view->visualRect(at).top() > m_view->viewport()->height()) break;
		if (library_folders_model::is_folder(at) || library_folders_model::is_track(at)) continue;
		if (!at.siblingAtColumn(BPM).data().toString().isEmpty() || !at.siblingAtColumn(KEY).data().toString().isEmpty()) continue;
		const QString path = at.siblingAtColumn(NAME).data(PATH_ROLE).toString();
		if (QFileInfo(path).isFile()) unknown << path;
	}
	if (!unknown.isEmpty()) snurra_scanner::shared().glance(unknown);
}

/* All of it in full ahead, and their lyrics last (scanner.h), what is
 * listed being the library. */
void snurra_library::scan_ahead() {
	if (!snurra_scanner::ahead_on()) return;
	QStringList all;
	for (int row = 0; row < m_model->rowCount(); ++row) {
		const QString path = m_model->item(row, NAME)->data(PATH_ROLE).toString();
		if (QFileInfo(path).isFile()) all << path;
	}
	snurra_scanner::shared().ahead(all);
}

void snurra_library::add_ahead_menu(QMenu *into) {
	QMenu *menu = into->addMenu(tr("Scanned ahead"));
	menu->setObjectName(QStringLiteral("snurra-scan-ahead-menu"));
	auto toggle = [&](const QString &words, const QString &key, bool now, const QString &name) {
		QAction *one = menu->addAction(words);
		one->setObjectName(name);
		one->setCheckable(true);
		one->setChecked(now);
		connect(one, &QAction::toggled, this, [this, key](bool on) {
			QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(key, on);
			if (!on) return;
			if (key == QLatin1String("scan/quick")) glance_at_rows();
			else scan_ahead();
		});
	};
	toggle(tr("What is in sight, and what is put on a deck"), QStringLiteral("scan/quick"), snurra_scanner::quick_on(), QStringLiteral("snurra-scan-quick"));
	toggle(tr("The whole library, in full, behind everything else"), QStringLiteral("scan/ahead"), snurra_scanner::ahead_on(), QStringLiteral("snurra-scan-ahead"));
	toggle(tr("And then each tune's lyrics, by Whisper, while nothing plays"), QStringLiteral("scan/lyrics_ahead"), snurra_scanner::lyrics_ahead_on(),
	       QStringLiteral("snurra-lyrics-ahead"));
}

/* Into a file asked for; the tunes' tags are read again, so not here. */
void snurra_library::write_scans(const QStringList &paths, bool xml) {
	const QString to = snurra_save_file_name(this, tr("What the scans found, for other programs"), QDir::homePath() + (xml ? QStringLiteral("/snurra.xml") : QStringLiteral("/snurra.json")),
	                                         xml ? tr("rekordbox XML (*.xml)") : tr("JSON (*.json)"));
	if (to.isEmpty()) return;
	const QString name = crate().isEmpty() ? QStringLiteral("snurra") : crate();
	QPointer<snurra_library> self(this);
	QThreadPool::globalInstance()->start([self, paths, xml, to, name] {
		const QByteArray said = xml ? snurra_rekordbox_xml(paths, name) : snurra_scans_json(paths);
		/* Whole or not at all where it is a path; what Android's dialog
		 * hands out is none, and is written as picked (qtkit_picked.h). */
		bool written = false;
		QString why;
		if (to.startsWith(QLatin1String("content:"))) {
			QFile file(to);
			written = qtkit_open_picked(file, QIODevice::WriteOnly | QIODevice::Truncate) && file.write(said) == said.size();
			why = file.errorString();
		} else {
			QSaveFile file(to);
			written = file.open(QIODevice::WriteOnly) && file.write(said) == said.size() && file.commit();
			why = file.errorString();
		}
		if (!written) qCWarning(library_log, "the scans of %d tunes could not be written to %s: %s", int(paths.size()), qUtf8Printable(to), qUtf8Printable(why));
		QMetaObject::invokeMethod(QCoreApplication::instance(), [self, written, to, why, many = int(paths.size())] {
			if (self) self->set_status(written ? tr("%n tune(s) written to %1", nullptr, many).arg(qtkit_picked_name(to)) : tr("%1 could not be written: %2").arg(qtkit_picked_name(to), why));
		}, Qt::QueuedConnection);
	});
}

QStringList snurra_library::chosen() const {
	QStringList paths;
	/* Tracks of one mix are its one file, once. */
	QSet<QString> had;
	for (const QModelIndex &index : m_view->selectionModel()->selectedRows(NAME)) {
		const QString path = index.data(PATH_ROLE).toString();
		if (library_folders_model::is_folder(index) || had.contains(path)) continue;
		had.insert(path);
		paths << path;
	}
	return paths;
}

QList<snurra_part> snurra_library::chosen_parts() const {
	QList<snurra_part> parts;
	const QModelIndexList rows = m_view->selectionModel()->selectedRows(NAME);
	QSet<QString> whole;
	for (const QModelIndex &row : rows)
		if (!library_folders_model::is_folder(row) && !library_folders_model::is_track(row)) whole.insert(row.data(PATH_ROLE).toString());
	for (const QModelIndex &row : rows) {
		if (library_folders_model::is_folder(row)) continue;
		const QString path = row.data(PATH_ROLE).toString();
		if (!library_folders_model::is_track(row)) parts << snurra_part{ path };
		else if (!whole.contains(path)) parts << snurra_part{ path, row.data(FROM_ROLE).toLongLong(), row.data(TO_ROLE).toLongLong() };
	}
	return parts;
}

void snurra_library::choose_row(int at) {
	/* The rows as they are seen, folders and all, from the top. */
	QModelIndex index = m_folders->index(0, NAME, m_view->rootIndex());
	if (!index.isValid()) return;
	for (int i = 0; i < at; ++i) {
		const QModelIndex next = m_view->indexBelow(index);
		if (!next.isValid()) break;
		index = next;
	}
	m_view->setCurrentIndex(index);
	m_view->selectionModel()->select(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
	m_view->scrollTo(index);
}

void snurra_library::set_match(int key, double bpm, const QString &deck) {
	QColor tint = palette().color(QPalette::Highlight);
	tint.setAlpha(80);
	QStringList said;
	if (key >= 0) said << snurra_key_name(key);
	if (bpm > 0) said << tr("%1 BPM").arg(bpm, 0, 'f', 1);
	m_filter->set_match(key, bpm, tint, tr("Mixes with %1 (%2)").arg(deck, said.join(QStringLiteral(", "))));
	if (key != m_match_key || bpm != m_match_bpm || deck != m_match_deck) {
		m_match_key = key;
		m_match_bpm = bpm;
		m_match_deck = deck;
		relate_soon();
	}
}

bool snurra_library::key_matches(int row) const {
	QStandardItem *item = m_items.value(shown().value(row));
	return item && m_filter->key_mixes(m_filter->mapFromSource(item->index()).siblingAtColumn(KEY));
}

bool snurra_library::bpm_matches(int row) const {
	QStandardItem *item = m_items.value(shown().value(row));
	return item && m_filter->bpm_mixes(m_filter->mapFromSource(item->index()).siblingAtColumn(BPM));
}

void snurra_library::step_choice(int by) {
	QModelIndex index = m_view->currentIndex().siblingAtColumn(NAME);
	if (!index.isValid()) {
		index = m_folders->index(0, NAME, m_view->rootIndex());
		if (by < 0)
			for (QModelIndex next = m_view->indexBelow(index); next.isValid(); next = m_view->indexBelow(next)) index = next;
	} else {
		for (int i = 0; i < std::abs(by); ++i) {
			const QModelIndex next = by > 0 ? m_view->indexBelow(index) : m_view->indexAbove(index);
			if (!next.isValid()) break;
			index = next;
		}
	}
	if (!index.isValid()) return;
	m_view->setCurrentIndex(index);
	m_view->selectionModel()->select(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
	m_view->scrollTo(index);
}

QWidget *snurra_library::list() const {
	return m_view;
}

void snurra_library::identify(const QStringList &paths) {
	if (paths.isEmpty() || m_identifying) return;
	/* AcoustID's key, asked for here and kept: without one Identify said
	 * "set acoustid/key", a setting nothing in the program could set, so
	 * a phone could never identify (seen 2026-12-13). The key is the
	 * person's own to register. */
	if (snurra_acoustid_key().isEmpty()) {
		snurra_ask_line(this, tr("An AcoustID key"),
		                tr("Identify asks AcoustID, which wants a key of each person using it: "
		                   "register one, free, at acoustid.org, and paste it here. It is kept for next time."),
		                QString(), [this, paths](const QString &line) {
			                const QString key = line.trimmed();
			                if (key.isEmpty()) return;
			                QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("acoustid/key"), key);
			                identify(paths);
		                });
		return;
	}
	stop_identify();
	m_identifying = true;
	m_identify->setEnabled(false);
	m_prints_stop = false;
	m_asking = m_identify_asked = int(paths.size());
	const int run = ++m_identify_run;
	show_loading();
	set_status(tr("Identifying %n tune(s) through AcoustID ...", nullptr, int(paths.size())));
	QPointer<snurra_library> self(this);
	m_prints = std::thread([this, paths, self, run] {
		snurra_name_thread("snurra names");
		for (const QString &path : paths) {
			if (m_prints_stop.load()) return;
			const snurra_fingerprint print = snurra_fingerprint_of(path, 120, [this] { return m_prints_stop.load(); });
			QMetaObject::invokeMethod(this, [self, path, print, run] {
				/* Stopped, or another begun: not asked of AcoustID. */
				if (!self || run != self->m_identify_run || !self->m_identifying) return;
				auto done = [self, path, run](const snurra_identity &identity, const QString &error) {
					if (!self) return;
					if (identity.found()) {
						snurra_cache_identity(path, identity);
						snurra_tags tags;
						tags.title = identity.title;
						tags.artist = identity.artist;
						self->tagged({ { path, tags } });
						self->set_status(tr("AcoustID: %1 -- %2").arg(identity.title, identity.artist));
					} else {
						self->set_status(tr("%1: %2").arg(QFileInfo(path).fileName(), error));
					}
					/* An answer to a run stopped since: told, not counted
					 * against the one under way. */
					if (run != self->m_identify_run) return;
					if (--self->m_asking <= 0) {
						self->m_identifying = false;
						self->m_identify->setEnabled(true);
					}
					self->show_loading();
				};
				if (!print.valid()) done(snurra_identity{}, tr("no fingerprint could be made"));
				else snurra_identify(self->m_network, print, int(std::lround(print.length)), done);
			});
		}
	});
}

#ifdef CONFIG_SNURRA_KNOWN
void snurra_library::find_tunes_in(const QStringList &sets) {
	if (sets.isEmpty() || finding_tunes()) return;
	stop_finding_tunes();
	m_hunt_stop = false;
	m_hunting = int(sets.size());
	m_hunted = 0;
	show_loading();
	set_status(tr("Listening through %n file(s) for your tunes ...", nullptr, int(sets.size())));
	QPointer<snurra_library> self(this);
	m_hunt = std::thread([this, sets, self] {
		snurra_name_thread("snurra hunt");
		const auto stop = [this] { return m_hunt_stop.load(); };
		snurra_known_tunes &known = snurra_known_tunes::shared();
		for (int i = 0; i < sets.size(); ++i) {
			const QString set = sets[i], title = snurra_title_of(set);
			QString said;
			snurra_tags tags;
			known.gather();
			if (known.count() == 0) {
				said = tr("No tunes are known by ear yet: scan the library in full first");
			} else if (snurra_has_own_tracks(set)) {
				said = tr("%1 has a tracklist of its own").arg(title);
			} else {
				int last = -1;
				const std::vector<snurra_known_tunes::part_t> parts = known.parts_of(set, stop, [&](double part) {
					const int now = int(part * 100);
					if (now == last) return;
					last = now;
					QMetaObject::invokeMethod(this, [self, i, now] {
						if (!self || !self->finding_tunes()) return;
						self->m_hunted = i * 100 + now;
						self->show_loading();
					});
				});
				if (stop()) return;
				if (parts.empty()) said = tr("None of the %n tune(s) known by ear is in %1", nullptr, known.count()).arg(title);
				else if (parts.size() == 1 && double(snurra_read_tags(set).length_us) / 1e6 <= SHORTEST_SET_S) {
					/* A part of a tune, or the tune in another file: said, and
					 * no tracklist of one. */
					const snurra_known_tunes::part_t &part = parts.front();
					auto clock = [](double s) { return snurra_tile::clock_text(qint64(std::max(0.0, s) * 1e6)); };
					said = tr("%1: from %2 to %3 it is %4, from %5 on").arg(title, clock(part.from_s), clock(part.to_s), snurra_title_of(part.path), clock(part.at_s));
				} else if (snurra_put_tracks(set, parts).isEmpty()) said = tr("The tunes found in %1 could not be written down").arg(title);
				else {
					said = tr("%n of your tunes found in %1", nullptr, int(parts.size())).arg(title);
					tags = snurra_read_tags(set);
					tags.chapters = snurra_read_chapters(set);
				}
			}
			QMetaObject::invokeMethod(this, [self, set, said, tags, i, last = i + 1 == sets.size()] {
				if (!self || !self->finding_tunes()) return;
				/* Looked through before: its tracks anew. */
				if (QStandardItem *item = self->m_items.value(set); item && !tags.chapters.empty()) {
					item->removeRows(0, item->rowCount());
					self->tagged({ { set, tags } });
				}
				self->set_status(said);
				self->m_hunted = (i + 1) * 100;
				if (last) self->m_hunting = 0;
				self->show_loading();
			});
		}
	});
}

void snurra_library::stop_finding_tunes() {
	m_hunt_stop = true;
	if (m_hunt.joinable()) m_hunt.join();
	if (m_hunting > 0) set_status(tr("Stopped looking for your tunes"));
	m_hunting = 0;
	show_loading();
}
#endif

void snurra_library::stop_identify() {
	m_prints_stop = true;
	if (m_prints.joinable()) m_prints.join();
	m_identifying = false;
	if (m_identify) m_identify->setEnabled(true);
	show_loading();
}

void snurra_library::stop_tempos() {
	if (m_finding) snurra_scanner::shared().stop_scans();
	m_finding = false;
	m_wanted.clear();
	if (m_find) m_find->setEnabled(true);
	show_loading();
}

void snurra_library::stop_scan() {
	m_stop = true;
	if (m_thread.joinable()) m_thread.join();
	m_scanning = false;
	m_filling = false;
	show_loading();
	m_look_stop = true;
	if (m_looker.joinable()) m_looker.join();
	m_looking = false;
	m_seen_folders.clear();
}

void snurra_library::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	/* A phone on its side: what the status says costs a tune's row, of
	 * four. */
	m_status->setVisible(!m_touch || height() > 240);
	fold_buttons();
	fit_columns();
}

bool snurra_library::event(QEvent *event) {
	/* Come back to, from wherever a tune was just saved. */
	if (event->type() == QEvent::WindowActivate && (!m_looked.isValid() || m_looked.elapsed() > 2000)) look_again();
	const bool done = QWidget::event(event);
	/* The desktop's letters changed: the list's scaled from them anew. */
	if (event->type() == QEvent::FontChange && m_zoom != 100) apply_zoom();
	return done;
}

void snurra_library::zoom_by(int steps) {
	/* From the step nearest to where it is. */
	int at = 0;
	for (int i = 0; i < int(std::size(ZOOM_STEPS)); ++i)
		if (std::abs(ZOOM_STEPS[i] - m_zoom) < std::abs(ZOOM_STEPS[at] - m_zoom)) at = i;
	const int to = std::clamp(at + steps, 0, int(std::size(ZOOM_STEPS)) - 1);
	if (to == at && m_zoom_chosen) {
		qCDebug(library_log, "text size at its %s already, %d %%", steps > 0 ? "largest" : "smallest", m_zoom);
		return;
	}
	/* A choice, kept, even where it is the size followed: a step back to
	 * 100 is the person's 100. */
	m_zoom_chosen = true;
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(ZOOM_KEY, ZOOM_STEPS[to]);
	set_zoom(ZOOM_STEPS[to]);
}

void snurra_library::follow_zoom() {
	m_zoom_chosen = false;
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(ZOOM_KEY);
	set_zoom(100);
}

void snurra_library::set_zoom(int percent) {
	qCInfo(library_log, "the list's text at %d %% of the desktop's, %s", percent, m_zoom_chosen ? "chosen" : "followed");
	m_zoom = percent;
	apply_zoom();
	set_status(m_zoom_chosen ? tr("Text at %1 %: Ctrl+0 for the usual size").arg(percent) : tr("Text at the usual size"));
}

/* The list's and the related tunes' font, the header with them: the
 * library's own scaled, or, at 100, none of their own, so they follow the
 * desktop's as before. Their widths fitted again, by the new letters. */
void snurra_library::apply_zoom() {
	QFont scaled = font();
	snurra_scale_font(scaled, m_zoom / 100.0);
	for (QWidget *one : { static_cast<QWidget *>(m_view), static_cast<QWidget *>(m_related_list) }) {
		if (!one) continue;
		one->setFont(m_zoom == 100 ? QFont() : scaled);
		if (m_zoom == 100) one->setAttribute(Qt::WA_SetFont, false);
	}
	if (m_touch) set_touch(true);   /* a finger's rows, as high as the letters ask */
	fit_columns();
}

void snurra_library::add_zoom_menu(QMenu *into) {
	QMenu *size = into->addMenu(m_zoom_chosen ? tr("Text size: %1 %").arg(m_zoom) : tr("Text size"));
	size->setObjectName(QStringLiteral("snurra-text-size"));
	const struct {
		int steps;
		const char *text, *name;
		QKeySequence keys;
	} lines[] = {
		{ 1, QT_TR_NOOP("Larger"), "snurra-text-larger", QKeySequence(Qt::CTRL | Qt::Key_Plus) },
		{ -1, QT_TR_NOOP("Smaller"), "snurra-text-smaller", QKeySequence(Qt::CTRL | Qt::Key_Minus) },
		{ 0, QT_TR_NOOP("The usual size"), "snurra-text-usual", QKeySequence(Qt::CTRL | Qt::Key_0) },
	};
	for (const auto &one : lines) {
		QAction *line = size->addAction(tr(one.text));
		line->setObjectName(QLatin1String(one.name));
		line->setShortcut(one.keys);
		/* The usual size ticked while it is followed. */
		if (one.steps == 0) {
			line->setCheckable(true);
			line->setChecked(!m_zoom_chosen);
		}
		const int steps = one.steps;
		connect(line, &QAction::triggered, this, [this, steps] {
			if (steps == 0) follow_zoom();
			else zoom_by(steps);
		});
	}
}

bool snurra_library::eventFilter(QObject *watched, QEvent *event) {
	if (m_view && watched == m_view->viewport() && event->type() == QEvent::Resize) {
		fit_columns();
		if (m_loading) place_loading();
	}
	/* A width changed while the header is held is the person's. */
	if (m_view && watched == m_view->header()->viewport()) {
		/* The left button only: a right press opens the header's menu,
		 * which takes the release, so the header stayed "held" and the next
		 * resize of the window was kept as widths the person had dragged
		 * -- the columns fitted no more, the name cut beside an empty
		 * Released (Xvfb, 2026-12-24). */
		if ((event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)
		    && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
			m_header_held = true;
		else if (event->type() == QEvent::MouseButtonRelease) m_header_held = false;
	}
	return QWidget::eventFilter(watched, event);
}

/*
 * Narrow -- a phone's portrait -- the name had what the four fixed
 * columns left: 38 of 370 at 412 wide (2026-11-13). Where it would have
 * under 20 letters, Folder is hidden -- the search still finds by it --
 * and Artist takes a quarter of what BPM and Key leave; wide again, both
 * come back as they were first set.
 */
void snurra_library::fit_columns() {
	if (!m_view) return;
	QHeaderView *header = m_view->header();
	/* The list's letters, which its text size scales (#browser-zoom). */
	const int letter = m_view->fontMetrics().horizontalAdvance(QLatin1Char('M'));
	const int width = m_view->viewport()->width() > 0 ? m_view->viewport()->width() : this->width();
	/* Without the date, which comes only where there is room for it too. */
	const int fixed = letter * (12 + 4 + 7 + 12 + 6);
	const bool narrow = width - fixed < letter * 20;
	m_fitting = true;
	if (m_fields.isEmpty()) {
		m_narrow = narrow;
		header->setSectionHidden(FOLDER, narrow);
		/* By a folder nobody sees, the names look to be in no order. */
		/* In a playlist that sort is its own order, kept however narrow. */
		if (narrow && header->sortIndicatorSection() == FOLDER && crate().isEmpty()) m_view->sortByColumn(NAME, Qt::AscendingOrder);
		header->setSectionHidden(CATCHY, narrow);
		for (int column : { ALBUM, GENRE, LENGTH, LIKE, PLAYS, PLAYED, ADDED, COLOUR, COMMENT, LABEL, REMIXER, BITRATE, TYPE, ENERGY, DISCOGS })
			header->setSectionHidden(column, true);   /* once asked for */
		header->setSectionHidden(RELEASED, width - fixed - letter * LETTERS[RELEASED] < letter * 20);
		/* The stars where there is room for them too: the colour is before
		 * the name already. */
		header->setSectionHidden(RATING, width - fixed - letter * (LETTERS[RELEASED] + LETTERS[RATING]) < letter * 20);
		/* And what was scanned, last: the least of them to choose a tune by. */
		header->setSectionHidden(SCANNED, width - fixed - letter * (LETTERS[RELEASED] + LETTERS[RATING] + LETTERS[SCANNED]) < letter * 20);
	}
	if (!m_columns_set) {
		/* Narrow, Artist is sized at every width, not only on becoming
		 * narrow: sized once for the width it first had, it kept that
		 * when the list settled narrower, and the name fell under half
		 * (seen at a phone's 412, 2026-12-08). The name keeps half the
		 * list at least. */
		int others = 0;
		QHash<int, int> wanted;
		for (int column = NAME + 1; column < COLUMNS; ++column) {
			if (header->isSectionHidden(column)) continue;
			int wide = letter * LETTERS[column];
			/* Five stars whole: a star is wider than an M in some fonts,
			 * and the list's showed three and an ellipsis. */
			if (column == RATING) wide = std::max(wide, m_view->fontMetrics().horizontalAdvance(QString(5, QChar(0x2605))) + letter * 2);
			if (column == SCANNED) wide = snurra_badges_wide(m_view->fontMetrics().height()) + letter;
			if (column == ARTIST && narrow) wide = std::max(letter * 4, std::min((width - letter * (4 + 7)) / 4, width / 2 - letter * (4 + 7)));
			wanted.insert(column, wide);
			others += wide;
		}
		/* Many columns asked for -- comment, label, remixer beside the
		 * usual -- and the name kept room for 20 letters, or two fifths of
		 * a narrower list: the others share what is left by what each
		 * wants. Given what was over, the name read "Ap..." beside a list
		 * scrolled sideways (Xvfb, 640 px, eight columns, 2026-12-25). */
		const int indent = m_view->indentation() * (m_view_mode == tree_view ? 2 : 0);
		const int room = width - indent - std::min(letter * 20, width * 2 / 5);
		if (others > room && room > 0) {
			qCDebug(library_log, "%d columns want %d px beside the name, %d there: each given its share", int(wanted.size()), others, room);
			/* Not under its own title where there is room for the titles --
			 * "Bitrat" at three letters -- and where there is not, the name
			 * first: a phone's 412 px with eight columns, down to three
			 * letters. Those a share would put under their least are given
			 * it, and the rest share what that leaves, until none is. */
			for (const bool titled : { true, false }) {
				QHash<int, int> least;
				int floors = 0;
				for (auto one = wanted.cbegin(); one != wanted.cend(); ++one) {
					const int title = header->fontMetrics().horizontalAdvance(m_model->headerData(one.key(), Qt::Horizontal).toString()) + letter;
					least.insert(one.key(), std::min(one.value(), titled ? title : letter * 3));
					floors += least.value(one.key());
				}
				if (titled && floors > room) continue;
				QHash<int, int> given;
				QList<int> sharing = wanted.keys();
				int left = room;
				for (bool pinned = true; pinned && !sharing.isEmpty();) {
					pinned = false;
					int asked = 0;
					for (int column : std::as_const(sharing)) asked += wanted.value(column);
					const double share = asked > 0 ? double(std::max(0, left)) / asked : 0;
					for (int column : std::as_const(sharing))
						if (int(wanted.value(column) * share) < least.value(column)) {
							given.insert(column, least.value(column));
							left -= least.value(column);
							sharing.removeOne(column);
							pinned = true;
							break;
						}
					if (!pinned)
						for (int column : std::as_const(sharing)) given.insert(column, int(wanted.value(column) * share));
				}
				others = 0;
				for (int wide : std::as_const(given)) others += wide;
				wanted = given;
				break;
			}
		}
		for (auto one = wanted.cbegin(); one != wanted.cend(); ++one) header->resizeSection(one.key(), one.value());
		header->resizeSection(NAME, std::max(letter * 6, width - others - indent));
	}
	m_fitting = false;
}

/* The columns in sight, in the order they stand. */
QList<int> snurra_library::fields_shown() const {
	QList<int> shown;
	const QHeaderView *header = m_view->header();
	for (int at = 0; at < header->count(); ++at)
		if (const int column = header->logicalIndex(at); !header->isSectionHidden(column)) shown << column;
	return shown;
}

/* The person's columns, kept; none, the usual ones as they fit. */
void snurra_library::choose_fields(const QList<int> &fields) {
	m_fields = fields;
	QStringList names;
	for (int column : fields) names << QLatin1String(FIELD[column]);
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (fields.isEmpty()) kept.remove(FIELDS_KEY);
	else kept.setValue(FIELDS_KEY, names.join(QLatin1Char(' ')));
	place_fields();
	fit_columns();
}

void snurra_library::place_fields() {
	QHeaderView *header = m_view->header();
	m_fitting = true;
	if (m_fields.isEmpty()) {
		for (int column = 0; column < COLUMNS; ++column) {
			header->moveSection(header->visualIndex(column), column);
			header->setSectionHidden(column, false);   /* fit_columns takes what does not fit */
		}
	} else {
		int at = 1;   /* the name first */
		for (int column : std::as_const(m_fields))
			if (column != NAME) header->moveSection(header->visualIndex(column), at++);
		for (int column = NAME + 1; column < COLUMNS; ++column) header->setSectionHidden(column, !m_fields.contains(column));
	}
	m_fitting = false;
}

void snurra_library::fit_columns_again() {
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(COLUMNS_KEY);
	m_columns_set = false;
	fit_columns();
}

/*
 * The marks (marks.h) as a small sign before the name, the decoration's
 * place, one glyph a kind: a check, in the text's colour dimmed, for a
 * tune played within the night -- small, so a list of names stays a list
 * of names. Said in the tooltip too, with when.
 */
void snurra_library::show_marks_of(QStandardItem *name, const QHash<QString, QMap<QString, QString>> &all) {
	if (!name) return;
	const QString path = name->data(PATH_ROLE).toString();
	const QMap<QString, QString> marks = all.value(snurra_kept_key(path, -1));
	const QDateTime played = QDateTime::fromString(marks.value(QStringLiteral("played")), Qt::ISODate);
	const bool lately = snurra_played_lately(played);
	/* How often and when last, in their columns, by the numbers sorted and
	 * searched by. */
	const int plays = snurra_plays_of(marks);
	if (QStandardItem *count = m_model->item(name->row(), PLAYS); count && count->data(KEY_ROLE).toInt() != plays) {
		count->setText(plays > 0 ? QString::number(plays) : QString());
		count->setData(plays, KEY_ROLE);
		count->setToolTip(plays > 0 ? tr("Heard played %n time(s), for 20 s or half of it at the least", nullptr, plays) : QString());
	}
	const qint64 played_ms = played.isValid() ? played.toMSecsSinceEpoch() : 0;
	if (QStandardItem *last = m_model->item(name->row(), PLAYED); last && last->data(KEY_ROLE).toLongLong() != played_ms) {
		last->setText(played.isValid() ? shown_when(played) : QString());
		last->setData(played_ms, KEY_ROLE);
		last->setToolTip(played.isValid() ? tr("Last played %1").arg(QLocale().toString(played.toLocalTime(), QLocale::LongFormat)) : QString());
	}
	QString tip = name->data(TIP_ROLE).toString();
	const int kind = name->data(KIND_ROLE).toInt();
	if (kind > 0) tip += QLatin1Char('\n') + (kind == 2 ? tr("Video") : tr("Music"));
	if (lately) tip += QLatin1Char('\n') + tr("Played at %1").arg(QLocale().toString(played.toLocalTime().time(), QLocale::ShortFormat));
	/* Only what has changed: told for every tune at every mark, 10700 of
	 * them, it held the window for a fifth of a second. */
	const QString said = lately ? QStringLiteral("played") : QString();
	const QVariant was = name->data(MARKS_ROLE);
	if (was.isValid() && was.toString() == said && name->toolTip() == tip) return;
	name->setToolTip(tip);
	name->setData(said, MARKS_ROLE);
	const QStandardItem *colour = m_model->item(name->row(), COLOUR);
	const int place = colour ? colour->data(KEY_ROLE).toInt() : 0;
	name->setData(sign_of(name->data(KIND_ROLE).toInt(), lately, place > 0 ? colour_of(place) : QColor()), Qt::DecorationRole);
}

/* Before a name, what it is and whether it was played: a film a filled
 * frame with a play mark in it, music a note, then a check or the room for
 * one, so every name starts at one place. (The holder, 2026-12-16: "it is
 * impossible to see which file is music and which is video".) */
QPixmap snurra_library::sign_of(int kind, bool played, const QColor &colour) const {
	const int size = std::max(8, fontMetrics().height() * 2 / 3);
	const QColor text = palette().color(QPalette::Text), accent = palette().color(QPalette::Highlight);
	static QHash<QString, QPixmap> made;
	const double ratio = devicePixelRatioF();
	const QString key = QStringLiteral("%1 %2 %3 %4 %5 %6 %7").arg(kind).arg(played).arg(size).arg(text.rgba()).arg(accent.rgba()).arg(ratio).arg(colour.isValid() ? colour.rgba() : 0);
	if (const auto found = made.constFind(key); found != made.constEnd()) return *found;
	if (made.size() > 64) made.clear();
	const int film = size * 3 / 2;
	/* A colour tag first, a bar as rekordbox's column is, or the room for
	 * one: every name starts at one place. */
	const int bar = std::max(3, size / 3);
	const int lead = bar + size / 4;
	QPixmap sign(QSize(lead + film + size / 3 + size, size) * ratio);
	sign.setDevicePixelRatio(ratio);
	sign.fill(Qt::transparent);
	QPainter painter(&sign);
	painter.setRenderHint(QPainter::Antialiasing);
	if (colour.isValid()) {
		painter.setPen(Qt::NoPen);
		painter.setBrush(colour);
		painter.drawRoundedRect(QRectF(0, 0, bar, size), bar / 2.0, bar / 2.0);
	}
	painter.translate(lead, 0);
	QColor ink = text;
	ink.setAlphaF(0.55f);
	if (kind == 2) {
		painter.setPen(Qt::NoPen);
		painter.setBrush(accent);
		painter.drawRoundedRect(QRectF(0, 0, film, size), size / 6.0, size / 6.0);
		painter.setBrush(snurra_mark_on(palette().color(QPalette::HighlightedText), accent));
		painter.drawPolygon(QPolygonF{ QPointF(film * 0.36, size * 0.22), QPointF(film * 0.36, size * 0.78), QPointF(film * 0.72, size * 0.5) });
	} else if (kind == 1) {
		/* An eighth note: its head, its stem, its flag. */
		painter.setPen(Qt::NoPen);
		painter.setBrush(ink);
		painter.drawEllipse(QRectF(film * 0.22, size * 0.62, size * 0.42, size * 0.34));
		painter.setPen(QPen(ink, std::max(1.2, size / 9.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		const double stem = film * 0.22 + size * 0.40;
		painter.drawPolyline(QPolygonF{ QPointF(stem, size * 0.78), QPointF(stem, size * 0.08), QPointF(stem + size * 0.32, size * 0.36) });
	}
	if (played) {
		painter.setPen(QPen(ink, std::max(1.5, size / 7.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		const double at = film + size / 3;
		painter.drawPolyline(QPolygonF{ QPointF(at + size * 0.15, size * 0.55), QPointF(at + size * 0.4, size * 0.8), QPointF(at + size * 0.85, size * 0.2) });
	}
	painter.end();
	made.insert(key, sign);
	return sign;
}

/* Written beside them now, not in 20 s: a list opened before would read
 * the old (beside.h); shown at once, in their rows, where they stand. */
void snurra_library::set_genre(const QStringList &paths, const QString &genre) {
	for (const QString &path : paths) snurra_put_genre_beside(path, genre);
	snurra_write_beside_now();
	/* Shown as any change of a row is, where it stands (tagged): given by
	 * hand, else heard, else the file's. */
	std::vector<std::pair<QString, snurra_tags>> told;
	for (const QString &path : paths)
		if (snurra_tags tags; m_items.contains(path) && tags_of(path, tags)) told.emplace_back(path, tags);
	if (!told.empty()) tagged(told);
	qCInfo(library_log, "%d tunes given the genre \"%s\" by hand", int(paths.size()), qUtf8Printable(genre));
}

void snurra_library::set_rating(const QStringList &paths, int stars) {
	stars = std::clamp(stars, 0, 5);
	for (const QString &path : paths) snurra_put_rating_beside(path, stars);
	qCInfo(library_log, "%d tunes given %d stars by hand", int(paths.size()), stars);
	kept_by_hand(paths, "stars");
}

void snurra_library::set_colour(const QStringList &paths, const QString &colour) {
	const QString word = snurra_colour_place(colour) > 0 ? colour : QString();
	for (const QString &path : paths) snurra_put_colour_beside(path, word);
	qCInfo(library_log, "%d tunes given the colour \"%s\" by hand", int(paths.size()), qUtf8Printable(word));
	kept_by_hand(paths, "colour");
}

/* What a person gave them, written beside them now and shown where they
 * stand, as the genre is -- or said, where nothing can be kept. */
void snurra_library::kept_by_hand(const QStringList &paths, const char *what) {
	snurra_write_beside_now();
	if (!snurra_beside_on()) {
		qCInfo(library_log, "%s of %d tunes not kept: writing beside the tunes is turned off (scan/beside)", what, int(paths.size()));
		set_status(tr("Not kept: writing what is known beside the tunes is turned off"));
		return;
	}
	std::vector<std::pair<QString, snurra_tags>> told;
	for (const QString &path : paths)
		if (snurra_tags tags; m_items.contains(path) && tags_of(path, tags)) told.emplace_back(path, tags);
	if (!told.empty()) tagged(told);
	/* Kept in the store's rows too, so the list opened again shows them
	 * before the files are looked at. */
	snurra_store_rows(told);
}

/* The bar, from what is under way: the list read, then the scans asked
 * for, then Identify -- worked out each time rather than set and cleared,
 * so no way of ending leaves it standing. */
void snurra_library::show_loading() {
	if (!m_loading) return;
	if (m_filling) return;   /* its reader says how far, as it goes */
	if (m_finding && !m_wanted.isEmpty()) set_loading(int(m_asked - m_wanted.size()), m_asked);
	else if (m_hunting > 0) set_loading(m_hunted, m_hunting * 100);
	else if (m_identifying && m_identify_asked > 0) set_loading(m_identify_asked - m_asking, m_identify_asked);
#ifdef CONFIG_SNURRA_LRCLIB
	else if (snurra_lrclib::shared().going()) set_loading(snurra_lrclib::shared().asked() - snurra_lrclib::shared().left(), snurra_lrclib::shared().asked());
#endif
	else set_loading(0, -1);
}

void snurra_library::set_loading(int done, int total) {
	if (total < 0) {
		m_loading->hide();
		return;
	}
	/* Drawn with the rest, not there and then: QProgressBar::setValue
	 * paints the bar at once, and the list beneath it with it, some four
	 * million instructions each time it moved as a folder's tags came
	 * in. Turned back on, it is drawn when the window is. */
	m_loading->setUpdatesEnabled(false);
	m_loading->setRange(0, total);
	m_loading->setValue(std::min(done, total));
	m_loading->setUpdatesEnabled(true);
	place_loading();
	m_loading->show();
	m_loading->raise();
}

void snurra_library::place_loading() {
	const QRect list = m_view->viewport()->geometry();
	m_loading->setGeometry(list.left(), list.top(), list.width(), std::max(4, fontMetrics().height() / 3));
}

void snurra_library::set_status(const QString &text) {
	m_status->setText(text);
	m_status->setToolTip(text);
}

void snurra_library::mark_played(const QStringList &paths, bool played) {
	for (const QString &path : paths) {
		if (played) snurra_mark_played(path, false);   /* not heard here: not one of its plays */
		else snurra_clear_mark(path, QStringLiteral("played"));
	}
	show_marks();
}

void snurra_library::show_marks() {
	m_marks_seen = QFileInfo(snurra_marks_file()).lastModified();
	const auto all = snurra_marks_by_key();
	for (QStandardItem *name : std::as_const(m_items)) show_marks_of(name, all);
	/* What is searched by them -- plays:, played: -- found again: a tune
	 * played now comes into "played:<1d". */
	if (!m_search->text().trimmed().isEmpty() || !m_smart.isEmpty()) {
		const bool holding = !m_folders->held();
		if (holding) m_folders->hold();
		m_filter->set_words(m_search->text());
		if (holding) m_folders->release();
		say();
	}
}

void snurra_library::found(const QStringList &paths, bool last) {
	const QDir root(m_folder);
	const bool crate = !this->crate().isEmpty();
	const QStringList order = crate ? snurra_playlist(m_folder, 100000) : QStringList();
	m_folders->hold();
	for (const QString &path : paths) {
		const QFileInfo info(path);
		QStandardItem *name = new QStandardItem(snurra_shown_name(path));
		name->setData(path, PATH_ROLE);
		name->setData(QString(), TITLE_ROLE);
		name->setData(path, TIP_ROLE);
		name->setData(snurra_video_by_name(path) ? 2 : 1, KIND_ROLE);
		/* In a crate, the folder it is in itself, the crate's being none. */
		QString where = crate ? QDir::toNativeSeparators(info.absolutePath()) : root.relativeFilePath(info.absolutePath());
		if (where == QLatin1String(".")) where.clear();
		if (crate) name->setData(int(order.indexOf(path)), ORDER_ROLE);
		m_items.insert(path, name);
		m_model->appendRow(row_of(name, QString(), where));
	}
	if (!paths.isEmpty()) {
		const auto all = snurra_marks_by_key();
		for (const QString &path : paths) show_marks_of(m_items.value(path), all);
	}
	/* While a folder fills, each batch sorted in; after, new rows wait at
	 * the end for the next sort (filled, or a header pressed). */
	if (m_filling || m_filter->sortColumn() < 0) sort_now();
	m_folders->release();
	hold_anchor();
	if (last) {
		m_scanning = false;
		qCDebug(library_log, "%d tunes listed from %s", int(m_model->rowCount()), qUtf8Printable(m_folder));
		scan_ahead();
	}
	say();
}

void snurra_library::say() {
	const QString where = !m_smart.isEmpty() ? tr("the smart playlist %1").arg(m_smart)
	                      : crate().isEmpty() ? QDir::toNativeSeparators(m_folder)
	                      : crate() == prepare_crate() ? tr("the preparation list")
	                                                   : tr("the playlist %1").arg(crate());
	if (m_scanning) {
		set_status(tr("Looking in %1 ... %2 so far").arg(where).arg(m_model->rowCount()));
	} else if (m_model->rowCount() == 0) {
		/* What would fill it: a playlist's tunes come from its menu, and
		 * a phone has nothing to drop, its folder chosen under More. */
		if (!m_smart.isEmpty()) set_status(tr("No tune found for %1").arg(where));
		else if (!crate().isEmpty()) set_status(m_touch ? tr("Empty: hold a tune in the list, Add to playlist") : tr("No music in %1 -- right-click tunes, Add to playlist").arg(where));
		else set_status(m_touch ? tr("No music here: choose a folder under More") : tr("No music in %1 -- choose another folder, or drop files on a snurra.").arg(where));
	} else {
		/* For a finger there is no dragging out (set_touch). */
		const QString word = m_touch ? (m_double_click_loads ? tr("%1 of %2 in %3 -- double-tap to load onto a deck") : tr("%1 of %2 in %3 -- double-tap to play"))
		                             : (m_double_click_loads ? tr("%1 of %2 in %3 -- double-click to load onto a deck, or drag onto one")
		                                                     : tr("%1 of %2 in %3 -- double-click to play, drag out to place"));
		set_status(word
		                          .arg(m_filter->rowCount())
		                          .arg(m_model->rowCount())
		                          .arg(where));
	}
}

snurra_library_folders::snurra_library_folders(snurra_library *library, QWidget *parent) : QTreeView(parent), m_library(library) {
	setObjectName(QStringLiteral("snurra-folders"));
	setAccessibleName(tr("Folders"));
	setHeaderHidden(true);
	setUniformRowHeights(true);
	setFocusPolicy(Qt::NoFocus);
	connect(this, &QTreeView::clicked, this, [this](const QModelIndex &index) {
		const QString path = m_model ? m_model->filePath(index) : QString();
		if (!path.isEmpty() && path != m_library->folder()) m_library->set_folder(path, true);
	});
	connect(library, &snurra_library::folder_changed, this, [this](const QString &folder) {
		if (m_model) show_folder(folder);
	});
}

/*
 * The file system read only once the tree is seen: the model watches each
 * folder it has read, and re-reads one on every change on the main
 * thread -- hidden in every layout but Traktor's, it had a deck view
 * re-reading /tmp as files came and went there, slow enough that a deck
 * playing missed being marked played (2026-12-08).
 */
void snurra_library_folders::showEvent(QShowEvent *event) {
	QTreeView::showEvent(event);
	if (m_model) return;
	m_model = new QFileSystemModel(this);
	/* Icons by name: Qt's own provider opens every file in a folder read,
	 * the store's too (file_dialog.h). Before the root is set, which
	 * starts the reading. */
	m_model->setIconProvider(snurra_icons_by_name());
	/* Folders only, the hidden ones left out, as a file manager's tree. */
	m_model->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot);
	m_moving = new QTimer(this);
	m_moving->setInterval(50);
	connect(m_moving, &QTimer::timeout, this, [this] {
		const qint64 now = snurra_clock_us() / 1000;
		for (auto it = m_reading.begin(); it != m_reading.end();) {
			if (now - it.value() > 20000) {
				qCInfo(library_log, "the folder tree gave up waiting for %s to be read", qUtf8Printable(it.key()));
				it = m_reading.erase(it);
			} else ++it;
		}
		if (m_reading.isEmpty()) m_moving->stop();
		viewport()->update();
	});
	wait_for(QDir::rootPath());
	m_model->setRootPath(QDir::rootPath());
	setModel(m_model);
	setRootIndex(m_model->index(QDir::rootPath()));
	for (int column = 1; column < m_model->columnCount(); ++column) hideColumn(column);
	/* The model reads folders on a thread of its own: opened to the
	 * library's once each folder on the way there is read. */
	connect(m_model, &QFileSystemModel::directoryLoaded, this, [this](const QString &loaded) {
		read(loaded);
		if (!m_showing.isEmpty() && (m_showing == loaded || m_showing.startsWith(loaded + QLatin1Char('/')) || loaded == QDir::rootPath()))
			show_folder(m_showing);
	});
	/* A folder opened that has nothing in it yet is being read. */
	connect(this, &QTreeView::expanded, this, [this](const QModelIndex &at) {
		if (m_model->rowCount(at) == 0 && m_model->hasChildren(at)) wait_for(m_model->filePath(at));
	});
	show_folder(m_library->folder());
}

void snurra_library_folders::wait_for(const QString &folder) {
	if (folder.isEmpty() || m_reading.contains(folder)) return;
	m_reading.insert(folder, snurra_clock_us() / 1000);
	if (m_moving && !m_moving->isActive()) m_moving->start();
	viewport()->update();
}

void snurra_library_folders::read(const QString &folder) {
	if (m_reading.remove(folder)) viewport()->update();
}

void snurra_library_folders::paintEvent(QPaintEvent *event) {
	QTreeView::paintEvent(event);
	if (m_reading.isEmpty()) return;
	QPainter painter(viewport());
	snurra_paint_loading(painter, QRect(0, 0, viewport()->width(), std::max(4, fontMetrics().height() / 3)), -1, palette());
}

QSize snurra_library_folders::sizeHint() const {
	/* A folder's name or two, not the half of the browser a tree asks. */
	return QSize(fontMetrics().horizontalAdvance(QLatin1Char('M')) * 14, QTreeView::sizeHint().height());
}

void snurra_library_folders::show_folder(const QString &folder) {
	m_showing = folder;
	const QModelIndex at = m_model->index(folder);
	if (!at.isValid()) {
		wait_for(folder);
		return;
	}
	read(folder);
	for (QModelIndex up = at.parent(); up.isValid(); up = up.parent()) expand(up);
	setCurrentIndex(at);
	scrollTo(at, QAbstractItemView::PositionAtCenter);
}

namespace {
/* A file a playlist may hold, as the list's own drop takes them. */
bool fit_for_a_playlist_drop(const QString &path) {
	return !snurra_is_url(path) && !snurra_is_set(path) && QFileInfo(path).isFile();
}
const int PLACE_KIND_ROLE = Qt::UserRole;
const int PLACE_NAME_ROLE = Qt::UserRole + 1;
}

snurra_library_playlists::snurra_library_playlists(snurra_library *library, QWidget *parent) : QTreeWidget(parent), m_library(library) {
	setObjectName(QStringLiteral("snurra-playlists-tree"));
	setAccessibleName(tr("Playlists"));
	setAccessibleDescription(tr("The preparation list, the folders of playlists and the playlists; one chosen is shown in the browser, and tunes dropped on a playlist are added to it"));
	setHeaderHidden(true);
	setColumnCount(1);
	setUniformRowHeights(true);
	setFocusPolicy(Qt::NoFocus);
	setAcceptDrops(true);
	viewport()->setAcceptDrops(true);
	setDropIndicatorShown(true);
	setDragDropMode(QAbstractItemView::DropOnly);
	connect(this, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
		const int kind = item->data(0, PLACE_KIND_ROLE).toInt();
		const QString name = item->data(0, PLACE_NAME_ROLE).toString();
		if (kind == prepare_kind) {
			const QString file = snurra_library::crate_file(snurra_library::prepare_crate());
			/* Made empty when first chosen, as the menu's line makes it. */
			if (!QFileInfo(file).isFile() && !m_library->add_to_crate(snurra_library::prepare_crate(), {})) {
				qCWarning(library_log, "the preparation list could not be made in %s for the playlists' tree", qUtf8Printable(snurra_library::crates_folder()));
				return;
			}
			m_library->set_folder(file, true);
		} else if (kind == playlist_kind) {
			m_library->set_folder(snurra_library::crate_file(name), true);
		} else if (kind == smart_kind) {
			m_library->set_folder(snurra_library::smart_file(name), true);
		} else {
			/* A folder, or the top: opened or closed, as a file manager's. */
			item->setExpanded(!item->isExpanded());
		}
	});
	/* Read again after the turn that changed them: a playlist chosen here
	 * changes the folder from within the click on its row, which the
	 * reading would take away under Qt's feet. */
	connect(library, &snurra_library::folder_changed, this, &snurra_library_playlists::refill_soon);
	connect(library, &snurra_library::playlists_changed, this, &snurra_library_playlists::refill_soon);
}

void snurra_library_playlists::refill_soon() {
	if (!m_filled || m_refilling) return;
	m_refilling = true;
	QTimer::singleShot(0, this, [this] {
		m_refilling = false;
		refill();
	});
}

/* Read once seen, as the folders' tree is: hidden in every layout but
 * Traktor's, it reads nothing. */
void snurra_library_playlists::showEvent(QShowEvent *event) {
	QTreeWidget::showEvent(event);
	refill();
}

QSize snurra_library_playlists::sizeHint() const {
	return QSize(fontMetrics().horizontalAdvance(QLatin1Char('M')) * 14, fontMetrics().height() * 8);
}

void snurra_library_playlists::refill() {
	/* What was open stays open; the top is open the first time. */
	QSet<QString> open;
	for (QTreeWidgetItemIterator it(this); *it; ++it)
		if ((*it)->isExpanded()) open.insert((*it)->data(0, PLACE_KIND_ROLE).toInt() == top_kind ? QString() : (*it)->data(0, PLACE_NAME_ROLE).toString());
	if (!m_filled) open.insert(QString());
	m_filled = true;
	clear();
	/* Icons of the style's own: no file is opened to draw one. */
	const QIcon folder_icon = style()->standardIcon(QStyle::SP_DirIcon);
	const QIcon list_icon = style()->standardIcon(QStyle::SP_FileIcon);
	QTreeWidgetItem *top = new QTreeWidgetItem(this, { tr("Playlists") });
	top->setData(0, PLACE_KIND_ROLE, int(top_kind));
	top->setData(0, Qt::AccessibleTextRole, tr("Playlists"));
	top->setIcon(0, folder_icon);
	top->setFlags(Qt::ItemIsEnabled);
	{
		const QString file = snurra_library::crate_file(snurra_library::prepare_crate());
		const int count = QFileInfo(file).isFile() ? int(snurra_playlist(file, 100000).size()) : 0;
		QTreeWidgetItem *prepare = new QTreeWidgetItem(top, { count > 0 ? tr("Prepare (%1)").arg(count) : tr("Prepare") });
		prepare->setData(0, PLACE_KIND_ROLE, int(prepare_kind));
		prepare->setData(0, PLACE_NAME_ROLE, snurra_library::prepare_crate());
		prepare->setData(0, Qt::AccessibleTextRole, tr("The preparation list, %n tune(s)", nullptr, count));
		prepare->setToolTip(0, tr("The tunes meant for the set, put in by Ctrl+P or Prepare on a right-click; those played stay, marked, until taken out"));
		prepare->setIcon(0, list_icon);
		QFont bold = prepare->font(0);
		bold.setBold(true);
		prepare->setFont(0, bold);
		prepare->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled);
	}
	QHash<QString, QTreeWidgetItem *> folders;
	folders.insert(QString(), top);
	/* Every folder after the one it is in: they come as people count, so
	 * a folder's own name is before its folders' names. */
	for (const QString &name : snurra_library::playlist_folders()) {
		QTreeWidgetItem *above = folders.value(folder_part(name), top);
		QTreeWidgetItem *one = new QTreeWidgetItem(above, { qtkit_plain_caption(leaf_part(name)) });
		one->setData(0, PLACE_KIND_ROLE, int(folder_kind));
		one->setData(0, PLACE_NAME_ROLE, name);
		one->setData(0, Qt::AccessibleTextRole, tr("Folder of playlists %1").arg(leaf_part(name)));
		one->setIcon(0, folder_icon);
		one->setFlags(Qt::ItemIsEnabled);
		folders.insert(name, one);
	}
	for (const QString &name : snurra_library::crates()) {
		if (name == snurra_library::prepare_crate()) continue;
		QTreeWidgetItem *one = new QTreeWidgetItem(folders.value(folder_part(name), top), { qtkit_plain_caption(leaf_part(name)) });
		one->setData(0, PLACE_KIND_ROLE, int(playlist_kind));
		one->setData(0, PLACE_NAME_ROLE, name);
		one->setData(0, Qt::AccessibleTextRole, tr("Playlist %1").arg(leaf_part(name)));
		one->setToolTip(0, name.contains(QLatin1Char('/')) ? name.split(QLatin1Char('/')).join(QStringLiteral(" / ")) : name);
		one->setIcon(0, list_icon);
		one->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled);
	}
	/* The smart ones marked as the menu marks them, and taking no drop:
	 * what is in one is found by its search. */
	for (const QString &name : snurra_library::smart_playlists()) {
		QTreeWidgetItem *one = new QTreeWidgetItem(folders.value(folder_part(name), top), { tr("%1 (search)").arg(qtkit_plain_caption(leaf_part(name))) });
		one->setData(0, PLACE_KIND_ROLE, int(smart_kind));
		one->setData(0, PLACE_NAME_ROLE, name);
		one->setData(0, Qt::AccessibleTextRole, tr("Smart playlist %1, the search %2").arg(leaf_part(name), snurra_library::smart_search(name)));
		one->setToolTip(0, snurra_library::smart_search(name));
		one->setIcon(0, style()->standardIcon(QStyle::SP_FileDialogContentsView));
		QFont slanted = one->font(0);
		slanted.setItalic(true);
		one->setFont(0, slanted);
		one->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
	}
	for (QTreeWidgetItemIterator it(this); *it; ++it) {
		const int kind = (*it)->data(0, PLACE_KIND_ROLE).toInt();
		if ((kind == top_kind && open.contains(QString())) || (kind == folder_kind && open.contains((*it)->data(0, PLACE_NAME_ROLE).toString())))
			(*it)->setExpanded(true);
	}
	show_current();
}

/* The one shown in the browser chosen here, its folders opened to it. */
void snurra_library_playlists::show_current() {
	const QString crate = m_library->crate();
	const QString smart = m_library->smart();
	QTreeWidgetItem *shown = nullptr;
	for (QTreeWidgetItemIterator it(this); *it && !shown; ++it) {
		const int kind = (*it)->data(0, PLACE_KIND_ROLE).toInt();
		const QString name = (*it)->data(0, PLACE_NAME_ROLE).toString();
		if ((!smart.isEmpty() && kind == smart_kind && name == smart) || (smart.isEmpty() && !crate.isEmpty() && (kind == playlist_kind || kind == prepare_kind) && name == crate))
			shown = *it;
	}
	if (!shown) {
		clearSelection();
		setCurrentItem(nullptr);
		return;
	}
	for (QTreeWidgetItem *up = shown->parent(); up; up = up->parent()) up->setExpanded(true);
	setCurrentItem(shown);
	scrollToItem(shown);
}

/* The playlist a drop at `at` would go into: a playlist's row or the
 * preparation list's, not a smart one's or a folder's. */
QTreeWidgetItem *snurra_library_playlists::taking_drop(const QPointF &at) const {
	QTreeWidgetItem *item = itemAt(at.toPoint());
	if (!item) return nullptr;
	const int kind = item->data(0, PLACE_KIND_ROLE).toInt();
	return kind == playlist_kind || kind == prepare_kind ? item : nullptr;
}

void snurra_library_playlists::dragEnterEvent(QDragEnterEvent *event) {
	const QMimeData *mime = event->mimeData();
	if (mime && (mime->hasFormat(QLatin1String(SNURRA_FILES_MIME)) || mime->hasUrls())) {
		event->setDropAction(Qt::CopyAction);
		event->accept();
	} else {
		event->ignore();
	}
}

void snurra_library_playlists::dragMoveEvent(QDragMoveEvent *event) {
	QTreeWidgetItem *item = taking_drop(event->position());
	if (!item) {
		event->ignore();
		return;
	}
	setCurrentItem(item);
	event->setDropAction(Qt::CopyAction);
	event->accept();
}

/* The row marked as the drop's place, back to the one shown. */
void snurra_library_playlists::dragLeaveEvent(QDragLeaveEvent *event) {
	QTreeWidget::dragLeaveEvent(event);
	show_current();
}

void snurra_library_playlists::dropEvent(QDropEvent *event) {
	QTreeWidgetItem *item = taking_drop(event->position());
	const QString name = item ? item->data(0, PLACE_NAME_ROLE).toString() : QString();
	QStringList paths;
	for (const QString &path : snurra_dropped(event->mimeData())) {
		if (fit_for_a_playlist_drop(path)) paths << path;
		else qCInfo(library_log, "%s dropped on the playlist %s in the tree and left out: a playlist holds files of sound and video", qUtf8Printable(path), qUtf8Printable(name));
	}
	if (name.isEmpty() || paths.isEmpty()) {
		show_current();
		return event->ignore();
	}
	/* Copied, whatever the giver offers: a file manager told "moved" may
	 * delete what it gave (XDND's move). */
	event->setDropAction(Qt::CopyAction);
	event->accept();
	if (m_library->add_to_crate(name, paths)) {
		qCInfo(library_log, "%d tunes dropped on the playlist %s in the tree, put at its end where not in it already", int(paths.size()), qUtf8Printable(name));
	} else {
		qCWarning(library_log, "%d tunes dropped on the playlist %s in the tree could not be written to it in %s", int(paths.size()), qUtf8Printable(name), qUtf8Printable(snurra_library::crates_folder()));
	}
	refill_soon();
}

snurra_library_places::snurra_library_places(snurra_library *library, QWidget *parent) : QSplitter(Qt::Vertical, parent) {
	setObjectName(QStringLiteral("snurra-places"));
	setAccessibleName(tr("Playlists and folders"));
	setChildrenCollapsible(false);
	m_playlists = new snurra_library_playlists(library, this);
	m_folders = new snurra_library_folders(library, this);
	addWidget(m_playlists);
	addWidget(m_folders);
	setStretchFactor(0, 1);
	setStretchFactor(1, 2);
	handle(1)->setAccessibleName(tr("Between the playlists and the folders"));
}

QSize snurra_library_places::sizeHint() const {
	return QSize(m_folders->sizeHint().width(), QSplitter::sizeHint().height());
}

void snurra_library::set_double_click_loads(bool loads) {
	m_double_click_loads = loads;
	say();
}

/*
 * A screen reader's double tap toggles the row in the selection and does
 * no more: a folder could be read and never opened, and each tune tapped
 * was chosen beside the last. Told from a finger by no button down, and
 * from the program by a current row not moved in the same turn. The row is then the
 * one chosen, and a folder entered, or opened and closed in the tree.
 */
void snurra_library::reader_chose(const QItemSelection &on, const QItemSelection &off) {
	if (!m_touch || !snurra_read_aloud()) return;
	/* qtkit gives a list a finger's press as it lifts (52cc439), when no
	 * button is down any more: asked of qtkit too, or every tap read as a
	 * screen reader's and acted twice (qtkit's note, 2026-12-26). */
	if (QGuiApplication::mouseButtons() != Qt::NoButton || qtkit_finger_acts()) {
		qCDebug(library_log, "a choice with buttons %#x held or a finger acting taken as the mouse's or a finger's, not a screen reader's", unsigned(QGuiApplication::mouseButtons()));
		return;
	}
	const QItemSelection &moved = on.isEmpty() ? off : on;
	if (moved.size() != 1 || moved.first().height() != 1) return;
	const QPersistentModelIndex row = QModelIndex(moved.first().topLeft()).siblingAtColumn(NAME);
	const bool folder = library_folders_model::is_folder(row);
	/* Taken out of the selection, a tune is no longer chosen; a folder was
	 * tapped once more. */
	if (on.isEmpty() && !folder) return;
	if (m_view->currentIndex().siblingAtColumn(NAME) == row && m_current_settled != row) {
		qCDebug(library_log, "%s chosen as it was made current, by a press rather than a screen reader", qUtf8Printable(row.data().toString()));
		return;
	}
	QTimer::singleShot(0, this, [this, row, folder] {
		if (!row.isValid()) return;
		qCDebug(library_log, "chosen by a screen reader: %s", qPrintable(row.data().toString()));
		m_view->selectionModel()->setCurrentIndex(row, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
		library_view *view = static_cast<library_view *>(m_view);
		if (folder && view->on_tap) view->on_tap(row, 0);   /* no finger's: each is one */
	});
}

/*
 * The row at the top of what is in sight, by its name, and held there
 * while rows come in above it: kept by its scroll alone, a list still
 * being read slid on under the finger, a row a piece, and a double tap
 * began on one tune and ended on another (2026-12-17). At the very top,
 * what comes first is shown.
 */
void snurra_library::take_anchor() {
	m_anchor.clear();
	if (m_view->verticalScrollBar()->value() <= 0) return;
	const QModelIndex top = m_view->indexAt(QPoint(4, 1));
	if (!top.isValid() || library_folders_model::is_track(top)) return;
	m_anchor = library_folders_model::is_folder(top) ? QLatin1Char('/') + library_folders_model::folder_key(top) : top.siblingAtColumn(NAME).data(PATH_ROLE).toString();
	m_anchor_at = m_view->visualRect(top).top();
}

void snurra_library::hold_anchor() {
	if (m_anchor.isEmpty()) return;
	const QString name = std::exchange(m_anchor, QString());
	QModelIndex row;
	if (QStandardItem *item = m_items.value(name)) row = m_folders->mapFromSource(m_filter->mapFromSource(item->index()));
	else if (name.startsWith(QLatin1Char('/'))) row = m_folders->folder_index(name.mid(1));
	/* Another folder by now, or filtered out: as it is. */
	if (!row.isValid() || (m_view_mode == folder_view && row.parent() != m_view->rootIndex())) return;
	const QRect now = m_view->visualRect(row);
	if (!now.isValid() || now.top() == m_anchor_at) return;
	QScrollBar *bar = m_view->verticalScrollBar();
	const int moved = now.top() - m_anchor_at;
	qCDebug(library_log, "the list moved %d pixels under what was at its top, %s: scrolled after it from %d", moved, qUtf8Printable(name), bar->value());
	bar->setValue(bar->value() + (m_view->verticalScrollMode() == QAbstractItemView::ScrollPerPixel ? moved : moved / std::max(1, now.height())));
}

/* As TDE's programs have theirs (the holder, 2026-12-17: ours came out
 * "much taller than they'd normally be"): four pixels in a window of its
 * own, none in another's, whose own they are; a phone's two. Qt's 9 to 11
 * were there twice, round the decks and again round their browser. */
void snurra_library::set_margins() {
	const int round = m_touch ? 2 : isWindow() ? 4 : 0;
	layout()->setContentsMargins(round, round, round, round);
	layout()->setSpacing(4);
}

void snurra_library::set_touch(bool touch) {
	/* The chosen row's text said too, and from the highlight itself: the
	 * palette Qt makes on Android pairs a dark highlight with dark text
	 * (6.12, API 34). */
	const QColor chosen_by = m_view->palette().color(QPalette::Highlight);
	m_view->setStyleSheet(touch ? QStringLiteral("QTreeView::item { height: %1px; }"
	                                             "QTreeView::item:selected { color: %2; background: %3; }")
	                                      .arg(std::max(snurra_tile::TOUCH * 5 / 6, m_view->fontMetrics().height() * 3 / 2))
	                                      .arg(QLatin1String(qGray(chosen_by.rgb()) < 140 ? "white" : "black"), chosen_by.name())
	                            : QString());
	for (QPushButton *one : findChildren<QPushButton *>()) one->setMinimumHeight(touch ? snurra_tile::TOUCH * 5 / 6 : 0);
	m_search->setMinimumHeight(touch ? snurra_tile::TOUCH * 5 / 6 : 0);
	m_up->setMinimumSize(touch ? QSize(snurra_tile::TOUCH, snurra_tile::TOUCH * 5 / 6) : QSize(0, 0));
	/*
	 * For a finger the list scrolls under it, and a row is not dragged:
	 * a swipe started a drag, which Qt cannot do on Android
	 * ("startDragAndDrop() failed", the Fold3's log, 2026-12-13), so the
	 * list never moved and of some 15,000 tunes only the first screen's
	 * could be reached. A tune goes on a deck by its "load", or by a
	 * double tap. The scrolling itself is qtkit's, for every list of
	 * the program (qtkit_scroll_lists_by_finger, 52cc439): from 8 px,
	 * also begun sideways, a row pressed as the finger lifts or after
	 * half a second still. Qt's LeftMouseButtonGesture, which this list
	 * had, waited 5 mm and chose the row under a finger that went less
	 * far (the holder, 2026-12-25: "often keep selecting instead of
	 * scrolling").
	 */
	m_view->setDragEnabled(!touch);
	/*
	 * A folder opens at one tap, as a phone's own file manager has it: a
	 * finger has nothing else to do with a folder. A second tap of who
	 * taps twice, landing on what is there by then, is not one more.
	 */
	library_view *view = static_cast<library_view *>(m_view);
	view->on_tap = nullptr;
	if (touch) {
		/* By when the finger lifted, not when it is heard of here: the
		 * second of two quick taps waits while a large folder opens, and
		 * closed it again. */
		view->on_tap = [this](const QModelIndex &folder, quint64 at_ms) {
			if (m_tapped_ms > 0 && at_ms >= m_tapped_ms && at_ms - m_tapped_ms < quint64(QApplication::doubleClickInterval())) {
				qCDebug(library_log, "a second tap %d ms after the one that opened a folder: not one more", int(at_ms - m_tapped_ms));
				return;
			}
			if (at_ms > 0) m_tapped_ms = at_ms;
			const QModelIndex name = folder.siblingAtColumn(NAME);
			if (m_view_mode == folder_view) enter_folder(library_folders_model::folder_key(name));
			else m_view->setExpanded(name, !m_view->isExpanded(name));
		};
	}
	/* And the arrow by a mix or a folder wide enough to hit. */
	m_view->setIndentation(touch ? snurra_tile::TOUCH * 2 / 3 : m_indentation);
	/* And the chosen tunes' menu -- played, crates, Auto DJ, a deck to
	 * load on -- from a finger held on them: a phone has no right
	 * button, so none of it was on a phone (the emulator, 2026-12-13). */
	snurra_menu_on_hold(m_view->viewport(), m_view, touch);
	m_touch = touch;
	m_related_list->setDragEnabled(!touch);
	place_related();
	set_margins();
	m_folder_bar->setVisible((m_view_mode == folder_view || !crate().isEmpty()) && (!m_touch || m_up->isEnabled()));
	fold_buttons();
	say();
}

/* As with them folded: counted, they kept a window from being made narrow
 * enough to fold them. */
QSize snurra_library::minimumSizeHint() const {
	int wide = m_search->minimumSizeHint().width() + 2 * 6;
	for (const QPushButton *one : findChildren<QPushButton *>())
		if (one != m_folder_button && one != m_find && one != m_identify && one != m_lyrics) wide += one->sizeHint().width() + 6;
	return QSize(std::min(wide, QWidget::minimumSizeHint().width()), QWidget::minimumSizeHint().height());
}

/* The three behind "more", for a finger and where the search would be
 * left less than some twelve letters' room beside them. */
void snurra_library::fold_buttons() {
	/* Only where fingerprints can be made: the Android kit's FFmpeg has no
	 * chromaprint muxer (measured on 6.12.0's, both ABIs, 2026-11-14). */
	const bool identify = snurra_fingerprints_available();
	int wanted = fontMetrics().averageCharWidth() * 12;
	for (QPushButton *one : findChildren<QPushButton *>())
		if (one != m_more && (one != m_identify || identify)) wanted += one->sizeHint().width() + 6;
	for (const QToolButton *one : m_view_button)
		if (one) wanted += one->sizeHint().width() + 6;
	const bool folded = m_touch || width() < wanted;
	m_more->setVisible(folded);
	/* Folded, the three views are the first lines of "more". */
	for (QToolButton *one : m_view_button)
		if (one) one->setVisible(!folded);
	m_folder_button->setVisible(!folded);
	m_find->setVisible(!folded);
	m_identify->setVisible(!folded && identify);
	if (m_lyrics) m_lyrics->setVisible(!folded);
	/* And folded, the crates too where the search would be left less
	 * than ten letters or so (a fold's cover screen, 2026-12-12: "Sear..."
	 * between Auto DJ, Crates and more). */
	if (!m_crates) return;
	int beside = 0;
	for (QPushButton *one : findChildren<QPushButton *>())
		if (one != m_crates && !one->isHidden()) beside += one->sizeHint().width() + 6;
	const int search = width() - beside - m_crates->sizeHint().width() - 6;
	m_crates->setVisible(!folded || search >= fontMetrics().averageCharWidth() * 10);
	/* A window of its own may be made as narrow as with them folded: Qt
	 * holds a window to its layout's least size, which counts the buttons
	 * shown, so the library let alone could not be narrowed to fold them,
	 * and one narrowed further came back at that width with them hidden
	 * (Xvfb, 2026-12-24). Shown inside another window, that window's
	 * layout asks minimumSizeHint itself, and a width set here before it
	 * was put there is taken back. */
	const char *own = "snurra_own_minimum";
	if (isWindow() && isVisible() && minimumWidth() != minimumSizeHint().width()) {
		qCDebug(library_log, "a window of its own, %d wide: as narrow as %d, its buttons %s", width(), minimumSizeHint().width(), folded ? "folded" : "in the row");
		setMinimumWidth(minimumSizeHint().width());
		setProperty(own, true);
	} else if (!isWindow() && property(own).toBool()) {
		setMinimumWidth(0);
		setProperty(own, false);
	}
}

QPushButton *snurra_library::add_button(const QString &text, const QString &tip) {
	QPushButton *made = new QPushButton(text, this);
	made->setToolTip(tip);
	/* Before "Folder...", by finding it: at a fixed place it went between
	 * the views' buttons, "List", then it, then "Folders" and "Tree". */
	QHBoxLayout *top = static_cast<QHBoxLayout *>(layout()->itemAt(0)->layout());
	top->insertWidget(top->indexOf(m_folder_button), made);
	tab_in_order();
	return made;
}

void snurra_library::add_sort_menu(QMenu *into) {
	QMenu *sort = into->addMenu(tr("Sort by"));
	sort->setObjectName(QStringLiteral("snurra-sort-by"));
	const QHeaderView *header = m_view->header();
	for (int column = 0; column < COLUMNS; ++column) {
		if (header->isSectionHidden(column)) continue;
		const bool now = header->sortIndicatorSection() == column;
		QAction *one = sort->addAction(m_model->headerData(column, Qt::Horizontal).toString());
		one->setObjectName(QStringLiteral("snurra-sort-%1").arg(QLatin1String(FIELD[column])));
		one->setCheckable(true);
		one->setChecked(now);
		/* Again on the one sorted by, the other way, as the header's click. */
		connect(one, &QAction::triggered, this, [this, column, now] {
			const Qt::SortOrder order = now && m_view->header()->sortIndicatorOrder() == Qt::AscendingOrder ? Qt::DescendingOrder : Qt::AscendingOrder;
			qCDebug(library_log, "sorted from the menu by column %d, %s", column, order == Qt::AscendingOrder ? "up" : "down");
			m_view->sortByColumn(column, order);
		});
	}
}

void snurra_library::tab_in_order() {
	const QHBoxLayout *top = static_cast<QHBoxLayout *>(layout()->itemAt(0)->layout());
	QList<QWidget *> order = snurra_widgets_of(top);
	order << snurra_widgets_of(m_folder_bar->layout()) << m_view << m_related_list;
	snurra_tab_along(order);
}

QString snurra_library::current() const {
	const QStringList paths = chosen();
	if (!paths.isEmpty()) return paths.first();
	const QModelIndex at = m_view->currentIndex();
	return at.isValid() && !library_folders_model::is_folder(at) ? at.siblingAtColumn(NAME).data(PATH_ROLE).toString() : QString();
}

bool snurra_library::current_part(qint64 &from_us, qint64 &to_us) const {
	const QModelIndexList rows = m_view->selectionModel()->selectedRows(NAME);
	const QModelIndex at = rows.isEmpty() ? m_view->currentIndex() : rows.first();
	if (!at.isValid() || !library_folders_model::is_track(at)) return false;
	const QModelIndex track = at.siblingAtColumn(NAME);
	from_us = track.data(FROM_ROLE).toLongLong();
	to_us = track.data(TO_ROLE).toLongLong();
	return true;
}

/*
 * The related tunes (#related-pane): of those listed, the ones that mix
 * with the tune chosen, or with none chosen the deck heard. Mixing is the
 * tint's test made a filter -- a key that mixes round the Camelot wheel
 * (snurra_keys_mix) and a tempo within 6 % of it, its half or its double
 * -- and where the one it is related to has no key, or no tempo, that
 * part is not asked. Ranked by how near: the tempo's distance counts
 * most, then a key other than its own, a genre other than its own, the
 * years apart (released, else the year it sounds like) and the energy
 * apart (#energy) -- the catchiness apart where either's energy is not
 * known, as it stood in for it before there was one -- those last three
 * only where both are known, an unknown counting as half way. Ties by
 * name.
 */
void snurra_library::relate_soon() {
	if (!m_related_timer || !related_visible() || m_related_timer->isActive()) return;
	m_related_timer->start();
}

namespace {
struct related_of {
	QString path, name;
	int key = -1;
	double bpm = 0;
	QString genre;
	int year = 0;
	int catchy = -1;
	int energy = 0;
};
}   // namespace

void snurra_library::relate() {
	if (!m_related_list || !related_visible()) return;
	auto row_of = [this](int row) {
		related_of one;
		one.path = m_model->item(row, NAME)->data(PATH_ROLE).toString();
		one.name = m_model->item(row, NAME)->text();
		const QVariant key = m_model->item(row, KEY)->data(KEY_ROLE);
		if (key.isValid() && !m_model->item(row, KEY)->text().isEmpty()) one.key = key.toInt();
		one.bpm = m_model->item(row, BPM)->text().toDouble();
		one.genre = m_model->item(row, GENRE)->text().trimmed();
		one.year = m_model->item(row, RELEASED)->text().left(4).toInt();
		if (one.year <= 0) one.year = m_model->item(row, LIKE)->text().left(4).toInt();
		bool sure = false;
		const int catchy = QString(m_model->item(row, CATCHY)->text()).remove(QLatin1Char('?')).toInt(&sure);
		if (sure) one.catchy = catchy;
		one.energy = m_model->item(row, ENERGY)->text().toInt();
		return one;
	};
	/* What they are to mix with. */
	related_of basis;
	QString said_of;
	const QString chosen_path = current();
	if (QStandardItem *item = chosen_path.isEmpty() ? nullptr : m_items.value(chosen_path); item && !item->parent()) {
		basis = row_of(item->row());
		said_of = basis.name;
		m_related_to = basis.path;
	} else if (m_match_key >= 0 || m_match_bpm > 0) {
		basis.key = m_match_key;
		basis.bpm = m_match_bpm;
		said_of = tr("%1, heard").arg(m_match_deck);
		m_related_to = m_match_deck;
	} else {
		m_related_to.clear();
	}
	QStringList said;
	if (basis.key >= 0) said << snurra_key_name(basis.key);
	if (basis.bpm > 0) said << tr("%1 BPM").arg(basis.bpm, 0, 'f', 1);
	m_related_words.clear();
	if (basis.key >= 0) m_related_words = QStringLiteral("key:~") + snurra_key_name(basis.key).section(QLatin1Char(' '), 0, 0);
	if (basis.bpm > 0)
		m_related_words += QStringLiteral("%1bpm:%2-%3").arg(m_related_words.isEmpty() ? QString() : QStringLiteral(" "))
		                           .arg(std::floor(basis.bpm * (1 - RELATED_TEMPO) * 10) / 10)
		                           .arg(std::ceil(basis.bpm * (1 + RELATED_TEMPO) * 10) / 10);
	struct ranked {
		double score;
		related_of tune;
		QString why;
	};
	std::vector<ranked> found;
	int looked = 0;
	if (!said.isEmpty()) {
		for (int row = 0; row < m_model->rowCount(); ++row) {
			const related_of one = row_of(row);
			if (one.path == basis.path && !basis.path.isEmpty()) continue;
			++looked;
			QStringList why;
			double score = 0;
			if (basis.key >= 0) {
				if (one.key < 0 || !snurra_keys_mix(basis.key, one.key)) continue;
				if (one.key != basis.key) score += 0.5;
				why << (one.key == basis.key ? tr("the same key") : tr("%1 mixes with %2").arg(snurra_key_name(one.key), snurra_key_name(basis.key)));
			}
			if (basis.bpm > 0) {
				double off = 2;
				double times_best = 1;
				for (double times : { 1.0, 0.5, 2.0 }) {
					const double now = one.bpm > 0 ? std::abs(one.bpm * times / basis.bpm - 1) : 2;
					if (now < off) {
						off = now;
						times_best = times;
					}
				}
				if (off > RELATED_TEMPO) continue;
				score += off / RELATED_TEMPO;
				QString tempo = tr("%1 % off in tempo").arg(off * 100, 0, 'f', 1);
				if (times_best != 1) tempo += times_best < 1 ? tr(", at its half") : tr(", at its double");
				why << tempo;
			}
			/* Nearer in kind, where both are known; half way where not. */
			if (!basis.genre.isEmpty() && !one.genre.isEmpty()) {
				const bool same = basis.genre.compare(one.genre, Qt::CaseInsensitive) == 0;
				if (!same) score += 0.5;
				else why << tr("the same genre");
			} else if (!basis.genre.isEmpty()) {
				score += 0.25;
			}
			if (basis.year > 0 && one.year > 0) {
				const int apart = std::abs(basis.year - one.year);
				score += 0.5 * std::min(apart, 20) / 20.0;
				why << tr("%n year(s) apart", nullptr, apart);
			} else if (basis.year > 0) {
				score += 0.25;
			}
			/* As much energy, where both are known: four steps apart as far
			 * as two tunes' kinds are; else how catchy, as before. */
			if (basis.energy > 0 && one.energy > 0) {
				score += 0.5 * std::min(std::abs(basis.energy - one.energy), 4) / 4.0;
				why << tr("energy %1").arg(one.energy);
			} else if (basis.catchy >= 0 && one.catchy >= 0) {
				score += 0.5 * std::min(std::abs(basis.catchy - one.catchy), 50) / 50.0;
			} else if (basis.energy > 0 || basis.catchy >= 0) {
				score += 0.25;
			}
			found.push_back({ score, one, why.join(QStringLiteral(", ")) });
		}
	}
	const QCollator counting = [] {
		QCollator made;
		made.setNumericMode(true);
		made.setCaseSensitivity(Qt::CaseInsensitive);
		return made;
	}();
	std::stable_sort(found.begin(), found.end(), [&counting](const ranked &a, const ranked &b) {
		if (a.score != b.score) return a.score < b.score;
		return counting.compare(a.tune.name, b.tune.name) < 0;
	});
	const int mixing = int(found.size());
	if (found.size() > size_t(RELATED_MOST)) found.resize(RELATED_MOST);
	/* The one chosen in it kept chosen as it is made again. */
	const QStringList kept = static_cast<library_related_list *>(m_related_list)->chosen();
	m_related_list->setUpdatesEnabled(false);
	m_related_list->clearContents();
	m_related_list->setRowCount(int(found.size()));
	for (int row = 0; row < int(found.size()); ++row) {
		const ranked &one = found[size_t(row)];
		QTableWidgetItem *name = new QTableWidgetItem(one.tune.name);
		name->setData(Qt::UserRole, one.tune.path);
		name->setToolTip(one.why.isEmpty() ? one.tune.name : tr("%1: %2").arg(one.tune.name, one.why));
		m_related_list->setItem(row, 0, name);
		m_related_list->setItem(row, 1, new QTableWidgetItem(one.tune.bpm > 0 ? QString::number(one.tune.bpm, 'f', 1) : QString()));
		m_related_list->setItem(row, 2, new QTableWidgetItem(one.tune.key >= 0 ? snurra_key_name(one.tune.key) : QString()));
		if (kept.contains(one.tune.path)) m_related_list->selectRow(row);
	}
	m_related_list->setUpdatesEnabled(true);
	QString title;
	if (m_related_to.isEmpty()) title = m_touch ? tr("Choose a tune, or play a deck, for what mixes with it") : tr("Choose a tune, or play a deck, to see what mixes with it");
	else if (said.isEmpty()) title = tr("%1 has no tempo or key yet: Scan finds them").arg(said_of);
	else if (mixing == 0) title = tr("Nothing listed mixes with %1 (%2)").arg(said_of, said.join(QStringLiteral(", ")));
	else title = tr("Mixes with %1 (%2)").arg(said_of, said.join(QStringLiteral(", ")));
	m_related_title->setText(title);
	m_related_title->setToolTip(title);
	qCDebug(library_log, "related to %s (%s): %d of %d listed mix, %d shown", qUtf8Printable(m_related_to.isEmpty() ? QStringLiteral("nothing") : m_related_to),
	        qUtf8Printable(said.join(QStringLiteral(", "))), mixing, looked, int(found.size()));
}

QStringList snurra_library::related() const {
	QStringList paths;
	if (!m_related_list) return paths;
	for (int row = 0; row < m_related_list->rowCount(); ++row) paths << m_related_list->item(row, 0)->data(Qt::UserRole).toString();
	return paths;
}

bool snurra_library::related_visible() const {
	return m_related_choice == related_on || (m_related_choice == related_follow && !m_touch);
}

/* Kept only where chosen: following, nothing is written, and a change
 * of the default reaches it (working-practice, "a config file records
 * choices"). */
void snurra_library::set_related_choice(related_t choice) {
	m_related_choice = choice;
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (choice == related_follow) kept.remove(RELATED_KEY);
	else kept.setValue(RELATED_KEY, choice == related_on ? QStringLiteral("shown") : QStringLiteral("hidden"));
	qCInfo(library_log, "related tunes %s", choice == related_follow ? (m_touch ? "following the default, hidden for a finger" : "following the default, shown for a mouse")
	                                        : choice == related_on   ? "shown, as chosen"
	                                                                 : "hidden, as chosen");
	place_related();
}

void snurra_library::place_related() {
	if (!m_related) return;
	/* Where it is wanted and the list keeps its rows: in a deck view at
	 * 1366 x 700 the pane under it left the list 51 px, three rows, and
	 * a tune double-clicked there was another than the one pointed at
	 * (the_faders_have_their_throw_before_the_list_grows,
	 * the_list_stays_where_it_is_as_a_tune_is_loaded). */
	const int line = m_view->fontMetrics().height();
	const int need = line * (m_related->isHidden() ? RELATED_ROOM + 2 : RELATED_ROOM);
	const bool room = m_split->height() >= need;
	const bool shown = related_visible() && room;
	if (shown == m_related->isHidden()) {
		if (shown) {
			/* A third of the height, the list the rest. */
			const int high = m_split->height();
			m_split->setSizes({ high - high / 3, high / 3 });
		}
		qCDebug(library_log, "related tunes %s: %d px for the list and them, %d asked", shown ? "shown" : related_visible() ? "hidden, the list keeps its rows" : "hidden",
		        m_split->height(), need);
	}
	m_related->setVisible(shown);
	if (shown) relate_soon();
	else if (m_related_timer) m_related_timer->stop();
}

void snurra_library::add_related_menu(QMenu *into) {
	QMenu *menu = into->addMenu(tr("Related tunes"));
	menu->setObjectName(QStringLiteral("snurra-related-menu"));
	menu->setToolTip(tr("Under the list, the tunes that mix with the one chosen, or with the deck heard"));
	QActionGroup *group = new QActionGroup(menu);
	const struct {
		related_t choice;
		QString text;
		const char *name;
	} lines[] = {
		{ related_follow, m_touch ? tr("Default (hidden)") : tr("Default (shown)"), "snurra-related-default" },
		{ related_on, tr("Shown"), "snurra-related-shown" },
		{ related_off, tr("Hidden"), "snurra-related-hidden" },
	};
	for (const auto &line : lines) {
		QAction *one = menu->addAction(line.text);
		one->setObjectName(QLatin1String(line.name));
		one->setCheckable(true);
		one->setChecked(m_related_choice == line.choice);
		group->addAction(one);
		connect(one, &QAction::triggered, this, [this, choice = line.choice] { set_related_choice(choice); });
	}
}
