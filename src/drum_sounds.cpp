#include "snurra/drum_sounds.h"
#include <QDateTime>
#include <QtEndian>

#include <cstring>

#include <algorithm>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>

#include "snurra/source.h"

#include "qtkit/qtkit_picked.h"

namespace {
const char *const WORDS[snurra_fx::HITS] = { "kick", "snare", "clap", "hat" };

QString key_of(int hit) {
	return QStringLiteral("drums/") + QLatin1String(WORDS[hit]);
}

/* Where a picked file's copy is kept, by its own name. */
QString copy_folder(int hit) {
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/drums/") + QLatin1String(WORDS[hit]) + QLatin1Char('/');
}

constexpr int RATE = 48000;
}

std::shared_ptr<const snurra_sample> snurra_decode_sample(const QString &path, int seconds, const std::shared_ptr<std::atomic<bool>> &stop) {
	std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0, [stop] { return stop->load(); });
	if (!source || source->stand_in()) return nullptr;
	auto made = std::make_shared<snurra_sample>();
	made->rate = RATE;
	constexpr int PIECE = 4096;
	const size_t most = size_t(RATE) * size_t(std::max(1, seconds)) * 2;
	while (made->frames.size() < most && !stop->load()) {
		const size_t had = made->frames.size();
		made->frames.resize(had + PIECE * 2);
		const int got = source->read(made->frames.data() + had, PIECE);
		made->frames.resize(had + size_t(std::max(0, got)) * 2);
		if (got <= 0) break;
	}
	if (made->frames.empty()) return nullptr;
	if (made->frames.size() >= most) {
		/* Cut short: faded, or its end is a click. */
		constexpr size_t FADE = RATE / 100;
		made->frames.resize(most);
		for (size_t i = 0; i < FADE * 2; ++i) made->frames[most - 1 - i] *= float(i / 2) / float(FADE);
	}
	return made;
}

QString snurra_keep_picked(const QString &path, const QString &folder, const QString &replacing) {
	if (!path.startsWith(QLatin1String("content:"))) return path;
	QDir().mkpath(folder);
	const QString chosen = folder + QFileInfo(qtkit_picked_name(path)).fileName();
	if (chosen != replacing) QFile::remove(chosen);
	QFile from(path), to(chosen);
	bool copied = qtkit_open_picked(from, QIODevice::ReadOnly) && to.open(QIODevice::WriteOnly | QIODevice::Truncate);
	/* A sample, not an album: no more than 64 MB of it. Read until
	 * nothing comes: a file in a cloud has no size. */
	for (qint64 left = 64 << 20; copied && left > 0;) {
		const QByteArray piece = from.read(std::min<qint64>(left, 1 << 20));
		if (piece.isEmpty()) break;
		copied = to.write(piece) == piece.size();
		left -= piece.size();
	}
	return copied ? chosen : path;   /* said as the file that failed */
}

snurra_drum_sounds &snurra_drum_sounds::all() {
	static QPointer<snurra_drum_sounds> one;
	if (!one) one = new snurra_drum_sounds(QCoreApplication::instance());
	return *one;
}

snurra_drum_sounds::snurra_drum_sounds(QObject *parent) : QObject(parent), m_stop(std::make_shared<std::atomic<bool>>(false)) {
	const QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	for (int hit = 0; hit < snurra_fx::HITS; ++hit) {
		m_paths[hit] = kept.value(key_of(hit)).toString();
		if (!m_paths[hit].isEmpty()) load(snurra_fx::hit_t(hit));
	}
}

snurra_drum_sounds::~snurra_drum_sounds() {
	m_stop->store(true);
}

void snurra_drum_sounds::choose(snurra_fx::hit_t hit, const QString &path) {
	const QString chosen = snurra_keep_picked(path, copy_folder(hit), m_paths[hit]);
	/* The copy it replaces is nobody else's. */
	if (m_paths[hit] != chosen && m_paths[hit].startsWith(copy_folder(hit))) QFile::remove(m_paths[hit]);
	m_paths[hit] = chosen;
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (chosen.isEmpty()) kept.remove(key_of(hit));
	else kept.setValue(key_of(hit), chosen);
	load(hit);
}

bool snurra_drum_sounds::take(snurra_fx::hit_t hit, const std::vector<float> &stereo, int rate) {
	if (stereo.size() < 2 || rate <= 0) return false;
	QDir().mkpath(copy_folder(hit));
	/* A name of its own each time, so the one it replaces goes (choose). */
	const QString path = copy_folder(hit) + QStringLiteral("sampled-%1.wav").arg(QDateTime::currentMSecsSinceEpoch());
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
	/* 32-bit float WAV, stereo. */
	const quint32 data = quint32(stereo.size() * sizeof(float));
	QByteArray head;
	auto u32 = [&head](quint32 v) { for (int i = 0; i < 4; ++i) head.append(char((v >> (8 * i)) & 0xff)); };
	auto u16 = [&head](quint16 v) { head.append(char(v & 0xff)); head.append(char(v >> 8)); };
	head.append("RIFF");
	u32(36 + data);
	head.append("WAVEfmt ");
	u32(16);
	u16(3);
	u16(2);
	u32(quint32(rate));
	u32(quint32(rate) * 8);
	u16(8);
	u16(32);
	head.append("data");
	u32(data);
	QByteArray body(int(data), Qt::Uninitialized);
	for (size_t i = 0; i < stereo.size(); ++i) {
		quint32 bits;
		std::memcpy(&bits, &stereo[i], 4);
		qToLittleEndian(bits, body.data() + 4 * i);
	}
	const bool written = file.write(head) == head.size() && file.write(body) == body.size();
	file.close();
	if (!written) {
		QFile::remove(path);
		return false;
	}
	choose(hit, path);
	return true;
}

void snurra_drum_sounds::load(snurra_fx::hit_t hit) {
	const int asked = ++m_asked[hit];
	m_sounds[hit] = nullptr;
	m_failed[hit] = false;
	if (!m_paths[hit].isEmpty()) {
		QPointer<snurra_drum_sounds> self = this;
		QThreadPool::globalInstance()->start([self, hit, asked, path = m_paths[hit], stop = m_stop] {
			std::shared_ptr<const snurra_sample> made = snurra_decode_sample(path, SECONDS, stop);
			if (stop->load()) return;
			QMetaObject::invokeMethod(
			        QCoreApplication::instance(),
			        [self, hit, asked, made] {
				        if (!self || self->m_asked[hit] != asked) return;
				        self->m_sounds[hit] = made;
				        self->m_failed[hit] = made == nullptr;
				        emit self->changed();
			        },
			        Qt::QueuedConnection);
		});
	}
	emit changed();
}
