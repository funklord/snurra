#ifndef SNURRA_NOW_PLAYING_H
#define SNURRA_NOW_PLAYING_H

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>

class QTimer;
class QWidget;
class snurra_tile;

/*
 * What this process plays, said to the system, and what the system asks of
 * it: play and pause from a keyboard's or a headset's buttons, a desktop's
 * player applet, a phone's lock screen. On a desktop through D-Bus, as
 * MPRIS, the interface players share there; on Android through a service
 * of snurra's (android/src/.../snurra_session.java), which is also what
 * lets the music go on with another app in front: without one Android
 * froze snurra, the music with it, once two other apps had been opened
 * (measured 2026-12-11, API 34).
 *
 * The player's alone: a program embedding the library says what it plays
 * itself. It looks at the view's tiles four times a second; nothing is
 * said until something has played.
 */
struct now_playing_facts {
	bool any = false;       /* a tile to play at all */
	bool playing = false;
	bool can_step = false;  /* tracks to step between */
	bool live = false;      /* a stream: no length, no seek */
	QString title;
	QString artist;
	QString source;
	qint64 position_us = 0;
	qint64 duration_us = 0;
	double rate = 1;
};

class now_playing : public QObject {
public:
	/* `view`: whose tiles they are, a window or the decks. `step`, where
	 * there is a train to step along: by one track, either way, when
	 * `can_step` says -- without it, where there are two tiles. `silent`
	 * says the view only shows what another process plays. */
	now_playing(QWidget *view, std::function<void(int direction)> step = nullptr, std::function<bool()> silent = nullptr,
	            std::function<bool()> can_step = nullptr);
	~now_playing() override;

	now_playing_facts facts() const;
	/* Pause holds every tile that plays, and play starts those again: two
	 * decks in a mix stop and go on together. */
	void play();
	void pause();
	void toggle();
	void step(int direction);
	void seek_to(qint64 position_us);
	void seek_by(qint64 delta_us);
	void raise();

	/* What is told to the system; one a platform. */
	class end {
	public:
		virtual ~end() = default;
		/* `moved`: the place is not where playing on would have it. */
		virtual void say(const now_playing_facts &facts, bool moved) = 0;
	};

private:
	void look();
	QList<snurra_tile *> tiles() const;
	snurra_tile *heard() const;
	QPointer<QWidget> m_view;
	std::function<void(int)> m_step;
	std::function<bool()> m_silent, m_can_step;
	QList<QPointer<snurra_tile>> m_held;   /* what pause held */
	QPointer<snurra_tile> m_last;          /* what was heard most, last */
	QString m_tagged, m_title, m_artist;   /* a source, and what its tags say */
	QTimer *m_timer;
	std::unique_ptr<end> m_end;
	now_playing_facts m_said;
	qint64 m_said_at_us = 0;
};

#endif
