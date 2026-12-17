#ifndef SNURRA_EAR_H
#define SNURRA_EAR_H

#include <QString>

#include <array>
#include <functional>
#include <memory>
#include <vector>

class snurra_source;

/*
 * A track heard once through, for what is worked out of all of it: where
 * its beats are (beat_map.h) and what its parts are (sections.h). Read at
 * SNURRA_EAR_RATE.
 */
constexpr int SNURRA_EAR_RATE = 22050;
/* A hundred looks a second, for what rises when: seven bands' energy from
 * 20 Hz to 11 kHz. */
constexpr int SNURRA_EAR_HOP = 220, SNURRA_EAR_RISES = 7;
/* And some twenty-one a second of a fifth of a second each, for what it is:
 * how strong each of the twelve notes is, C first, told apart down to 65
 * Hz, and thirteen bands' energy from 30 Hz to 11 kHz. */
constexpr int SNURRA_EAR_NOTE_HOP = 1024, SNURRA_EAR_BANDS = 13;

struct snurra_heard {
	std::array<std::vector<float>, SNURRA_EAR_RISES> energy;
	std::vector<std::array<float, 12>> notes;
	std::vector<std::array<float, SNURRA_EAR_BANDS>> bands;
};

/* False where `stop` had it given up. Looks are centred on their time. */
bool snurra_hear(snurra_source &source, snurra_heard &heard, const std::function<bool()> &stop = {});
/* A file so heard, once for all that want it while any of them has it: it
 * is the costly half of either. Null where it does not open. */
std::shared_ptr<const snurra_heard> snurra_heard_of(const QString &path, int audio_track, const std::function<bool()> &stop = {});

#endif
