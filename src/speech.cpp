#include "snurra/speech.h"

#include <QFileInfo>
#include <QHash>
#include <QLoggingCategory>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>

#include <algorithm>
#include <cstring>
#include <functional>

Q_LOGGING_CATEGORY(speech_log, "snurra.speech", QtInfoMsg)

namespace {
#include "speech_rules.inc"   /* RULES, WORDS */

const char *const NAMES[SNURRA_PHONES] = { "",  "AA", "AE", "AH", "AO", "AX", "EH", "ER", "IH", "IY", "UH", "UW", "AW", "AY", "EY", "OW", "OY", "B", "D", "G", "P",
	                                   "T", "K",  "CH", "JH", "F",  "V",  "TH", "DH", "S",  "Z",  "SH", "ZH", "HH", "M",  "N",  "NG", "L",  "R", "W", "Y" };

bool is_vowel(char c) { return c && std::strchr("AEIOUY", c); }
bool is_consonant(char c) { return c >= 'A' && c <= 'Z' && !is_vowel(c); }

/* The letters left of a match, right to left, against a rule's left side;
 * and those right of it. The classes are the report's: # a vowel or more,
 * : any consonants, ^ one, . a voiced one, + E I or Y, % a suffix, & a
 * sibilant, @ one after which a long U is OO. */
bool left_fits(const std::string &word, int at, const std::string &pattern) {
	int w = at - 1;
	for (int p = int(pattern.size()) - 1; p >= 0; --p) {
		const char c = w >= 0 ? word[size_t(w)] : ' ';
		switch (pattern[size_t(p)]) {
		case '#':
			if (!is_vowel(c)) return false;
			while (w >= 0 && is_vowel(word[size_t(w)])) --w;
			break;
		case ':':
			while (w >= 0 && is_consonant(word[size_t(w)])) --w;
			break;
		case '^':
			if (!is_consonant(c)) return false;
			--w;
			break;
		case '.':
			if (!std::strchr("BDVGJLMNRWZ", c)) return false;
			--w;
			break;
		case '+':
			if (!std::strchr("EIY", c)) return false;
			--w;
			break;
		case '&':
			if (c == 'H' && w > 0 && std::strchr("CS", word[size_t(w - 1)])) w -= 2;
			else if (std::strchr("SCGZXJ", c)) --w;
			else return false;
			break;
		case '@':
			if (c == 'H' && w > 0 && std::strchr("TCS", word[size_t(w - 1)])) w -= 2;
			else if (std::strchr("TSRDLZNJ", c)) --w;
			else return false;
			break;
		case ' ':
			if (w >= 0) return false;
			break;
		default:
			if (c != pattern[size_t(p)]) return false;
			--w;
		}
	}
	return true;
}

bool right_fits(const std::string &word, int at, const std::string &pattern) {
	const int size = int(word.size());
	int w = at;
	for (char want : pattern) {
		const char c = w < size ? word[size_t(w)] : ' ';
		switch (want) {
		case '#':
			if (!is_vowel(c)) return false;
			while (w < size && is_vowel(word[size_t(w)])) ++w;
			break;
		case ':':
			while (w < size && is_consonant(word[size_t(w)])) ++w;
			break;
		case '^':
			if (!is_consonant(c)) return false;
			++w;
			break;
		case '.':
			if (!std::strchr("BDVGJLMNRWZ", c)) return false;
			++w;
			break;
		case '+':
			if (!std::strchr("EIY", c)) return false;
			++w;
			break;
		case '%': {
			const std::string rest = word.substr(size_t(std::min(w, size)));
			bool any = false;
			for (const char *suffix : { "ER", "E", "ES", "ED", "ING", "ELY" }) any = any || rest == suffix;
			if (!any) return false;
			w = size;
			break;
		}
		case ' ':
			if (w < size) return false;
			break;
		default:
			if (c != want) return false;
			++w;
		}
	}
	return true;
}

std::vector<uint8_t> phones_in(const char *said) {
	std::vector<uint8_t> all;
	for (const QString &one : QString::fromLatin1(said).split(QLatin1Char(' '), Qt::SkipEmptyParts))
		if (const uint8_t phone = snurra_phone_named(one)) all.push_back(phone);
	return all;
}

const QHash<QByteArray, std::vector<uint8_t>> &known_words() {
	static const QHash<QByteArray, std::vector<uint8_t>> all = [] {
		QHash<QByteArray, std::vector<uint8_t>> made;
		for (const char *one : WORDS) {
			const QByteArray line(one);
			const int space = int(line.indexOf(' '));
			made.insert(line.left(space).toUpper(), phones_in(one + space));
		}
		return made;
	}();
	return all;
}

/* Whether a word may begin with these consonants. */
bool begins(const uint8_t *c, int count) {
	if (count <= 1) return count == 0 || c[0] != SNURRA_PH_NG;
	auto is = [](uint8_t phone, std::initializer_list<uint8_t> among) { return std::find(among.begin(), among.end(), phone) != among.end(); };
	if (count == 2) {
		if (c[0] == SNURRA_PH_S) return is(c[1], { SNURRA_PH_P, SNURRA_PH_T, SNURRA_PH_K, SNURRA_PH_M, SNURRA_PH_N, SNURRA_PH_L, SNURRA_PH_W });
		if (c[1] == SNURRA_PH_R) return is(c[0], { SNURRA_PH_B, SNURRA_PH_D, SNURRA_PH_G, SNURRA_PH_P, SNURRA_PH_T, SNURRA_PH_K, SNURRA_PH_F, SNURRA_PH_TH, SNURRA_PH_SH });
		if (c[1] == SNURRA_PH_L) return is(c[0], { SNURRA_PH_B, SNURRA_PH_G, SNURRA_PH_P, SNURRA_PH_K, SNURRA_PH_F });
		if (c[1] == SNURRA_PH_W) return is(c[0], { SNURRA_PH_T, SNURRA_PH_D, SNURRA_PH_K, SNURRA_PH_G });
		if (c[1] == SNURRA_PH_Y) return is(c[0], { SNURRA_PH_M, SNURRA_PH_F, SNURRA_PH_V, SNURRA_PH_K, SNURRA_PH_B, SNURRA_PH_P, SNURRA_PH_HH });
		return false;
	}
	return count == 3 && c[0] == SNURRA_PH_S && is(c[1], { SNURRA_PH_P, SNURRA_PH_T, SNURRA_PH_K }) && is(c[2], { SNURRA_PH_R, SNURRA_PH_L, SNURRA_PH_W, SNURRA_PH_Y })
	       && !(c[1] == SNURRA_PH_T && c[2] == SNURRA_PH_L);
}

QString number_said(int n) {
	static const char *const ONES[] = { "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve",
		                            "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen" };
	static const char *const TENS[] = { "", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety" };
	if (n < 20) return QString::fromLatin1(ONES[n]);
	if (n < 100) return QString::fromLatin1(TENS[n / 10]) + (n % 10 ? QLatin1Char(' ') + QString::fromLatin1(ONES[n % 10]) : QString());
	/* A year, as it is said: nineteen ninety nine. */
	if (n >= 1100 && n < 2000) return number_said(n / 100) + QLatin1Char(' ') + (n % 100 ? (n % 100 < 10 ? QStringLiteral("oh ") : QString()) + number_said(n % 100) : QStringLiteral("hundred"));
	if (n < 1000) return QString::fromLatin1(ONES[n / 100]) + QStringLiteral(" hundred") + (n % 100 ? QLatin1Char(' ') + number_said(n % 100) : QString());
	if (n < 1000000) return number_said(n / 1000) + QStringLiteral(" thousand") + (n % 1000 ? QLatin1Char(' ') + number_said(n % 1000) : QString());
	return QString();
}

/* Words nobody leans on. */
bool weak(const QString &word) {
	static const QStringList all{ "A", "THE", "AND", "OF", "TO", "IN", "ON", "AT", "IS", "IT", "AS", "FOR", "OR", "BUT", "MY", "YOUR", "WITH", "AM", "ARE", "BE", "CAN", "THAT", "FROM", "BY", "IF", "AN", "WAS" };
	return all.contains(word);
}
}

const char *snurra_phone_name(uint8_t phone) { return phone < SNURRA_PHONES ? NAMES[phone] : ""; }

uint8_t snurra_phone_named(const QString &name) {
	for (uint8_t i = 1; i < SNURRA_PHONES; ++i)
		if (name.compare(QLatin1String(NAMES[i]), Qt::CaseInsensitive) == 0) return i;
	return SNURRA_PH_NONE;
}

std::vector<uint8_t> snurra_word_phones(const QString &said) {
	const QByteArray asked = said.toUpper().toLatin1();
	const auto known = known_words().constFind(asked);
	if (known != known_words().constEnd()) return known.value();
	std::string word;
	for (char c : asked)
		if ((c >= 'A' && c <= 'Z') || c == '\'') word += c;
	std::vector<uint8_t> all;
	/* Letters that make no word are named: "TV", "KLF". */
	const bool spelt = word.size() >= 2 && word.size() <= 4 && std::none_of(word.begin(), word.end(), is_vowel);
	if (spelt || (word.size() == 1 && word != "A" && word != "I")) {
		static const char *const LETTERS[26] = { "EY", "B IY", "S IY", "D IY", "IY", "EH F", "JH IY", "EY CH", "AY", "JH EY", "K EY", "EH L", "EH M",
			                                 "EH N", "OW", "P IY", "K Y UW", "AA R", "EH S", "T IY", "Y UW", "V IY", "D AH B AX L Y UW", "EH K S", "W AY", "Z IY" };
		for (char c : word) {
			if (c == '\'') continue;
			for (uint8_t phone : phones_in(LETTERS[c - 'A'])) all.push_back(phone);
		}
		return all;
	}
	for (int at = 0; at < int(word.size());) {
		const char c = word[size_t(at)];
		int taken = 0;
		if (c >= 'A' && c <= 'Z')
			for (const char *const *rule = RULES[c - 'A']; *rule; ++rule) {
				const std::string text(*rule);
				const size_t open = text.find('['), shut = text.find(']'), is = text.find('=', shut);
				const std::string match = text.substr(open + 1, shut - open - 1);
				if (word.compare(size_t(at), match.size(), match) != 0) continue;
				if (!left_fits(word, at, text.substr(0, open)) || !right_fits(word, at + int(match.size()), text.substr(shut + 1, is - shut - 1))) continue;
				for (uint8_t phone : phones_in(text.c_str() + is + 1)) all.push_back(phone);
				taken = int(match.size());
				break;
			}
		at += std::max(1, taken);
	}
	/* One sound twice is one. */
	all.erase(std::unique(all.begin(), all.end(), [](uint8_t a, uint8_t b) { return a == b && !snurra_vowel(a); }), all.end());
	qCDebug(speech_log, "%s by the rules, %d sounds", asked.constData(), int(all.size()));
	return all;
}

std::vector<snurra_syllable> snurra_syllables_of(const std::vector<uint8_t> &phones, const QString &said, const std::vector<bool> *leaned) {
	std::vector<snurra_syllable> all;
	std::vector<uint8_t> waiting;   /* consonants since the last vowel */
	auto put = [](std::array<uint8_t, 4> &to, const uint8_t *from, int count) {
		for (int i = 0; i < std::min(4, count); ++i) to[size_t(i)] = from[i];
	};
	for (uint8_t phone : phones) {
		if (!snurra_vowel(phone)) {
			waiting.push_back(phone);
			continue;
		}
		snurra_syllable one;
		one.vowel = phone;
		int from = 0;
		if (!all.empty())
			while (!begins(waiting.data() + from, int(waiting.size()) - from)) ++from;
		if (!all.empty()) put(all.back().coda, waiting.data(), from);
		put(one.onset, waiting.data() + from, int(waiting.size()) - from);
		waiting.clear();
		all.push_back(one);
	}
	if (all.empty()) {
		if (waiting.empty()) return all;
		/* "Shh", "mmm": on a vowel that is hardly one. */
		snurra_syllable one;
		put(one.onset, waiting.data(), int(waiting.size()));
		all.push_back(one);
	} else put(all.back().coda, waiting.data(), int(waiting.size()));
	all.back().ends_word = true;
	const QString word = said.toUpper();
	/* Where it is known which are leaned on, those. */
	if (leaned && all.size() > 1 && leaned->size() == all.size() && std::count(leaned->begin(), leaned->end(), true) > 0) {
		for (size_t i = 0; i < all.size(); ++i) all[i].stressed = (*leaned)[i];
		return all;
	}
	/* The stress: a schwa has none; before -tion, -ic, -ity; past a
	 * prefix; else the first. */
	size_t at = 0;
	if (all.size() > 1) {
		if (word.endsWith(QLatin1String("TION")) || word.endsWith(QLatin1String("SION")) || word.endsWith(QLatin1String("IC"))) at = all.size() - 2;
		else if (word.endsWith(QLatin1String("ITY")) && all.size() > 2) at = all.size() - 3;
		else {
			for (const char *prefix : { "RE", "DE", "BE", "A", "EN", "EX", "SUR", "TO", "UN", "DIS", "CON", "COM" })
				if (word.startsWith(QLatin1String(prefix)) && all[1].vowel != SNURRA_PH_AX && all[1].vowel != SNURRA_PH_ER
				    && (all[0].vowel == SNURRA_PH_AX || all[0].vowel == SNURRA_PH_IH || (all.size() == 2 && all[0].vowel == SNURRA_PH_IY)))
					at = 1;
		}
		while (at + 1 < all.size() && all[at].vowel == SNURRA_PH_AX) ++at;
	}
	all[at].stressed = all.size() > 1 || !weak(word);
	return all;
}

namespace {
/* The lines, each word's syllables by `word_said`. */
std::vector<std::vector<snurra_syllable>> lines_of(const QString &text, const std::function<std::vector<snurra_syllable>(const QString &)> &word_said) {
	std::vector<std::vector<snurra_syllable>> lines;
	size_t count = 0;
	static const QRegularExpression ends(QStringLiteral("[/\\n\\r]+")), token(QStringLiteral("\\{[^}]*\\}|[0-9]+|[\\p{L}]+(?:'[\\p{L}]+)*|~+|\\?"));
	for (const QString &typed : text.split(ends, Qt::SkipEmptyParts)) {
		std::vector<snurra_syllable> line;
		bool asks = false;
		auto add = [&](const std::vector<snurra_syllable> &more) {
			for (const snurra_syllable &one : more)
				if (count < 255) {
					line.push_back(one);
					++count;
				}
		};
		for (auto found = token.globalMatch(QString(typed).replace(QChar(0x2019), QLatin1Char('\''))); found.hasNext();) {
			const QString one = found.next().captured();
			if (one.startsWith(QLatin1Char('{'))) {
				const QByteArray said = one.mid(1, one.size() - 2).toLatin1();
				add(snurra_syllables_of(phones_in(said.constData())));
			} else if (one[0].isDigit()) {
				const QString said = one.size() <= 6 ? number_said(one.toInt()) : QString();
				const QStringList words = said.isEmpty() ? one.split(QString(), Qt::SkipEmptyParts) : said.split(QLatin1Char(' '));
				for (const QString &word : words) {
					const QString name = word[0].isDigit() ? number_said(word.toInt()) : word;
					add(word_said(name));
				}
			} else if (one[0] == QLatin1Char('~')) {
				if (!line.empty()) line.back().holds = uint8_t(std::min<int>(15, line.back().holds + int(one.size())));
			} else if (one[0] == QLatin1Char('?')) asks = true;
			/* Another language's letters by their nearest English ones. */
			else {
				const QString plain = one.normalized(QString::NormalizationForm_D).remove(QRegularExpression(QStringLiteral("\\p{Mn}")));
				add(word_said(plain));
			}
		}
		if (line.empty()) continue;
		line.back().ends_line = true;
		for (snurra_syllable &one : line) one.asks = asks;
		lines.push_back(std::move(line));
	}
	return lines;
}

/* What espeak is asked for: not a word written out here, nor one nobody
 * leans on, which it says as though it stood alone. */
bool for_espeak(const QString &word) {
	const QString upper = word.toUpper();
	return !weak(upper) && !known_words().contains(upper.toLatin1());
}

QString espeak_program() {
	const QString asked = qEnvironmentVariable("SNURRA_ESPEAK");
	if (asked == QLatin1String("none")) return QString();
	if (!asked.isEmpty()) return QFileInfo(asked).isExecutable() ? asked : QString();
	for (const char *name : { "espeak-ng", "espeak" }) {
		const QString found = QStandardPaths::findExecutable(QLatin1String(name));
		if (!found.isEmpty()) return found;
	}
	return QString();
}

/* espeak's English sounds (its -x names) as ours, the longest first. */
struct espeak_sound_t {
	const char *name, *ours;
};
const espeak_sound_t ESPEAK[] = {
	{ "aI@", "AY ER" }, { "aI3", "AY ER" }, { "aU@", "AW ER" }, { "i@3", "IH R" },
	{ "A@", "AA R" }, { "O@", "AO R" }, { "o@", "AO R" }, { "e@", "EH R" }, { "i@", "IH R" }, { "U@", "UH R" },
	{ "3:", "ER" }, { "A:", "AA" }, { "O:", "AO" }, { "i:", "IY" }, { "u:", "UW" }, { "aU", "AW" }, { "aI", "AY" }, { "eI", "EY" }, { "oU", "OW" }, { "OI", "OY" },
	{ "@L", "AX L" }, { "@2", "AX" }, { "@5", "AX" }, { "@-", "AX" }, { "a#", "AX" }, { "I2", "IH" }, { "I#", "IH" },
	{ "tS", "CH" }, { "dZ", "JH" }, { "t#", "T" }, { "d#", "D" }, { "t2", "T" }, { "d2", "D" }, { "n-", "AX N" }, { "l-", "AX L" }, { "r-", "R" },
	{ "@", "AX" }, { "3", "ER" }, { "a", "AE" }, { "V", "AH" }, { "E", "EH" }, { "I", "IH" }, { "i", "IY" }, { "U", "UH" }, { "u", "UW" }, { "0", "AA" }, { "O", "AO" },
	{ "T", "TH" }, { "D", "DH" }, { "S", "SH" }, { "Z", "ZH" }, { "N", "NG" }, { "j", "Y" }, { "r", "R" }, { "?", "T" }, { "x", "K" },
	{ "p", "P" }, { "b", "B" }, { "t", "T" }, { "d", "D" }, { "k", "K" }, { "g", "G" }, { "f", "F" }, { "v", "V" }, { "s", "S" }, { "z", "Z" },
	{ "h", "HH" }, { "m", "M" }, { "n", "N" }, { "l", "L" }, { "w", "W" },
};

/* One line of `espeak -x --sep=_`: false where a sound is not known. */
bool read_espeak(const QString &line, snurra_word_said &said) {
	for (QString sound : line.split(QRegularExpression(QStringLiteral("[_ ]+")), Qt::SkipEmptyParts)) {
		bool leaned = false;
		while (!sound.isEmpty() && QStringLiteral("',%=").contains(sound[0])) {
			leaned = leaned || sound[0] == QLatin1Char('\'');
			sound.remove(0, 1);
		}
		if (sound.isEmpty() || sound == QLatin1String(":") || sound == QLatin1String(";") || sound == QLatin1String("!")) continue;
		const auto found = std::find_if(std::begin(ESPEAK), std::end(ESPEAK), [&sound](const espeak_sound_t &one) { return sound == QLatin1String(one.name); });
		if (found == std::end(ESPEAK)) {
			qCDebug(speech_log, "espeak's sound %s is not known here", qUtf8Printable(sound));
			return false;
		}
		bool first = true;
		for (uint8_t phone : phones_in(found->ours)) {
			/* Its r-coloured schwa before an r: one r. */
			if (phone == SNURRA_PH_R && !said.phones.empty() && said.phones.back() == SNURRA_PH_ER) continue;
			said.phones.push_back(phone);
			if (snurra_vowel(phone)) {
				said.leaned.push_back(leaned && first);
				first = false;
			}
		}
	}
	return !said.phones.empty();
}
}

std::vector<snurra_word_said> snurra_espeak_words(const QStringList &words) {
	const QString program = espeak_program();
	if (program.isEmpty() || words.isEmpty()) return {};
	QProcess espeak;
	espeak.start(program, { QStringLiteral("-q"), QStringLiteral("-x"), QStringLiteral("--sep=_"), QStringLiteral("-v"), QStringLiteral("en-us") });
	if (!espeak.waitForStarted(5000)) {
		qCWarning(speech_log, "espeak (%s) did not start: %s; the words are read by the rules", qUtf8Printable(program), qUtf8Printable(espeak.errorString()));
		return {};
	}
	/* A word a clause, so each is a line of its own. */
	espeak.write(words.join(QStringLiteral(",\n")).toUtf8() + ",\n");
	espeak.closeWriteChannel();
	if (!espeak.waitForFinished(10000) || espeak.exitStatus() != QProcess::NormalExit || espeak.exitCode() != 0) {
		espeak.kill();
		espeak.waitForFinished(1000);
		qCWarning(speech_log, "espeak (%s) failed or took over ten seconds for %d words; the words are read by the rules", qUtf8Printable(program), int(words.size()));
		return {};
	}
	const QStringList lines = QString::fromUtf8(espeak.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
	QStringList kept;
	for (const QString &line : lines)
		if (!line.trimmed().isEmpty()) kept << line.trimmed();
	if (kept.size() != words.size()) {
		qCWarning(speech_log, "espeak gave %d lines for %d words; the words are read by the rules", int(kept.size()), int(words.size()));
		return {};
	}
	std::vector<snurra_word_said> all(size_t(words.size()));
	int read = 0;
	for (qsizetype i = 0; i < words.size(); ++i) {
		if (read_espeak(kept[i], all[size_t(i)])) ++read;
		else all[size_t(i)] = {};
	}
	qCDebug(speech_log, "espeak read %d of %d words", read, int(words.size()));
	return all;
}

std::vector<std::vector<snurra_syllable>> snurra_speech_lines(const QString &text, bool by_espeak) {
	auto by_rules = [](const QString &word) { return snurra_syllables_of(snurra_word_phones(word), word); };
	if (!by_espeak) return lines_of(text, by_rules);
	QStringList wanted;
	lines_of(text, [&wanted](const QString &word) {
		if (for_espeak(word)) wanted << word;
		return std::vector<snurra_syllable>();
	});
	const std::vector<snurra_word_said> said = snurra_espeak_words(wanted);
	size_t next = 0;
	return lines_of(text, [&](const QString &word) {
		if (for_espeak(word) && next < said.size()) {
			const snurra_word_said &one = said[next++];
			if (!one.phones.empty()) return snurra_syllables_of(one.phones, word, &one.leaned);
		}
		return by_rules(word);
	});
}
