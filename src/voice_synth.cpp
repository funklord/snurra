#include "snurra/voice_synth.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr float TAU = 6.2831853f;

const snurra_voice_kind KINDS[SNURRA_VOICE_KINDS] = {
	/* word, caption, home, size, saw, open, breath, tilt, shake, vibrato, hz, frame, ring, crush, together, detune, chord, whispers, narrow */
	{ "robot", QT_TRANSLATE_NOOP("snurra_voice_panel", "Robot"), 45, 1.0f, 1, 0.5f, 0.02f, 5000, 0, 0, 5, 14, 0, 0, 1, 0, false, false, false },
	{ "vocoder", QT_TRANSLATE_NOOP("snurra_voice_panel", "Vocoder"), 52, 1.05f, 1, 0.5f, 0.05f, 7000, 0, 0, 5, 0, 0, 0, 2, 0.10f, true, false, false },
	{ "toy", QT_TRANSLATE_NOOP("snurra_voice_panel", "Toy"), 45, 1.0f, 0.8f, 0.35f, 0.03f, 4000, 0, 0, 5, 25, 0, 8000, 1, 0, false, false, false },
	{ "machine", QT_TRANSLATE_NOOP("snurra_voice_panel", "Machine"), 36, 0.9f, 1, 0.5f, 0.02f, 5000, 0, 0, 5, 10, 52, 0, 1, 0, false, false, false },
	{ "alien", QT_TRANSLATE_NOOP("snurra_voice_panel", "Alien"), 57, 1.28f, 0.6f, 0.5f, 0.15f, 6000, 0, 0.9f, 7.5f, 0, 130, 0, 2, 0.35f, false, false, false },
	{ "giant", QT_TRANSLATE_NOOP("snurra_voice_panel", "Giant"), 33, 0.78f, 0, 0.5f, 0.10f, 2500, 0.2f, 0.15f, 4, 0, 0, 0, 2, 0.08f, false, false, false },
	{ "whisper", QT_TRANSLATE_NOOP("snurra_voice_panel", "Whisper"), 48, 1.08f, 0, 0.6f, 1, 5000, 0, 0, 5, 0, 0, 0, 1, 0, false, true, false },
	{ "radio", QT_TRANSLATE_NOOP("snurra_voice_panel", "Radio"), 48, 1.0f, 0.1f, 0.45f, 0.05f, 5000, 0.1f, 0.15f, 5, 0, 0, 11025, 1, 0, false, false, true },
	{ "old", QT_TRANSLATE_NOOP("snurra_voice_panel", "Old man"), 45, 0.97f, 0, 0.6f, 0.28f, 2600, 0.9f, 0.45f, 4.6f, 0, 0, 0, 1, 0, false, false, false },
	{ "deep", QT_TRANSLATE_NOOP("snurra_voice_panel", "Deep man"), 40, 0.92f, 0, 0.5f, 0.06f, 3000, 0.12f, 0.25f, 5, 0, 0, 0, 1, 0, false, false, false },
	{ "man", QT_TRANSLATE_NOOP("snurra_voice_panel", "Man"), 48, 1.0f, 0, 0.55f, 0.07f, 3600, 0.12f, 0.3f, 5.4f, 0, 0, 0, 1, 0, false, false, false },
	{ "woman", QT_TRANSLATE_NOOP("snurra_voice_panel", "Woman"), 57, 1.17f, 0, 0.62f, 0.12f, 3800, 0.10f, 0.35f, 5.7f, 0, 0, 0, 1, 0, false, false, false },
	{ "diva", QT_TRANSLATE_NOOP("snurra_voice_panel", "Diva"), 60, 1.14f, 0, 0.5f, 0.06f, 6000, 0.08f, 0.6f, 5.6f, 0, 0, 0, 2, 0.06f, false, false, false },
	{ "child", QT_TRANSLATE_NOOP("snurra_voice_panel", "Child"), 64, 1.33f, 0, 0.6f, 0.12f, 4500, 0.18f, 0.15f, 5.8f, 0, 0, 0, 1, 0, false, false, false },
	{ "choir", QT_TRANSLATE_NOOP("snurra_voice_panel", "Choir"), 52, 1.08f, 0, 0.62f, 0.18f, 3200, 0.15f, 0.3f, 5.2f, 0, 0, 0, 3, 0.16f, true, false, false },
};

/* A man's mouth for each sound: the first three resonances; for a
 * consonant, where they make for. After Peterson and Barney's vowels and
 * Klatt's tables (1980). */
struct place_t {
	float f1, f2, f3;
};
place_t place_of(uint8_t phone) {
	switch (phone) {
	case SNURRA_PH_AA: return { 720, 1120, 2500 };
	case SNURRA_PH_AE: return { 680, 1720, 2450 };
	case SNURRA_PH_AH: return { 620, 1200, 2500 };
	case SNURRA_PH_AO: return { 590, 900, 2500 };
	case SNURRA_PH_AX: return { 500, 1400, 2450 };
	case SNURRA_PH_EH: return { 540, 1820, 2550 };
	case SNURRA_PH_ER: return { 480, 1280, 1650 };
	case SNURRA_PH_IH: return { 400, 1960, 2600 };
	case SNURRA_PH_IY: return { 285, 2250, 3000 };
	case SNURRA_PH_UH: return { 440, 1050, 2300 };
	case SNURRA_PH_UW: return { 320, 930, 2250 };
	case SNURRA_PH_AW: return { 720, 1250, 2500 };
	case SNURRA_PH_AY: return { 720, 1150, 2500 };
	case SNURRA_PH_EY: return { 500, 1920, 2550 };
	case SNURRA_PH_OW: return { 540, 1050, 2400 };
	case SNURRA_PH_OY: return { 560, 870, 2450 };
	case SNURRA_PH_B: case SNURRA_PH_P: return { 220, 850, 2200 };
	case SNURRA_PH_D: case SNURRA_PH_T: return { 220, 1700, 2650 };
	case SNURRA_PH_G: case SNURRA_PH_K: return { 220, 1950, 2500 };
	case SNURRA_PH_CH: case SNURRA_PH_JH: case SNURRA_PH_SH: case SNURRA_PH_ZH: return { 270, 1850, 2550 };
	case SNURRA_PH_F: case SNURRA_PH_V: return { 260, 1050, 2200 };
	case SNURRA_PH_TH: case SNURRA_PH_DH: return { 290, 1350, 2550 };
	case SNURRA_PH_S: case SNURRA_PH_Z: return { 280, 1650, 2600 };
	case SNURRA_PH_M: return { 260, 1000, 2150 };
	case SNURRA_PH_N: return { 260, 1550, 2600 };
	case SNURRA_PH_NG: return { 260, 2050, 2600 };
	case SNURRA_PH_L: return { 350, 1050, 2750 };
	case SNURRA_PH_R: return { 330, 1080, 1420 };
	case SNURRA_PH_W: return { 290, 640, 2200 };
	case SNURRA_PH_Y: return { 270, 2200, 3000 };
	default: return { 500, 1500, 2500 };
	}
}
/* Where one that moves ends. */
bool moves_to(uint8_t phone, place_t &to) {
	switch (phone) {
	case SNURRA_PH_AW: to = { 420, 880, 2350 }; return true;
	case SNURRA_PH_AY: to = { 340, 2080, 2650 }; return true;
	case SNURRA_PH_EY: to = { 320, 2200, 2800 }; return true;
	case SNURRA_PH_OW: to = { 360, 820, 2300 }; return true;
	case SNURRA_PH_OY: to = { 350, 2000, 2600 }; return true;
	default: return false;
	}
}

/* How long a consonant is at its own pace, in seconds. */
float length_of(uint8_t phone) {
	switch (phone) {
	case SNURRA_PH_P: case SNURRA_PH_T: case SNURRA_PH_K: return 0.105f;
	case SNURRA_PH_B: case SNURRA_PH_D: case SNURRA_PH_G: return 0.065f;
	case SNURRA_PH_CH: return 0.125f;
	case SNURRA_PH_JH: return 0.095f;
	case SNURRA_PH_S: case SNURRA_PH_SH: return 0.105f;
	case SNURRA_PH_F: case SNURRA_PH_TH: return 0.085f;
	case SNURRA_PH_Z: case SNURRA_PH_ZH: return 0.090f;
	case SNURRA_PH_V: case SNURRA_PH_DH: return 0.055f;
	case SNURRA_PH_HH: return 0.060f;
	case SNURRA_PH_M: case SNURRA_PH_N: case SNURRA_PH_NG: return 0.070f;
	case SNURRA_PH_L: case SNURRA_PH_R: case SNURRA_PH_W: case SNURRA_PH_Y: return 0.065f;
	default: return 0.06f;
	}
}

/* Several together are each said shorter. */
float pace_of(int count) { return count >= 3 ? 0.72f : count == 2 ? 0.84f : 1.0f; }
int count_of(const std::array<uint8_t, 4> &phones) {
	int n = 0;
	while (n < 4 && phones[size_t(n)]) ++n;
	return n;
}
}

const snurra_voice_kind &snurra_voice_kind_at(int kind) { return KINDS[std::clamp(kind, 0, SNURRA_VOICE_KINDS - 1)]; }

double snurra_voice_synth::lead_of(const snurra_syllable &syllable) {
	const int count = count_of(syllable.onset);
	double all = 0;
	for (int i = 0; i < count; ++i) all += double(length_of(syllable.onset[size_t(i)]) * pace_of(count));
	return all;
}

void snurra_voice_synth::resonance_t::set(float hz, float wide, float rate) {
	hz = std::clamp(hz, 50.0f, rate * 0.45f);
	c = -std::exp(-TAU * wide / rate);
	b = 2 * std::exp(-TAU / 2 * wide / rate) * std::cos(TAU * hz / rate);
	a = 1 - b - c;
}

float snurra_voice_synth::noise() {
	m_seed = m_seed * 1664525u + 1013904223u;
	return float(int32_t(m_seed)) / 2147483648.0f;
}

/* A sound's own sounds, one after another: a stop is a closed mouth, a
 * burst, a breath. */
void snurra_voice_synth::add(uint8_t phone, uint8_t before, uint8_t after, float pace, float vowel_s) {
	auto put = [this](sound_t one) {
		if (m_count < SOUNDS && one.seconds > 0) m_sounds[size_t(m_count++)] = one;
	};
	const place_t at = place_of(phone);
	sound_t s;
	s.f1 = at.f1;
	s.f2 = at.f2;
	s.f3 = at.f3;
	if (snurra_vowel(phone)) {
		s.voiced = 1;
		s.seconds = vowel_s;
		s.ease_ms = 16;
		place_t to;
		if (moves_to(phone, to)) {
			/* Sung long, it stays where it begins and moves at the end. */
			const float last = std::min(0.16f, vowel_s * 0.5f);
			s.seconds = vowel_s - last;
			put(s);
			s.f1 = to.f1;
			s.f2 = to.f2;
			s.f3 = to.f3;
			s.ease_ms = std::max(20.0f, last * 1000 * 0.45f);
			s.seconds = last;
		}
		put(s);
		return;
	}
	const float all = length_of(phone) * pace;
	/* A back vowel beside it draws a k or a g back, and the throat's h is
	 * whatever comes after. */
	const uint8_t beside = snurra_vowel(after) ? after : before;
	if ((phone == SNURRA_PH_K || phone == SNURRA_PH_G) && snurra_vowel(beside)) s.f2 = std::clamp(place_of(beside).f2 * 1.1f, 1000.0f, 2300.0f);
	switch (phone) {
	case SNURRA_PH_P: case SNURRA_PH_T: case SNURRA_PH_K:
	case SNURRA_PH_B: case SNURRA_PH_D: case SNURRA_PH_G: {
		const bool voiced = phone == SNURRA_PH_B || phone == SNURRA_PH_D || phone == SNURRA_PH_G;
		const float burst_hz = phone == SNURRA_PH_P || phone == SNURRA_PH_B ? 900.0f : phone == SNURRA_PH_T || phone == SNURRA_PH_D ? 4300.0f : s.f2 * 1.05f;
		s.seconds = all * (voiced ? 0.75f : 0.48f);
		s.voiced = voiced ? 0.10f : 0;
		s.wide = 2;
		s.ease_ms = 12;
		put(s);
		s.snap = true;
		s.seconds = 0.010f;
		s.hiss = phone == SNURRA_PH_P || phone == SNURRA_PH_B ? 0.55f : 0.8f;
		s.hiss_hz = burst_hz;
		s.hiss_wide = phone == SNURRA_PH_K || phone == SNURRA_PH_G ? 500 : 1600;
		put(s);
		s.snap = false;
		s.hiss = 0;
		if (!voiced) {
			/* The breath after it, the mouth already on its way; hardly
			 * any after an s, as in "stop". */
			if (snurra_vowel(after)) {
				const place_t to = place_of(after);
				s.f1 = to.f1;
				s.f2 = to.f2;
				s.f3 = to.f3;
			}
			s.voiced = 0;
			s.breath = before == SNURRA_PH_S ? 0.08f : 0.42f;
			s.wide = 3;   /* the folds open, which damps the throat */
			s.ease_ms = 18;
			s.seconds = std::max(0.004f, all * 0.52f - 0.010f);
			put(s);
		}
		return;
	}
	case SNURRA_PH_CH: case SNURRA_PH_JH:
		s.seconds = all * 0.4f;
		s.voiced = phone == SNURRA_PH_JH ? 0.10f : 0;
		s.wide = 2;
		put(s);
		s.voiced = phone == SNURRA_PH_JH ? 0.35f : 0;
		s.seconds = all * 0.6f;
		s.hiss = phone == SNURRA_PH_JH ? 0.55f : 0.8f;
		s.hiss_hz = 2900;
		s.hiss_wide = 1300;
		put(s);
		return;
	case SNURRA_PH_S: case SNURRA_PH_Z:
		s.hiss = phone == SNURRA_PH_S ? 0.62f : 0.55f;
		s.hiss_hz = 6300;
		s.hiss_wide = 2400;
		s.voiced = phone == SNURRA_PH_Z ? 0.25f : 0;
		break;
	case SNURRA_PH_SH: case SNURRA_PH_ZH:
		s.hiss = phone == SNURRA_PH_SH ? 0.75f : 0.5f;
		s.hiss_hz = 2800;
		s.hiss_wide = 1200;
		s.voiced = phone == SNURRA_PH_ZH ? 0.4f : 0;
		break;
	case SNURRA_PH_F: case SNURRA_PH_V: case SNURRA_PH_TH: case SNURRA_PH_DH: {
		const bool voiced = phone == SNURRA_PH_V || phone == SNURRA_PH_DH;
		s.hiss = voiced ? 0.10f : 0.26f;
		s.hiss_hz = phone == SNURRA_PH_F || phone == SNURRA_PH_V ? 5000 : 6800;
		s.hiss_wide = 5000;
		s.voiced = voiced ? 0.45f : 0;
		break;
	}
	case SNURRA_PH_HH: {
		const place_t to = place_of(snurra_vowel(after) ? after : uint8_t(SNURRA_PH_AX));
		s.f1 = to.f1;
		s.f2 = to.f2;
		s.f3 = to.f3;
		s.breath = 0.5f;
		s.wide = 2.5f;
		break;
	}
	case SNURRA_PH_M: case SNURRA_PH_N: case SNURRA_PH_NG:
		s.voiced = 0.55f;
		s.wide = 1.8f;
		s.ease_ms = 9;
		break;
	default:   /* l r w y */
		s.voiced = 0.75f;
		s.ease_ms = 20;
		break;
	}
	s.seconds = all;
	put(s);
}

void snurra_voice_synth::say(const snurra_voice_note &note, double lead) {
	const snurra_syllable &syl = note.syllable;
	m_count = m_at = 0;
	const int before = count_of(syl.onset), after = count_of(syl.coda);
	const double own = lead_of(syl);
	const float hurry = own > 0 ? float(std::clamp(lead / own, 0.0, 1.0)) : 1;
	for (int i = 0; i < before; ++i)
		if (hurry > 0.05f)
			add(syl.onset[size_t(i)], i ? syl.onset[size_t(i - 1)] : uint8_t(0), i + 1 < before ? syl.onset[size_t(i + 1)] : syl.vowel, pace_of(before) * hurry, 0);
	/* What closes it, within its length; half of it at most. */
	float closing = 0;
	for (int i = 0; i < after; ++i) closing += length_of(syl.coda[size_t(i)]) * pace_of(after);
	const float whole = float(std::max(0.05, note.seconds));
	const float squeeze = closing > whole * 0.5f ? whole * 0.5f / closing : 1;
	add(syl.vowel, 0, 0, 1, std::max(0.03f, whole - closing * squeeze));
	for (int i = 0; i < after; ++i)
		add(syl.coda[size_t(i)], i ? syl.coda[size_t(i - 1)] : syl.vowel, i + 1 < after ? syl.coda[size_t(i + 1)] : uint8_t(0), pace_of(after) * squeeze, 0);
	if (!m_sounding) {
		/* From silence: the mouth there already, and the pitch. */
		m_now = m_sounds[0];
		m_now.voiced = m_now.breath = m_now.hiss = 0;
		m_pitch = note.note;
	}
	m_left = m_count ? m_sounds[0].seconds : 0;
	m_sounding = m_count > 0;
	m_note = note.note;
	m_up[0] = note.up[0];
	m_up[1] = note.up[1];
	m_velocity = std::clamp(note.velocity, 0.0f, 1.0f);
	m_talk = std::clamp(note.talk, 0.0f, 1.0f);
	m_stressed = syl.stressed;
	m_asks = syl.asks;
	m_ends = syl.ends_line;
	m_since = 0;
	m_vowel_at = std::min(lead, own);
	m_lasts = whole;
}

/* Let go: what is left of it dropped, and a short fade. */
void snurra_voice_synth::hush() {
	m_at = m_count;
	m_left = 0;
}

void snurra_voice_synth::render_add(float *out, int frames, int rate, const snurra_voice_sound &sound) {
	if (!m_sounding || rate <= 0) return;
	const snurra_voice_kind &kind = snurra_voice_kind_at(sound.kind);
	const float robot = std::clamp(sound.robot, 0.0f, 1.0f), r = float(rate);
	const float size = kind.size * std::pow(1.35f, std::clamp(sound.size, -1.0f, 1.0f));
	const float saw = std::max(kind.saw, robot);
	const float breath = std::clamp(kind.breath + sound.breath * 0.8f, 0.0f, 1.0f);
	const float shake = kind.shake * (1 - robot);
	const float frame_ms = std::max(kind.frame_ms, robot * 22);
	const float tilt_hz = kind.tilt_hz * std::pow(4.0f, std::clamp(sound.bright, 0.0f, 1.0f) * 2 - 1);
	const float tilt = 1 - std::exp(-TAU * std::min(tilt_hz, r * 0.4f) / r);
	const float glide_s = (1 - robot) * sound.glide * sound.glide * 0.2f + 0.002f;
	constexpr int STEP = 32;
	const float step_s = STEP / r;
	const int parts = std::min(PARTS, 3 * kind.together);
	for (int i = 0; i < frames;) {
		if (m_fresh <= 0) {
			m_fresh = STEP;
			/* ---- what the mouth is to do now ---- */
			m_since += double(step_s);
			m_left -= step_s;
			while (m_at < m_count && m_left <= 0) {
				++m_at;
				if (m_at < m_count) m_left += m_sounds[size_t(m_at)].seconds;
			}
			sound_t to = m_at < m_count ? m_sounds[size_t(m_at)] : m_now;
			if (m_at >= m_count) to.voiced = to.breath = to.hiss = 0;
			auto ease = [step_s](float &now, float wanted, float ms) { now += (wanted - now) * (1 - std::exp(-step_s * 1000 / ms)); };
			/* Its places by steps, where it is a machine. */
			m_frame += double(step_s) * 1000;
			if (frame_ms <= 0 || m_frame >= double(frame_ms)) {
				const float ms = std::max(1.0f, to.ease_ms * (1 - 0.6f * robot));
				const float turns = frame_ms > 0 ? float(m_frame) / (step_s * 1000) : 1;
				ease(m_now.f1, to.f1, ms / turns);
				ease(m_now.f2, to.f2, ms / turns);
				ease(m_now.f3, to.f3, ms / turns);
				ease(m_now.wide, to.wide, ms / turns);
				m_frame = 0;
			}
			const float fast = to.snap ? 0.4f : 4.0f;
			ease(m_now.voiced, to.voiced, m_at >= m_count ? 12.0f : fast * 1.6f);
			ease(m_now.breath, to.breath, fast);
			ease(m_now.hiss, to.hiss, fast);
			if (to.hiss > 0.01f) {
				m_now.hiss_hz = to.hiss_hz;
				m_now.hiss_wide = to.hiss_wide;
			}
			/* ---- the pitch ---- */
			float wanted = m_note;
			const float into = float((m_since - m_vowel_at) / std::max(0.05, m_lasts));
			if (m_talk > 0 && into > -0.5f) {
				/* As speech goes: up on what is leaned on, down through
				 * each, falling away at a line's end or rising in a
				 * question. */
				const float x = std::clamp(into, 0.0f, 1.0f);
				const float lean = m_stressed ? 2.6f * std::sin(std::min(1.0f, x * 1.4f) * TAU / 2) : 0.0f;
				const float ends = m_ends ? (m_asks ? 7.0f : -4.0f) * x * x : -1.0f * x;
				wanted += m_talk * (1 - robot) * (lean + ends);
			}
			ease(m_pitch, wanted, glide_s * 1000);
			/* It wavers once the note has been held a little. */
			m_vibrato += double(kind.vibrato_hz * step_s);
			m_vibrato -= std::floor(m_vibrato);
			const float held = std::clamp((float(m_since - m_vowel_at) - 0.18f) / 0.25f, 0.0f, 1.0f);
			const float wave = held * (1 - m_talk) * (1 - robot) * kind.vibrato * 2 * std::clamp(sound.vibrato, 0.0f, 1.0f) * std::sin(TAU * float(m_vibrato));
			m_drift += (noise() * 0.5f * (0.1f + shake) - m_drift) * 0.02f;
			/* ---- each part ---- */
			if (m_at >= m_count && m_now.voiced < 1e-3f && m_now.breath < 1e-3f && m_now.hiss < 1e-3f) {
				m_sounding = false;
				for (part_t &one : m_parts) {
					for (resonance_t &res : one.throat) res.y1 = res.y2 = 0;
					one.hiss.y1 = one.hiss.y2 = 0;
				}
				return;
			}
			for (int p = 0; p < parts; ++p) {
				part_t &part = m_parts[size_t(p)];
				const int line = p / kind.together, twin = p % kind.together;
				const float up = line == 0 ? 0 : m_up[line - 1];
				if (line == 0 || up > 0) part.offset = up;
				part.wanted = line == 0 ? 1.0f : up > 0 ? 0.75f : 0.0f;
				part.wanted /= std::sqrt(float(kind.together));
				part.gain += (part.wanted - part.gain) * 0.05f;
				const float spread = parts > 1 ? float(p) / float(parts - 1) * 2 - 1 : 0;
				part.pan = (line > 0 || kind.together > 1) ? spread * std::clamp(sound.width, 0.0f, 1.0f) : 0;
				const float apart = kind.together > 1 ? kind.detune * (float(twin) - 0.5f * float(kind.together - 1)) : 0;
				const float hz = 440 * std::pow(2.0f, (m_pitch + part.offset + wave + m_drift + apart - 69) / 12);
				part.jitter = hz;
				/* Twice the pulses are no louder a voice. */
				part.even = (0.30f - 0.06f * saw) * std::pow(130 / std::max(60.0f, hz), 0.45f);
				if (part.gain < 1e-3f) continue;
				/* Each twin's throat a little its own. */
				const float own = size * (1 + 0.025f * (float(twin) - 0.5f * float(kind.together - 1)));
				/* A resonance is not let under the voice's own pitch: sung
				 * high, a mouth opens. */
				const float f1 = std::max(m_now.f1 * own, hz * 1.02f);
				part.throat[0].set(f1, 70 * m_now.wide, r);
				part.throat[1].set(m_now.f2 * own, 95 * m_now.wide, r);
				part.throat[2].set(m_now.f3 * own, 150 * m_now.wide, r);
				part.throat[3].set(3350 * own, 260, r);
				part.throat[4].set(4100 * own, 330, r);
				part.hiss.set(m_now.hiss_hz * (1 + (size - 1) * 0.4f), m_now.hiss_wide, r);
			}
		}
		const int n = std::min(frames - i, m_fresh);
		m_fresh -= n;
		const float level = std::clamp(sound.level, 0.0f, 1.0f) * m_velocity;
		for (int k = 0; k < n; ++k) {
			float left = 0, right = 0;
			const float wind = noise(), hiss = noise();
			float ring = 1;
			if (kind.ring_hz > 0) {
				m_ring += double(kind.ring_hz / r);
				m_ring -= std::floor(m_ring);
				ring = 0.35f + 0.9f * std::sin(TAU * float(m_ring));
			}
			for (int p = 0; p < parts; ++p) {
				part_t &part = m_parts[size_t(p)];
				if (part.gain < 1e-3f) continue;
				const float by = part.jitter / r;
				part.phase += double(by);
				if (part.phase >= 1) {
					part.phase -= 1;
					/* Each pulse a little its own, in time and strength. */
					part.phase += double(noise() * shake * 0.02f + 1);
					part.phase -= std::floor(part.phase);
					part.shimmer = 1 + noise() * shake * 0.25f;
				}
				const float x = float(part.phase);
				/* The folds' flow, as it changes (Rosenberg's, KLGLOTT88). */
				const float q = x / kind.open;
				const float folds = q < 1 ? (2 * q - 3 * q * q) * 1.6f : 0.0f;
				/* A saw, its jump rounded over a sample either side. */
				float edge = 2 * x - 1;
				if (x < by) {
					const float t = x / by;
					edge -= t + t - t * t - 1;
				} else if (x > 1 - by) {
					const float t = (x - 1) / by;
					edge -= t * t + t + t + 1;
				}
				const float pulse = (folds * (1 - saw) - edge * 0.55f * saw) * part.shimmer;
				const float open = q < 1 ? 1.0f : 0.35f;
				float source = kind.whispers ? 0 : pulse * m_now.voiced * (1 - 0.5f * breath);
				part.tilt += (source - part.tilt) * tilt;
				source = part.tilt + wind * (m_now.breath * 0.35f + m_now.voiced * (kind.whispers ? 0.5f : breath * 0.28f * open));
				float y = source;
				for (resonance_t &res : part.throat) y = res.run(y);
				y = y * part.even + part.hiss.run(hiss * m_now.hiss) * 0.9f * (p < kind.together ? 1 : 0.2f);
				y *= ring;
				if (kind.crush_hz > 0) {
					part.hold += kind.crush_hz / r;
					if (part.hold >= 1) {
						part.hold -= 1;
						part.held = std::round(y * 48) / 48;
					}
					y = part.held;
				}
				if (kind.narrow) {
					/* 400 Hz to 3 kHz. */
					part.band[0] += (y - part.band[0]) * (TAU * 400 / r);
					y -= part.band[0];
					part.band[1] += (y - part.band[1]) * std::min(0.9f, TAU * 3000 / r);
					y = part.band[1] * 1.5f;
				}
				y *= part.gain;
				left += y * (1 - std::max(0.0f, part.pan));
				right += y * (1 + std::min(0.0f, part.pan));
			}
			/* Held under full scale softly, as a mouth's loudest vowel is
			 * some ten dB over its quietest. */
			out[2 * (i + k)] += std::tanh(left * 1.4f) * 0.75f * level;
			out[2 * (i + k) + 1] += std::tanh(right * 1.4f) * 0.75f * level;
		}
		i += n;
	}
}
