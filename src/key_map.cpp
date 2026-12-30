#include "snurra/key_map.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLoggingCategory>
#include <QPushButton>
#include <QPointer>
#include <QSettings>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

Q_LOGGING_CATEGORY(keys_log, "snurra.decks.keys", QtInfoMsg)

namespace {

const QString GROUP = QStringLiteral("keys/");

QSettings settings() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra"));
}

/* A deck's keys, by the hand it is under. */
struct hand {
	const char *play, *cue, *back, *forward, *loop_4, *halve, *twice, *listen, *kill;
	const char *pads[4];
	const char *clear[4];   /* the pads' keys with Shift, as they are typed */
	const char *sync, *loop_in, *loop_out, *loop, *slower, *faster, *bend_down, *bend_up, *load;
};

/*
 * Mixxx's keyboard map (its manual's "Keyboard mapping table"), the
 * best known of the six programs' and the one written as a whole for two
 * hands: deck 1 under the left, deck 2 under the right.
 */
const hand HANDS[2] = {
	{ "D", "F", "A", "S", "Q", "W", "E", "T", "B", { "Z", "X", "C", "V" }, { "Shift+Z", "Shift+X", "Shift+C", "Shift+V" },
	  "1", "2", "3", "4", "F1", "F2", "F3", "F4", "Shift+Left" },
	{ "L", ";", "J", "K", "U", "I", "O", "Y", "N", { "M", ",", ".", "/" }, { "Shift+M", "Shift+<", "Shift+>", "Shift+?" },
	  "6", "7", "8", "9", "F5", "F6", "F7", "F8", "Shift+Right" },
};

QKeySequence key(const char *text, bool ctrl = false) {
	if (!text) return QKeySequence();
	return QKeySequence(QString::fromLatin1(ctrl ? "Ctrl+" : "") + QLatin1String(text), QKeySequence::PortableText);
}

}   // namespace

QList<snurra_key_action> snurra_key_map::built_in(int decks) {
	QList<snurra_key_action> all;
	auto add = [&](const QString &control, const QKeySequence &sequence, bool repeats = false) {
		snurra_key_action one;
		one.control = control;
		one.key = sequence;
		one.repeats = repeats;
		all.append(one);
	};
	decks = std::clamp(decks, 1, 4);
	for (int deck = 0; deck < decks; ++deck) {
		const hand &h = HANDS[deck % 2];
		/* Decks 3 and 4: the same hand with Ctrl -- on the letters only,
		 * since Ctrl with a digit is the browser's view and with an F
		 * key a desktop's. */
		const bool ctrl = deck >= 2;
		const bool all_keys = deck < 2;
		const QString slot = QStringLiteral("ch_%1_").arg(deck + 1);
		add(slot + QStringLiteral("play"), key(h.play, ctrl));
		add(slot + QStringLiteral("cue"), key(h.cue, ctrl));
		add(slot + QStringLiteral("sync"), all_keys ? key(h.sync) : QKeySequence());
		add(slot + QStringLiteral("tempo_down"), all_keys ? key(h.slower) : QKeySequence(), true);
		add(slot + QStringLiteral("tempo_up"), all_keys ? key(h.faster) : QKeySequence(), true);
		add(slot + QStringLiteral("tempo_down_small"), all_keys ? QKeySequence(QStringLiteral("Shift+") + QLatin1String(h.slower)) : QKeySequence(), true);
		add(slot + QStringLiteral("tempo_up_small"), all_keys ? QKeySequence(QStringLiteral("Shift+") + QLatin1String(h.faster)) : QKeySequence(), true);
		add(slot + QStringLiteral("bend_down"), all_keys ? key(h.bend_down) : QKeySequence());
		add(slot + QStringLiteral("bend_up"), all_keys ? key(h.bend_up) : QKeySequence());
		add(slot + QStringLiteral("load"), key(h.load, ctrl));
		for (int pad = 0; pad < 8; ++pad)
			add(slot + QStringLiteral("hotcue_%1").arg(pad + 1), pad < 4 ? key(h.pads[pad], ctrl) : QKeySequence());
		for (int pad = 0; pad < 8; ++pad)
			add(slot + QStringLiteral("hotcue_%1_clear").arg(pad + 1), pad < 4 ? key(h.clear[pad], ctrl) : QKeySequence());
		add(slot + QStringLiteral("loop_in"), all_keys ? key(h.loop_in) : QKeySequence());
		add(slot + QStringLiteral("loop_out"), all_keys ? key(h.loop_out) : QKeySequence());
		add(slot + QStringLiteral("loop"), all_keys ? key(h.loop) : QKeySequence());
		add(slot + QStringLiteral("loop_size_2"), key(h.loop_4, ctrl));
		add(slot + QStringLiteral("loop_halve"), key(h.halve, ctrl));
		add(slot + QStringLiteral("loop_double"), key(h.twice, ctrl));
		add(slot + QStringLiteral("jump_back"), key(h.back, ctrl), true);
		add(slot + QStringLiteral("jump_forward"), key(h.forward, ctrl), true);
		add(slot + QStringLiteral("listen"), key(h.listen, ctrl));
		add(slot + QStringLiteral("eq_low_kill"), key(h.kill, ctrl));
	}
	/* Mixxx's G and H, a tenth of the way a press, Shift a hundredth; and
	 * the middle, which Mixxx has no key for. */
	add(QStringLiteral("crossfader_left"), QKeySequence(QStringLiteral("G")), true);
	add(QStringLiteral("crossfader_right"), QKeySequence(QStringLiteral("H")), true);
	add(QStringLiteral("crossfader_left_small"), QKeySequence(QStringLiteral("Shift+G")), true);
	add(QStringLiteral("crossfader_right_small"), QKeySequence(QStringLiteral("Shift+H")), true);
	add(QStringLiteral("crossfader_centre"), QKeySequence(QStringLiteral("Ctrl+G")));
	/* The whole mix wound, as a player's arrows wind its file: every deck
	 * that plays together, or the set unfolded on them. */
	add(QStringLiteral("mix_back"), QKeySequence(Qt::Key_Left), true);
	add(QStringLiteral("mix_forward"), QKeySequence(Qt::Key_Right), true);
	add(QStringLiteral("mix_back_large"), QKeySequence(Qt::Key_Down), true);
	add(QStringLiteral("mix_forward_large"), QKeySequence(Qt::Key_Up), true);
	add(QStringLiteral("mix_back_far"), QKeySequence(Qt::Key_PageDown), true);
	add(QStringLiteral("mix_forward_far"), QKeySequence(Qt::Key_PageUp), true);
	return all;
}

snurra_key_map::snurra_key_map(QList<snurra_key_action> defaults) : m_actions(std::move(defaults)) {
	load();
}

void snurra_key_map::load() {
	m_chosen.clear();
	QSettings kept = settings();
	/* A key learned on a control the build gives none (key_lock, a stem's
	 * pad): an action of its own, after the build's. */
	kept.beginGroup(GROUP.chopped(1));
	const QStringList named = kept.childKeys();
	kept.endGroup();
	for (const QString &control : named) {
		bool known = false;
		for (const snurra_key_action &one : m_actions) known = known || one.control == control;
		if (known) continue;
		snurra_key_action learned;
		learned.control = control;
		m_actions.append(learned);
	}
	for (const snurra_key_action &one : m_actions) {
		const QString name = GROUP + one.control;
		if (!kept.contains(name)) continue;
		const QString text = kept.value(name).toString();
		const QKeySequence chosen(text, QKeySequence::PortableText);
		if (!text.isEmpty() && chosen.isEmpty()) {
			qCWarning(keys_log, "the key \"%s\" chosen for %s is no key: the build's (%s) kept", qPrintable(text), qPrintable(one.control),
			          qPrintable(one.key.toString(QKeySequence::PortableText)));
			continue;
		}
		m_chosen.insert(one.control, chosen);
	}
	qCDebug(keys_log, "%d of the decks' %d keys chosen by the person, the rest the build's", int(m_chosen.size()), int(m_actions.size()));
}

QKeySequence snurra_key_map::key_of(const QString &control) const {
	const auto chosen = m_chosen.constFind(control);
	if (chosen != m_chosen.constEnd()) return *chosen;
	for (const snurra_key_action &one : m_actions)
		if (one.control == control) return one.key;
	return QKeySequence();
}

bool snurra_key_map::repeats(const QString &control) const {
	for (const snurra_key_action &one : m_actions)
		if (one.control == control) return one.repeats;
	return false;
}

QString snurra_key_map::control_for(const QKeyCombination &pressed) const {
	auto find = [this](const QKeyCombination &combination) {
		for (const snurra_key_action &one : m_actions) {
			const QKeySequence now = key_of(one.control);
			if (now.count() == 1 && now[0] == combination) return one.control;
		}
		return QString();
	};
	const Qt::KeyboardModifiers modifiers = pressed.keyboardModifiers() & ~Qt::KeypadModifier;
	QString found = find(QKeyCombination(modifiers, pressed.key()));
	/* A symbol typed with Shift, bound without it. */
	const int typed = int(pressed.key());
	const bool symbol = typed > 0x20 && typed < 0x7f && !(typed >= Qt::Key_A && typed <= Qt::Key_Z);
	if (found.isEmpty() && (modifiers & Qt::ShiftModifier) && symbol)
		found = find(QKeyCombination(modifiers & ~Qt::ShiftModifier, pressed.key()));
	return found;
}

QString snurra_key_map::choose(const QString &control, const QKeySequence &sequence) {
	QSettings kept = settings();
	QString took;
	if (!sequence.isEmpty()) {
		for (const snurra_key_action &one : m_actions) {
			if (one.control == control || key_of(one.control) != sequence) continue;
			took = one.control;
			m_chosen.insert(one.control, QKeySequence());
			kept.setValue(GROUP + one.control, QString());
			qCInfo(keys_log, "%s gives up its key %s to %s: none, as chosen", qPrintable(one.control),
			       qPrintable(sequence.toString(QKeySequence::PortableText)), qPrintable(control));
		}
	}
	bool known = false;
	for (const snurra_key_action &one : m_actions) known = known || one.control == control;
	if (!known) {
		snurra_key_action learned;
		learned.control = control;
		m_actions.append(learned);
	}
	m_chosen.insert(control, sequence);
	kept.setValue(GROUP + control, sequence.toString(QKeySequence::PortableText));
	qCInfo(keys_log, "%s: the key %s chosen (the build's: %s)", qPrintable(control),
	       sequence.isEmpty() ? "none" : qPrintable(sequence.toString(QKeySequence::PortableText)),
	       qPrintable([&] {
		       for (const snurra_key_action &one : m_actions)
			       if (one.control == control) return one.key.isEmpty() ? QStringLiteral("none") : one.key.toString(QKeySequence::PortableText);
		       return QStringLiteral("no such action");
	       }()));
	return took;
}

void snurra_key_map::follow_build(const QString &control) {
	if (!m_chosen.remove(control)) return;
	settings().remove(GROUP + control);
	qCInfo(keys_log, "%s follows the build's key again: %s", qPrintable(control), qPrintable(key_of(control).toString(QKeySequence::PortableText)));
}

void snurra_key_map::restore_defaults() {
	qCInfo(keys_log, "the decks' keys back to the build's: %d choices forgotten", int(m_chosen.size()));
	m_chosen.clear();
	settings().remove(GROUP.chopped(1));
}

QString snurra_key_map::words_for(const QString &control) {
	QString what = control;
	QString deck;
	if (control.startsWith(QLatin1String("ch_"))) {
		deck = control.section(QLatin1Char('_'), 1, 1);
		what = control.section(QLatin1Char('_'), 2);
	}
	QString said;
	if (what.startsWith(QLatin1String("hotcue_"))) {
		const QString pad = what.section(QLatin1Char('_'), 1, 1);
		said = what.endsWith(QLatin1String("_clear")) ? tr("clear hot cue %1").arg(pad) : tr("hot cue %1").arg(pad);
	} else if (what == QLatin1String("play")) said = tr("play or pause");
	else if (what == QLatin1String("cue")) said = tr("cue");
	else if (what == QLatin1String("sync")) said = tr("sync");
	else if (what == QLatin1String("tempo_up")) said = tr("tempo up");
	else if (what == QLatin1String("tempo_down")) said = tr("tempo down");
	else if (what == QLatin1String("tempo_up_small")) said = tr("tempo up a little");
	else if (what == QLatin1String("tempo_down_small")) said = tr("tempo down a little");
	else if (what == QLatin1String("bend_up")) said = tr("nudge faster, held");
	else if (what == QLatin1String("bend_down")) said = tr("nudge slower, held");
	else if (what == QLatin1String("load")) said = tr("load the browser's tune");
	else if (what == QLatin1String("loop_in")) said = tr("loop in");
	else if (what == QLatin1String("loop_out")) said = tr("loop out");
	else if (what == QLatin1String("loop")) said = tr("loop on or off");
	else if (what == QLatin1String("loop_size_2")) said = tr("4-beat loop");
	else if (what == QLatin1String("loop_halve")) said = tr("halve the loop");
	else if (what == QLatin1String("loop_double")) said = tr("double the loop");
	else if (what == QLatin1String("jump_back")) said = tr("jump back");
	else if (what == QLatin1String("jump_forward")) said = tr("jump forward");
	else if (what == QLatin1String("listen")) said = tr("headphones");
	else if (what == QLatin1String("eq_low_kill")) said = tr("kill the lows");
	else if (what == QLatin1String("crossfader_left")) said = tr("Crossfader left");
	else if (what == QLatin1String("crossfader_right")) said = tr("Crossfader right");
	else if (what == QLatin1String("crossfader_left_small")) said = tr("Crossfader a little left");
	else if (what == QLatin1String("crossfader_right_small")) said = tr("Crossfader a little right");
	else if (what == QLatin1String("crossfader_centre")) said = tr("Crossfader to the middle");
	else if (what == QLatin1String("mix_back")) said = tr("The mix back");
	else if (what == QLatin1String("mix_forward")) said = tr("The mix forward");
	else if (what == QLatin1String("mix_back_large")) said = tr("The mix back, four times as far");
	else if (what == QLatin1String("mix_forward_large")) said = tr("The mix forward, four times as far");
	else if (what == QLatin1String("mix_back_far")) said = tr("The mix back 10 minutes");
	else if (what == QLatin1String("mix_forward_far")) said = tr("The mix forward 10 minutes");
	else said = what;
	return deck.isEmpty() ? said : tr("Deck %1: %2").arg(deck, said);
}

snurra_key_dialog::snurra_key_dialog(snurra_key_map *keys, QWidget *parent) : QDialog(parent), m_keys(keys) {
	setObjectName(QStringLiteral("snurra-keys"));
	setWindowTitle(tr("The decks' keys"));
	QVBoxLayout *column = new QVBoxLayout(this);
	QLabel *said = new QLabel(tr("Click a key and press another to change it; the clear button leaves an action without one. "
	                             "Keys pressed in a text field are the field's."),
	                          this);
	said->setWordWrap(true);
	column->addWidget(said);
	m_table = new QTableWidget(this);
	m_table->setColumnCount(3);
	m_table->setHorizontalHeaderLabels({ tr("Action"), tr("Key"), QString() });
	m_table->verticalHeader()->hide();
	m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_table->setSelectionMode(QAbstractItemView::NoSelection);
	column->addWidget(m_table);
	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::RestoreDefaults | QDialogButtonBox::Close, this);
	connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, [this] {
		m_keys->restore_defaults();
		fill();
		emit changed();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	column->addWidget(buttons);
	resize(520, 600);
	fill();
}

void snurra_key_dialog::fill() {
	const QList<snurra_key_action> &actions = m_keys->actions();
	m_table->setRowCount(int(actions.size()));
	for (int row = 0; row < actions.size(); ++row) {
		const QString control = actions.at(row).control;
		QTableWidgetItem *name = new QTableWidgetItem(snurra_key_map::words_for(control));
		name->setFlags(Qt::ItemIsEnabled);
		name->setToolTip(control);
		m_table->setItem(row, 0, name);
		QKeySequenceEdit *edit = new QKeySequenceEdit(m_keys->key_of(control), m_table);
		edit->setObjectName(QStringLiteral("snurra-key-") + control);
		edit->setMaximumSequenceLength(1);
		edit->setClearButtonEnabled(true);
		m_table->setCellWidget(row, 1, edit);
		QToolButton *build = new QToolButton(m_table);
		build->setText(tr("default"));
		build->setToolTip(tr("Back to the build's key: %1").arg(actions.at(row).key.isEmpty() ? tr("none") : actions.at(row).key.toString(QKeySequence::NativeText)));
		build->setEnabled(m_keys->chosen(control));
		m_table->setCellWidget(row, 2, build);
		connect(build, &QToolButton::clicked, this, [this, control] {
			m_keys->follow_build(control);
			QTimer::singleShot(0, this, [this] { fill(); });
			emit changed();
		});
		/* Written when it differs from what the row shows: filled in, the
		 * row writes nothing. */
		connect(edit, &QKeySequenceEdit::keySequenceChanged, this, [this, control](const QKeySequence &sequence) {
			if (sequence == m_keys->key_of(control)) return;
			m_keys->choose(control, sequence);
			/* Another row may have given its key up: shown, once this
			 * edit has finished with its signal. */
			QTimer::singleShot(0, this, [this] { fill(); });
			emit changed();
		});
	}
	m_table->resizeColumnToContents(1);
	m_table->resizeColumnToContents(2);
}
