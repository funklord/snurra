#ifndef SNURRA_RENDER_H
#define SNURRA_RENDER_H

#include <QString>

#include <functional>
#include <vector>

#include "snurra/engine.h"
#include "snurra/tile_state.h"

/*
 * A player's set rendered to a FLAC file (project.md sec 3, the holder,
 * 2026-12-07: "yes, render a player's set to FLAC"): `states`' timeline,
 * as snurra_open_timeline plays it -- every track at its tempo, key, EQ,
 * level, envelope and level match, the trains crossing at their overlaps
 * -- through the master section as `master` sets it, at `rate`, 24-bit
 * stereo, as fast as it decodes. `progress` is told the share done, 0 to
 * 1, a block at a time, and stops the render by returning false; a file
 * stopped or failed is removed. False with the reason in `error`.
 */
bool snurra_render_set(const std::vector<snurra_tile_state> &states, const QString &path, const snurra_master_settings &master,
                       int rate, const std::function<bool(double done)> &progress, QString *error);

class QWidget;

/*
 * The same, as a person asks for it from a window of the set (the
 * player's or the decks'): a FLAC file chosen -- `to` where given, else
 * asked, named after `named` -- and rendered on a thread of its own with
 * a progress over `parent` that can stop it; a failure said. The window
 * going stops the render and waits for it to remove what it began.
 */
void snurra_render_asked(QWidget *parent, const std::vector<snurra_tile_state> &states, const snurra_master_settings &master,
                         int rate, const QString &named, const QString &to = QString());

#endif
