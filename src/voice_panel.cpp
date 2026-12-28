#include "snurra/voice_panel.h"

#include <QComboBox>
#include <QLineEdit>
#include <QPainter>
#include <QSettings>
#include <QTimer>
#include <QToolButton>

#include "snurra/controls.h"
#include "snurra/motion.h"

#include <cmath>

namespace {
struct about_t {
	const char *name;
	const char *caption;
	const char *says;
	int least, most;
	bool sound;
};
const about_t ABOUT[] = {
	{ "sing", QT_TRANSLATE_NOOP("snurra_voice_panel", "sing"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Sing: left, it talks; a third of the way, it chants on one note; right, it sings a tune of the chords"), 0, 100, false },
	{ "busy", QT_TRANSLATE_NOOP("snurra_voice_panel", "busy"), QT_TRANSLATE_NOOP("snurra_voice_panel", "How busy: left, some three syllables a bar; right, one on nearly every sixteenth"), 0, 100, false },
	{ "push", QT_TRANSLATE_NOOP("snurra_voice_panel", "push"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Push: left, between the beats; right, on them"), -100, 100, false },
	{ "space", QT_TRANSLATE_NOOP("snurra_voice_panel", "space"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Space: bars of rest after each line, none to eight; all the way right, it speaks only when SAY is pressed"), 0, 100, false },
	{ "length", QT_TRANSLATE_NOOP("snurra_voice_panel", "length"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Length: left, each syllable short; right, held to the next"), 0, 100, false },
	{ "memory", QT_TRANSLATE_NOOP("snurra_voice_panel", "memory"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Memory: left, another rhythm and tune each time a line comes round; right, the same"), 0, 100, false },
	{ "parts", QT_TRANSLATE_NOOP("snurra_voice_panel", "parts"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Parts: left, one voice; then a second over it in the chord; right, a third"), 0, 100, false },
	{ "pitch", QT_TRANSLATE_NOOP("snurra_voice_panel", "pitch"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Pitch: lower or higher than the voice's own, up to an octave"), -12, 12, true },
	{ "robot", QT_TRANSLATE_NOOP("snurra_voice_panel", "robot"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Robot: left, as alive as the voice is; right, a machine"), 0, 100, true },
	{ "size", QT_TRANSLATE_NOOP("snurra_voice_panel", "size"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Size: left, a larger body; right, a smaller one; the pitch stays"), -100, 100, true },
	{ "breath", QT_TRANSLATE_NOOP("snurra_voice_panel", "breath"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Breath: how much air is in it"), 0, 100, true },
	{ "vibrato", QT_TRANSLATE_NOOP("snurra_voice_panel", "vibrato"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Vibrato: on a note held, none to twice the voice's own"), 0, 100, true },
	{ "glide", QT_TRANSLATE_NOOP("snurra_voice_panel", "glide"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Glide: left, from note to note at once; right, sliding"), 0, 100, true },
	{ "bright", QT_TRANSLATE_NOOP("snurra_voice_panel", "bright"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Bright: left, soft; right, sharp"), 0, 100, true },
	{ "width", QT_TRANSLATE_NOOP("snurra_voice_panel", "width"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Width: how far its parts stand apart, left to right"), 0, 100, true },
	{ "level", QT_TRANSLATE_NOOP("snurra_voice_panel", "level"), QT_TRANSLATE_NOOP("snurra_voice_panel", "Level"), 0, 100, true },
};

/* A parameter by its knob's name; "pitch", the one counted in semitones,
 * apart. */
float *param_of(snurra_voice_params &p, const QByteArray &n) {
	return n == "sing" ? &p.sing : n == "busy" ? &p.busy : n == "push" ? &p.push : n == "space" ? &p.space : n == "length" ? &p.length : n == "memory" ? &p.memory
	       : n == "parts" ? &p.parts : n == "robot" ? &p.sound.robot : n == "size" ? &p.sound.size : n == "breath" ? &p.sound.breath
	       : n == "vibrato" ? &p.sound.vibrato : n == "glide" ? &p.sound.glide : n == "bright" ? &p.sound.bright : n == "width" ? &p.sound.width : &p.sound.level;
}

std::vector<snurra_follower_panel::knob_spec> specs() {
	snurra_voice_params made;
	std::vector<snurra_follower_panel::knob_spec> all;
	for (const about_t &about : ABOUT)
		all.push_back({ about.name, snurra_voice_panel::tr(about.caption), snurra_voice_panel::tr(about.says), about.least, about.most,
		                qstrcmp(about.name, "pitch") == 0 ? made.pitch : int(std::lround(*param_of(made, about.name) * 100)), about.sound });
	return all;
}

snurra_follower_panel::words_t words() {
	return { snurra_voice_panel::tr("voice"), snurra_voice_panel::tr("Voice on"),
		     snurra_voice_panel::tr("A voice that says or sings what you write, on the beat of the deck heard most and to its chords"),
		     snurra_voice_panel::tr("Pressed on a bar's first beat: the voice's bars start there"), snurra_voice_panel::tr("words"), snurra_voice_panel::tr("sound") };
}

snurra_follower_panel::choice_spec voices() {
	snurra_follower_panel::choice_spec all{ "voice", snurra_voice_panel::tr("Voice: who says it, from a robot to a choir"), {} };
	for (int i = 0; i < SNURRA_VOICE_KINDS; ++i) all.items.push_back({ snurra_voice_kind_at(i).word, snurra_voice_panel::tr(snurra_voice_kind_at(i).caption) });
	/* After them, the people's voices installed: a name is a name. */
	for (const snurra_person_voice &one : snurra_person_voices()) all.items.push_back({ one.word.constData(), one.caption });
	return all;
}

/* Which place in the list a voice has. */
int place(const char *word) {
	for (int i = 0; i < SNURRA_VOICE_KINDS; ++i)
		if (qstrcmp(snurra_voice_kind_at(i).word, word) == 0) return i;
	return 0;
}

std::vector<snurra_follower_panel::style_spec> styles() {
	using panel = snurra_voice_panel;
	return {
		{ panel::tr("Robot chant"), { { "voice", place("robot") }, { "sing", 35 }, { "busy", 35 }, { "push", 60 }, { "length", 60 }, { "parts", 0 }, { "robot", 0 } } },
		{ panel::tr("Vocoder chords"), { { "voice", place("vocoder") }, { "sing", 60 }, { "busy", 25 }, { "push", 40 }, { "length", 100 }, { "robot", 0 } } },
		{ panel::tr("Talking"), { { "voice", place("man") }, { "sing", 0 }, { "busy", 55 }, { "push", 0 }, { "length", 85 }, { "parts", 0 }, { "robot", 0 } } },
		{ panel::tr("Rap"), { { "voice", place("deep") }, { "sing", 5 }, { "busy", 90 }, { "push", 10 }, { "length", 60 }, { "parts", 0 }, { "robot", 0 } } },
		{ panel::tr("Song"), { { "voice", place("woman") }, { "sing", 80 }, { "busy", 20 }, { "push", 30 }, { "length", 100 }, { "parts", 0 }, { "robot", 0 } } },
		{ panel::tr("House diva"), { { "voice", place("diva") }, { "sing", 100 }, { "busy", 10 }, { "push", 20 }, { "length", 100 }, { "parts", 40 }, { "robot", 0 } } },
		{ panel::tr("Off-beat stabs"), { { "voice", place("radio") }, { "sing", 35 }, { "busy", 10 }, { "push", -100 }, { "length", 10 }, { "parts", 0 } } },
		{ panel::tr("Choir"), { { "voice", place("choir") }, { "sing", 60 }, { "busy", 5 }, { "push", 50 }, { "length", 100 }, { "robot", 0 } } },
	};
}

QSettings settings() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")); }

/* Along the foot of the words, while a person's voice reads them. */
class making_t : public QWidget {
public:
	using QWidget::QWidget;

protected:
	void paintEvent(QPaintEvent *) override {
		QPainter painter(this);
		snurra_paint_loading(painter, rect(), -1, palette());
	}
};
}

snurra_voice_panel::snurra_voice_panel(std::function<snurra_voice_follower *()> follower, QWidget *parent, int number)
        : snurra_follower_panel("voice", number, words(), specs(), [follower] { return follower ? static_cast<snurra_follower *>(follower()) : nullptr; }, parent, voices(), styles()),
          m_follower(follower) {
	m_words = new QLineEdit;
	m_words->setObjectName(QStringLiteral("snurra-%1-text").arg(word()));
	m_words->setAccessibleName(tr("What it says"));
	m_words->setToolTip(tr("What it says: \"/\" between lines, \"~\" after a word to hold it longer, \"?\" for a question, and {HH AH L OW} for the sounds themselves where a name is read wrong"));
	m_words->setProperty("snurra-tip", m_words->toolTip());
	m_words->setPlaceholderText(tr("write what it says / line by line"));
	/* None kept, the build's own, and a line emptied is kept empty. */
	m_words->setText(settings().value(word() + QStringLiteral("/text"), tr("feel the music / move your body / all night long~")).toString());
	m_words->setMinimumWidth(fontMetrics().averageCharWidth() * 3);
	m_words->setMinimumHeight(m_words->sizeHint().height());
	auto *say = new QToolButton;
	say->setObjectName(QStringLiteral("snurra-%1-say").arg(word()));
	say->setText(tr("SAY"));
	say->setAccessibleName(tr("Say it now"));
	say->setToolTip(tr("From the next bar: the first line again; with SPACE all the way right, the next line, once"));
	connect(say, &QToolButton::pressed, this, [this, follower] {
		if (!on()) set_on(true);
		if (snurra_voice_follower *one = follower ? follower() : nullptr) one->say();
	});
	connect(m_words, &QLineEdit::textEdited, this, [this](const QString &said) { settings().setValue(word() + QStringLiteral("/text"), said); });
	/* Told once the line is done with, not at each letter. */
	connect(m_words, &QLineEdit::editingFinished, this, [this] { told_again(); });
	/* The list no wider than its words are: a folded phone's is 317. */
	if (QComboBox *voices = findChild<QComboBox *>(QStringLiteral("snurra-%1-voice").arg(word()))) {
		voices->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		voices->setMinimumContentsLength(4);
		voices->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	}
	add_row(m_words, { { "say", say } });
	m_making = new making_t(m_words);
	m_making->setObjectName(QStringLiteral("snurra-%1-making").arg(word()));
	m_making->setAttribute(Qt::WA_TransparentForMouseEvents);
	m_making->hide();
	auto *looks = new QTimer(this);
	looks->setInterval(100);
	connect(looks, &QTimer::timeout, this, &snurra_voice_panel::show_making);
	looks->start();
	/* A voice is read only for a follower on, with a deck playing
	 * (motion.h); and while a person's voice reads the words it moves,
	 * so the bar goes when the reading ends. */
	snurra_motion::shared().follow(looks);
	snurra_motion::shared().moves_while(this, [this] {
		if (choice() < SNURRA_VOICE_KINDS || !on() || !m_follower) return false;
		const snurra_voice_follower *one = m_follower();
		return one && one->on() && one->person_making();
	});
}

/* The bar while a person's voice reads the words; where it could not, the
 * words say why when pointed at. */
void snurra_voice_panel::show_making() {
	const bool person = choice() >= SNURRA_VOICE_KINDS;
	/* Asked only of a person's voice switched on: asking makes the
	 * follower, and with it a sound in the engine, which then never held
	 * its output with nothing loaded (project.md #front-still). */
	snurra_voice_follower *one = person && on() && m_follower ? m_follower() : nullptr;
	const bool making = person && one && one->on() && one->person_making();
	if (making) {
		m_making->setGeometry(m_words->rect());
		m_making->show();
		m_making->raise();
		m_making->update();
	} else m_making->hide();
	const QString failed = person && one ? one->person_failed() : QString();
	const QString tip = failed.isEmpty() ? m_words->property("snurra-tip").toString() : tr("The voice could not say this: %1").arg(failed);
	if (making) m_words->setToolTip(tr("The voice is reading the words: some seconds"));
	else if (m_words->toolTip() != tip) m_words->setToolTip(tip);
}

QString snurra_voice_panel::text() const { return m_words->text(); }

void snurra_voice_panel::set_text(const QString &text) {
	m_words->setText(text);
	settings().setValue(word() + QStringLiteral("/text"), text);
	told_again();
}

snurra_voice_params snurra_voice_panel::params() const {
	snurra_voice_params p;
	for (const about_t &about : ABOUT) {
		if (qstrcmp(about.name, "pitch") == 0) p.pitch = value(about.name);
		else *param_of(p, about.name) = float(value(about.name)) / 100.0f;
	}
	p.sound.kind = choice();
	if (p.sound.kind >= SNURRA_VOICE_KINDS) {
		const size_t person = size_t(p.sound.kind - SNURRA_VOICE_KINDS);
		if (person < snurra_person_voices().size()) p.person = snurra_person_voices()[person].word;
		p.sound.kind = place("man");
	}
	return p;
}

void snurra_voice_panel::apply(snurra_follower *follower) {
	auto *voice = static_cast<snurra_voice_follower *>(follower);
	voice->set_params(params());
	voice->set_text(m_words ? m_words->text() : QString());
}
