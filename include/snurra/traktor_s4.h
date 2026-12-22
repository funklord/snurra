#ifndef SNURRA_TRAKTOR_S4_H
#define SNURRA_TRAKTOR_S4_H

#include "snurra/midi.h"

#include <QObject>
#include <QString>

#include <array>

class QSocketNotifier;

/*
 * Native Instruments' Traktor Kontrol S4 (Mk1) as a controller (project.md
 * sec 3f, #traktor-s4; the holder, 2026-12-22: "we want Traktor S4 MK1
 * support"). It is no MIDI device: on Linux snd-usb-caiaq gives its 96
 * buttons as keys BTN_MISC + n and its 46 knobs, faders, jogs and
 * encoders as axes ABS_HAT0X + n of an input device, 17cc:baff.
 *
 * Read so, each becomes what a MIDI controller's would (snurra_midi_event,
 * port "Traktor Kontrol S4"): a button a note, a knob or fader a
 * controller of its axis' number, the tempo faders pitch bends of
 * channels 2 and 3 for their 12 bits, a jog or an encoder relative steps.
 * Those the kernel names -- the channels' volume faders and EQs, the
 * crossfader, the tempo faders, the jogs -- move the deck view's controls
 * at once, unless the person bound them to something else; the rest, the
 * buttons and encoders the kernel numbers but does not name, are bound as
 * any controller's are, by learning. Nothing is written to the settings
 * for what is built in. The lights are not driven yet.
 */
class snurra_traktor_s4 : public QObject {
public:
	snurra_traktor_s4(snurra_controller *controller, snurra_controller::apply_t apply, QObject *parent);
	~snurra_traktor_s4() override;

	/* The device's input, where one is plugged in and may be read; its
	 * path, or empty. */
	static QString find_device();
	bool open();
	/* A test's: input events written to `fd` as the kernel writes them.
	 * Taken over; closed with this. */
	bool open_fd(int fd);
	bool is_open() const { return m_fd >= 0; }

	/* Where a control the kernel names goes unless bound otherwise. */
	static QString built_in(const snurra_midi_event &event, snurra_control_kind *kind);

	static constexpr const char *PORT = "Traktor Kontrol S4";

private:
	void read_events();
	void key(int button, bool down);
	void axis(int index, int value);
	void step(int index, int steps);
	void give(const snurra_midi_event &event, snurra_control_kind kind);

	snurra_controller *m_controller;
	snurra_controller::apply_t m_apply;
	int m_fd = -1;
	QSocketNotifier *m_notifier = nullptr;
	std::array<int, 47> m_last;   /* each axis's last value; -1 none yet */
};

#endif
