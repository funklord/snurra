#ifndef SNURRA_SONG_MATCH_H
#define SNURRA_SONG_MATCH_H

#include <QCoreApplication>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

/*
 * "Do I have this?" (project.md #song-list): a song by its artist and
 * title looked for among files by their tags, names and folders. No sound
 * is compared, so the answer comes with the file it is of, to be looked at.
 *
 * Versions as the holder wants them (2026-12-29): the original, a radio
 * edit, an extended or an album's are one song, any of them good for any
 * other; a named remix is its own, whatever its length, and where only
 * another version is there that is an answer of its own, not a no.
 */
struct snurra_song {
	QString artist;
	QString title;
};

/* A file as the matcher takes it: its tags where it has any. */
struct snurra_song_file {
	QString path;
	QString artist;
	QString title;
};

struct snurra_song_answer {
	/* `unsure`: a title rare enough to tell, in a file that names no
	 * artist, or one that names the song's only as its guest. */
	enum have_t { missing, unsure, other_version, held };
	have_t have = missing;
	QString path;   /* the file that says so; empty where missing */
};

class snurra_song_matcher {
	Q_DECLARE_TR_FUNCTIONS(snurra_song_matcher)
public:
	/* `stop` given up on: what was read by then is looked among. */
	explicit snurra_song_matcher(const QList<snurra_song_file> &files, const std::function<bool()> &stop = {});
	snurra_song_answer find(const snurra_song &song) const;

private:
	struct title_t {
		quint64 key;   /* of its first words, joined */
		int file;
		int name;      /* which of the file's readings, and its first word past the key */
		int words;
	};
	struct word_t {
		QString text;
		int group = 0;   /* 0 outside brackets, else which, or which part after a " - " */
	};
	/* One way to read a file's name: a title, and who else is named. */
	struct reading_t {
		std::vector<word_t> title;
		QStringList artists;   /* folded */
		QStringList guests;
		bool unspaced = false;   /* a name with no space in it, as yt-dlp and rippers write */
	};
	struct version_t;
	static std::vector<word_t> words_of(const QString &title);
	static void read_artists(const QString &text, QStringList *artists, QStringList *guests);
	static version_t version_of(const QStringList &words, const QStringList &artists);
	void add(int file, reading_t reading);
	QStringList m_paths;
	std::vector<QStringList> m_folders;   /* each file's last two, folded */
	std::vector<reading_t> m_readings;
	std::vector<title_t> m_titles;        /* sorted by key */
};

/*
 * A list of songs read from a file: CSV with a line of names over its
 * columns (Shazam's, Exportify's of Spotify, rekordbox's text in UTF-16,
 * snurra's own), a playlist (#EXTINF's names, else its files'), or text
 * with "Artist - Title" on a line, numbered or timed or not. Empty with
 * `error` said where there is none in it; `passed`, lines that were none.
 */
QList<snurra_song> snurra_read_songs(const QString &file, QString *error = nullptr, int *passed = nullptr);

#endif
