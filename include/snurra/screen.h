#ifndef SNURRA_SCREEN_H
#define SNURRA_SCREEN_H

#include <QImage>
#include <QPointer>
#include <QStringList>
#include <QWidget>

#include <complex>
#include <functional>
#include <vector>

#include "snurra/lyrics.h"
#include "snurra/video.h"

class QProgressDialog;
class QTimer;
class snurra_lyrics_maker;
class snurra_tile;

/*
 * The decks' screen for the dancefloor (project.md sec 3h, the holder
 * 2026-12-15: lyrics "displayed on the dancefloor screen while mixing. On
 * top of video or on an animated visualization or black screen"): a
 * window of its own, put on a projector or a second screen and made full
 * screen there, following the deck heard most. Behind, that deck's video
 * where it has one, else a picture moving with its sound, or black, as
 * chosen; over it the line being sung, its words lit as they are sung,
 * and the next line under it, dimmer.
 *
 * It also makes lyrics (lyrics_maker.h), one track after another: those
 * asked for, and each track loaded where that is chosen.
 */
class snurra_screen : public QWidget {
	Q_OBJECT
public:
	/* `tiles` gives the decks to follow, asked at each picture. */
	explicit snurra_screen(std::function<QList<snurra_tile *>()> tiles, QWidget *parent = nullptr);
	~snurra_screen() override;

	/* What is behind the words. */
	enum behind_t { video_else_moving, video_else_black, moving, black };
	behind_t behind() const { return m_behind; }
	void set_behind(behind_t behind);
	bool words_shown() const { return m_words; }
	void set_words_shown(bool shown);
	/* Each word thrown on the screen as it is sung, a syllable at a time,
	 * as large and as tilted as it is sung hard, every voice at once
	 * (project.md #lyric-hits); or a line at a time, its words lit. */
	bool words_hit() const { return m_hits; }
	void set_words_hit(bool on);

	/* Lyrics made for `paths`, one after another; `quietly`, a failure is
	 * only logged (a track loaded) rather than said in a box. */
	void make_lyrics(const QStringList &paths, bool quietly = false);
	bool making() const;
	/* Each track loaded on a deck has its lyrics made, kept as a choice. */
	static bool make_on_load();
	static void set_make_on_load(bool on);
	/* A track loaded: its lyrics made, if that is chosen and it has none. */
	void track_loaded(const QString &path);

	/* For a test: the track followed, the line shown and how many of its
	 * words are lit, as at the last picture. */
	QString following() const { return m_source; }
	QString line_shown() const;
	int words_lit() const { return m_lit; }
	/* The loudest film's picture shown behind the words; null where none
	 * is, or where it is drawn from its planes on the card (film_frame). */
	QImage film() const { return m_picture; }
	snurra_video_frame film_frame() const { return m_frame; }
	/* How many films are mixed into it, each by how loud it is heard. */
	int films_mixed() const { return int(std::max(m_mixed.size(), m_mixed_pictures.size())); }
	bool on_card() const;
	/* Brought up to the decks as they are now, as each picture is. */
	void look();

signals:
	/* Lyrics made and kept for `path`, or none heard in it. */
	void lyrics_made(const QString &path, const QString &kept);
	/* What is being done for `track`, each time it moves; empty when over. */
	void lyrics_making(const QString &track, const QString &said);
	/* Shown or hidden, by its button or its own window's. */
	void shown(bool shown);

protected:
	void paintEvent(QPaintEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void hideEvent(QHideEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	void watch(bool on);
	void load_lyrics(const QString &source);
	void judge(const QString &path, bool then_make);
	void make_next();
	void tell(const QString &why);
	void hear_sound();
	void paint_moving(QPainter &painter);
	void paint_words(QPainter &painter, bool over_video);
	void paint_hits(QPainter &painter, bool over_video);
	void full_screen_on(int screen);

	std::function<QList<snurra_tile *>()> m_tiles;
	QTimer *m_timer = nullptr;
	behind_t m_behind = video_else_moving;
	bool m_words = true, m_hits = true;
	/* What is followed now. */
	QPointer<snurra_tile> m_tile;
	QString m_source;
	int64_t m_at_us = -1;
	snurra_lyrics m_lyrics;
	int m_line = -1, m_next = -1, m_lit = 0;
	QImage m_picture;
	snurra_video_frame m_frame;   /* on the card: the loudest's frame, with its planes */
	/* The decks heard, each's frame (on the card) or picture, and weight. */
	std::vector<std::pair<snurra_video_frame, double>> m_mixed;
	std::vector<std::pair<QImage, double>> m_mixed_pictures;
#if SNURRA_GL
	class snurra_video_gl *m_gl = nullptr;
#endif
	QList<QPointer<snurra_tile>> m_watched;
	/* The moving picture: bands of the sound, smoothed, and a beat's push. */
	std::vector<float> m_bands;
	float m_low = 0, m_push = 0;
	double m_turn = 0;
	qint64 m_last_ms = -1;
	std::vector<std::complex<float>> m_fft;
	std::vector<float> m_heard;
	/* Lyrics being made. */
	snurra_lyrics_maker *m_maker = nullptr;
	QStringList m_queue;
	QStringList m_quiet;
	QPointer<QProgressDialog> m_progress;
	int m_made = 0;
};

#endif
