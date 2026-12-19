#ifndef SNURRA_CAPTURE_H
#define SNURRA_CAPTURE_H

#include <QList>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>

/*
 * Where sound comes in (project.md #direct-input): a microphone, a line
 * input, a phone's own microphone. The output's twin (output.h), a backend
 * per kind, each calling `came` from a thread of its own with what it
 * captured -- interleaved stereo float, a one-channel device's in both --
 * and when, on the shared clock (clock.h), its first frame was captured.
 */
class snurra_capture {
public:
	using came_t = std::function<void(const float *stereo, int frames, int64_t captured_us)>;
	virtual ~snurra_capture() = default;
	/* Starts calling `came`; false where the device will not run. */
	virtual bool start(came_t came) = 0;
	/* Stops, and `came` is not called again once this returns. */
	virtual void stop() = 0;
	virtual int rate() const = 0;
	/* Frames it usually comes in. */
	virtual int period() const = 0;
	virtual QString name() const = 0;
	/* It has gone -- unplugged, taken away -- and is not coming back by
	 * itself: to be opened again. Any thread. */
	virtual bool lost() const { return false; }
};

/*
 * A capture by its spec:
 *
 *   alsa:<device>    ALSA: alsa:default, or alsa:plughw:CARD=x,DEV=n
 *   aaudio[:<id>]    Android's AAudio: what Android routes the microphone
 *                    to, or the device of that id; needs the permission
 *   system           what this computer plays, every program's together
 *                    (Linux, not a phone); system:<card>,<device>,<sub>
 *                    one stream of it alone
 *   file:<path>      a sound file played in by the clock, round and round,
 *                    as a device would: for the tests
 *
 * Null where it will not open, `why` then saying so for a person.
 */
std::unique_ptr<snurra_capture> snurra_open_capture(const QString &spec, QString *why = nullptr);
std::unique_ptr<snurra_capture> snurra_open_capture_alsa(const QString &device, QString *why);
std::unique_ptr<snurra_capture> snurra_open_capture_system(const QString &which, QString *why);
std::unique_ptr<snurra_capture> snurra_open_capture_aaudio(int device, QString *why);

/* The inputs there are, the default first, always there: it is what is
 * opened where nothing is chosen. $SNURRA_INPUT names it, else
 * alsa:default, or aaudio on Android. */
struct snurra_capture_device {
	QString spec;
	QString name;
};
QList<snurra_capture_device> snurra_capture_devices();
QString snurra_capture_default();
QList<snurra_capture_device> snurra_capture_devices_alsa();
QList<snurra_capture_device> snurra_capture_devices_aaudio();

#endif
