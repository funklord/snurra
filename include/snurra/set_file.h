#ifndef SNURRA_SET_FILE_H
#define SNURRA_SET_FILE_H

#include <QList>
#include <QPair>
#include <QString>

#include <vector>

#include "snurra/engine.h"
#include "snurra/tile_state.h"

/*
 * A set kept as a file (project.md #set-files): what a window's tiles or
 * the decks' player are laid out as -- the lanes, where each track comes
 * in and how it crosses, its part of its file, tempo, key, EQ, level and
 * envelope, the stems that are off, and a player inside a track -- and the
 * master's level, EQ and limiter. The music itself is not in it, only
 * where it is. JSON with every value named and one at its default left
 * out, so it can be read by a person and by a snurra older or newer.
 */

/* By its name: *.snurraset. */
bool snurra_is_set(const QString &path);

/* Named places on its timeline (`markers`, sec 3b's markers): (microseconds
 * from the set's start, name), kept where given -- a window's, not the
 * decks'. */
using snurra_set_markers = QList<QPair<qint64, QString>>;
/* Its lanes' look (`lanes`, sec 3b's lanes' heights): a lane by its row,
 * its waveforms' height (0 as usual) and whether it is folded -- only the
 * lanes a hand changed, as a window's, not the decks'. */
struct snurra_set_lane {
	int row = 0;
	int height = 0;
	bool folded = false;
	bool operator==(const snurra_set_lane &other) const { return row == other.row && height == other.height && folded == other.folded; }
};
using snurra_set_lanes = QList<snurra_set_lane>;
bool snurra_write_set(const QString &path, const std::vector<snurra_tile_state> &states, const snurra_master_settings &master,
                      QString *error = nullptr, const snurra_set_markers *markers = nullptr, const snurra_set_lanes *lanes = nullptr);

/* The states stand at their beginnings, paused. `missing` is told the
 * tracks whose file is not where it was, nor where it was beside the set
 * file; they are in the set all the same, silent, so nothing moves. */
bool snurra_read_set(const QString &path, std::vector<snurra_tile_state> &states, snurra_master_settings &master,
                     QStringList *missing = nullptr, QString *error = nullptr, snurra_set_markers *markers = nullptr,
                     snurra_set_lanes *lanes = nullptr);

/* Asked for, beside where the last one was; empty when not given. */
class QWidget;
QString snurra_ask_set_file(QWidget *parent, const QString &named);

#endif
