#include "snurra/notes.h"
#include "snurra/bytes_input.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLoggingCategory>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <fcntl.h>
#include <unistd.h>

#ifdef SNURRA_TAGLIB
#include <taglib/aifffile.h>
#include <taglib/asffile.h>
#include <taglib/fileref.h>
#include <taglib/flacfile.h>
#include <taglib/id3v2tag.h>
#include <taglib/mp4file.h>
#include <taglib/mpegfile.h>
#include <taglib/textidentificationframe.h>
#include <taglib/tpropertymap.h>
#include <taglib/wavfile.h>
#include <taglib/xiphcomment.h>
#endif

extern "C" {
#include <libavformat/avformat.h>
}

Q_LOGGING_CATEGORY(notes_log, "snurra.notes", QtInfoMsg)

namespace {
const QString SOURCE_GENRE = QStringLiteral("-genre");
constexpr int CUES = 8;

using forms = std::vector<snurra_form>;
snurra_form sym(const char *name) { return snurra_form::symbol(QLatin1String(name)); }
snurra_form seconds(double us) { return snurra_form::number(us / 1e6); }
double us_of(const snurra_form *value) { return value ? std::round(value->to_number() * 1e6) : 0; }
}

snurra_form snurra_notes_of(const QJsonObject &entry) {
	forms all{ sym("snurra"), snurra_form::number(SNURRA_NOTES_FORMAT) };
	auto later = entry;
	if (const QString genre = later.take(QLatin1String("genre")).toString(); !genre.isEmpty())
		all.push_back(snurra_form::named(QStringLiteral("genre"), { snurra_form::string(genre), snurra_form::named(QStringLiteral("by"), { sym("hand") }) }));
	for (const QString &key : entry.keys()) {
		if (!key.endsWith(SOURCE_GENRE)) continue;
		QJsonObject said = later.take(key).toObject();
		forms rest{ snurra_form::string(said.take(QLatin1String("genre")).toString()),
			        snurra_form::named(QStringLiteral("by"), { snurra_form::symbol(key.chopped(SOURCE_GENRE.size())) }) };
		/* Whose release told it, which the entry calls "by". */
		if (said.contains(QLatin1String("by"))) rest.push_back(snurra_form::named(QStringLiteral("release"), { snurra_form_of(said.take(QLatin1String("by"))) }));
		for (snurra_form &field : snurra_fields_of(said)) rest.push_back(std::move(field));
		all.push_back(snurra_form::named(QStringLiteral("genre"), std::move(rest)));
	}
	if (later.contains(QLatin1String("rating"))) all.push_back(snurra_form::named(QStringLiteral("rating"), { snurra_form_of(later.take(QLatin1String("rating"))) }));
	if (const QString colour = later.take(QLatin1String("colour")).toString(); !colour.isEmpty())
		all.push_back(snurra_form::named(QStringLiteral("colour"), { snurra_form::string(colour) }));
	if (later.contains(QLatin1String("cues"))) {
		const QJsonArray cues = later.take(QLatin1String("cues")).toArray();
		bool any = false;
		for (int i = 0; i < cues.size(); ++i) {
			const QJsonObject cue = cues[i].toObject();
			const double at = cue.value(QLatin1String("at_us")).toDouble(-1), loop = cue.value(QLatin1String("loop_us")).toDouble();
			if (at < 0) continue;
			forms rest{ snurra_form::number(i + 1), snurra_form::named(QStringLiteral("at"), { seconds(at) }) };
			if (const QString name = cue.value(QLatin1String("name")).toString(); !name.isEmpty()) rest.push_back(snurra_form::named(QStringLiteral("name"), { snurra_form::string(name) }));
			if (const QString colour = cue.value(QLatin1String("colour")).toString(); !colour.isEmpty()) rest.push_back(snurra_form::named(QStringLiteral("colour"), { snurra_form::string(colour) }));
			if (loop > 0) rest.push_back(snurra_form::named(QStringLiteral("loop"), { seconds(loop) }));
			all.push_back(snurra_form::named(QStringLiteral("cue"), std::move(rest)));
			any = true;
		}
		/* All cleared by hand, which is not the same as none ever set. */
		if (!any && !cues.isEmpty()) all.push_back(snurra_form::named(QStringLiteral("cues"), { sym("none") }));
	}
	/* Kept as the text of the form it is (lyric_hits.h). */
	if (snurra_form lyrics; later.contains(QLatin1String("lyrics"))) {
		QString why;
		if (snurra_read_form(later.take(QLatin1String("lyrics")).toString().toUtf8(), lyrics, why) && lyrics.head() == QLatin1String("lyrics")) all.push_back(std::move(lyrics));
		else qCWarning(notes_log, "lyrics that are no form left out of the notes: %s", qUtf8Printable(why));
	}
	const QJsonObject scans = later.take(QLatin1String("scans")).toObject();
	const QJsonValue stamp = later.take(QLatin1String("stamp"));
	/* What is not known here, as it came. */
	for (snurra_form &field : snurra_fields_of(later)) all.push_back(std::move(field));
	if (!scans.isEmpty()) {
		forms rest;
		if (stamp.isString()) rest.push_back(snurra_form::named(QStringLiteral("stamp"), { snurra_form_of(stamp) }));
		for (snurra_form &field : snurra_fields_of(scans)) rest.push_back(std::move(field));
		all.push_back(snurra_form::named(QStringLiteral("scans"), std::move(rest)));
	}
	return all.size() > 2 ? snurra_form::list(std::move(all)) : snurra_form();
}

bool snurra_notes_later(const snurra_form &notes) {
	return notes.head() == QLatin1String("snurra") && notes.items.size() > 1 && notes.items[1].to_number() > SNURRA_NOTES_FORMAT;
}

QString snurra_sound_key(AVFormatContext *format, int stream) {
	const AVCodecParameters *said = format->streams[stream]->codecpar;
	QCryptographicHash hash(QCryptographicHash::Sha1);
	hash.addData(QStringLiteral("sound 1 %1 %2 %3").arg(int(said->codec_id)).arg(said->sample_rate).arg(said->ch_layout.nb_channels).toLatin1());
	/* The bytes, not the packets: a muxer may cut them otherwise. */
	qint64 taken = 0;
	AVPacket *packet = av_packet_alloc();
	if (!packet) return {};
	while (taken < SNURRA_SOUND_KEY_BYTES && av_read_frame(format, packet) >= 0) {
		if (packet->stream_index == stream && packet->size > 0) {
			const qint64 some = std::min<qint64>(packet->size, SNURRA_SOUND_KEY_BYTES - taken);
			hash.addData(QByteArrayView(reinterpret_cast<const char *>(packet->data), some));
			taken += some;
		}
		av_packet_unref(packet);
	}
	av_packet_free(&packet);
	return taken > 0 ? QString::fromLatin1(hash.result().toHex().left(16)) : QString();
}

QString snurra_sound_key(const QString &path) {
	AVFormatContext *format = nullptr;
	if (snurra_avformat_open(&format, path) < 0) return {};
	const int stream = avformat_find_stream_info(format, nullptr) >= 0 ? av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0) : -1;
	const QString key = stream >= 0 ? snurra_sound_key(format, stream) : QString();
	avformat_close_input(&format);
	return key;
}

QJsonObject snurra_entry_of(const snurra_form &notes) {
	if (notes.head() != QLatin1String("snurra") || notes.items.size() < 2) return {};
	if (const double format = notes.items[1].to_number(); format != SNURRA_NOTES_FORMAT) {
		qCInfo(notes_log, "notes of format %g, where %d is read here: left alone", format, SNURRA_NOTES_FORMAT);
		return {};
	}
	QJsonObject entry;
	snurra_form rest = snurra_form::list();
	QJsonArray cues;
	auto blank = [] { return QJsonObject{ { "at_us", -1.0 }, { "name", QString() }, { "colour", QString() }, { "loop_us", 0.0 } }; };
	auto word = [](const snurra_form *value) { return value ? value->text : QString(); };
	for (size_t i = 2; i < notes.items.size(); ++i) {
		const snurra_form &one = notes.items[i];
		const QString head = one.head();
		if (head == QLatin1String("genre") && one.items.size() > 1) {
			const QString by = word(one.value("by"));
			if (by == QLatin1String("hand")) {
				entry.insert(head, one.items[1].text);
				continue;
			}
			if (by.isEmpty()) continue;
			QJsonObject said = snurra_object_of(one, 2);
			said.remove(QLatin1String("by"));
			if (said.contains(QLatin1String("release"))) said.insert(QLatin1String("by"), said.take(QLatin1String("release")));
			said.insert(head, one.items[1].text);
			entry.insert(by + SOURCE_GENRE, said);
		} else if (head == QLatin1String("cue") && one.items.size() > 1) {
			const int number = int(one.items[1].to_number());
			if (number < 1 || number > CUES || !one.value("at")) continue;
			while (cues.size() < CUES) cues.append(blank());
			cues[number - 1] = QJsonObject{ { "at_us", us_of(one.value("at")) }, { "name", word(one.value("name")) }, { "colour", word(one.value("colour")) }, { "loop_us", us_of(one.value("loop")) } };
		} else if (head == QLatin1String("cues")) {
			while (cues.size() < CUES) cues.append(blank());
		} else if (head == QLatin1String("lyrics")) {
			entry.insert(head, QString::fromUtf8(snurra_write_form(one)));
		} else if (head == QLatin1String("scans")) {
			QJsonObject scans = snurra_object_of(one, 1);
			if (scans.contains(QLatin1String("stamp"))) entry.insert(QStringLiteral("stamp"), scans.take(QLatin1String("stamp")));
			entry.insert(head, scans);
		} else {
			rest.items.push_back(one);
		}
	}
	const QJsonObject others = snurra_object_of(rest);
	for (auto it = others.constBegin(); it != others.constEnd(); ++it) entry.insert(it.key(), it.value());
	if (!cues.isEmpty()) entry.insert(QStringLiteral("cues"), cues);
	return entry;
}

bool snurra_notes_can_tag() {
#ifdef SNURRA_TAGLIB
	return true;
#else
	return false;
#endif
}

QString snurra_notes_file(const QString &path) { return path + QStringLiteral(".snurra"); }

namespace {
#ifdef SNURRA_TAGLIB
constexpr const char *ID3_NAME = "snurra", *XIPH_NAME = "SNURRA", *MP4_NAME = "----:com.apple.iTunes:snurra", *ASF_NAME = "snurra";

/* The tag `file` holds the field in, null for a format with none. */
struct tags_t {
	TagLib::ID3v2::Tag *id3 = nullptr;
	TagLib::Ogg::XiphComment *xiph = nullptr;
	TagLib::MP4::Tag *mp4 = nullptr;
	TagLib::ASF::Tag *asf = nullptr;
	bool any() const { return id3 || xiph || mp4 || asf; }
};
tags_t tags_of(TagLib::File *file) {
	tags_t tags;
	if (!file || !file->isValid()) return tags;
	if (auto *one = dynamic_cast<TagLib::MPEG::File *>(file)) {
		/* One made now hides the older tags after the sound from whoever
		 * reads the first it finds: it says what they say. */
		const bool had = one->hasID3v2Tag() && !one->ID3v2Tag()->isEmpty();
		TagLib::PropertyMap said = had ? TagLib::PropertyMap() : one->properties();
		/* The older ones are filled out with spaces. */
		for (auto &[name, values] : said)
			for (TagLib::String &value : values) value = value.stripWhiteSpace();
		tags.id3 = one->ID3v2Tag(true);
		if (!had && !said.isEmpty()) tags.id3->setProperties(said);
	}
	else if (auto *one = dynamic_cast<TagLib::RIFF::WAV::File *>(file)) tags.id3 = one->ID3v2Tag();
	else if (auto *one = dynamic_cast<TagLib::RIFF::AIFF::File *>(file)) tags.id3 = one->tag();
	else if (auto *one = dynamic_cast<TagLib::FLAC::File *>(file)) tags.xiph = one->xiphComment(true);
	else if (auto *one = dynamic_cast<TagLib::MP4::File *>(file)) tags.mp4 = one->tag();
	else if (auto *one = dynamic_cast<TagLib::ASF::File *>(file)) tags.asf = one->tag();
	else tags.xiph = dynamic_cast<TagLib::Ogg::XiphComment *>(file->tag());
	return tags;
}

bool write_field(const QString &path, const QByteArray &text, QString &why) {
	TagLib::FileRef ref(QFile::encodeName(path).constData(), false);
	TagLib::File *const file = ref.file();
	const tags_t tags = tags_of(file);
	if (!tags.any()) {
		why = QStringLiteral("no tags in this format");
		return false;
	}
	const TagLib::String value(text.toStdString(), TagLib::String::UTF8);
	const bool none = text.isEmpty();
	if (tags.id3) {
		auto *frame = TagLib::ID3v2::UserTextIdentificationFrame::find(tags.id3, ID3_NAME);
		if (none) {
			if (frame) tags.id3->removeFrame(frame);
		} else {
			if (!frame) {
				frame = new TagLib::ID3v2::UserTextIdentificationFrame(TagLib::String::UTF8);
				frame->setDescription(ID3_NAME);
				tags.id3->addFrame(frame);
			}
			frame->setTextEncoding(value.isLatin1() ? TagLib::String::Latin1 : TagLib::String::UTF8);
			frame->setText(value);
		}
	} else if (tags.xiph) {
		if (none) tags.xiph->removeFields(XIPH_NAME);
		else tags.xiph->addField(XIPH_NAME, value, true);
	} else if (tags.mp4) {
		if (none) tags.mp4->removeItem(MP4_NAME);
		else tags.mp4->setItem(MP4_NAME, TagLib::StringList(value));
	} else {
		if (none) tags.asf->removeItem(ASF_NAME);
		else tags.asf->setAttribute(ASF_NAME, TagLib::ASF::Attribute(value));
	}
	bool saved;
	if (auto *mpeg = dynamic_cast<TagLib::MPEG::File *>(file)) {
		/* In the ID3v2 it has; the older tags after the sound left alone. */
		const bool third = mpeg->hasID3v2Tag() && tags.id3->header()->majorVersion() <= 3;
		saved = mpeg->save(TagLib::MPEG::File::ID3v2, TagLib::File::StripNone, third ? TagLib::ID3v2::v3 : TagLib::ID3v2::v4, TagLib::File::DoNotDuplicate);
	} else {
		saved = file->save();
	}
	if (!saved) why = QStringLiteral("its tags could not be saved");
	return saved;
}
#endif

/* Every stream's packets and where each is, with the chapters and all
 * tags but ours: what must be the same of a file after a write. */
QByteArray all_but_notes(const QString &path) {
	AVFormatContext *format = nullptr;
	if (snurra_avformat_open(&format, path) < 0) return {};
	QByteArray mark;
	if (avformat_find_stream_info(format, nullptr) >= 0) {
		std::vector<QCryptographicHash *> hashes;
		auto tags = [](const AVDictionary *from) {
			/* Names in any case and order: an Ogg's are in neither. */
			QList<QByteArray> all;
			const AVDictionaryEntry *one = nullptr;
			while ((one = av_dict_iterate(from, one)))
				if (qstricmp(one->key, "snurra") != 0) all << QByteArray(one->key).toUpper() + '=' + one->value + '\n';
			std::sort(all.begin(), all.end());
			return all.join();
		};
		for (unsigned i = 0; i < format->nb_streams; ++i) {
			const AVStream *const stream = format->streams[i];
			hashes.push_back(new QCryptographicHash(QCryptographicHash::Sha1));
			const AVCodecParameters *const codec = stream->codecpar;
			mark += QByteArray::number(codec->codec_id) + ' ' + QByteArray::number(codec->sample_rate) + ' ' + QByteArray::number(qint64(stream->start_time)) + '\n' + tags(stream->metadata);
			if (codec->extradata_size > 0) hashes.back()->addData(QByteArrayView(reinterpret_cast<const char *>(codec->extradata), codec->extradata_size));
		}
		mark += tags(format->metadata);
		for (unsigned i = 0; i < format->nb_chapters; ++i) mark += QByteArray::number(qint64(format->chapters[i]->start)) + ' ' + tags(format->chapters[i]->metadata);
		AVPacket *packet = av_packet_alloc();
		int said = 0;
		while ((said = av_read_frame(format, packet)) >= 0) {
			if (size_t(packet->stream_index) < hashes.size()) {
				hashes[size_t(packet->stream_index)]->addData(QByteArrayView(reinterpret_cast<const char *>(packet->data), packet->size));
				hashes[size_t(packet->stream_index)]->addData(QByteArray::number(qint64(packet->pts)));
			}
			av_packet_unref(packet);
		}
		av_packet_free(&packet);
		mark += QByteArray::number(said);
		for (QCryptographicHash *one : hashes) {
			mark += one->result().toHex() + '\n';
			delete one;
		}
	}
	avformat_close_input(&format);
	return mark;
}

QByteArray field_in(const QString &path) {
	AVFormatContext *format = nullptr;
	if (snurra_avformat_open(&format, path) < 0) return {};
	/* Ogg's are its stream's. */
	const AVDictionaryEntry *found = av_dict_get(format->metadata, "snurra", nullptr, 0);
	for (unsigned i = 0; !found && i < format->nb_streams; ++i) found = av_dict_get(format->streams[i]->metadata, "snurra", nullptr, 0);
	const QByteArray text = found ? QByteArray(found->value) : QByteArray();
	avformat_close_input(&format);
	return text;
}

snurra_form form_in(const QByteArray &text, const QString &where) {
	snurra_form notes;
	QString why;
	if (!text.isEmpty() && !snurra_read_form(text, notes, why)) qCWarning(notes_log, "%s: its notes could not be read: %s", qUtf8Printable(where), qUtf8Printable(why));
	return notes;
}

/* Bigger than any tune; a copy of a film for a genre's sake is none. */
constexpr qint64 LARGEST_COPIED = qint64(1) << 30;
}

snurra_notes_place snurra_notes_go(const QString &path) {
	const QFileInfo info(path);
	if (!info.isFile()) return SNURRA_NOTES_NOWHERE;
#ifdef SNURRA_TAGLIB
	if (info.size() <= LARGEST_COPIED) {
		TagLib::FileRef ref(QFile::encodeName(path).constData(), false);
		if (tags_of(ref.file()).any()) return SNURRA_NOTES_IN_TAGS;
	}
#endif
	return SNURRA_NOTES_BESIDE;
}

snurra_form snurra_read_notes(const QString &path) {
	/* Beside it first: a stat, where its tags are the file opened. */
	QFile beside(snurra_notes_file(path));
	if (beside.exists()) {
		if (beside.size() <= SNURRA_SEXPR_LARGEST && beside.open(QIODevice::ReadOnly)) return form_in(beside.readAll(), beside.fileName());
		qCWarning(notes_log, "%s could not be read: %s", qUtf8Printable(beside.fileName()), qUtf8Printable(beside.errorString()));
	}
	return form_in(field_in(path), path);
}

#ifdef SNURRA_TAGLIB
namespace {
/* On the disk, before it stands where the tune did: renamed first, a power
 * cut left some file systems with an empty one. */
bool on_disk(const QString &file) {
	const int fd = ::open(QFile::encodeName(file).constData(), O_RDONLY | O_CLOEXEC);
	if (fd < 0) return false;
	const bool good = ::fsync(fd) == 0;
	::close(fd);
	return good;
}

/* What a write cut short left in a folder, a day old: a whole tune each
 * and hidden. Looked for once a folder. */
void sweep(const QString &folder) {
	static std::mutex lock;
	static QSet<QString> seen;
	{
		std::lock_guard<std::mutex> hold(lock);
		if (seen.contains(folder)) return;
		seen.insert(folder);
	}
	static const QRegularExpression OURS(QStringLiteral("^\\.snurra-[0-9a-f]{16}\\.part\\.[^.]*$"));
	const QDateTime old = QDateTime::currentDateTime().addDays(-1);
	for (const QFileInfo &one : QDir(folder).entryInfoList({ QStringLiteral(".snurra-*.part.*") }, QDir::Files | QDir::Hidden | QDir::NoSymLinks)) {
		if (!OURS.match(one.fileName()).hasMatch() || !one.metadataChangeTime().isValid() || one.metadataChangeTime() > old) continue;
		const bool gone = QFile::remove(one.filePath());
		qCInfo(notes_log, "%s, left by a write cut short, %s", qUtf8Printable(one.filePath()), gone ? "removed" : "could not be removed");
	}
}
}
#endif

bool snurra_write_notes(const QString &path, const snurra_form &notes, QString &why) {
	const snurra_notes_place place = snurra_notes_go(path);
	const QByteArray text = notes.items.empty() ? QByteArray() : snurra_write_form(notes);
	if (place == SNURRA_NOTES_NOWHERE) {
		why = QStringLiteral("no such file");
		return false;
	}
	if (place == SNURRA_NOTES_BESIDE) {
		const QString beside = snurra_notes_file(path);
		if (text.isEmpty()) {
			if (!QFileInfo::exists(beside) || QFile::remove(beside)) return true;
			why = QStringLiteral("%1 could not be removed").arg(beside);
			return false;
		}
		QSaveFile out(beside);
		const QByteArray lines = snurra_write_form(notes, true) + '\n';
		if (out.open(QIODevice::WriteOnly) && out.write(lines) == lines.size() && out.commit()) return true;
		why = out.errorString();
		return false;
	}
#ifdef SNURRA_TAGLIB
	if (field_in(path) == text) return true;
	const QFileInfo was(path);
	sweep(was.absolutePath());
	const QDateTime changed = was.lastModified();
	const qint64 size = was.size();
	/* Its own ending kept, by which its format is known. */
	const QString part = was.absolutePath() + QStringLiteral("/.snurra-%1.part.").arg(QRandomGenerator::global()->generate64(), 16, 16, QLatin1Char('0')) + was.suffix();
	auto failed = [&](const QString &what) {
		QFile::remove(part);
		why = what;
		return false;
	};
	if (QFile from(path); !from.copy(part)) return failed(QStringLiteral("no copy of it: %1").arg(from.errorString()));
	if (!write_field(part, text, why)) return failed(why);
	const QByteArray before = all_but_notes(path), after = all_but_notes(part);
	if (before.isEmpty() || before != after) return failed(QStringLiteral("more than its notes would have changed"));
	if (field_in(part) != text) return failed(QStringLiteral("its notes did not read back as written"));
	if (!on_disk(part)) return failed(QStringLiteral("it could not be put on the disk: %1").arg(QString::fromLocal8Bit(std::strerror(errno))));
	const QFileInfo now(path);
	if (now.size() != size || now.lastModified() != changed) return failed(QStringLiteral("it changed meanwhile"));
	if (std::rename(QFile::encodeName(part).constData(), QFile::encodeName(path).constData()) != 0) return failed(QString::fromLocal8Bit(std::strerror(errno)));
	qCDebug(notes_log, "%s: %d bytes of notes written in its tags, %lld to %lld bytes", qUtf8Printable(path), int(text.size()), size, QFileInfo(path).size());
	return true;
#else
	return false;
#endif
}
