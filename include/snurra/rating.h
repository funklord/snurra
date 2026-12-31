#ifndef SNURRA_RATING_H
#define SNURRA_RATING_H

#include <QObject>
#include <QWidget>

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "snurra/beats.h"

class snurra_tap;

/*
 * The catchiness meter live, over all that goes out (project.md sec 3i,
 * the holder 2026-12-16: "operate the catchiness rater in realtime over
 * the entire output constantly rating the performance of the DJ"). Every
 * EVERY_S seconds the last WINDOW_S of the output -- faders, effects,
 * followers and all -- are read as a track is (snurra_find_beats) and
 * given the number a track would have (snurra_catchiness). Its voice, the
 * part that weighs most, cannot be heard in a mix: the deck heard most
 * says its own, where it is known (set_voice). On a thread of its own.
 */
class snurra_rating : public QObject {
	Q_OBJECT
public:
	static constexpr int WINDOW_S = 90;
	static constexpr int LEAST_S = 30;
	static constexpr int EVERY_S = 4;

	struct rated_t {
		double at_s = 0;   /* of sound, since it was turned on */
		int score = -1;
		bool sure = false;   /* its voice known */
		snurra_catchy_parts parts;
		QString amiss;       /* with its spectrum, in words (balance.h) */
	};

	/* Takes from `tap`, which is to outlive it, sound at `rate`. */
	snurra_rating(snurra_tap *tap, int rate, QObject *parent = nullptr);
	~snurra_rating() override;

	/* From now on `tap`, which it holds, at `rate`: what went before is no
	 * part of what comes after, but the set's line goes on. */
	void listen_to(std::shared_ptr<snurra_tap> tap, int rate);

	void set_voice(double share, double sung = -1) {
		m_voice.store(share, std::memory_order_relaxed);
		m_sung.store(sung, std::memory_order_relaxed);
	}
	/* Two decks heard together, `in_time` 1 on one beat and 0 half a beat
	 * apart, `weight` how loud the quieter is beside the other: from the
	 * decks' own beats, which a mix heard cannot say (the holder,
	 * 2026-12-18: "do we accurately detect on-timeness also? Like off-beat
	 * beat-mixing?"). Any thread; the window's mean is the rating's. */
	void note_in_time(double in_time, double weight);

	/* Every rating since it was made, in order; the last is now's. */
	std::vector<rated_t> rated() const;
	/* The number now, -1 while there is too little sound to say. */
	int now() const;
	/* The mean of them all, and the highest's place in rated(); -1 none. */
	int average() const;
	int best() const;

signals:
	/* Another number, or none any more: the sound has stopped. */
	void changed();

private:
	void work();
	snurra_tap *m_tap;             /* the worker's, once it has begun */
	int m_rate;
	std::shared_ptr<snurra_tap> m_held, m_next;   /* m_next under m_lock */
	int m_next_rate = 0;
	std::atomic<double> m_voice{ -1 };
	std::atomic<double> m_sung{ -1 };   /* how well it is sung (snurra_sung) */
	struct in_time_t {
		int64_t at_us;
		double in_time, weight;
	};
	std::vector<in_time_t> m_in_time;   /* under m_lock */
	double in_time_now(int64_t now_us);
	std::atomic<bool> m_stop{ false };
	std::atomic<bool> m_silent{ true };
	mutable std::mutex m_lock;
	std::vector<rated_t> m_rated;
	std::thread m_thread;
};

/* It on screen: the number now, the set's mean and its best moment, what
 * the number is made of, and the whole set as a line. */
class snurra_rating_view : public QWidget {
	Q_OBJECT
public:
	explicit snurra_rating_view(QWidget *parent = nullptr);
	void show_rating(const snurra_rating *rating);
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	std::vector<snurra_rating::rated_t> m_rated;
	int m_now = -1, m_average = -1, m_best = -1;
	bool m_listening = false;
};

#endif
