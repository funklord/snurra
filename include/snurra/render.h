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

#endif
