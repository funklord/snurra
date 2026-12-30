#ifndef SNURRA_SPECTRUM_H
#define SNURRA_SPECTRUM_H

#include <QString>
#include <QWidget>

#include <cstdint>
#include <vector>

/*
 * A channel's spectrum, drawn behind its EQ (the holder, 2026-12-14: "I
 * meant a spectrum analyzer behind the EQ, it helps when adjusting the
 * EQ" -- a level meter, built 2026-12-11 from "a VU-meter feature behind
 * the EQ, configurable for performance or off", was the wrong reading).
 * What it shows is the deck as heard after its gain and EQ, before the
 * fader (snurra_deck::scope), so a band killed falls out of the picture
 * as it falls out of the sound: bars of 4 px, each the loudest bin of an
 * FFT of the last 4096 frames in its stretch of frequency, -66 dB to 0
 * dB full scale, faint enough that the knobs read over it.
 *
 * Its axis is the EQ's it sits behind. Across, as behind a tile's drawn
 * line: 20 Hz to 20 kHz left to right by octaves, the line's own reckoning
 * (snurra_eq_fraction_of), bars rising. Upward, behind a strip's knobs
 * HI over MID over LOW: the low third 20 to 250 Hz, the middle 250 Hz to 4
 * kHz, the top 4 to 20 kHz -- each knob's band behind it, as the
 * crossovers are -- bars reaching out from the left.
 */
class snurra_deck;
class snurra_engine;
class snurra_spectrum : public QWidget {
public:
	explicit snurra_spectrum(QWidget *parent);
	static constexpr float FLOOR_DB = -66.0f;
	void set_across(bool across) { m_across = across; }
	/* The deck's last frames, a picture of them. Smooth: a bar falls at
	 * 40 dB a second, an analyser's way; else shown as it is. A deck that
	 * kept nothing new since the last look shows silence. */
	void show_deck(const snurra_deck *deck, bool smooth);
	/* The same of all that goes out, behind the master's EQ. */
	void show_master(const snurra_engine *engine, bool smooth);
	/* The level shown at a frequency, in dB, for a test. */
	float level_at(double hz) const;
	/* Where a frequency is along the axis, 0 at its low end to 1. */
	double fraction_of(double hz) const;
	double hz_at(double fraction) const;

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	static constexpr int FRAMES = 4096;
	/* `frames` the last FRAMES of `at` ever kept, at `rate`; null, none. */
	void show(const float *frames, uint32_t at, double rate, bool smooth);
	bool m_across = false;
	std::vector<float> m_shown;   /* dB, a bar each, low to high */
	uint32_t m_last_at = 0;
	qint64 m_last_ms = -1;
};

#ifdef CONFIG_SNURRA_EQ_LINE
/* How spectra are drawn, one choice for every one in the process:
 * "full", "light" or "off" (snurra_mixer::set_spectrum_mode makes it). */
QString snurra_spectrum_shown();
/* The choice as made, "" for the default; and making it, kept as
 * mixer/spectrum only where it is not the default. */
QString snurra_spectrum_chosen();
void snurra_spectrum_choose(const QString &mode);
/* The choice as a menu's submenu; everything drawn follows it at its
 * next look. */
void snurra_add_spectrum_menu(class QMenu *into);

#else
/* Built without the drawn EQ (Kconfig): no spectrum anywhere. */
inline QString snurra_spectrum_shown() { return QStringLiteral("off"); }
inline QString snurra_spectrum_chosen() { return QString(); }
inline void snurra_spectrum_choose(const QString &) {}
inline void snurra_add_spectrum_menu(class QMenu *) {}
#endif

#endif
