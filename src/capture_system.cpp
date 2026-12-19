//! @os linux
/* Linux's desktop, as snurra.pri's linux:!android {} block builds it. */

#include "snurra/capture.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLoggingCategory>

#include <fcntl.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <ctime>
#include <unistd.h>

#include <sound/asound.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#include <vector>

#include "snurra/clock.h"
#include "snurra/output.h"

Q_LOGGING_CATEGORY(capture_system_log, "snurra.capture.system", QtInfoMsg)

namespace {
/* A card's playback as /proc/asound tells it. */
struct stream_t {
	int card = -1, device = 0, subdevice = 0;
	int rate = 0, channels = 0, buffer = 0;
	enum format_t { NONE, S16, S24_3, S24, S32, FLOAT } format = NONE;
	int bytes() const { return format == S16 ? 2 : format == S24_3 ? 3 : 4; }
	bool operator==(const stream_t &o) const {
		return card == o.card && device == o.device && subdevice == o.subdevice && rate == o.rate && channels == o.channels && buffer == o.buffer && format == o.format;
	}
};

QByteArray read_all(const QString &path) {
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/* What a stream runs as, or a format of none: closed, stopped, or laid out
 * in memory as snurra does not read. */
stream_t running(int card, int device, int subdevice) {
	stream_t found;
	const QString at = QStringLiteral("/proc/asound/card%1/pcm%2p/sub%3/").arg(card).arg(device).arg(subdevice);
	const QByteArray status = read_all(at + QStringLiteral("status"));
	if (!status.contains("RUNNING") && !status.contains("DRAINING")) return found;
	found.card = card;
	found.device = device;
	found.subdevice = subdevice;
	stream_t::format_t format = stream_t::NONE;
	bool in_turn = false;
	for (const QByteArray &line : read_all(at + QStringLiteral("hw_params")).split('\n')) {
		const int colon = int(line.indexOf(':'));
		const QByteArray name = line.left(colon), value = line.mid(colon + 1).trimmed();
		if (name == "access") in_turn = value == "MMAP_INTERLEAVED" || value == "RW_INTERLEAVED";
		else if (name == "format")
			format = value == "S16_LE" ? stream_t::S16 : value == "S24_3LE" ? stream_t::S24_3 : value == "S24_LE" ? stream_t::S24
			         : value == "S32_LE" ? stream_t::S32 : value == "FLOAT_LE" ? stream_t::FLOAT : stream_t::NONE;
		else if (name == "channels") found.channels = value.toInt();
		else if (name == "rate") found.rate = value.split(' ').value(0).toInt();
		else if (name == "buffer_size") found.buffer = value.toInt();
	}
	if (in_turn && found.channels >= 1 && found.rate >= 8000 && found.buffer > 0) found.format = format;
	return found;
}

/* The stream the room hears: a real card's before a loopback's, which is
 * on its way to somewhere else. */
stream_t find_running() {
	stream_t loopback;
	const QDir cards(QStringLiteral("/proc/asound"));
	for (const QString &card : cards.entryList({ QStringLiteral("card[0-9]*") }, QDir::Dirs, QDir::Name)) {
		const QDir at(cards.filePath(card));
		const bool looped = read_all(at.filePath(QStringLiteral("id"))).trimmed() == "Loopback";
		for (const QString &pcm : at.entryList({ QStringLiteral("pcm*p") }, QDir::Dirs, QDir::Name)) {
			for (const QString &sub : QDir(at.filePath(pcm)).entryList({ QStringLiteral("sub*") }, QDir::Dirs, QDir::Name)) {
				const stream_t one = running(card.mid(4).toInt(), pcm.mid(3, pcm.size() - 4).toInt(), sub.mid(3).toInt());
				if (one.format == stream_t::NONE) continue;
				if (!looped) return one;
				if (loopback.format == stream_t::NONE) loopback = one;
			}
		}
	}
	return loopback;
}

float sample_of(const unsigned char *at, stream_t::format_t format) {
	switch (format) {
	case stream_t::S16: {
		int16_t v;
		std::memcpy(&v, at, 2);
		return float(v) / 32768.0f;
	}
	case stream_t::S24_3: return float(int32_t(uint32_t(at[0]) << 8 | uint32_t(at[1]) << 16 | uint32_t(at[2]) << 24)) / 2147483648.0f;
	case stream_t::FLOAT: {
		float v;
		std::memcpy(&v, at, 4);
		return v;
	}
	case stream_t::S24:
	case stream_t::S32: {
		uint32_t v;
		std::memcpy(&v, at, 4);
		return float(int32_t(format == stream_t::S24 ? v << 8 : v)) / 2147483648.0f;
	}
	case stream_t::NONE: break;
	}
	return 0;
}

/*
 * What this computer plays, every program's together, read out of the
 * sound card's own buffer a few milliseconds before it sounds. ALSA has no
 * such input -- a dmix shared by the players has nowhere to listen -- but
 * the kernel lets a stream that is open be opened once more (O_APPEND,
 * which is how dmix's own clients share one), and its buffer read. So it
 * needs nothing set up, and hears the same under PipeWire or PulseAudio,
 * whose mix ends in that buffer too.
 *
 * Read only, and never held: opened, copied from and closed again each
 * time, some 50 us every 5 ms. A stream held open after its player let go
 * would keep the next one out ("device busy"), and one held mapped would
 * refuse its player a new format. One that is not running is never opened,
 * and O_APPEND on one that nobody has is refused by the kernel, so this
 * starts and stops no sound card.
 *
 * The frames are those about to sound, not those that have: a dmix has the
 * kernel blank each as it is played.
 */
class system_capture : public snurra_capture {
public:
	/* `only`: one stream and no other, for the tests. */
	explicit system_capture(const stream_t &only) : m_only(only) {
		const stream_t now = look();
		if (now.format != stream_t::NONE) m_rate = now.rate;
	}
	~system_capture() override { stop(); }

	bool start(came_t came) override {
		if (m_thread.joinable()) return false;
		m_running = true;
		m_thread = std::thread([this, came = std::move(came)] { run(came); });
		return true;
	}
	void stop() override {
		m_running = false;
		if (m_thread.joinable()) m_thread.join();
	}
	int rate() const override { return m_rate; }
	int period() const override { return m_rate / 200; }
	QString name() const override { return QStringLiteral("system"); }
	bool lost() const override { return m_lost; }

private:
	stream_t look() const { return m_only.card >= 0 ? running(m_only.card, m_only.device, m_only.subdevice) : find_running(); }

	void run(const came_t &came) {
		sched_param param{};
		param.sched_priority = sched_get_priority_min(SCHED_FIFO) + 5;
		pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
		stream_t stream;
		std::vector<float> block;
		const std::vector<float> still(2 * size_t(m_rate / 10), 0.0f);
		int64_t next = -1, looked_us = 0, quiet_to = snurra_clock_us();
		while (m_running) {
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			const int64_t now = snurra_clock_us();
			/* Which plays can change with nothing closed: looked at anew
			 * each second, and more often while nothing does. */
			if (now - looked_us > (stream.format == stream_t::NONE ? 200000 : 1000000)) {
				looked_us = now;
				const stream_t found = look();
				if (!(found == stream)) {
					stream = found;
					next = -1;
					m_clock.restart();
					if (stream.format == stream_t::NONE) qCInfo(capture_system_log, "nothing plays on this computer now");
					else qCInfo(capture_system_log, "listening to card %d, device %d: %d Hz, %d channels", stream.card, stream.device, stream.rate, stream.channels);
					if (stream.format != stream_t::NONE && stream.rate != m_rate) {
						/* Another rate than it was opened at: anew. */
						m_lost = true;
						return;
					}
				}
			}
			int64_t captured = 0;
			if (stream.format != stream_t::NONE && copy(stream, next, block, captured)) {
				if (!block.empty()) came(block.data(), int(block.size() / 2), m_clock.next(captured, int(block.size() / 2), m_rate));
				quiet_to = now;
				continue;
			}
			next = -1;
			/* Nothing playing is silence, and time goes on. */
			if (now - quiet_to >= 100000) {
				m_clock.restart();
				came(still.data(), int(still.size() / 2), now - 100000);
				quiet_to = now;
			}
		}
	}

	/* From `next` on, or from now where it is below 0, up to a little
	 * ahead of what sounds; false where the stream is not there. */
	bool copy(const stream_t &stream, int64_t &next, std::vector<float> &block, int64_t &captured) {
		block.clear();
		const QByteArray control = "/dev/snd/controlC" + QByteArray::number(stream.card);
		const QByteArray device = "/dev/snd/pcmC" + QByteArray::number(stream.card) + "D" + QByteArray::number(stream.device) + "p";
		/* Which of a card's several, said on its control first. */
		const int chooser = ::open(control.constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
		if (chooser >= 0) {
			int wanted = stream.subdevice;
			ioctl(chooser, SNDRV_CTL_IOCTL_PCM_PREFER_SUBDEVICE, &wanted);
		}
		const int fd = ::open(device.constData(), O_RDONLY | O_APPEND | O_CLOEXEC | O_NONBLOCK);
		if (chooser >= 0) ::close(chooser);
		if (fd < 0) return false;
		bool read = false;
		snd_pcm_status status;
		std::memset(&status, 0, sizeof status);
		if (ioctl(fd, SNDRV_PCM_IOCTL_STATUS, &status) == 0 && (status.state == SNDRV_PCM_STATE_RUNNING || status.state == SNDRV_PCM_STATE_DRAINING)) {
			const size_t frame_bytes = size_t(stream.bytes() * stream.channels), page = size_t(sysconf(_SC_PAGESIZE));
			const size_t size = (frame_bytes * size_t(stream.buffer) + page - 1) / page * page;
			void *data = mmap(nullptr, size, PROT_READ, MAP_SHARED, fd, SNDRV_PCM_MMAP_OFFSET_DATA);
			if (data != MAP_FAILED) {
				const int64_t sounding = int64_t(status.hw_ptr);
				const int64_t to = sounding + std::min<int64_t>(int64_t(stream.rate) * 8 / 1000, stream.buffer / 2);
				/* The pointer gone round, or the stream begun again. */
				if (next < sounding - stream.rate || next > to + stream.rate) next = sounding;
				captured = int64_t(status.tstamp.tv_sec) * 1000000 + status.tstamp.tv_nsec / 1000;
				if (!on_our_clock(captured)) captured = snurra_clock_us();
				captured += (next - sounding) * 1000000 / stream.rate;
				const int right = stream.channels > 1 ? stream.bytes() : 0;
				/* Read too late, and blanked: a silence of just as many
				 * frames, so that what is found at a place in it -- snurra's
				 * own sound -- is there still. */
				for (; next < sounding; ++next) block.insert(block.end(), 2, 0.0f);
				for (; next < to; ++next) {
					const unsigned char *at = static_cast<const unsigned char *>(data) + size_t(next % stream.buffer) * frame_bytes;
					block.push_back(sample_of(at, stream.format));
					block.push_back(sample_of(at + right, stream.format));
				}
				munmap(data, size);
				read = true;
			}
		}
		::close(fd);
		return read;
	}

	/* The stream's stamps are on the clock its own player chose. */
	static bool on_our_clock(int64_t us) { return std::abs(us - snurra_clock_us()) < 500000; }

	const stream_t m_only;
	int m_rate = 48000;
	snurra_heard_clock m_clock;
	std::atomic<bool> m_running{ false }, m_lost{ false };
	std::thread m_thread;
};
}

std::unique_ptr<snurra_capture> snurra_open_capture_system(const QString &which, QString *why) {
	if (!QDir(QStringLiteral("/proc/asound")).exists()) {
		*why = QCoreApplication::translate("snurra_capture", "This computer has no sound card");
		return nullptr;
	}
	stream_t only;
	const QStringList parts = which.split(QLatin1Char(','));
	if (parts.size() == 3) {
		only.card = parts[0].toInt();
		only.device = parts[1].toInt();
		only.subdevice = parts[2].toInt();
	}
	return std::make_unique<system_capture>(only);
}
