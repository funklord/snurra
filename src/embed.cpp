#include "snurra/embed.h"

#include <QFileInfo>
#include <QHBoxLayout>
#include <QLoggingCategory>

#include <algorithm>

#include "snurra/deck.h"
#include "snurra/engine.h"
#include "snurra/headroom.h"
#include "snurra/subtitles.h"
#include "snurra/tile.h"
#include "snurra/source.h"

Q_LOGGING_CATEGORY(embed_log, "snurra.embed", QtInfoMsg)

/* The process's one engine, made on first use and kept while any player
 * holds it (embed.h: the engine is inside). */
std::shared_ptr<snurra_engine> snurra_shared_engine() {
	static std::weak_ptr<snurra_engine> one;
	std::shared_ptr<snurra_engine> engine = one.lock();
	if (!engine) {
		engine = std::make_shared<snurra_engine>();
		one = engine;
		/* Its headroom kept by turning up what comes after it, where the
		 * person has said what that is (headroom.h); nothing otherwise. */
		snurra_headroom_remake(engine.get());
	}
	return engine;
}

class snurra_player_private {
public:
	std::shared_ptr<snurra_engine> engine;
	QHBoxLayout *row = nullptr;
	QList<snurra_tile *> tiles;
};

snurra_player::snurra_player(QWidget *parent) : QWidget(parent), d(std::make_unique<snurra_player_private>()) {
	d->row = new QHBoxLayout(this);
	d->row->setContentsMargins(0, 0, 0, 0);
	d->row->setSpacing(2);
}

/*
 * Every reader of the host's bytes is stopped and joined before the tiles
 * go -- the waveform's by the tile itself -- so nothing calls them once
 * this returns; the decks are retired to the engine, which outlives this
 * only while another player holds it.
 */
snurra_player::~snurra_player() {
	const QList<snurra_tile *> tiles = d->tiles;
	d->tiles.clear();
	for (snurra_tile *tile : tiles) {
		tile->disconnect(this);
		tile->deck()->stop_reading();
		delete tile;
	}
}

bool snurra_player::can_play(const QString &name) {
	static const QSet<QString> kinds{
		/* sound */ QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("oga"),
		QStringLiteral("opus"), QStringLiteral("wav"), QStringLiteral("aac"), QStringLiteral("m4a"),
		QStringLiteral("ac3"), QStringLiteral("mp2"), QStringLiteral("aif"), QStringLiteral("aiff"),
		QStringLiteral("ape"), QStringLiteral("wv"), QStringLiteral("wma"), QStringLiteral("alac"),
		/* pictures with sound */ QStringLiteral("mp4"), QStringLiteral("m4v"), QStringLiteral("mkv"),
		QStringLiteral("mka"), QStringLiteral("webm"), QStringLiteral("avi"), QStringLiteral("mov"),
		QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("ts"), QStringLiteral("flv"),
		QStringLiteral("wmv"), QStringLiteral("ogv"), QStringLiteral("3gp")
	};
	const QString suffix = QFileInfo(name).suffix().toLower();
	const int by_extension = snurra_playable_by_extension(suffix);
	if (by_extension >= 0) return by_extension == 1;
	return kinds.contains(suffix);
}

bool snurra_player::open(const snurra_media &media) {
	if (!media.bytes && media.path.isEmpty()) return false;
	if (!d->engine) d->engine = snurra_shared_engine();
	snurra_tile_state state;
	state.source = media.bytes ? media.name : media.path;
	state.playing = true;
	/* Compact: the controls in from the first, so pushing them in never
	 * stops it, and a play button in the title row (tile.h). */
	state.controls = !media.compact;
	state.sampled_at_us = snurra_clock_us();
	/* The host's bytes serve the waveform too: embed.h has hosts allow
	 * reads from more than one thread. */
	snurra_tile *tile = snurra_tile::embedded(*d->engine, state, media.bytes, this, media.bytes);
	/* The host's subtitle files first; then, where the bytes are a local
	 * file's, the .srt beside that file -- the tile looks beside its
	 * source, which for bytes is only their name (BeerSSH, inbox
	 * 20261113T0834Z: none found on a phone with film.srt beside film). */
	QStringList subtitles = media.subtitles;
	if (media.bytes && !media.path.isEmpty())
		for (const QString &beside : snurra_srt_beside(media.path))
			if (!subtitles.contains(beside)) subtitles << beside;
	tile->set_subtitle_files(subtitles);
	if (media.compact) {
		qCDebug(embed_log, "%s opened compact: its controls in, a play button in its title row", qPrintable(media.name.isEmpty() ? media.path : media.name));
		tile->set_play_in_bar(true);
	}
	d->tiles.append(tile);
	d->row->addWidget(tile);
	tile->show();
	const QString name = media.name.isEmpty() ? snurra_title_of(media.path) : media.name;
	connect(tile, &snurra_tile::failed, this,
	        [this, name] { emit failed(name, tr("snurra cannot play %1: it is not sound or video it can read.").arg(name)); });
	connect(tile, &snurra_tile::ended, this, [this, name] { emit ended(name); });
	connect(tile, &snurra_tile::playing_changed, this, [this](snurra_tile *changed, bool playing) {
		const int index = int(d->tiles.indexOf(changed));
		if (index >= 0) emit playing_changed(index, playing);
	});
	connect(tile, &snurra_tile::close_requested, this, [this](snurra_tile *closing) {
		if (!d->tiles.removeOne(closing)) return;
		closing->deck()->stop_reading();
		closing->hide();
		closing->deleteLater();
		if (d->tiles.isEmpty()) emit emptied();
	});
	return true;
}

int snurra_player::count() const {
	return int(d->tiles.size());
}

qint64 snurra_player::position_ms(int tile) const {
	if (tile < 0 || tile >= d->tiles.size()) return -1;
	const snurra_deck *deck = d->tiles.at(tile)->deck();
	return qint64(snurra_frames_to_us(deck->position_at(snurra_clock_us()), deck->rate()) / 1000);
}

qint64 snurra_player::length_ms(int tile) const {
	if (tile < 0 || tile >= d->tiles.size()) return -1;
	const snurra_deck *deck = d->tiles.at(tile)->deck();
	return deck->length() > 0 ? qint64(snurra_frames_to_us(deck->length(), deck->rate()) / 1000) : -1;
}

snurra_player::play_state snurra_player::state_of(int tile) const {
	if (tile < 0 || tile >= d->tiles.size()) return play_state::none;
	const snurra_tile *shown = d->tiles.at(tile);
	const snurra_deck *deck = shown->deck();
	if (deck->ended()) return play_state::ended;
	if (!shown->playing()) return play_state::paused;
	/* Asked to play, and its last period put out nothing: the bytes stop
	 * there, or it has not begun to sound yet. */
	int64_t frame = 0, at = 0, advanced = 0;
	deck->last_rendered(frame, at, advanced);
	return advanced > 0 ? play_state::playing : play_state::waiting;
}

void snurra_player::set_playing(int tile, bool playing) {
	if (tile < 0 || tile >= d->tiles.size()) return;
	d->tiles.at(tile)->request_playing(playing);
}

void snurra_player::seek_ms(int tile, qint64 position_ms) {
	/* Before its length is known there is nowhere to go but its start,
	 * which is not what was asked: nothing. */
	if (length_ms(tile) < 0) {
		qCDebug(embed_log, "tile %d sent to %lld ms: no such tile, or its length not yet known; not moved", tile, (long long)position_ms);
		return;
	}
	d->tiles.at(tile)->seek_to(std::max<qint64>(0, position_ms) * 1000);
}

void snurra_player::close_all() {
	const QList<snurra_tile *> tiles = d->tiles;
	d->tiles.clear();
	for (snurra_tile *tile : tiles) {
		tile->disconnect(this);
		tile->deck()->stop_reading();
		tile->hide();
		tile->deleteLater();
	}
	if (!tiles.isEmpty()) emit emptied();
}

