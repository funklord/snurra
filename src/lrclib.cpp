#include "snurra/lrclib.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThreadPool>
#include <QTimer>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#endif

#include "snurra/fingerprint.h"
#include "snurra/lyrics.h"
#include "snurra/names.h"
#include "snurra/source.h"

Q_LOGGING_CATEGORY(lrclib_log, "snurra.lyrics.lrclib", QtInfoMsg)

namespace {

/* Another edit, or another rip: past this its lines are out of step. */
constexpr double SAME_S = 3;
/* An answer of twenty songs' words is some 100 kB. */
constexpr qint64 MOST_BYTES = 4 << 20;
constexpr int TIMEOUT_MS = 20000;
/* Between two requests, as LRCLIB's documentation asks. */
constexpr int APART_MS = 300;
constexpr int LONGEST_WAIT_S = 60;

QStringList words_in(const QString &text) {
	static const QRegularExpression NOT_WORD(QStringLiteral("[^\\p{L}\\p{N}]+"));
	/* Accents apart from their letters, and gone: "Beyonce" is found. */
	QString plain;
	for (const QChar one : text.normalized(QString::NormalizationForm_KD))
		if (!one.isMark() && one != QLatin1Char('\'') && one != QChar(0x2019)) plain += one.toLower();
	return plain.split(NOT_WORD, Qt::SkipEmptyParts);
}

/* What a video's or a rip's name says besides the tune's. A remix or a
 * live one is another tune, and stays. */
QString without_notes(QString title) {
	static const QRegularExpression NOTE(
	        QStringLiteral("\\s*[(\\[][^)\\]]*\\b(official|video|videoclip|audio|lyrics?|visuali[sz]er|hd|hq|4k|explicit|clean|remaster(ed)?|mv|m/v)\\b[^)\\]]*[)\\]]"),
	        QRegularExpression::CaseInsensitiveOption);
	return title.remove(NOTE).simplified();
}

/* "Somebody ft. Another" is listed under Somebody as often as both. */
QString first_artist(const QString &artist) {
	static const QRegularExpression WITH(QStringLiteral("\\s*(\\bfeat\\b|\\bft\\b|\\bfeaturing\\b|,|;|/).*$"), QRegularExpression::CaseInsensitiveOption);
	QString first = artist;
	first.remove(WITH);
	first = first.simplified();
	return first.isEmpty() ? artist.simplified() : first;
}

/* "Artist - Title" as its two. */
bool split_name(const QString &name, QString &artist, QString &title) {
	static const QRegularExpression DASH(QStringLiteral("^(.+?)\\s+[-\\x{2013}\\x{2014}]\\s+(.+)$"));
	const QRegularExpressionMatch match = DASH.match(name);
	if (!match.hasMatch()) return false;
	artist = match.captured(1).simplified();
	title = match.captured(2).simplified();
	return true;
}

QUrl service() { return QUrl(qEnvironmentVariable("SNURRA_LRCLIB_URL", QStringLiteral("https://lrclib.net")) + QStringLiteral("/api/search")); }

/* The program, as LRCLIB asks every caller to say; nothing of the person. */
QString agent() {
	const QString version = QCoreApplication::applicationVersion();
	return version.isEmpty() ? QStringLiteral("snurra") : QStringLiteral("snurra/") + version;
}

bool write(const QString &file, const QString &text) {
	QDir().mkpath(QFileInfo(file).absolutePath());
	QSaveFile out(file);
	const QByteArray bytes = text.toUtf8();
	if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit()) return true;
	qCWarning(lrclib_log, "lyrics could not be written to %s: %s", qUtf8Printable(file), qUtf8Printable(out.errorString()));
	return false;
}

}

QList<snurra_lyrics_wanted> snurra_lyrics_wanted_from(const QString &artist, const QString &title, const QString &file_name, double seconds) {
	QList<snurra_lyrics_wanted> wanted;
	auto add = [&](const QString &by, const QString &name) {
		const snurra_lyrics_wanted one{ first_artist(by), without_notes(name), seconds };
		if (!words_in(one.title).isEmpty() && !words_in(one.artist).isEmpty() && !wanted.contains(one)) wanted << one;
	};
	QString split_artist, split_title;
	/* A video's title has both, and the artist its tags name is who put it
	 * there. */
	if (split_name(without_notes(title), split_artist, split_title)) add(split_artist, split_title);
	add(artist, title);
	/* The file's: no ending, no video's ID, no number in front. */
	snurra_name_rules rules;
	rules.id = false;
	QString name = snurra_shown_name(file_name, rules);
	/* "05-", "3. ", "07 "; and "12 " alone may be a number or the name's
	 * own, as "50 Cent": both asked for, as it stands first. */
	static const QRegularExpression NUMBER(QStringLiteral("^\\s*(\\d{1,3}\\s*[-._)]\\s*|0\\d{1,2}\\s+)")), MAYBE(QStringLiteral("^\\s*\\d{1,3}\\s+"));
	if (const QString rest = QString(name).remove(NUMBER); !rest.isEmpty()) name = rest;
	for (const QString &one : { name, QString(name).remove(MAYBE) })
		if (split_name(without_notes(one), split_artist, split_title)) add(split_artist, split_title);
	return wanted;
}

QList<snurra_lyrics_wanted> snurra_lyrics_wanted_of(const QString &track) {
	const snurra_tags tags = snurra_read_tags(track);
	const double seconds = double(tags.length_us) / 1e6;
	QList<snurra_lyrics_wanted> wanted;
	if (snurra_identity known; snurra_cached_identity(track, known) && known.found())
		wanted = snurra_lyrics_wanted_from(known.artist, known.title, QString(), seconds);
	for (const snurra_lyrics_wanted &one : snurra_lyrics_wanted_from(tags.artist, tags.title, QFileInfo(track).fileName(), seconds))
		if (!wanted.contains(one)) wanted << one;
	return wanted;
}

/* Every word of the title, and one at least of who it is by: the search is
 * a loose one, and another tune's words are worse than none. */
static bool is_wanted(const QJsonObject &one, const QStringList &title, const QStringList &artist) {
	const QStringList names = words_in(one.value(QStringLiteral("trackName")).toString()), all = names + words_in(one.value(QStringLiteral("artistName")).toString());
	return std::all_of(title.begin(), title.end(), [&](const QString &word) { return names.contains(word); })
	       && std::any_of(artist.begin(), artist.end(), [&](const QString &word) { return all.contains(word); });
}

QList<snurra_lyrics_offer> snurra_lyrics_offered(const QByteArray &json, const snurra_lyrics_wanted &wanted) {
	constexpr int MOST = 20;
	QList<snurra_lyrics_offer> offers;
	if (wanted.seconds <= 0 || wanted.seconds >= 1200) return offers;
	const QStringList title = words_in(wanted.title), artist = words_in(wanted.artist);
	for (const QJsonValue &value : QJsonDocument::fromJson(json).array()) {
		const QJsonObject one = value.toObject();
		const snurra_lyrics_offer offer{ one.value(QStringLiteral("id")).toInt(), one.value(QStringLiteral("duration")).toDouble(), one.value(QStringLiteral("syncedLyrics")).toString() };
		if (!is_wanted(one, title, artist) || snurra_read_lrc(offer.lrc.toUtf8()).empty()) continue;
		if (std::none_of(offers.begin(), offers.end(), [&](const snurra_lyrics_offer &had) { return had.lrc == offer.lrc; })) offers << offer;
	}
	std::stable_sort(offers.begin(), offers.end(), [&](const snurra_lyrics_offer &a, const snurra_lyrics_offer &b) { return std::abs(a.seconds - wanted.seconds) < std::abs(b.seconds - wanted.seconds); });
	return offers.mid(0, MOST);
}

snurra_lyrics_found snurra_lyrics_chosen(const QByteArray &json, const snurra_lyrics_wanted &wanted) {
	snurra_lyrics_found best;
	double nearest = INFINITY;
	const QStringList title = words_in(wanted.title), artist = words_in(wanted.artist);
	for (const QJsonValue &value : QJsonDocument::fromJson(json).array()) {
		const QJsonObject one = value.toObject();
		const QString name = one.value(QStringLiteral("trackName")).toString(), by = one.value(QStringLiteral("artistName")).toString();
		if (!is_wanted(one, title, artist)) continue;
		const double seconds = one.value(QStringLiteral("duration")).toDouble();
		const double off = wanted.seconds > 0 && seconds > 0 ? std::abs(seconds - wanted.seconds) : 1e6;
		const QString synced = one.value(QStringLiteral("syncedLyrics")).toString(), plain = one.value(QStringLiteral("plainLyrics")).toString();
		snurra_lyrics_found found;
		if (off <= SAME_S && !snurra_read_lrc(synced.toUtf8()).empty()) {
			found.what = snurra_lyrics_found::timed;
			found.text = synced;
		} else if (off <= SAME_S && one.value(QStringLiteral("instrumental")).toBool()) {
			found.what = snurra_lyrics_found::instrumental;
		} else if (wanted.seconds < 1200) {   /* an hour's mix named for one tune is not it */
			found.text = plain.trimmed();
			if (found.text.isEmpty()) {
				QStringList rows;
				for (const snurra_lyric_line &line : snurra_read_lrc(synced.toUtf8()).lines) rows << line.text;
				found.text = rows.join(QLatin1Char('\n'));
			}
			if (!found.text.isEmpty()) found.what = snurra_lyrics_found::words;
		}
		if (found.what == snurra_lyrics_found::nothing) continue;
		/* Timed ones before words, words before "there are none". */
		auto rank = [](snurra_lyrics_found::what_t what) { return what == snurra_lyrics_found::timed ? 3 : what == snurra_lyrics_found::words ? 2 : what == snurra_lyrics_found::instrumental ? 1 : 0; };
		if (rank(found.what) < rank(best.what) || (found.what == best.what && off >= nearest)) continue;
		nearest = off;
		found.id = one.value(QStringLiteral("id")).toInt();
		found.said = QStringLiteral("%1 - %2").arg(by, name);
		best = found;
	}
	return best;
}

snurra_lrclib::snurra_lrclib(QObject *parent) : QObject(parent) {}

snurra_lrclib &snurra_lrclib::shared() {
	static QPointer<snurra_lrclib> one;
	if (!one) one = new snurra_lrclib(QCoreApplication::instance());
	return *one;
}

void snurra_lrclib::fetch(const QStringList &tracks) {
	const bool idle = m_queue.isEmpty();
	if (idle) m_asked = 0;
	for (const QString &track : tracks)
		if (!m_queue.contains(track)) {
			m_queue << track;
			++m_asked;
		}
	if (idle) next();
}

void snurra_lrclib::stop() {
	++m_turn;
	if (m_queue.isEmpty()) return;
	const QString track = m_queue.first();
	qCInfo(lrclib_log, "stopped, %d still to ask for", int(m_queue.size()));
	m_queue.clear();
	emit asking(track, QString());
	emit finished();
}

void snurra_lrclib::next() {
	if (m_queue.isEmpty()) {
		emit finished();
		return;
	}
	const QString track = m_queue.first();
	m_wanted.clear();
	m_kept = {};
	m_offered.clear();
	m_loosely = false;
	m_waited = 0;
	const int turn = ++m_turn;
	if (!QFileInfo(track).isFile()) return done(tr("%1 is not a file here, so its tags cannot be read").arg(snurra_title_of(track)));
	if (const QStringList beside = snurra_lyrics_beside(track); !beside.isEmpty())
		return done(tr("%1 has its own, %2").arg(snurra_title_of(track), QFileInfo(beside.first()).fileName()));
	emit asking(track, tr("Asking LRCLIB for the lyrics ..."));
	/* Its tags off this thread: a file on a network's disk is slow. */
	QPointer<snurra_lrclib> self(this);
	QThreadPool::globalInstance()->start([self, track, turn] {
		const QList<snurra_lyrics_wanted> wanted = snurra_lyrics_wanted_of(track);
		QMetaObject::invokeMethod(QCoreApplication::instance(), [self, wanted, turn] {
			if (!self || self->m_turn != turn) return;
			self->m_wanted = wanted;
			if (wanted.isEmpty()) return self->done(tr("Neither its tags nor its name say who %1 is by").arg(snurra_title_of(self->m_queue.first())));
			self->ask();
		}, Qt::QueuedConnection);
	});
}

void snurra_lrclib::ask() {
	const snurra_lyrics_wanted &one = m_wanted.first();
	QUrl url = service();
	QUrlQuery query;
	/* By field; and where that finds nothing, all its words anywhere. */
	auto add = [&query](const char *name, const QString &value) { query.addQueryItem(QLatin1String(name), QString::fromLatin1(QUrl::toPercentEncoding(value))); };
	if (m_loosely) {
		add("q", one.artist + QLatin1Char(' ') + one.title);
	} else {
		add("track_name", one.title);
		add("artist_name", one.artist);
	}
	url.setQuery(query.query(QUrl::FullyEncoded), QUrl::StrictMode);
	qCDebug(lrclib_log, "asking %s", url.toEncoded().constData());
	get(url);
}

#ifdef Q_OS_ANDROID
/*
 * Through Android's own HTTPS (snurra_web.java): Qt's needs an OpenSSL the
 * kit does not have, which is found only where every library of the app is
 * unpacked beside it, some 60 MB more on the phone for one request.
 */
void snurra_lrclib::get(const QUrl &url) {
	QPointer<snurra_lrclib> self(this);
	const int turn = m_turn;
	QThreadPool::globalInstance()->start([self, turn, address = QString::fromLatin1(url.toEncoded()), who = agent()] {
		QJniEnvironment env;
		const QJniObject answer = QJniObject::callStaticMethod<jobjectArray>(
		        "se/vibes/snurra/snurra_web", "get", "(Ljava/lang/String;Ljava/lang/String;II)[Ljava/lang/String;",
		        QJniObject::fromString(address).object<jstring>(), QJniObject::fromString(who).object<jstring>(), jint(TIMEOUT_MS), jint(MOST_BYTES));
		QStringList parts;
		if (answer.isValid()) {
			const jobjectArray array = answer.object<jobjectArray>();
			for (jsize i = 0; i < env->GetArrayLength(array); ++i) parts << QJniObject::fromLocalRef(env->GetObjectArrayElement(array, i)).toString();
		}
		env.checkAndClearExceptions();
		QMetaObject::invokeMethod(QCoreApplication::instance(), [self, turn, parts] {
			if (!self || self->m_turn != turn) return;
			if (parts.size() != 4) self->answered(0, 0, {}, tr("this app has no way to the network"));
			else self->answered(parts[0].toInt(), parts[1].toInt(), parts[2].toUtf8(), parts[3]);
		}, Qt::QueuedConnection);
	});
}
#else
void snurra_lrclib::get(const QUrl &url) {
	if (!m_network) m_network = new QNetworkAccessManager(this);
	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::UserAgentHeader, agent());
	request.setTransferTimeout(TIMEOUT_MS);
	QNetworkReply *reply = m_network->get(request);
	const int turn = m_turn;
	connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 have, qint64 all) {
		if (std::max(have, all) > MOST_BYTES) reply->abort();
	});
	connect(reply, &QNetworkReply::finished, this, [this, reply, turn] {
		reply->deleteLater();
		if (m_turn != turn) return;
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QByteArray body = reply->error() == QNetworkReply::OperationCanceledError ? QByteArray() : reply->readAll();
		answered(body.isEmpty() ? 0 : status, reply->rawHeader("Retry-After").toInt(), body, reply->errorString());
	});
}
#endif

void snurra_lrclib::answered(int status, int retry_after_s, const QByteArray &body, const QString &error) {
	const int turn = m_turn;
	auto again_in = [this, turn](int ms) {
		QTimer::singleShot(ms, this, [this, turn] {
			if (m_turn == turn) ask();
		});
	};
	/* Too many at once, or it is busy: after as long as it says, and a
	 * little more. Not for ever. */
	if (status == 429 || status == 503) {
		if (++m_waited > 3 || retry_after_s > LONGEST_WAIT_S) return done(tr("LRCLIB is busy; try again later"));
		qCInfo(lrclib_log, "LRCLIB answered %d and asks for %d s: waiting, time %d of 3", status, retry_after_s, m_waited);
		return again_in(int(std::max(1, retry_after_s) * 1000 * (1 + QRandomGenerator::global()->bounded(0.3))));
	}
	if (status != 200 && status != 404) {
		qCWarning(lrclib_log, "LRCLIB could not be asked: status %d, %s", status, qUtf8Printable(error));
		return done(status > 0 ? tr("LRCLIB answered with an error, %1").arg(status) : tr("LRCLIB could not be reached: %1").arg(error));
	}
	if (status == 200 && !QJsonDocument::fromJson(body).isArray()) {
		qCWarning(lrclib_log, "LRCLIB's answer of %d bytes is not a list", int(body.size()));
		return done(tr("LRCLIB's answer could not be read"));
	}
	const snurra_lyrics_wanted wanted = m_wanted.first();
	const snurra_lyrics_found found = status == 200 ? snurra_lyrics_chosen(body, wanted) : snurra_lyrics_found();
	qCDebug(lrclib_log, "%s - %s, %.0f s: %s (%s)", qUtf8Printable(wanted.artist), qUtf8Printable(wanted.title), wanted.seconds,
	        found.what == snurra_lyrics_found::timed ? "timed" : found.what == snurra_lyrics_found::words ? "words" : found.what == snurra_lyrics_found::instrumental ? "instrumental" : "nothing", qUtf8Printable(found.said));
	const QString track = m_queue.first();
	if (status == 200)
		for (const snurra_lyrics_offer &offer : snurra_lyrics_offered(body, wanted))
			if (std::none_of(m_offered.begin(), m_offered.end(), [&](const snurra_lyrics_offer &had) { return had.lrc == offer.lrc; })) m_offered << offer;
	if (found.what == snurra_lyrics_found::timed) {
		snurra_keep_offers(track, m_offered);
		if (!write(snurra_lyrics_fetched_file(track, true), QStringLiteral("[re:LRCLIB %1]\n").arg(found.id) + found.text)) return done(tr("The lyrics could not be kept"));
		emit fetched(track);
		return done(tr("The lyrics of %1, timed").arg(found.said));
	}
	if (m_kept.what == snurra_lyrics_found::nothing || found.what == snurra_lyrics_found::words) {
		if (m_kept.what != snurra_lyrics_found::words) m_kept = found;
	}
	/* Another way of asking may have them timed. */
	if (!m_loosely) {
		m_loosely = true;
		return again_in(APART_MS);
	}
	m_loosely = false;
	m_wanted.removeFirst();
	if (!m_wanted.isEmpty()) return again_in(APART_MS);
	if (!m_offered.isEmpty()) snurra_keep_offers(track, m_offered);
	if (m_kept.what == snurra_lyrics_found::words) {
		if (!write(snurra_lyrics_fetched_file(track, false), m_kept.text)) return done(tr("The lyrics could not be kept"));
		emit fetched(track);
		return done(tr("The words of %1, without times: no recording there is as long").arg(m_kept.said));
	}
	if (m_kept.what == snurra_lyrics_found::instrumental) return done(tr("LRCLIB says %1 has no words").arg(m_kept.said));
	done(tr("LRCLIB has no lyrics for %1 - %2").arg(wanted.artist, wanted.title));
}

void snurra_lrclib::done(const QString &said) {
	const QString track = m_queue.takeFirst();
	qCInfo(lrclib_log, "%s: %s", qUtf8Printable(track), qUtf8Printable(said));
	emit asking(track, QString());
	emit told(track, said);
	/* Stopped by whoever was told, or the next after a breath. */
	const int turn = ++m_turn;
	QTimer::singleShot(m_queue.isEmpty() ? 0 : APART_MS, this, [this, turn] {
		if (m_turn == turn) next();
	});
}
