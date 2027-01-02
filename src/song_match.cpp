/*
 * Songs looked for by name (song_match.h, project.md #song-list).
 */
#include "snurra/song_match.h"

#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>

#include <algorithm>

#include "snurra/names.h"

Q_LOGGING_CATEGORY(song_log, "snurra.songs", QtInfoMsg)

namespace {

/* Small letters without their marks, an apostrophe gone and any other sign
 * a space, "and" with it: yt-dlp writes "Me & U" as "Me_U". Letters of any script stay: folded to ASCII, a
 * Thai or a Cyrillic title is empty and so like every other. */
QString fold(const QString &text) {
	QString out;
	out.reserve(text.size());
	const QString parts = text.normalized(QString::NormalizationForm_KD).toCaseFolded();
	for (const QChar one : parts) {
		switch (one.unicode()) {
		case u'\'': case 0x2019: case 0x2018: case u'`': case 0x00b4: case 0x02bc: continue;
		case 0x00f8: out += u'o'; continue;       /* o-slash; NFKD leaves these */
		case 0x00e6: out += QLatin1String("ae"); continue;
		case 0x0153: out += QLatin1String("oe"); continue;
		case 0x0142: out += u'l'; continue;
		case 0x0111: case 0x00f0: out += u'd'; continue;
		case 0x0131: out += u'i'; continue;
		default: break;
		}
		if (one.isMark() || one.category() == QChar::Other_Format) continue;
		out += one.isLetterOrNumber() || one.isSurrogate() ? one : QChar(u' ');
	}
	out = out.simplified();
	const QString less = QString(QLatin1Char(' ') + out + QLatin1Char(' ')).replace(QLatin1String(" and "), QLatin1String(" ")).trimmed();
	return less.isEmpty() ? out : less;
}

/* `name` in `text`, both folded, as words of their own. */
bool holds_name(const QString &text, QString name) {
	if (name.startsWith(QLatin1String("the ")) && name.size() > 7) name.remove(0, 4);
	return (QLatin1Char(' ') + text + QLatin1Char(' ')).contains(QLatin1Char(' ') + name + QLatin1Char(' '));
}

QStringList words(const QString &folded) {
	return folded.split(u' ', Qt::SkipEmptyParts);
}

const QSet<QString> &version_words() {
	static const QSet<QString> all{
		QStringLiteral("mix"), QStringLiteral("remix"), QStringLiteral("rmx"), QStringLiteral("edit"), QStringLiteral("dub"), QStringLiteral("rework"),
		QStringLiteral("bootleg"), QStringLiteral("version"), QStringLiteral("vip"), QStringLiteral("acapella"), QStringLiteral("acappella"),
		QStringLiteral("instrumental"), QStringLiteral("mixed"), QStringLiteral("remaster"), QStringLiteral("remastered"), QStringLiteral("live"),
		QStringLiteral("karaoke"), QStringLiteral("cover"), QStringLiteral("refix"), QStringLiteral("mashup"), QStringLiteral("flip"),
		QStringLiteral("original"), QStringLiteral("extended"), QStringLiteral("remode"), QStringLiteral("nightcore"), QStringLiteral("slowed"),
	};
	return all;
}

/* Said of a version that is still the same song: how long, off what. */
const QSet<QString> &plain_words() {
	static const QSet<QString> all{
		QStringLiteral("mix"), QStringLiteral("mixed"), QStringLiteral("edit"), QStringLiteral("version"), QStringLiteral("original"), QStringLiteral("radio"),
		QStringLiteral("extended"), QStringLiteral("full"), QStringLiteral("length"), QStringLiteral("album"), QStringLiteral("single"), QStringLiteral("remaster"),
		QStringLiteral("remastered"), QStringLiteral("club"), QStringLiteral("main"), QStringLiteral("long"), QStringLiteral("short"), QStringLiteral("inch"),
		QStringLiteral("in"), QStringLiteral("the"), QStringLiteral("a"), QStringLiteral("video"), QStringLiteral("digital"),
	};
	return all;
}

/* About the file, not the song. */
const QSet<QString> &idle_words() {
	static const QSet<QString> all{
		QStringLiteral("official"), QStringLiteral("video"), QStringLiteral("audio"), QStringLiteral("music"), QStringLiteral("hq"), QStringLiteral("hd"),
		QStringLiteral("4k"), QStringLiteral("lyrics"), QStringLiteral("lyric"), QStringLiteral("visualizer"), QStringLiteral("visualiser"), QStringLiteral("full"),
		QStringLiteral("free"), QStringLiteral("download"), QStringLiteral("explicit"),
	};
	return all;
}

bool guest_word(const QString &word) {
	return word == QLatin1String("feat") || word == QLatin1String("ft") || word == QLatin1String("featuring");
}

/* Two spellings of a name: "nightwriters", "night writers"; and one of
 * eight letters or more a letter wrong, of twelve two. */
bool same_name(const QString &one, const QString &other) {
	auto bare = [](QString name) {
		if (name.startsWith(QLatin1String("the ")) && name.size() > 4) name.remove(0, 4);
		return name.remove(u' ');
	};
	const QString a = bare(one), b = bare(other);
	if (a == b) return !a.isEmpty();
	const qsizetype least = std::min(a.size(), b.size());
	const int most = least >= 12 ? 2 : least >= 8 ? 1 : 0;
	if (most == 0 || std::abs(a.size() - b.size()) > most) return false;
	std::vector<int> row(size_t(b.size()) + 1);
	for (size_t j = 0; j < row.size(); ++j) row[j] = int(j);
	for (qsizetype i = 0; i < a.size(); ++i) {
		int corner = row[0];
		row[0] = int(i) + 1;
		int best = row[0];
		for (qsizetype j = 0; j < b.size(); ++j) {
			const int here = std::min({ row[size_t(j)] + 1, row[size_t(j) + 1] + 1, corner + (a.at(i) == b.at(j) ? 0 : 1) });
			corner = row[size_t(j) + 1];
			row[size_t(j) + 1] = here;
			best = std::min(best, here);
		}
		if (best > most) return false;
	}
	return row.back() <= most;
}

bool any_same(const QStringList &some, const QStringList &others) {
	for (const QString &one : some)
		for (const QString &other : others)
			if (same_name(one, other)) return true;
	return false;
}

quint64 key_of(const QString &joined) {
	return quint64(qHash(joined, size_t(0x9e3779b97f4a7c15ull)));
}

constexpr int MOST_WORDS = 16;   /* of a title, looked up by */
}

/* Which version a title's last words tell of. */
struct snurra_song_matcher::version_t {
	bool named = false;
	QStringList by;   /* what tells it from others, sorted: a remixer, "dub" */
	bool same(const version_t &other) const { return named == other.named && by == other.by; }
};

/* A title's words in order, those in brackets and those after a " - " each
 * a group of their own. */
std::vector<snurra_song_matcher::word_t> snurra_song_matcher::words_of(const QString &title) {
	std::vector<word_t> all;
	QString part;
	int group = 0, last = 0;
	auto end = [&] {
		for (const QString &word : words(fold(part))) all.push_back({ word, group });
		part.clear();
	};
	for (qsizetype i = 0; i < title.size(); ++i) {
		const QChar one = title.at(i);
		if (one == u'(' || one == u'[' || one == u'{') {
			end();
			group = ++last;
		} else if (one == u')' || one == u']' || one == u'}') {
			end();
			group = 0;
		} else if (group == 0 && (!all.empty() || !part.trimmed().isEmpty()) && QStringView(title).mid(i).startsWith(QLatin1String(" - "))) {
			end();
			group = ++last;
		} else {
			part += one;
		}
	}
	end();
	/* "The Sax Track", "Sax Track". */
	if (all.size() > 1 && all[0].group == all[1].group && (all[0].text == QLatin1String("the") || all[0].text == QLatin1String("a"))) all.erase(all.begin());
	return all;
}

/* The names in an artist's field: each alone, and the whole, since "Above
 * & Beyond" is one. Those after "feat." are guests. */
void snurra_song_matcher::read_artists(const QString &text, QStringList *artists, QStringList *guests) {
	static const QRegularExpression guest(QStringLiteral("[(\\[]?\\b(?:feat|ft|featuring)\\b\\.?"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression between(QStringLiteral("\\s*[,;/&+]\\s*|\\s+(?:and|x|vs\\.?|versus|with|pres\\.?|presents)\\s+"), QRegularExpression::CaseInsensitiveOption);
	const QRegularExpressionMatch from = guest.match(text);
	const QString mains = from.hasMatch() ? text.left(from.capturedStart()) : text;
	auto put = [](const QString &name, QStringList *into) {
		const QString folded = fold(name);
		if (!folded.isEmpty() && !into->contains(folded)) *into << folded;
	};
	put(mains, artists);
	for (const QString &one : mains.split(between, Qt::SkipEmptyParts)) put(one, artists);
	if (!from.hasMatch()) return;
	const QString others = text.mid(from.capturedEnd());
	put(others, guests);
	for (const QString &one : others.split(between, Qt::SkipEmptyParts)) put(one, guests);
}

snurra_song_matcher::version_t snurra_song_matcher::version_of(const QStringList &said, const QStringList &artists) {
	version_t version;
	QStringList own = said;
	/* "Kosmonova - Ayla (Kosmonova Radio Mix)" is the artist's own. */
	for (const QString &artist : artists) {
		const QStringList name = words(artist);
		for (qsizetype i = 0; !name.isEmpty() && i + name.size() <= own.size(); ++i)
			if (own.mid(i, name.size()) == name) {
				own.remove(i, name.size());
				break;
			}
	}
	const bool artists_own = own.size() != said.size();
	bool remixed = false;
	for (QString word : own) {
		if (word == QLatin1String("clubmix")) continue;
		if (word == QLatin1String("rmx")) word = QStringLiteral("remix");
		if (word == QLatin1String("acappella")) word = QStringLiteral("acapella");
		bool number = false;
		word.toInt(&number);
		static const QRegularExpression size(QStringLiteral("^\\d+(?:inch|in|bpm)$"));
		/* "Liquid '95 Mix", of Liquid's: made again that year. */
		if (number && artists_own && own.contains(QStringLiteral("mix"))) version.by << word;
		if (number || plain_words().contains(word) || idle_words().contains(word) || size.match(word).hasMatch()) continue;
		if (word == QLatin1String("remix")) remixed = true;
		else version.by << word;
	}
	/* A remix nobody is named for, or its own artist, is still not the
	 * original. */
	if (version.by.isEmpty() && remixed) version.by << QStringLiteral("remix");
	version.by.removeDuplicates();
	version.by.sort();
	version.named = !version.by.isEmpty();
	return version;
}

void snurra_song_matcher::add(int file, reading_t reading) {
	if (reading.title.empty()) return;
	const int name = int(m_readings.size());
	QString joined;
	for (int i = 0; i < int(reading.title.size()) && i < MOST_WORDS; ++i) {
		joined += reading.title[size_t(i)].text;
		m_titles.push_back({ key_of(joined), file, name, i + 1 });
	}
	m_readings.push_back(std::move(reading));
}

snurra_song_matcher::snurra_song_matcher(const QList<snurra_song_file> &files, const std::function<bool()> &stop) {
	const snurra_name_rules bare{ true, true, false, false };
	static const QRegularExpression number(QStringLiteral("^(?:\\(?\\d{1,3}\\)?|[A-Da-d]\\d{1,2})(?:\\s*[.)-]+\\s*|\\s+)"));
	static const QRegularExpression group(QStringLiteral("[-_ ][a-z0-9]{2,5}$"));
	for (const snurra_song_file &one : files) {
		if (stop && stop()) break;
		const int file = int(m_paths.size());
		m_paths << one.path;
		const QStringList folders = one.path.split(u'/', Qt::SkipEmptyParts);
		QStringList near;
		for (qsizetype i = std::max<qsizetype>(0, folders.size() - 3); i + 1 < folders.size(); ++i) near << fold(QString(folders.at(i)).replace(u'_', u' '));
		m_folders.push_back(near);

		reading_t by_tag;
		read_artists(one.artist, &by_tag.artists, &by_tag.guests);
		by_tag.title = words_of(one.title);
		const QStringList tagged = by_tag.artists;
		const QStringList tagged_guests = by_tag.guests;
		add(file, std::move(by_tag));

		/* The name, read each way it may have been meant: with a number
		 * before it or as a title that begins with one, and with a
		 * ripper's letters after it or not. */
		const QString plain = snurra_shown_name(one.path, bare);
		QStringList names{ plain };
		if (const QString less = QString(plain).remove(number); !less.isEmpty() && less != plain) names << less;
		const QString written = QFileInfo(one.path).completeBaseName();
		const bool unspaced = !written.contains(u' ');
		static const QRegularExpression short_group(QStringLiteral("_[a-z0-9]{2,5}$"));
		if (written.contains(unspaced ? group : short_group))
			for (const QString &name : QStringList(names)) names << QString(name).remove(group);
		for (const QString &name : std::as_const(names)) {
			QString parted = name;
			parted.replace(QChar(0x2013), u'-').replace(QChar(0x2014), u'-');
			/* "artist-title", a name with no space of its own. */
			static const QRegularExpression leaning(QStringLiteral("(?<=\\w)- (?=\\w)"));
			parted.replace(leaning, QStringLiteral(" - "));
			if (!parted.contains(QLatin1String(" - ")) && unspaced) parted.replace(u'-', QLatin1String(" - "));
			const QStringList parts = parted.split(QStringLiteral(" - "), Qt::SkipEmptyParts);
			for (qsizetype i = 0; i < parts.size(); ++i) {
				reading_t reading;
				reading.unspaced = unspaced;
				reading.artists = tagged;
				reading.guests = tagged_guests;
				for (qsizetype j = 0; j < i; ++j) read_artists(QString(parts.at(j)).remove(number), &reading.artists, &reading.guests);
				/* "Title - Artist": only two parts say so. */
				if (i == 0 && parts.size() == 2) read_artists(parts.at(1), &reading.artists, &reading.guests);
				reading.title = words_of(parts.mid(i).join(QStringLiteral(" - ")));
				add(file, std::move(reading));
			}
		}
	}
	std::sort(m_titles.begin(), m_titles.end(), [](const title_t &one, const title_t &other) { return one.key < other.key; });
	qCDebug(song_log, "%d files to look among, read %d ways", int(m_paths.size()), int(m_readings.size()));
}

snurra_song_answer snurra_song_matcher::find(const snurra_song &song) const {
	reading_t asked;
	read_artists(song.artist, &asked.artists, &asked.guests);
	const std::vector<word_t> title = words_of(song.title);
	/* The song's own words, those that are a version's, and those in
	 * brackets that are more of the title, which a file may leave out. */
	QHash<int, QStringList> groups;
	for (const word_t &word : title) groups[word.group] << word.text;
	auto tells_version = [](const QStringList &group) {
		return std::any_of(group.begin(), group.end(), [](const QString &word) { return version_words().contains(word); });
	};
	auto idle = [](const QStringList &group) {
		return std::all_of(group.begin(), group.end(), [](const QString &word) { return idle_words().contains(word); });
	};
	QString base, more, whole;
	int base_words = 0;
	QStringList version_said;
	/* What comes in brackets first is the title's, whatever it says. */
	const int first = title.empty() ? 0 : title.front().group;
	for (const word_t &word : title) {
		const QStringList &group = groups[word.group];
		whole += word.text;
		if (word.group != 0 && word.group != first && guest_word(group.first())) continue;
		if (word.group != 0 && word.group != first && tells_version(group)) {
			version_said << word.text;
			continue;
		}
		if (word.group != 0 && word.group != first && idle(group)) continue;
		more += word.text;
		if (word.group == 0 || word.group == first) {
			base += word.text;
			++base_words;
		}
	}
	snurra_song_answer best;
	if (base.isEmpty()) return best;
	const version_t wanted = version_of(version_said, asked.artists + asked.guests);
	/* What to look for: the title, with what its brackets add and with its
	 * version, each also after the artist, for a name with no dash. */
	struct look_t {
		QString key;
		bool whole = false, after_artist = false;
	};
	std::vector<look_t> looks;
	auto look_for = [&](const QString &key, bool with_version, bool after_artist) {
		if (std::none_of(looks.begin(), looks.end(), [&](const look_t &one) { return one.key == key; })) looks.push_back({ key, with_version, after_artist });
	};
	for (const QString &artist : QStringList{ QString() } + asked.artists) {
		const QString before = QString(artist).remove(u' ');
		look_for(before + base, false, !before.isEmpty());
		look_for(before + more, false, !before.isEmpty());
		look_for(before + whole, whole != more, !before.isEmpty());
	}
	/* A title that tells the song with no artist: three words or more, or
	 * long. "Sunshine" is anybody's. One in no Latin letters is written
	 * without spaces, and shorter. */
	const bool latin = base.at(0).unicode() < 0x250;
	const bool rare = base_words >= 3 || base.size() >= (latin ? 14 : 6);
	int best_rank = -1;
	for (const look_t &look : looks) {
		const QString &key_text = look.key;
		const quint64 key = key_of(key_text);
		for (auto at = std::lower_bound(m_titles.begin(), m_titles.end(), key, [](const title_t &one, quint64 value) { return one.key < value; });
		     at != m_titles.end() && at->key == key; ++at) {
			const reading_t &file = m_readings[size_t(at->name)];
			QString had;
			for (int i = 0; i < at->words; ++i) had += file.title[size_t(i)].text;
			if (had != key_text) continue;   /* two words of one key */
			/* What the file's title says beyond the song's. */
			QHash<int, QStringList> rest;
			for (size_t i = size_t(at->words); i < file.title.size(); ++i) rest[file.title[i].group] << file.title[i].text;
			/* The part the song's words ended in goes on with them. */
			const int open = file.title[size_t(at->words) - 1].group;
			bool another = false, doubt = false;
			QStringList said;
			const QStringList everybody = asked.artists + asked.guests + file.artists;
			for (auto one = rest.constBegin(); one != rest.constEnd(); ++one) {
				QStringList group = one.value();
				for (qsizetype i = 0; i < group.size(); ++i)
					if (guest_word(group.at(i))) group = group.mid(0, i);
				if (group.isEmpty() || idle(group)) continue;
				const bool version = tells_version(group);
				if (one.key() != open && one.key() != 0) {
					if (version) said << group;
					continue;
				}
				/* Its version was found with it: a label or a mood after. */
				if (look.whole && file.unspaced) continue;
				if (!file.unspaced) {
					/* Outside brackets: "You Don't Know Me" is not "You". */
					if (!version || version_of(group, everybody).named) another = true;
					said << group;
					continue;
				}
				/* yt-dlp leaves out brackets, and dashes between: a version
				 * may stand here, and after it the label, "Original_Mix_
				 * Transa_Records", or that alone, which cannot be told from
				 * more of a title. */
				static const QSet<QString> strong{ QStringLiteral("remix"), QStringLiteral("rmx"), QStringLiteral("dub"), QStringLiteral("rework"), QStringLiteral("bootleg"),
				                                   QStringLiteral("vip"), QStringLiteral("acapella"), QStringLiteral("instrumental") };
				qsizetype plain = 0, named = -1;
				while (plain < group.size() && (plain_words().contains(group.at(plain)) || idle_words().contains(group.at(plain)))) ++plain;
				for (qsizetype i = 0; i < group.size() && named < 0; ++i)
					if (strong.contains(group.at(i))) named = i;
				if (plain > 0) said << group.mid(0, plain);
				else if (named >= 0) said << group.mid(0, named + 1);
				else if (group.size() <= 3 && base.size() >= 4) doubt = true;
				else another = true;
			}
			if (another) continue;
			/* The whole title found with its version in it: that version. */
			const version_t version = look.whole ? wanted : version_of(said, everybody);
			const bool same_version = version.same(wanted);

			bool by_artist = look.after_artist || any_same(asked.artists, file.artists);
			const QString version_text = said.join(u' ');
			for (const QString &artist : std::as_const(asked.artists)) {
				if (by_artist) break;
				/* Names run together, "Ricky_Rich_ARAM_Mafia"; one with a
				 * catalogue number before it; the artist's folder,
				 * "Leftfield/1995 - Leftism/03 ..."; the remixer, whom
				 * Shazam puts among the artists. */
				const bool telling = artist.size() >= 8 || artist.contains(u' ');
				for (const QString &one : file.artists) by_artist = by_artist || ((telling || (file.unspaced && artist.size() >= 4)) && holds_name(one, artist));
				for (const QString &folder : m_folders[size_t(at->file)]) by_artist = by_artist || (artist.size() >= 4 && holds_name(folder, artist));
				by_artist = by_artist || (artist.size() >= 4 && holds_name(version_text, artist));
			}
			const bool guest = !by_artist && (any_same(asked.artists, file.guests) || any_same(asked.guests, file.artists));
			const bool unnamed = file.artists.isEmpty() || asked.artists.isEmpty();
			if (!by_artist && !guest && !(unnamed && rare)) continue;
			snurra_song_answer::have_t have = !by_artist || doubt ? snurra_song_answer::unsure : same_version ? snurra_song_answer::held : snurra_song_answer::other_version;
			/* Among as good ones, one that says no "club" before one that
			 * does, and the shorter name. */
			const int rank = int(have) * 4 + (said.contains(QStringLiteral("club")) ? 0 : 2);
			const QString &path = m_paths.at(at->file);
			if (rank > best_rank || (rank == best_rank && (path.size() < best.path.size() || (path.size() == best.path.size() && path < best.path)))) {
				best_rank = rank;
				best = { have, path };
			}
		}
	}
	return best;
}

namespace {

/* A line of a CSV into its fields, as RFC 4180 quotes them; `at` past it.
 * A quoted field may run over several lines. */
QStringList csv_line(const QString &text, qsizetype &at, QChar between) {
	QStringList fields;
	QString field;
	bool quoted = false;
	for (; at < text.size(); ++at) {
		const QChar one = text.at(at);
		if (quoted) {
			if (one != u'"') field += one;
			else if (at + 1 < text.size() && text.at(at + 1) == u'"') field += text.at(++at);
			else quoted = false;
		} else if (one == u'"' && field.isEmpty()) {
			quoted = true;
		} else if (one == between) {
			fields << field;
			field.clear();
		} else if (one == u'\n') {
			++at;
			break;
		} else if (one != u'\r') {
			field += one;
		}
	}
	fields << field;
	return fields;
}

int column_named(const QStringList &names, std::initializer_list<const char *> wanted) {
	for (const char *one : wanted)
		for (qsizetype i = 0; i < names.size(); ++i)
			if (names.at(i).trimmed().compare(QLatin1String(one), Qt::CaseInsensitive) == 0) return int(i);
	return -1;
}

/* "Artist - Title", with a number or a time before it or none. */
bool song_of(const QString &line, snurra_song &song) {
	static const QRegularExpression before(QStringLiteral(
	"^\\s*(?:[\\[(]?\\d{1,2}:\\d{2}(?::\\d{2})?[\\])]?\\s+)*(?:#?\\d{1,4}[.)]\\s+)?(?:[\\[(]?\\d{1,2}:\\d{2}(?::\\d{2})?[\\])]?\\s+)*"));
	QString text = line;
	text.remove(before);
	text.replace(QLatin1Char('\t'), QLatin1Char(' '));
	static const QRegularExpression dash(QStringLiteral("\\s+[-\\x{2013}\\x{2014}]\\s+"));
	const QRegularExpressionMatch at = dash.match(text);
	if (!at.hasMatch()) return false;
	song = { text.left(at.capturedStart()).trimmed(), text.mid(at.capturedEnd()).trimmed() };
	return !song.artist.isEmpty() && !song.title.isEmpty();
}
}

QList<snurra_song> snurra_read_songs(const QString &file, QString *error, int *passed) {
	auto refuse = [&](const QString &why) {
		qCInfo(song_log, "no songs read from %s: %s", qUtf8Printable(file), qUtf8Printable(why));
		if (error) *error = why;
		return QList<snurra_song>();
	};
	if (passed) *passed = 0;
	constexpr qint64 LARGEST = 32 << 20;
	QFile in(file);
	if (!in.open(QIODevice::ReadOnly)) return refuse(in.errorString());
	const QByteArray bytes = in.read(LARGEST + 1);
	if (bytes.size() > LARGEST) return refuse(QCoreApplication::translate("snurra_song_matcher", "it is too large to be a list of songs"));
	/* rekordbox writes its lists in UTF-16; without a mark, UTF-8, and
	 * Latin-1 where it is not that. */
	QString text;
	if (const auto marked = QStringConverter::encodingForData(bytes)) {
		QStringDecoder decoder(*marked);
		text = decoder(bytes);
	} else {
		QStringDecoder decoder(QStringConverter::Utf8);
		text = decoder(bytes);
		if (decoder.hasError()) text = QString::fromLatin1(bytes);
	}
	if (text.startsWith(QChar(0xfeff))) text.remove(0, 1);

	QList<snurra_song> songs;
	int none = 0;
	const QString first = text.section(u'\n', 0, 0);
	for (const QChar between : { QChar(u','), QChar(u'\t'), QChar(u';') }) {
		qsizetype at = 0;
		const QStringList names = csv_line(text, at, between);
		const int title = column_named(names, { "title", "track title", "track name", "song", "name", "track" });
		const int artist = column_named(names, { "artist", "artist name(s)", "artist name", "artists", "track artist" });
		if (title < 0 || artist < 0) continue;
		while (at < text.size()) {
			const QStringList fields = csv_line(text, at, between);
			if (fields.size() == 1 && fields.first().trimmed().isEmpty()) continue;
			const QString said = fields.value(title).trimmed();
			if (said.isEmpty()) ++none;
			else songs << snurra_song{ fields.value(artist).trimmed(), said };
		}
		qCInfo(song_log, "%d songs read from the columns of %s, %d lines without a title", int(songs.size()), qUtf8Printable(file), none);
		if (passed) *passed = none;
		if (songs.isEmpty()) return refuse(QCoreApplication::translate("snurra_song_matcher", "it has the columns and no song under them"));
		return songs;
	}

	const QString ending = QFileInfo(file).suffix().toLower();
	const bool playlist = first.startsWith(QLatin1String("#EXTM3U")) || ending == QLatin1String("m3u") || ending == QLatin1String("m3u8");
	bool named = false;   /* a playlist's next file already has its name */
	for (const QString &whole : text.split(u'\n')) {
		QString line = whole.trimmed();
		if (line.isEmpty()) continue;
		snurra_song song;
		if (playlist) {
			if (line.startsWith(QLatin1String("#EXTINF:"))) {
				named = song_of(line.mid(line.indexOf(u',') + 1), song);
				if (named) songs << song;
				continue;
			}
			if (line.startsWith(u'#')) continue;
			if (!named) {
				line = snurra_shown_name(line.replace(u'\\', u'/'), { true, true, false, false });
				if (song_of(line, song)) songs << song;
				else songs << snurra_song{ QString(), line };
			}
			named = false;
			continue;
		}
		if (song_of(line, song)) songs << song;
		else ++none;
	}
	qCInfo(song_log, "%d songs read from the lines of %s, %d lines with none", int(songs.size()), qUtf8Printable(file), none);
	if (passed) *passed = none;
	if (songs.isEmpty())
		return refuse(QCoreApplication::translate("snurra_song_matcher", "no line of it is \"Artist - Title\", and it has no columns named Artist and Title"));
	return songs;
}
