/*
 * The headroom's keeper (headroom.h), with stages that only pretend:
 * nothing here turns a real mixer or amplifier. Near full scale the first
 * stage with room goes up by whole steps and snurra's output down by as
 * much; the next stage when the first is at its ceiling; back down when
 * quiet, when the keeper ends, and after a run that never ended.
 */
#include <QtTest>

#include <cmath>
#include <memory>

#include "snurra/headroom.h"
#include "snurra/headroom_dialog.h"
#include "snurra/engine.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QLineEdit>

namespace {
struct pretend_t {
	double at_db = 0;       /* where it stands, from where it was left */
	double step = 1;
	double gives = 1;       /* of what is asked, what it does */
	int turns = 0;
};

class pretend_stage : public snurra_gain_stage {
public:
	pretend_stage(pretend_t &state, double ceiling) : m_state(state) { ceiling_db = ceiling; }
	QString name() const override { return QStringLiteral("pretend"); }
	bool ready() override { return true; }
	double step_db() const override { return m_state.step; }
	double turn(double db) override {
		const double done = std::round(db / m_state.step) * m_state.step * m_state.gives;
		m_state.at_db += done;
		++m_state.turns;
		return done;
	}

private:
	pretend_t &m_state;
};

double peak_at(double db) {
	return std::pow(10.0, db / 20);
}

void forget() {
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("headroom"));
}
} // namespace

class headroom_test : public QObject {
	Q_OBJECT
private slots:
	void init() { forget(); }
	void cleanup() { forget(); }
	void it_turns_the_first_stage_up_and_snurra_down_as_much();
	void a_stage_at_its_ceiling_hands_on_to_the_next();
	void it_gives_back_when_quiet_and_when_it_ends();
	void a_stage_left_turned_up_is_turned_down_at_the_next_start();
	void a_stage_short_of_what_was_asked_is_followed();
	void it_is_off_unless_the_person_says();
	void the_dialog_sets_it_up_and_remakes_the_keeper();
	void the_dialogs_buttons_stay_on_a_phone_with_many_stages();
};

void headroom_test::it_turns_the_first_stage_up_and_snurra_down_as_much() {
	snurra_headroom::measure_t heard;
	float gain = 1;
	pretend_t first, second;
	snurra_headroom keeper([&] { return heard; }, [&](float g) { gain = g; }, [] { return 0.0; });
	keeper.add_stage(QStringLiteral("one"), std::make_unique<pretend_stage>(first, 6));
	keeper.add_stage(QStringLiteral("two"), std::make_unique<pretend_stage>(second, 6));
	/* Well below: nothing. */
	heard.peak = float(peak_at(-10));
	keeper.tick(0.1);
	QCOMPARE(keeper.trim_db(), 0.0);
	/* The limiter taking 2 dB off a peak at -0.5: 1.5 dB over full scale,
	 * 5.5 over the aim of -4: six steps of the first. */
	heard.peak = float(peak_at(-0.5));
	heard.reduction = float(peak_at(-2));
	keeper.tick(0.1);
	QCOMPARE(keeper.trim_db(), -6.0);
	QTRY_COMPARE(first.at_db, 6.0);
	QCOMPARE(second.at_db, 0.0);
	QVERIFY(std::abs(gain - peak_at(-6)) < 1e-4);
	/* As loud in the room as before. */
	QCOMPARE(first.at_db + keeper.trim_db(), 0.0);
}

void headroom_test::a_stage_at_its_ceiling_hands_on_to_the_next() {
	snurra_headroom::measure_t heard;
	pretend_t first, second;
	second.step = 0.5;
	snurra_headroom keeper([&] { return heard; }, [](float) {}, [] { return 0.0; });
	keeper.add_stage(QStringLiteral("one"), std::make_unique<pretend_stage>(first, 2));
	keeper.add_stage(QStringLiteral("two"), std::make_unique<pretend_stage>(second, 3));
	heard.peak = float(peak_at(-0.5));   /* 3.5 over the aim */
	keeper.tick(0.1);
	QTRY_COMPARE(first.at_db, 2.0);
	/* Still near full: the first has no room left, the second takes it. */
	for (int i = 0; i < 20; ++i) keeper.tick(0.1);
	QTRY_COMPARE(second.at_db, 3.0);
	QCOMPARE(keeper.trim_db(), -5.0);
	/* Neither has room: nothing more, and snurra's output not lowered. */
	for (int i = 0; i < 20; ++i) keeper.tick(0.1);
	QCOMPARE(keeper.trim_db(), -5.0);
	QCOMPARE(first.at_db + second.at_db + keeper.trim_db(), 0.0);
}

void headroom_test::it_gives_back_when_quiet_and_when_it_ends() {
	snurra_headroom::measure_t heard;
	pretend_t first, second;
	{
		snurra_headroom keeper([&] { return heard; }, [](float) {}, [] { return 0.0; });
		keeper.set_levels(-1, -4, 5);
		keeper.add_stage(QStringLiteral("one"), std::make_unique<pretend_stage>(first, 4));
		keeper.add_stage(QStringLiteral("two"), std::make_unique<pretend_stage>(second, 4));
		heard.peak = float(peak_at(0));
		for (int i = 0; i < 30; ++i) keeper.tick(0.1);
		QTRY_COMPARE(first.at_db, 4.0);
		QTRY_COMPARE(second.at_db, 4.0);
		/* Quiet for its 5 s: the last turned up comes down 3 dB first, and
		 * snurra's output up once that is heard. */
		heard.peak = float(peak_at(-20));
		for (int i = 0; i < 52; ++i) keeper.tick(0.1);
		QCOMPARE(second.at_db, 1.0);
		QCOMPARE(first.at_db, 4.0);
		QTRY_COMPARE(keeper.trim_db(), -5.0);
		QVERIFY(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("headroom/raised/two")));
	}
	/* Ended: all of it back, nothing kept. */
	QCOMPARE(first.at_db, 0.0);
	QCOMPARE(second.at_db, 0.0);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("headroom/raised/one")));
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("headroom/raised/two")));
}

void headroom_test::a_stage_left_turned_up_is_turned_down_at_the_next_start() {
	/* A run that never ended left it 5 dB up. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("headroom/raised/amp"), 5.0);
	pretend_t amp;
	amp.at_db = 5;
	snurra_headroom keeper([] { return snurra_headroom::measure_t{}; }, [](float) {}, [] { return 0.0; });
	keeper.add_stage(QStringLiteral("amp"), std::make_unique<pretend_stage>(amp, 6));
	QCOMPARE(amp.at_db, 0.0);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("headroom/raised/amp")));
}

void headroom_test::a_stage_short_of_what_was_asked_is_followed() {
	/* It does half what it is asked: snurra's output follows what it did. */
	snurra_headroom::measure_t heard;
	pretend_t half;
	half.gives = 0.5;
	snurra_headroom keeper([&] { return heard; }, [](float) {}, [] { return 0.05; });
	keeper.add_stage(QStringLiteral("half"), std::make_unique<pretend_stage>(half, 6));
	heard.peak = float(peak_at(0));
	keeper.tick(0.1);
	QCOMPARE(keeper.trim_db(), -4.0);   /* at once, before the stage is heard */
	QCOMPARE(half.turns, 0);
	QTRY_COMPARE(half.turns, 1);
	QCOMPARE(half.at_db, 2.0);
	QCOMPARE(keeper.trim_db(), -2.0);
	QCOMPARE(keeper.raised_db(0), 2.0);
}

void headroom_test::it_is_off_unless_the_person_says() {
	QVERIFY(!snurra_headroom::from_settings(nullptr, nullptr, nullptr, nullptr));
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.setValue(QStringLiteral("headroom/on"), true);
	kept.beginWriteArray(QStringLiteral("headroom/stages"));
	kept.setArrayIndex(0);
	kept.setValue(QStringLiteral("kind"), QStringLiteral("command"));
	kept.setValue(QStringLiteral("up"), QStringLiteral("true {steps}"));
	kept.setValue(QStringLiteral("down"), QStringLiteral("true {steps}"));
	kept.setValue(QStringLiteral("step_db"), 1.5);
	kept.setArrayIndex(1);
	kept.setValue(QStringLiteral("kind"), QStringLiteral("nonsense"));
	kept.endArray();
	kept.sync();
	std::unique_ptr<snurra_headroom> keeper(snurra_headroom::from_settings([] { return snurra_headroom::measure_t{}; }, [](float) {},
	                                                                        [] { return 0.0; }, nullptr));
	QVERIFY(keeper);
	QCOMPARE(keeper->stages(), 1);
}

/* A command stage set in the dialog, headroom on: written, and the
 * engine's keeper made with it; read back as written; off again, no
 * keeper and no "on" kept. The commands are `true`: nothing is turned. */
void headroom_test::the_dialog_sets_it_up_and_remakes_the_keeper() {
	snurra_engine engine;
	QVERIFY(engine.findChildren<snurra_headroom *>().isEmpty());
	{
		snurra_headroom_dialog dialog(&engine);
		dialog.findChild<QCheckBox *>(QStringLiteral("snurra-headroom-on"))->setChecked(true);
		QWidget *stage = dialog.add_stage(QStringLiteral("command"));
		QVERIFY(stage);
		stage->findChild<QLineEdit *>(QStringLiteral("up"))->setText(QStringLiteral("true up {steps}"));
		stage->findChild<QLineEdit *>(QStringLiteral("down"))->setText(QStringLiteral("true down {steps}"));
		stage->findChild<QDoubleSpinBox *>(QStringLiteral("step_db"))->setValue(1.5);
		stage->findChild<QDoubleSpinBox *>(QStringLiteral("ceiling_db"))->setValue(9);
		QVERIFY(!dialog.add_stage(QStringLiteral("nonsense")));
		dialog.save();
	}
	QList<snurra_headroom *> keepers = engine.findChildren<snurra_headroom *>();
	QCOMPARE(keepers.size(), 1);
	QCOMPARE(keepers.first()->stages(), 1);
	{
		snurra_headroom_dialog again(&engine);
		QVERIFY(again.findChild<QCheckBox *>(QStringLiteral("snurra-headroom-on"))->isChecked());
		QCOMPARE(again.findChild<QLineEdit *>(QStringLiteral("up"))->text(), QStringLiteral("true up {steps}"));
		QCOMPARE(again.findChild<QDoubleSpinBox *>(QStringLiteral("ceiling_db"))->value(), 9.0);
		again.findChild<QCheckBox *>(QStringLiteral("snurra-headroom-on"))->setChecked(false);
		again.save();
	}
	QVERIFY(engine.findChildren<snurra_headroom *>().isEmpty());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("headroom/on")));

	/* Opened over what is kept and OK'd unchanged, it writes the same: a
	 * control's card and name apart, not its name for both; and what no
	 * field shows -- a command's latency, an id -- kept. */
	{
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.remove(QStringLiteral("headroom"));
		kept.beginWriteArray(QStringLiteral("headroom/stages"), 2);
		kept.setArrayIndex(0);
		kept.setValue(QStringLiteral("kind"), QStringLiteral("alsa"));
		kept.setValue(QStringLiteral("card"), QStringLiteral("NoSuchCard"));
		kept.setValue(QStringLiteral("control"), QStringLiteral("Master"));
		kept.setArrayIndex(1);
		kept.setValue(QStringLiteral("kind"), QStringLiteral("command"));
		kept.setValue(QStringLiteral("up"), QStringLiteral("true"));
		kept.setValue(QStringLiteral("down"), QStringLiteral("true"));
		kept.setValue(QStringLiteral("latency_s"), 0.4);
		kept.setValue(QStringLiteral("id"), QStringLiteral("amplifier"));
		kept.endArray();
		kept.sync();
	}
	{
		snurra_headroom_dialog unchanged(&engine);
		unchanged.save();
	}
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QCOMPARE(kept.beginReadArray(QStringLiteral("headroom/stages")), 2);
	kept.setArrayIndex(0);
	QCOMPARE(kept.value(QStringLiteral("card")).toString(), QStringLiteral("NoSuchCard"));
	QCOMPARE(kept.value(QStringLiteral("control")).toString(), QStringLiteral("Master"));
	kept.setArrayIndex(1);
	QCOMPARE(kept.value(QStringLiteral("latency_s")).toDouble(), 0.4);
	QCOMPARE(kept.value(QStringLiteral("id")).toString(), QStringLiteral("amplifier"));
	kept.endArray();
	kept.remove(QStringLiteral("headroom"));
}

/* Four stages on a phone's 360 x 640: the stages scroll, and OK and
 * Cancel stay inside the dialog -- without, its least height was all four,
 * taller than the screen. */
void headroom_test::the_dialogs_buttons_stay_on_a_phone_with_many_stages() {
	snurra_engine engine;
	snurra_headroom_dialog dialog(&engine);
	for (const char *kind : { "command", "command", "alsa", "command" }) QVERIFY(dialog.add_stage(QLatin1String(kind)));
	QVERIFY2(dialog.minimumSizeHint().height() <= 600, qPrintable(QString::number(dialog.minimumSizeHint().height())));
	dialog.resize(360, 600);
	dialog.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dialog));
	QVERIFY2(dialog.height() <= 600, qPrintable(QString::number(dialog.height())));
	QDialogButtonBox *buttons = dialog.findChild<QDialogButtonBox *>();
	QVERIFY(buttons);
	const QRect at(buttons->mapTo(&dialog, QPoint(0, 0)), buttons->size());
	QVERIFY2(dialog.rect().contains(at), qPrintable(QStringLiteral("OK and Cancel at %1,%2 %3x%4").arg(at.x()).arg(at.y()).arg(at.width()).arg(at.height())));
	/* OK is what Enter presses. */
	QVERIFY(buttons->button(QDialogButtonBox::Ok)->isDefault() || buttons->button(QDialogButtonBox::Ok)->autoDefault());
}

int run_headroom_tests(int argc, char **argv) {
	headroom_test test;
	return QTest::qExec(&test, argc, argv);
}

#include "headroom_test.moc"
