/*
 * A tune's genre, from what was heard of it (genre.h).
 */
#include "snurra/genre.h"

#include <QLoggingCategory>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

#include "snurra/strikes.h"
#include "snurra/year.h"

Q_LOGGING_CATEGORY(genre_log, "snurra.genre", QtInfoMsg)

namespace {
constexpr snurra_beat_feel F4 = SNURRA_FEEL_FOUR, BR = SNURRA_FEEL_BROKEN, HF = SNURRA_FEEL_HALF, SW = SNURRA_FEEL_SWING, NB = SNURRA_FEEL_NONE,
                           AF = SNURRA_FEEL_ANY;
constexpr snurra_voice_use VA = SNURRA_VOICE_ANY, VN = SNURRA_VOICE_NONE, VS = SNURRA_VOICE_SOME, VL = SNURRA_VOICE_LEAD;

/*
 * The families and their subgenres. Tempos are each style's usual, as DJs
 * and producers keep them (drum and bass 170 to 176, dubstep 140 with its
 * backbeat at half, and so on); a beat read at half or twice its tempo is
 * allowed for in the weighing. The years are when a style was made most,
 * not its every record. A family's own entry is broad, and stands for the
 * family where no subgenre stands out.
 */
const std::vector<snurra_genre> GENRES = {
	/* house */
	{ "House", "House", 115, 132, F4, VA, 1985, 0, "house;house music;club house", "electronic" },
	{ "House", "Chicago House", 116, 126, F4, VA, 1984, 1993, "chicago house;old school house;old skool house", "electronic" },
	{ "House", "Acid House", 118, 128, F4, VN, 1986, 1993, "acid house;acid", "electronic" },
	{ "House", "Deep House", 112, 125, F4, VA, 1987, 0, "deep house;deep", "electronic" },
	{ "House", "Garage House", 116, 126, F4, VL, 1985, 1996, "garage house;new york garage;us garage;nu groove", "electronic" },
	{ "House", "Soulful House", 118, 126, F4, VL, 1995, 0, "soulful house;soulful", "electronic" },
	{ "House", "Hip House", 116, 125, F4, VL, 1987, 1993, "hip house", "electronic" },
	{ "House", "Italo House", 116, 125, F4, VA, 1987, 1993, "italo house;piano house", "electronic" },
	{ "House", "French House", 118, 128, F4, VA, 1995, 2006, "french house;filter house;french touch", "electronic" },
	{ "House", "Disco House", 118, 128, F4, VA, 1995, 0, "disco house;nu disco house", "electronic" },
	{ "House", "Funky House", 124, 130, F4, VA, 1997, 2012, "funky house;funky", "electronic" },
	{ "House", "Jackin House", 122, 128, F4, VS, 2005, 0, "jackin house;jacking house;jackin", "electronic" },
	{ "House", "Tech House", 120, 128, F4, VN, 1995, 0, "tech house;minimal/tech house;tech-house", "electronic" },
	{ "House", "Minimal House", 118, 128, F4, VN, 2000, 0, "minimal house;microhouse;micro house", "electronic" },
	{ "House", "Progressive House", 118, 132, F4, VN, 1992, 0, "progressive house;progressive;prog house", "electronic" },
	{ "House", "Electro House", 125, 132, F4, VA, 2004, 2014, "electro house;dirty house", "electronic" },
	{ "House", "Big Room", 126, 132, F4, VN, 2010, 0, "big room;big room house;edm", "electronic" },
	{ "House", "Tribal House", 122, 130, F4, VN, 1993, 0, "tribal house;tribal", "electronic" },
	{ "House", "Afro House", 116, 124, F4, VA, 2005, 0, "afro house", "electronic" },
	{ "House", "Hard House", 135, 152, F4, VA, 1995, 2010, "hard house;hardhouse;nrg;hard nrg", "electronic" },
	{ "House", "Ambient House", 95, 122, F4, VN, 1989, 1998, "ambient house", "electronic" },
	{ "House", "Future House", 122, 128, F4, VA, 2014, 0, "future house", "electronic" },
	{ "House", "Bass House", 122, 130, F4, VA, 2014, 0, "bass house", "electronic" },
	{ "House", "Lo-fi House", 115, 125, F4, VA, 2014, 0, "lo-fi house;lofi house;outsider house", "electronic" },
	{ "House", "Tropical House", 95, 115, F4, VA, 2013, 0, "tropical house;tropical", "electronic" },
	{ "House", "Latin House", 120, 128, F4, VA, 1990, 0, "latin house", "electronic" },
	/* techno */
	{ "Techno", "Techno", 122, 145, F4, VN, 1988, 0, "techno", "electronic" },
	{ "Techno", "Detroit Techno", 120, 135, F4, VN, 1985, 1996, "detroit techno;detroit", "electronic" },
	{ "Techno", "Minimal Techno", 122, 132, F4, VN, 1994, 0, "minimal techno;minimal", "electronic" },
	{ "Techno", "Dub Techno", 112, 128, F4, VN, 1993, 0, "dub techno", "electronic" },
	{ "Techno", "Acid Techno", 128, 145, F4, VN, 1990, 2002, "acid techno", "electronic" },
	{ "Techno", "Hard Techno", 138, 160, F4, VN, 1995, 0, "hard techno;schranz", "electronic" },
	{ "Techno", "Industrial Techno", 128, 145, F4, VN, 1992, 0, "industrial techno;techno-industrial;techno industrial", "electronic" },
	{ "Techno", "Melodic Techno", 118, 126, F4, VN, 2013, 0, "melodic techno;melodic house & techno;melodic house and techno", "electronic" },
	{ "Techno", "Peak Time Techno", 126, 136, F4, VN, 2005, 0, "peak time techno;peak time;driving techno", "electronic" },
	{ "Techno", "Ambient Techno", 95, 125, F4, VN, 1991, 2000, "ambient techno", "electronic" },
	/* trance */
	{ "Trance", "Trance", 126, 150, F4, VA, 1990, 0, "trance", "electronic" },
	{ "Trance", "Goa Trance", 135, 150, F4, VN, 1990, 2000, "goa trance;goa", "electronic" },
	{ "Trance", "Psytrance", 138, 150, F4, VN, 1996, 0, "psytrance;psy trance;psy-trance;psychedelic trance;psychedelic;full on", "electronic" },
	{ "Trance", "Progressive Psytrance", 130, 140, F4, VN, 2003, 0, "progressive psytrance;progressive psy;prog psy", "electronic" },
	{ "Trance", "Dark Psytrance", 145, 165, F4, VN, 2000, 0, "dark psytrance;darkpsy;forest", "electronic" },
	{ "Trance", "Progressive Trance", 126, 136, F4, VN, 1993, 0, "progressive trance", "electronic" },
	{ "Trance", "Uplifting Trance", 135, 142, F4, VA, 1998, 0, "uplifting trance;uplifting;epic trance;anthem trance", "electronic" },
	{ "Trance", "Vocal Trance", 132, 140, F4, VL, 1997, 0, "vocal trance", "electronic" },
	{ "Trance", "Tech Trance", 135, 145, F4, VN, 2000, 0, "tech trance", "electronic" },
	{ "Trance", "Hard Trance", 140, 152, F4, VN, 1994, 2005, "hard trance", "electronic" },
	{ "Trance", "Acid Trance", 132, 145, F4, VN, 1990, 2000, "acid trance", "electronic" },
	{ "Trance", "Dream Trance", 126, 138, F4, VA, 1995, 2000, "dream trance;dream house;dream dance", "electronic" },
	{ "Trance", "Balearic Trance", 120, 134, F4, VA, 1996, 2004, "balearic trance;balearic", "electronic" },
	/* breakbeat */
	{ "Breakbeat", "Breakbeat", 115, 145, BR, VA, 1990, 0, "breakbeat;breakbeats;breaks", "electronic" },
	{ "Breakbeat", "Big Beat", 115, 140, BR, VA, 1994, 2003, "big beat;bigbeat", "electronic" },
	{ "Breakbeat", "Nu Skool Breaks", 126, 140, BR, VA, 1998, 2009, "nu skool breaks;nu-skool breaks;nu breaks", "electronic" },
	{ "Breakbeat", "Florida Breaks", 125, 135, BR, VA, 1993, 2003, "florida breaks;funky breaks", "electronic" },
	{ "Breakbeat", "Acid Breaks", 128, 140, BR, VN, 1995, 2005, "acid breaks", "electronic" },
	{ "Breakbeat", "Electro", 115, 135, BR, VA, 1982, 0, "electro;electro funk;electro-funk;miami bass", "electronic" },
	{ "Breakbeat", "Breakbeat Hardcore", 135, 155, BR, VA, 1990, 1994, "breakbeat hardcore;rave;oldskool;old skool rave", "electronic" },
	/* drum and bass */
	{ "Drum and Bass", "Drum and Bass", 160, 180, BR, VA, 1994, 0, "drum and bass;drum & bass;drum n bass;drum'n'bass;dnb;d&b", "electronic" },
	{ "Drum and Bass", "Jungle", 155, 175, BR, VA, 1991, 1998, "jungle;ragga jungle;oldskool jungle", "electronic" },
	{ "Drum and Bass", "Liquid Funk", 168, 178, BR, VA, 2000, 0, "liquid funk;liquid;liquid drum & bass;liquid dnb", "electronic" },
	{ "Drum and Bass", "Neurofunk", 170, 178, BR, VN, 1998, 0, "neurofunk;neuro", "electronic" },
	{ "Drum and Bass", "Jump-Up", 170, 178, BR, VS, 1997, 0, "jump up;jump-up", "electronic" },
	{ "Drum and Bass", "Techstep", 168, 178, BR, VN, 1996, 2003, "techstep;darkstep", "electronic" },
	{ "Drum and Bass", "Atmospheric Drum and Bass", 160, 176, BR, VN, 1994, 2002, "atmospheric drum and bass;intelligent drum and bass;intelligent;atmospheric", "electronic" },
	{ "Drum and Bass", "Drumfunk", 165, 178, BR, VN, 2000, 0, "drumfunk;drum funk", "electronic" },
	{ "Drum and Bass", "Halftime", 165, 176, HF, VN, 2010, 0, "halftime;half time", "electronic" },
	/* UK garage and its kin */
	{ "UK Garage", "UK Garage", 126, 140, BR, VA, 1995, 0, "uk garage;ukg;garage", "electronic" },
	{ "UK Garage", "Speed Garage", 128, 136, F4, VA, 1996, 2001, "speed garage", "electronic" },
	{ "UK Garage", "2-Step", 128, 138, BR, VL, 1997, 2004, "2-step;2 step;2step;two step", "electronic" },
	{ "UK Garage", "Bassline", 134, 142, F4, VA, 2004, 2011, "bassline;niche;bassline house", "electronic" },
	{ "UK Garage", "Grime", 136, 142, HF, VL, 2002, 0, "grime", "urban" },
	{ "UK Garage", "UK Funky", 126, 132, BR, VA, 2007, 0, "uk funky;funky house uk", "electronic" },
	{ "UK Garage", "Future Garage", 128, 140, BR, VS, 2008, 0, "future garage", "electronic" },
	/* dubstep and bass */
	{ "Dubstep", "Dubstep", 136, 145, HF, VN, 2004, 0, "dubstep", "electronic" },
	{ "Dubstep", "Deep Dubstep", 136, 142, HF, VN, 2004, 0, "deep dubstep;deep medi;dub step", "electronic" },
	{ "Dubstep", "Brostep", 138, 152, HF, VA, 2009, 0, "brostep;riddim;tearout", "electronic" },
	{ "Bass Music", "Bass Music", 100, 160, AF, VA, 2008, 0, "bass music;bass", "electronic" },
	{ "Bass Music", "Trap", 130, 160, HF, VA, 2010, 0, "trap;edm trap", "electronic" },
	{ "Bass Music", "Footwork", 155, 165, BR, VS, 2005, 0, "footwork;juke", "electronic" },
	{ "Bass Music", "Moombahton", 100, 112, BR, VA, 2009, 0, "moombahton;moombah", "electronic" },
	{ "Bass Music", "Jersey Club", 130, 145, BR, VS, 2005, 0, "jersey club;baltimore club", "electronic" },
	/* hardcore and hard dance */
	{ "Hardcore", "Hardcore", 150, 220, F4, VA, 1992, 0, "hardcore;hard dance", "electronic" },
	{ "Hardcore", "Happy Hardcore", 160, 182, F4, VL, 1994, 2005, "happy hardcore;happycore", "electronic" },
	{ "Hardcore", "Gabber", 160, 220, F4, VS, 1992, 0, "gabber;gabba;hardcore techno", "electronic" },
	{ "Hardcore", "UK Hardcore", 165, 178, F4, VL, 2000, 0, "uk hardcore", "electronic" },
	{ "Hardcore", "Hardstyle", 140, 158, F4, VA, 2000, 0, "hardstyle;rawstyle;jumpstyle", "electronic" },
	{ "Hardcore", "Frenchcore", 180, 220, F4, VA, 2010, 0, "frenchcore", "electronic" },
	/* the quiet ones */
	{ "Downtempo", "Downtempo", 60, 112, AF, VA, 1990, 0, "downtempo;down tempo", "quiet" },
	{ "Downtempo", "Trip Hop", 70, 100, BR, VA, 1991, 2003, "trip hop;trip-hop;triphop", "quiet" },
	{ "Downtempo", "Chillout", 70, 112, AF, VA, 1993, 0, "chillout;chill out;chill-out;chill", "quiet" },
	{ "Downtempo", "Lounge", 85, 125, AF, VA, 1995, 0, "lounge;cocktail;bar lounge", "quiet" },
	{ "Downtempo", "Nu Jazz", 95, 128, BR, VA, 1997, 0, "nu jazz;nu-jazz;future jazz", "quiet" },
	{ "Downtempo", "Psybient", 70, 110, AF, VN, 1995, 0, "psybient;psychill;psy chill", "quiet" },
	{ "Downtempo", "Chillwave", 80, 115, AF, VS, 2009, 2015, "chillwave", "quiet" },
	{ "Ambient", "Ambient", 0, 100, NB, VN, 1975, 0, "ambient;ambient music", "quiet" },
	{ "Ambient", "Dark Ambient", 0, 90, NB, VN, 1985, 0, "dark ambient", "quiet" },
	{ "Ambient", "Drone", 0, 80, NB, VN, 1970, 0, "drone", "quiet" },
	{ "Ambient", "New Age", 0, 100, NB, VN, 1975, 0, "new age;meditation", "quiet" },
	{ "Electronica", "Electronica", 80, 140, AF, VA, 1992, 0, "electronica;electronic listening", "electronic" },
	{ "Electronica", "IDM", 80, 170, BR, VN, 1992, 0, "idm;intelligent dance music;braindance", "electronic" },
	{ "Electronica", "Glitch", 80, 140, BR, VN, 1998, 0, "glitch;glitch hop", "electronic" },
	{ "Electronica", "Folktronica", 80, 130, AF, VS, 2000, 0, "folktronica", "electronic" },
	/* synth and electronic pop */
	{ "Synth", "Synth", 90, 150, AF, VA, 1977, 0, "synth;synthesizer music;electronic pop", "electronic" },
	{ "Synth", "Synthpop", 105, 135, F4, VL, 1979, 1992, "synthpop;synth pop;synth-pop;electropop", "electronic" },
	{ "Synth", "New Wave", 110, 160, AF, VL, 1977, 1988, "new wave", "band" },
	{ "Synth", "Italo Disco", 110, 128, F4, VL, 1979, 1990, "italo disco;italo", "electronic" },
	{ "Synth", "Hi-NRG", 120, 140, F4, VL, 1978, 1992, "hi-nrg;hi nrg;high energy", "electronic" },
	{ "Synth", "EBM", 110, 135, F4, VS, 1981, 1997, "ebm;electronic body music;industrial dance;industrial", "electronic" },
	{ "Synth", "Electroclash", 118, 132, F4, VL, 1999, 2006, "electroclash", "electronic" },
	{ "Synth", "Synthwave", 80, 120, AF, VA, 2008, 0, "synthwave;retrowave;outrun", "electronic" },
	{ "Synth", "Eurodance", 130, 150, F4, VL, 1990, 1999, "eurodance;euro dance;euro house", "electronic" },
	/* disco */
	{ "Disco", "Disco", 108, 132, F4, VL, 1973, 1983, "disco;discotheque", "band" },
	{ "Disco", "Nu-Disco", 110, 126, F4, VA, 2004, 0, "nu disco;nu-disco;indie dance;disco edits", "electronic" },
	{ "Disco", "Space Disco", 115, 130, F4, VS, 1977, 1983, "space disco;cosmic disco;cosmic", "electronic" },
	{ "Disco", "Boogie", 100, 122, BR, VL, 1979, 1987, "boogie;post-disco;post disco", "band" },
	{ "Disco", "Euro Disco", 112, 130, F4, VL, 1975, 1985, "euro disco;eurodisco", "band" },
	/* funk, soul, r&b */
	{ "Funk", "Funk", 88, 125, BR, VA, 1965, 0, "funk", "band" },
	{ "Funk", "P-Funk", 95, 115, BR, VL, 1970, 1983, "p-funk;p funk;parliament funk", "band" },
	{ "Funk", "Go-Go", 90, 110, BR, VL, 1975, 1995, "go-go;go go", "band" },
	{ "Funk", "Jazz-Funk", 95, 125, BR, VS, 1970, 1985, "jazz-funk;jazz funk", "band" },
	{ "Funk", "Afrobeat", 100, 130, BR, VL, 1970, 0, "afrobeat;afro beat;afro-funk", "world" },
	{ "Soul", "Soul", 60, 125, AF, VL, 1958, 0, "soul;soul music", "band" },
	{ "Soul", "Northern Soul", 100, 135, AF, VL, 1962, 1975, "northern soul", "band" },
	{ "Soul", "Motown", 100, 130, AF, VL, 1960, 1975, "motown", "band" },
	{ "Soul", "Neo Soul", 65, 100, SW, VL, 1994, 0, "neo soul;neo-soul", "urban" },
	{ "Soul", "Acid Jazz", 95, 122, BR, VA, 1987, 2001, "acid jazz;acid-jazz", "band" },
	{ "R&B", "R&B", 60, 110, AF, VL, 1988, 0, "r&b;rnb;r and b;rhythm and blues;contemporary r&b", "urban" },
	{ "R&B", "New Jack Swing", 95, 118, SW, VL, 1986, 1996, "new jack swing;new jack", "urban" },
	/* hip hop */
	{ "Hip Hop", "Hip Hop", 70, 115, BR, VL, 1979, 0, "hip-hop;hip hop;hiphop;rap", "urban" },
	{ "Hip Hop", "Old School Hip Hop", 95, 118, BR, VL, 1979, 1988, "old school hip hop;old school rap", "urban" },
	{ "Hip Hop", "Boom Bap", 84, 98, SW, VL, 1987, 0, "boom bap;boom-bap;golden age", "urban" },
	{ "Hip Hop", "G-Funk", 88, 102, BR, VL, 1992, 1999, "g-funk;g funk;west coast", "urban" },
	{ "Hip Hop", "Jazz Rap", 82, 98, SW, VL, 1989, 0, "jazz rap;jazz hop;jazzy hip hop", "urban" },
	{ "Hip Hop", "Lo-fi Hip Hop", 65, 95, SW, VN, 2012, 0, "lo-fi hip hop;lofi hip hop;lo-fi;lofi;chillhop", "urban" },
	{ "Hip Hop", "Trap Rap", 130, 160, HF, VL, 2008, 0, "trap rap;drill", "urban" },
	{ "Hip Hop", "Instrumental Hip Hop", 75, 100, BR, VN, 1995, 0, "instrumental hip hop;beats;turntablism;abstract hip hop", "urban" },
	/* jamaica and its children */
	{ "Reggae", "Reggae", 60, 100, AF, VL, 1968, 0, "reggae", "jamaican" },
	{ "Reggae", "Roots Reggae", 60, 84, AF, VL, 1970, 1985, "roots reggae;roots", "jamaican" },
	{ "Reggae", "Dub", 60, 90, AF, VN, 1970, 0, "dub;dub reggae", "jamaican" },
	{ "Reggae", "UK Steppers", 136, 150, F4, VS, 1990, 0, "steppers;uk dub;dub steppers", "jamaican" },
	{ "Reggae", "Lovers Rock", 60, 85, AF, VL, 1975, 1990, "lovers rock", "jamaican" },
	{ "Reggae", "Rocksteady", 75, 100, AF, VL, 1966, 1969, "rocksteady;rock steady", "jamaican" },
	{ "Reggae", "Ska", 110, 160, AF, VL, 1959, 0, "ska;two tone;2 tone", "jamaican" },
	{ "Reggae", "Dancehall", 88, 110, BR, VL, 1979, 0, "dancehall;ragga;raggamuffin", "jamaican" },
	{ "Reggae", "Reggaeton", 86, 102, BR, VL, 1998, 0, "reggaeton;dembow", "world" },
	/* jazz and blues */
	{ "Jazz", "Jazz", 60, 240, SW, VA, 1920, 0, "jazz", "band" },
	{ "Jazz", "Swing", 120, 220, SW, VA, 1930, 1950, "swing;big band", "band" },
	{ "Jazz", "Bebop", 160, 320, SW, VN, 1942, 1960, "bebop;bop;hard bop", "band" },
	{ "Jazz", "Cool Jazz", 70, 160, SW, VN, 1948, 1965, "cool jazz;west coast jazz", "band" },
	{ "Jazz", "Fusion", 80, 160, BR, VN, 1968, 1990, "fusion;jazz fusion;jazz-rock", "band" },
	{ "Jazz", "Smooth Jazz", 75, 110, AF, VN, 1980, 0, "smooth jazz", "band" },
	{ "Jazz", "Latin Jazz", 90, 180, BR, VA, 1945, 0, "latin jazz", "band" },
	{ "Jazz", "Electro Swing", 115, 130, SW, VA, 2005, 0, "electro swing;swing house", "electronic" },
	{ "Blues", "Blues", 55, 140, SW, VL, 1920, 0, "blues", "band" },
	{ "Blues", "Chicago Blues", 70, 140, SW, VL, 1945, 1975, "chicago blues;electric blues", "band" },
	{ "Blues", "Blues Rock", 80, 150, BR, VL, 1965, 0, "blues rock;blues-rock", "band" },
	/* rock */
	{ "Rock", "Rock", 80, 180, AF, VL, 1955, 0, "rock;rock & roll;rock and roll;classic rock", "band" },
	{ "Rock", "Hard Rock", 90, 170, AF, VL, 1967, 0, "hard rock;heavy rock", "band" },
	{ "Rock", "Metal", 90, 240, AF, VL, 1970, 0, "metal;heavy metal;thrash;death metal;black metal", "band" },
	{ "Rock", "Punk", 140, 220, AF, VL, 1975, 0, "punk;punk rock;hardcore punk", "band" },
	{ "Rock", "Post-Punk", 110, 170, AF, VL, 1978, 0, "post-punk;post punk;gothic rock;goth", "band" },
	{ "Rock", "Indie Rock", 100, 170, AF, VL, 1985, 0, "indie rock;indie;alternative;alternative rock;alt rock", "band" },
	{ "Rock", "Psychedelic Rock", 70, 160, AF, VL, 1965, 1975, "psychedelic rock;psych rock;acid rock", "band" },
	{ "Rock", "Progressive Rock", 60, 180, AF, VA, 1968, 1980, "progressive rock;prog rock;art rock", "band" },
	{ "Rock", "Shoegaze", 80, 140, AF, VS, 1988, 1996, "shoegaze;dream pop", "band" },
	{ "Rock", "Britpop", 100, 150, AF, VL, 1992, 1999, "britpop", "band" },
	{ "Rock", "Krautrock", 90, 160, AF, VA, 1968, 1980, "krautrock;kosmische", "band" },
	/* pop */
	{ "Pop", "Pop", 70, 140, AF, VL, 1955, 0, "pop;pop music;top 40", "band" },
	{ "Pop", "Dance Pop", 112, 132, F4, VL, 1983, 0, "dance pop;dance-pop;dance", "electronic" },
	{ "Pop", "Ballad", 55, 90, AF, VL, 1950, 0, "ballad;slow pop;power ballad", "band" },
	{ "Pop", "Indie Pop", 90, 150, AF, VL, 1985, 0, "indie pop;indie-pop", "band" },
	{ "Pop", "K-Pop", 90, 140, AF, VL, 2000, 0, "k-pop;kpop", "band" },
	{ "Pop", "J-Pop", 90, 160, AF, VL, 1990, 0, "j-pop;jpop;anime;anime songs", "band" },
	/* folk, country, world */
	{ "Folk", "Folk", 60, 150, AF, VL, 1950, 0, "folk;indie folk;singer-songwriter;acoustic", "band" },
	{ "Folk", "Country", 70, 160, AF, VL, 1930, 0, "country;americana;bluegrass", "band" },
	{ "Latin", "Latin", 80, 200, BR, VA, 1940, 0, "latin;latin music", "world" },
	{ "Latin", "Salsa", 150, 220, BR, VL, 1965, 0, "salsa", "world" },
	{ "Latin", "Bossa Nova", 100, 150, BR, VA, 1958, 1975, "bossa nova;bossa", "world" },
	{ "Latin", "Samba", 90, 110, BR, VA, 1920, 0, "samba;batucada", "world" },
	{ "Latin", "Cumbia", 85, 110, BR, VA, 1940, 0, "cumbia", "world" },
	{ "World", "World", 60, 180, AF, VA, 0, 0, "world;world music;ethnic", "world" },
	{ "World", "Afrobeats", 95, 118, BR, VL, 2010, 0, "afrobeats;afropop;afro pop", "world" },
	{ "World", "Amapiano", 108, 116, BR, VA, 2012, 0, "amapiano", "world" },
	{ "World", "Kwaito", 100, 120, F4, VA, 1993, 2010, "kwaito;gqom", "world" },
	/* not music to dance to */
	{ "Classical", "Classical", 0, 200, NB, VN, 0, 0, "classical;orchestral;baroque;opera;contemporary classical", "quiet" },
	{ "Soundtrack", "Soundtrack", 0, 180, AF, VA, 0, 0, "soundtrack;score;film score;ost;game soundtrack", "quiet" },
	{ "Spoken", "Spoken", 0, 0, NB, VL, 0, 0, "podcast;spoken word;speech;audiobook;radio;comedy", "spoken" },
};

/* Broad words: a kind, not a genre. */
const std::map<QString, QString> KINDS = {
	{ "electronic", "electronic" }, { "electronica/dance", "electronic" }, { "dance", "electronic" }, { "dancefloor", "electronic" },
	{ "club", "electronic" },       { "edm", "electronic" },             { "general club dance", "electronic" }, { "electronic dance music", "electronic" },
	{ "free club music", "electronic" }, { "rave", "electronic" },       { "urban", "urban" },                    { "instrumental", "quiet" },
};

/* The families of a wide kind, as Discogs' top genres have them; one not
 * here is a kind of its own. tool/genre_train.py reads these too. */
struct wide_kind {
	const char *wide, *family;
};
constexpr wide_kind WIDE_KINDS[] = {
	{ "Electronic", "House" },         { "Electronic", "Techno" },     { "Electronic", "Trance" },    { "Electronic", "Breakbeat" },
	{ "Electronic", "Drum and Bass" }, { "Electronic", "UK Garage" },  { "Electronic", "Dubstep" },   { "Electronic", "Bass Music" },
	{ "Electronic", "Hardcore" },      { "Electronic", "Downtempo" },  { "Electronic", "Ambient" },   { "Electronic", "Electronica" },
	{ "Electronic", "Synth" },         { "Soul and Funk", "Disco" },   { "Soul and Funk", "Funk" },   { "Soul and Funk", "Soul" },
	{ "Soul and Funk", "R&B" },        { "Folk and World", "Folk" },   { "Folk and World", "World" },
};

QString plain(const QString &tag) {
	QString said = tag.toLower().trimmed();
	said.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
	return said;
}

const std::map<QString, int> &by_alias() {
	static const std::map<QString, int> all = [] {
		std::map<QString, int> made;
		for (int i = 0; i < int(GENRES.size()); ++i) {
			made.emplace(plain(QString::fromLatin1(GENRES[size_t(i)].name)), i);
			for (const QString &alias : QString::fromLatin1(GENRES[size_t(i)].aliases).split(QLatin1Char(';'), Qt::SkipEmptyParts)) made.emplace(plain(alias), i);
		}
		return made;
	}();
	return all;
}

int family_of(int genre) {
	const QString family = QString::fromLatin1(GENRES[size_t(genre)].family);
	for (int i = 0; i < int(GENRES.size()); ++i)
		if (family == QLatin1String(GENRES[size_t(i)].name)) return i;
	return genre;
}

/* Out of a range, by how much, in its own measure: 0 inside. */
double outside(double value, double low, double high, double width) {
	if (value >= low && value <= high) return 0;
	return (value < low ? low - value : value - high) / width;
}
} // namespace

const std::vector<snurra_genre> &snurra_genres() {
	return GENRES;
}

int snurra_genre_of_tag(const QString &tag) {
	const QString said = plain(tag);
	if (said.isEmpty()) return -1;
	const auto &all = by_alias();
	if (auto found = all.find(said); found != all.end()) return found->second;
	/* A tag of several: "House / Deep House", "Techno, Minimal". The most
	 * particular of them, a subgenre over its family. */
	int best = -1;
	for (const QString &part : said.split(QRegularExpression(QStringLiteral("\\s*[/,;|]\\s*")), Qt::SkipEmptyParts))
		if (auto found = all.find(part); found != all.end())
			if (best < 0 || family_of(best) == best) best = found->second;
	return best;
}

QString snurra_genre_wide(int genre) {
	if (genre < 0 || genre >= int(GENRES.size())) return {};
	const QLatin1String family(GENRES[size_t(genre)].family);
	for (const wide_kind &one : WIDE_KINDS)
		if (family == QLatin1String(one.family)) return QString::fromLatin1(one.wide);
	return family;
}

snurra_genre_found snurra_find_genre(const snurra_heard_traits &heard) {
	snurra_genre_found found;
	const int tagged = snurra_genre_of_tag(heard.tag);
	const QString kind = KINDS.count(plain(heard.tag)) ? KINDS.at(plain(heard.tag)) : QString();
	std::vector<double> score(GENRES.size(), 0.0);
	for (size_t i = 0; i < GENRES.size(); ++i) {
		const snurra_genre &one = GENRES[i];
		double s = 0;
		/* Tempo: as read, or at half or twice it -- a detector's octave,
		 * or a style's own (drum and bass heard at 87). */
		if (heard.bpm > 0 && one.bpm_high > 0) {
			double least = 1e9;
			for (const auto &[factor, cost] : { std::pair{ 1.0, 0.0 }, std::pair{ 2.0, 0.8 }, std::pair{ 0.5, 0.8 } }) {
				const double t = heard.bpm * factor;
				const double off = outside(t, one.bpm_low, one.bpm_high, 0.03 * (one.bpm_low + one.bpm_high) / 2);
				least = std::min(least, cost + std::min(6.0, 0.5 * off * off));
			}
			s -= least;
			/* A tempo is the less likely the wider the range it is spread
			 * over: jazz's 60 to 240 says less than drum and bass's 160 to
			 * 180, as a uniform density does. */
			s -= 0.8 * std::log(std::max(10.0, one.bpm_high - one.bpm_low) / 10);
		}
		if (heard.bpm > 0 && one.bpm_high <= 0) s -= 3;   /* a beat where none is said */
		/* The beat's feel, by its syncopation (beats.h): four on the floor
		 * little, a broken beat or a shuffle more. */
		if (heard.syncopation >= 0) {
			double low = 0, high = 1;
			switch (one.feel) {
			case SNURRA_FEEL_FOUR: high = 0.2; break;
			case SNURRA_FEEL_BROKEN: low = 0.17; break;
			case SNURRA_FEEL_SWING: low = 0.14; break;
			case SNURRA_FEEL_HALF: low = 0.08; high = 0.4; break;
			default: break;
			}
			const double off = outside(heard.syncopation, low, high, 0.06);
			s -= std::min(4.0, 0.5 * off * off);
		}
		/* A clear machine's beat, or none. */
		if (heard.pulse >= 0) {
			if (one.feel == SNURRA_FEEL_NONE) s -= std::min(3.0, std::max(0.0, heard.pulse - 6) / 3);
			if (QLatin1String(one.kin) == QLatin1String("electronic") && one.feel == SNURRA_FEEL_FOUR) s -= std::min(2.0, std::max(0.0, 10 - heard.pulse) / 3);
		}
		if (heard.voice >= 0) {
			if (one.voice == SNURRA_VOICE_NONE && heard.voice > 0.15) s -= 1.5;
			if (one.voice == SNURRA_VOICE_LEAD && heard.voice < 0.07) s -= 1.5;
		}
		if (heard.year > 0 && (one.year_from > 0 || one.year_to > 0)) {
			const double off = outside(heard.year, one.year_from > 0 ? one.year_from : 0, one.year_to > 0 ? one.year_to : 9999, 6);
			s -= std::min(3.0, off);
		}
		/* The file's own word: the strongest there is. */
		if (tagged >= 0) {
			if (int(i) == tagged) s += 5;
			else if (family_of(int(i)) == family_of(tagged)) s += 3;
		}
		if (!kind.isEmpty() && QLatin1String(one.kin) == kind) s += 1;
		/* A subgenre says more than its family, and must earn it. */
		if (family_of(int(i)) != int(i)) s -= 0.3;
		score[i] = s;
	}
	/* The family first, as its best entry: summed, a family won by
	 * having many. */
	std::map<int, double> families;
	for (size_t i = 0; i < GENRES.size(); ++i) {
		const int f = family_of(int(i));
		families[f] = families.count(f) ? std::max(families[f], score[i]) : score[i];
	}
	int best = -1;
	double first = -1e300, second = -1e300;
	for (const auto &[f, s] : families) {
		if (s > first) {
			second = first;
			first = s;
			best = f;
		} else if (s > second) {
			second = s;
		}
	}
	const double family_sure = first - second;
	found.likeliest = best;
	if (best < 0 || family_sure < 0.7 || (heard.bpm <= 0 && tagged < 0)) {
		found.why = QStringLiteral("no family stands out (%1 over the next)").arg(family_sure, 0, 'f', 2);
		return found;
	}
	found.family = best;
	found.genre = best;
	found.sure = family_sure;
	/* Then within it, a subgenre where one stands out. */
	int sub = -1;
	double top = -1e300, next = -1e300;
	for (size_t i = 0; i < GENRES.size(); ++i) {
		if (family_of(int(i)) != best) continue;
		if (score[i] > top) {
			next = top;
			top = score[i];
			sub = int(i);
		} else if (score[i] > next) {
			next = score[i];
		}
	}
	if (sub >= 0 && sub != best && top - next >= 1.0) {
		found.genre = sub;
		found.sure = std::min(family_sure, top - next);
	}
	found.why = QStringLiteral("%1 by %2 over the next family").arg(QLatin1String(GENRES[size_t(best)].name)).arg(family_sure, 0, 'f', 2);
	qCDebug(genre_log, "%s: %s (%.2f)", qUtf8Printable(heard.tag), GENRES[size_t(found.genre)].name, found.sure);
	return found;
}

namespace {
/* GENRE_BANDS, _TEMPO, _STRIKES, _SHARP, _HIDDEN, _SECOND, _CLASSES, _NAMES; _MEAN, _SCALE; _IN,
 * _MID, _OUT and each one's _BIAS; _WIDE_FROM, _FAMILY_FROM. */
#include "genre_weights.inc"
static_assert(GENRE_BANDS * 5 == int(std::tuple_size<decltype(snurra_bands_heard::raw)>::value), "the genre's network hears what the year's pass gives");
static_assert(GENRE_STRIKES == int(std::tuple_size<decltype(snurra_strikes_heard::raw)>::value), "and what the strikes' pass gives");
static_assert(GENRE_SHARP == int(std::tuple_size<decltype(snurra_strikes_heard::sharp)>::value), "all of it");

/* From how much over the next this wide kind is named (genre_train.py). */
double wide_from(const QString &wide) {
	for (const genre_margin &one : GENRE_WIDE_FROM)
		if (wide == QLatin1String(one.name)) return one.from;
	return 9;
}

/* A layer of the network: what each of `out` makes of the `in` numbers. */
template <int out, int in> void through(const float (&weights)[out * in], const float (&bias)[out], const double (&given)[in], double (&made)[out]) {
	for (int o = 0; o < out; ++o) {
		double v = double(bias[o]);
		for (int i = 0; i < in; ++i) v += double(weights[o * in + i]) * given[i];
		made[o] = v;
	}
}

/* The likeliest of some, and by how much over the next. */
template <typename key> std::pair<key, double> stands_out(const std::map<key, double> &some, const key &none) {
	key best = none;
	double first = 0, second = 0;
	for (const auto &[one, p] : some) {
		if (p > first) {
			second = first;
			first = p;
			best = one;
		} else if (p > second) {
			second = p;
		}
	}
	return { best, first - second };
}
}

snurra_genre_found snurra_genre_of_bands(const snurra_bands_heard &bands, double bpm, const snurra_strikes_heard *strikes) {
	snurra_genre_found found;
	if (!bands.known) return found;
	/* Its outputs by name to the taxonomy's entries: an entry added or
	 * moved since it was taught is no other's. */
	static const std::vector<int> entry_of = [] {
		std::vector<int> made(GENRE_CLASSES, -1);
		for (int c = 0; c < GENRE_CLASSES; ++c)
			for (int i = 0; i < int(GENRES.size()); ++i)
				if (QLatin1String(GENRES[size_t(i)].name) == QLatin1String(GENRE_NAMES[c])) made[size_t(c)] = i;
		return made;
	}();
	/* The bands, then the tempo as genre_train.py gives it: its octave's
	 * log, and where it falls within one as a turn, which a tempo read at
	 * half or twice leaves alike; then what is struck on each beat, and how
	 * sharply it moves. What is not known, as the taught's mean. */
	constexpr int WIDTH = 5 * GENRE_BANDS + GENRE_TEMPO + GENRE_STRIKES + GENRE_SHARP;
	double given[WIDTH];
	for (int i = 0; i < 5 * GENRE_BANDS; ++i) given[i] = double(bands.raw[size_t(i)]);
	constexpr int AT = 5 * GENRE_BANDS;
	for (int i = AT; i < WIDTH; ++i) given[i] = double(GENRE_MEAN[i]);
	if (bpm > 30 && bpm < 300) {
		const double octave = std::log2(bpm / 120);
		given[AT] = octave;
		given[AT + 1] = std::sin(2 * M_PI * octave);
		given[AT + 2] = std::cos(2 * M_PI * octave);
	} else {
		qCDebug(genre_log, "no tempo (%.1f): heard without", bpm);
	}
	if (strikes && strikes->known)
		for (int i = 0; i < GENRE_STRIKES; ++i) given[AT + GENRE_TEMPO + i] = double(strikes->raw[size_t(i)]);
	else
		qCDebug(genre_log, "what is struck on its beats not known: heard without");
	if (strikes && strikes->sharp_known)
		for (int i = 0; i < GENRE_SHARP; ++i) given[AT + GENRE_TEMPO + GENRE_STRIKES + i] = double(strikes->sharp[size_t(i)]);
	else
		qCDebug(genre_log, "how sharply it moves not known: heard without");
	double heard[WIDTH];
	for (int i = 0; i < WIDTH; ++i) heard[i] = std::clamp((given[i] - double(GENRE_MEAN[i])) / double(GENRE_SCALE[i]), -4.0, 4.0);
	if (genre_log().isDebugEnabled()) {
		QString seen;
		for (int i = 0; i < WIDTH; ++i) seen += QString::number(heard[i], 'f', 1) + QLatin1Char(' ');
		qCDebug(genre_log, "the numbers heard against the taught: %s", qUtf8Printable(seen));
	}
	double hidden[GENRE_HIDDEN], second[GENRE_SECOND], said[GENRE_CLASSES];
	through<GENRE_HIDDEN, WIDTH>(GENRE_IN, GENRE_IN_BIAS, heard, hidden);
	for (double &v : hidden) v = std::max(v, 0.0);
	through<GENRE_SECOND, GENRE_HIDDEN>(GENRE_MID, GENRE_MID_BIAS, hidden, second);
	for (double &v : second) v = std::max(v, 0.0);
	through<GENRE_CLASSES, GENRE_SECOND>(GENRE_OUT, GENRE_OUT_BIAS, second, said);
	const double top = *std::max_element(std::begin(said), std::end(said));
	double all = 0;
	for (double &v : said) all += v = std::exp(v - top);
	/* A family is all of its entries, and a wide kind all of its families. */
	std::map<int, double> families;
	std::map<QString, double> wides;
	for (int c = 0; c < GENRE_CLASSES; ++c) {
		said[c] /= all;
		const int e = entry_of[size_t(c)];
		if (e < 0) continue;
		families[family_of(e)] += said[c];
		wides[snurra_genre_wide(e)] += said[c];
	}
	const auto [best, family_over] = stands_out(families, -1);
	const auto [wide, wide_over] = stands_out(wides, QString());
	found.likeliest = best;
	const QString named = best >= 0 ? QString::fromLatin1(GENRES[size_t(best)].name) : QStringLiteral("-");
	const bool family_known = best >= 0 && family_over >= GENRE_FAMILY_FROM && snurra_genre_wide(best) == wide;
	/* Or one of the two that go by each other's name: judged as one family
	 * of both, by the same margin. */
	static const int house = snurra_genre_of_tag(QStringLiteral("House")), garage = snurra_genre_of_tag(QStringLiteral("UK Garage"));
	if (!family_known && (best == house || best == garage)) {
		std::map<int, double> together = families;
		together[house] += together[garage];
		together.erase(garage);
		if (const auto [both, both_over] = stands_out(together, -1); both == house && both_over >= GENRE_FAMILY_FROM && snurra_genre_wide(house) == wide) {
			found.either = best;
			found.or_else = best == house ? garage : house;
			found.sure = both_over;
		}
	}
	if (family_known || found.either >= 0 || wide_over >= wide_from(wide)) {
		found.wide = wide;
		found.wide_sure = wide_over;
	}
	if (found.either >= 0) {
		found.why = QStringLiteral("heard as %1 or %2, the two %3 over the next, the one %4 over the other; %5 by %6").arg(named, QLatin1String(GENRES[size_t(found.or_else)].name)).arg(found.sure, 0, 'f', 2).arg(family_over, 0, 'f', 2).arg(wide).arg(wide_over, 0, 'f', 2);
		qCDebug(genre_log, "%s", qUtf8Printable(found.why));
		return found;
	}
	if (!family_known) {
		found.why = found.wide.isEmpty() ? QStringLiteral("heard as no one family: %1 by %2, nor one wide kind: %3 by %4").arg(named).arg(family_over, 0, 'f', 2).arg(wide).arg(wide_over, 0, 'f', 2)
		                                 : QStringLiteral("heard as %1, %2 over the next, but no one family of it: %3 by %4").arg(wide).arg(wide_over, 0, 'f', 2).arg(named).arg(family_over, 0, 'f', 2);
		qCDebug(genre_log, "%s", qUtf8Printable(found.why));
		return found;
	}
	found.family = found.genre = best;
	found.sure = family_over;
	for (int c = 0; c < GENRE_CLASSES; ++c) {
		const int e = entry_of[size_t(c)];
		if (e >= 0 && e != best && family_of(e) == best && said[c] > 0.5 * families[best]) found.genre = e;
	}
	found.why = QStringLiteral("heard as %1, %2 of it, %3 over the next; %4 by %5").arg(QLatin1String(GENRES[size_t(found.genre)].name)).arg(families[best], 0, 'f', 2).arg(family_over, 0, 'f', 2).arg(wide).arg(wide_over, 0, 'f', 2);
	qCDebug(genre_log, "%s", qUtf8Printable(found.why));
	return found;
}
