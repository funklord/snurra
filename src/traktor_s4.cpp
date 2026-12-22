#include "snurra/traktor_s4.h"
#include "snurra/clock.h"

#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QSocketNotifier>

#include <cerrno>
#include <cstring>

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <fcntl.h>
#include <linux/input.h>
#include <unistd.h>
#define SNURRA_EVDEV 1
#endif

Q_LOGGING_CATEGORY(s4_log, "snurra.controller.s4", QtInfoMsg)

namespace {

/* As snd-usb-caiaq numbers them (sound/usb/caiaq/input.c). */
constexpr int AXES = 47;
constexpr int KNOBS = 36;   /* 0..35: 12 bits each */
constexpr int JOG_LEFT = 36, JOG_RIGHT = 37;   /* 10 bits, turning round */
constexpr int ENCODERS = 38;                   /* 38..46: 4 bits, turning round */

struct named_t {
	int axis;
	const char *control;
	snurra_control_kind kind;
};

/* The axes the kernel names, as the deck view's controls; deck A is the
 * left, B the right, C and D the outer channels of the mixer. */
const named_t NAMED[] = {
	{ 2, "ch_1_level", snurra_control_kind::absolute },  { 1, "ch_2_level", snurra_control_kind::absolute },
	{ 3, "ch_3_level", snurra_control_kind::absolute },  { 0, "ch_4_level", snurra_control_kind::absolute },
	{ 7, "crossfader", snurra_control_kind::absolute },  { 5, "ch_1_tempo", snurra_control_kind::bend },
	{ 6, "ch_2_tempo", snurra_control_kind::bend },      { 24, "ch_1_filter", snurra_control_kind::absolute },
	{ 25, "ch_1_eq_low", snurra_control_kind::absolute }, { 26, "ch_1_eq_mid", snurra_control_kind::absolute },
	{ 27, "ch_1_eq_high", snurra_control_kind::absolute }, { 20, "ch_2_filter", snurra_control_kind::absolute },
	{ 21, "ch_2_eq_low", snurra_control_kind::absolute }, { 22, "ch_2_eq_mid", snurra_control_kind::absolute },
	{ 23, "ch_2_eq_high", snurra_control_kind::absolute }, { 28, "ch_3_filter", snurra_control_kind::absolute },
	{ 29, "ch_3_eq_low", snurra_control_kind::absolute }, { 30, "ch_3_eq_mid", snurra_control_kind::absolute },
	{ 31, "ch_3_eq_high", snurra_control_kind::absolute }, { 12, "ch_4_filter", snurra_control_kind::absolute },
	{ 13, "ch_4_eq_low", snurra_control_kind::absolute }, { 14, "ch_4_eq_mid", snurra_control_kind::absolute },
	{ 15, "ch_4_eq_high", snurra_control_kind::absolute }, { JOG_LEFT, "ch_1_jog", snurra_control_kind::relative },
	{ JOG_RIGHT, "ch_2_jog", snurra_control_kind::relative },
};

/* A tempo fader's channel: its 12 bits as a bend's 14. */
int bend_channel(int axis) {
	return axis == 5 ? 2 : axis == 6 ? 3 : 0;
}

/* A turn of `steps` as a relative controller's value (snurra_relative_step):
 * 1..31 forward, 127..97 back. */
int relative_value(int steps) {
	return steps >= 0 ? std::min(steps, 31) : 128 + std::max(steps, -31);
}

}

snurra_traktor_s4::snurra_traktor_s4(snurra_controller *controller, snurra_controller::apply_t apply, QObject *parent)
        : QObject(parent), m_controller(controller), m_apply(std::move(apply)) {
	m_last.fill(-1);
}

snurra_traktor_s4::~snurra_traktor_s4() {
#ifdef SNURRA_EVDEV
	if (m_fd >= 0) ::close(m_fd);
#endif
}

QString snurra_traktor_s4::find_device() {
	/* Each input device's ids, as the kernel lists them; the S4's input
	 * is the event node beside them. */
	const QDir inputs(QStringLiteral("/sys/class/input"));
	for (const QString &name : inputs.entryList({ QStringLiteral("event*") }, QDir::Dirs | QDir::System)) {
		auto id = [&](const char *what) {
			QFile file(inputs.filePath(name) + QStringLiteral("/device/id/") + QLatin1String(what));
			return file.open(QIODevice::ReadOnly) ? QString::fromLatin1(file.readAll()).trimmed() : QString();
		};
		if (id("vendor") == QLatin1String("17cc") && id("product") == QLatin1String("baff")) return QStringLiteral("/dev/input/") + name;
	}
	return QString();
}

bool snurra_traktor_s4::open() {
#ifdef SNURRA_EVDEV
	const QString path = find_device();
	if (path.isEmpty()) return false;
	const int fd = ::open(path.toLocal8Bit().constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) {
		/* Its node is root's and the input group's unless the package's
		 * udev rule gave it to whoever sits at the machine. */
		qCWarning(s4_log, "a Traktor Kontrol S4 at %s, not read: %s", qUtf8Printable(path), std::strerror(errno));
		return false;
	}
	qCInfo(s4_log, "a Traktor Kontrol S4 at %s", qUtf8Printable(path));
	return open_fd(fd);
#else
	return false;
#endif
}

bool snurra_traktor_s4::open_fd(int fd) {
#ifdef SNURRA_EVDEV
	if (fd < 0) return false;
	if (m_fd >= 0) ::close(m_fd);
	m_fd = fd;
	::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
	delete m_notifier;
	m_notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
	connect(m_notifier, &QSocketNotifier::activated, this, &snurra_traktor_s4::read_events);
	return true;
#else
	(void)fd;
	return false;
#endif
}

void snurra_traktor_s4::read_events() {
#ifdef SNURRA_EVDEV
	input_event events[64];
	for (;;) {
		const ssize_t got = ::read(m_fd, events, sizeof events);
		if (got <= 0) {
			if (got == 0 || (errno != EAGAIN && errno != EINTR)) {
				qCInfo(s4_log, "the Traktor Kontrol S4 is gone: %s", got == 0 ? "end of its events" : std::strerror(errno));
				m_notifier->setEnabled(false);
			}
			return;
		}
		for (size_t i = 0; i < size_t(got) / sizeof(input_event); ++i) {
			const input_event &event = events[i];
			if (event.type == EV_KEY && event.code >= BTN_MISC && event.code < BTN_MISC + 96) key(event.code - BTN_MISC, event.value != 0);
			else if (event.type == EV_ABS && event.code >= ABS_HAT0X && event.code < ABS_HAT0X + AXES) axis(event.code - ABS_HAT0X, event.value);
		}
	}
#endif
}

void snurra_traktor_s4::key(int button, bool down) {
	snurra_midi_event event;
	event.port = QLatin1String(PORT);
	event.kind = down ? snurra_midi_event::note_on : snurra_midi_event::note_off;
	event.number = button;
	event.value = down ? 127 : 0;
	event.at_us = snurra_clock_us();
	give(event, snurra_control_kind::button);
}

void snurra_traktor_s4::axis(int index, int value) {
	if (index < 0 || index >= AXES) return;
	const int last = m_last[size_t(index)];
	m_last[size_t(index)] = value;
	if (index == JOG_LEFT || index == JOG_RIGHT || index >= ENCODERS) {
		if (last < 0) return;   /* where it stands, not a turn */
		const int round = index >= ENCODERS ? 16 : 1024;
		int steps = (value - last) % round;
		if (steps >= round / 2) steps -= round;
		if (steps < -round / 2) steps += round;
		if (steps != 0) step(index, steps);
		return;
	}
	if (index >= KNOBS) return;
	snurra_midi_event event;
	event.port = QLatin1String(PORT);
	event.at_us = snurra_clock_us();
	if (const int channel = bend_channel(index)) {
		event.kind = snurra_midi_event::bend;
		event.channel = channel;
		event.value = std::clamp(value, 0, 0xfff) * 16383 / 0xfff;
		give(event, snurra_control_kind::bend);
		return;
	}
	/* 12 bits as a controller's 7; a knob's noise in the bits below is
	 * not a move. */
	event.kind = snurra_midi_event::cc;
	event.number = index;
	event.value = std::clamp(value, 0, 0xfff) * 127 / 0xfff;
	if (last >= 0 && std::clamp(last, 0, 0xfff) * 127 / 0xfff == event.value) return;
	give(event, snurra_control_kind::absolute);
}

void snurra_traktor_s4::step(int index, int steps) {
	/* Turns larger than a relative value carries, in pieces. */
	while (steps != 0) {
		const int piece = std::clamp(steps, -31, 31);
		steps -= piece;
		snurra_midi_event event;
		event.port = QLatin1String(PORT);
		event.kind = snurra_midi_event::cc;
		event.number = index;
		event.value = relative_value(piece);
		event.at_us = snurra_clock_us();
		give(event, snurra_control_kind::relative);
	}
}

QString snurra_traktor_s4::built_in(const snurra_midi_event &event, snurra_control_kind *kind) {
	const int axis = event.kind == snurra_midi_event::bend ? (event.channel == 2 ? 5 : event.channel == 3 ? 6 : -1)
	                 : event.kind == snurra_midi_event::cc ? event.number
	                                                       : -1;
	for (const named_t &named : NAMED)
		if (named.axis == axis) {
			if (kind) *kind = named.kind;
			return QLatin1String(named.control);
		}
	return QString();
}

void snurra_traktor_s4::give(const snurra_midi_event &event, snurra_control_kind kind) {
	/* Bound by the person, or learning: as any controller's. */
	if (!m_controller) return;
	snurra_control_kind named_kind = kind;
	const QString named = built_in(event, &named_kind);
	if (named.isEmpty() || !m_controller->bindings().control_for(event.control()).isEmpty() || m_controller->learning_now()) {
		qCDebug(s4_log, "%s, %d: as a controller's, bound or learned", qUtf8Printable(event.control()), event.value);
		m_controller->take(event);
		return;
	}
	qCDebug(s4_log, "%s, %d: %s, built in", qUtf8Printable(event.control()), event.value, qUtf8Printable(named));
	if (m_apply) m_apply(named, named_kind, event);
}
