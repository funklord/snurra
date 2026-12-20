#ifndef SNURRA_LRCLIB_H
#define SNURRA_LRCLIB_H

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

#include "snurra/lyrics.h"

/*
 * Lyrics from LRCLIB.net, a free collection of them with their times
 * (project.md #lrclib; the holder, 2026-12-17: "add a button to fetch
 * lyrics from LRCLIB"). Only ever asked by a person's press, since it is
 * told what is played: the artist and the title, and nothing else -- the
 * length is compared here.
 */

/* Who a track is, to ask for. */
struct snurra_lyrics_wanted {
	QString artist, title;
	double seconds = 0;   /* 0 not known */
	bool operator==(const snurra_lyrics_wanted &other) const { return artist == other.artist && title == other.title && seconds == other.seconds; }
};
/* Those to ask for `track`, the likeliest first: as AcoustID named it, as
 * its tags do, as its file's name does; without "(Official Video)" and its
 * like. Opens the file. */
QList<snurra_lyrics_wanted> snurra_lyrics_wanted_of(const QString &track);
/* The same from what is known, for a test. */
QList<snurra_lyrics_wanted> snurra_lyrics_wanted_from(const QString &artist, const QString &title, const QString &file_name, double seconds);

/* What an answer holds for `wanted`: the timed lines only of a recording
 * as long, within three seconds, since another edit's lines come at other
 * times; else the words alone, of one by that name. */
struct snurra_lyrics_found {
	enum what_t { nothing, words, timed, instrumental } what = nothing;
	QString text;   /* LRC, or a row to a line */
	int id = 0;     /* LRCLIB's */
	QString said;   /* whose: "artist - title" as they have it */
};
snurra_lyrics_found snurra_lyrics_chosen(const QByteArray &json, const snurra_lyrics_wanted &wanted);
/* Every timed one of that name in it, whatever its length, the nearest in
 * length first and no two alike: one of them may be moved into time once
 * there is a voice to judge by (lyric_fit.h). */
QList<snurra_lyrics_offer> snurra_lyrics_offered(const QByteArray &json, const snurra_lyrics_wanted &wanted);

class QNetworkAccessManager;

class snurra_lrclib : public QObject {
	Q_OBJECT
public:
	/* One for the program, so that it asks one thing at a time. */
	static snurra_lrclib &shared();

	/* Each in turn; one waiting already is not asked twice. */
	void fetch(const QStringList &tracks);
	void stop();
	bool going() const { return !m_queue.isEmpty(); }
	/* Of those asked for since it was last idle, how many; and how many
	 * are still to be asked, the one being asked among them. */
	int asked() const { return m_asked; }
	int left() const { return int(m_queue.size()); }

signals:
	/* What is being done for `track`, empty when that is over. */
	void asking(const QString &track, const QString &said);
	/* How it went, in words for a person. */
	void told(const QString &track, const QString &said);
	/* `track` has lyrics it had not (lyrics.h reads them). */
	void fetched(const QString &track);
	/* Nothing waits any more. */
	void finished();

private:
	explicit snurra_lrclib(QObject *parent);
	void next();
	void ask();
	void answered(int status, int retry_after_s, const QByteArray &body, const QString &error);
	void done(const QString &said);
	void get(const QUrl &url);

	QNetworkAccessManager *m_network = nullptr;
	QStringList m_queue;
	QList<snurra_lyrics_wanted> m_wanted;   /* the first track's, still to ask for */
	QList<snurra_lyrics_offer> m_offered;   /* every timed one, for this one */
	snurra_lyrics_found m_kept;             /* words alone, while timed ones are looked for */
	bool m_loosely = false;                 /* the second way of asking for the first wanted */
	int m_turn = 0;                         /* an answer to one stopped is nobody's */
	int m_waited = 0;                       /* times told to come back later, for this one */
	int m_asked = 0;                        /* since it was last idle */
};

#endif
