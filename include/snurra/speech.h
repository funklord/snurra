#ifndef SNURRA_SPEECH_H
#define SNURRA_SPEECH_H

#include <QString>

#include <array>
#include <cstdint>
#include <vector>

/*
 * Words to the sounds of them (project.md #voice-follower): English read by
 * letter-to-sound rules, after the Naval Research Laboratory's of 1976
 * (Elovitz and others, report 7948), and a short list of the words no rule
 * gets right; then cut into syllables, which is what is put on a beat.
 */
enum snurra_phone : uint8_t {
	SNURRA_PH_NONE,
	/* Vowels, and those that move. */
	SNURRA_PH_AA, SNURRA_PH_AE, SNURRA_PH_AH, SNURRA_PH_AO, SNURRA_PH_AX, SNURRA_PH_EH, SNURRA_PH_ER, SNURRA_PH_IH, SNURRA_PH_IY, SNURRA_PH_UH, SNURRA_PH_UW,
	SNURRA_PH_AW, SNURRA_PH_AY, SNURRA_PH_EY, SNURRA_PH_OW, SNURRA_PH_OY,
	/* Consonants. */
	SNURRA_PH_B, SNURRA_PH_D, SNURRA_PH_G, SNURRA_PH_P, SNURRA_PH_T, SNURRA_PH_K, SNURRA_PH_CH, SNURRA_PH_JH,
	SNURRA_PH_F, SNURRA_PH_V, SNURRA_PH_TH, SNURRA_PH_DH, SNURRA_PH_S, SNURRA_PH_Z, SNURRA_PH_SH, SNURRA_PH_ZH, SNURRA_PH_HH,
	SNURRA_PH_M, SNURRA_PH_N, SNURRA_PH_NG, SNURRA_PH_L, SNURRA_PH_R, SNURRA_PH_W, SNURRA_PH_Y,
	SNURRA_PHONES
};
inline bool snurra_vowel(uint8_t phone) { return phone >= SNURRA_PH_AA && phone <= SNURRA_PH_OY; }
/* "AA", "CH": the ARPABET's name, and back; NONE for another. */
const char *snurra_phone_name(uint8_t phone);
uint8_t snurra_phone_named(const QString &name);

/* Plain data, for the audio callback to read. */
struct snurra_syllable {
	std::array<uint8_t, 4> onset{};   /* 0 after the last */
	uint8_t vowel = SNURRA_PH_AX;
	std::array<uint8_t, 4> coda{};
	bool stressed = false;
	bool ends_word = false;
	bool ends_line = false;
	bool asks = false;                /* its line a question */
	uint8_t holds = 0;                /* "~" after it: held so much longer */
};

/* A word's sounds. Letters and apostrophes; anything else is not read. */
std::vector<uint8_t> snurra_word_phones(const QString &word);
/* Their syllables, each consonant with the vowel after it as far as a word
 * could begin so; which is stressed, guessed -- or, of a word of more than
 * one, where `leaned` says, a flag a vowel. */
std::vector<snurra_syllable> snurra_syllables_of(const std::vector<uint8_t> &phones, const QString &word = QString(),
                                                 const std::vector<bool> *leaned = nullptr);

/*
 * Words as espeak reads them, where it is installed: $SNURRA_ESPEAK, else
 * espeak-ng or espeak on PATH; "none" for none. Its English is right to the
 * sound for 90 % of the thousand commonest words of project.md against
 * festival's dictionary, where the rules are for 79 % (#voice-follower).
 * One run for them all, a word a line; a word it gave nothing for, or all
 * of them where it is not there or failed, empty.
 */
struct snurra_word_said {
	std::vector<uint8_t> phones;
	std::vector<bool> leaned;   /* its vowels', where espeak puts the stress */
};
std::vector<snurra_word_said> snurra_espeak_words(const QStringList &words);

/*
 * What is typed, as lines to sing: "/" or a new line between them; numbers
 * read out; "~" after a word holds its last syllable longer, each one more;
 * {HH AH L OW} says the sounds themselves, for a name the rules get wrong.
 * At most 255 syllables in all. `by_espeak`: words read by espeak where it
 * is installed, but for the few written out here and those nobody leans on,
 * which it reads as though they stood alone ("a" as "ay").
 */
std::vector<std::vector<snurra_syllable>> snurra_speech_lines(const QString &text, bool by_espeak = false);

#endif
