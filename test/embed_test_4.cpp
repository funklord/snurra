#include "embed_test.h"

/*
 * Each deck's side of the crossfader (project.md sec 3f, the layout's):
 * A and C left, B and D right by default, written nowhere. C clicked to
 * thru is out of the crossfader's reach -- full whichever way it goes --
 * and D clicked to left goes with A; both choices are kept and a deck view
 * made again has them; D clicked round to its default again forgets it.
 */
/*
 * A Traktor Kontrol S4 (traktor_s4.h; the holder, 2026-12-22): its input
 * events, as snd-usb-caiaq writes them, through a pipe in the device's
 * place. The crossfader, a channel's volume fader and EQ move the deck
 * view's at once, built in; a jog turns the deck it is beside.
 */
void embed_test::a_traktor_s4s_faders_and_jogs_move_the_decks() {
#if defined(CONFIG_SNURRA_DJ) && defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	/* A file, which a hand on the record turns (a generated tone it does not). */
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("s4.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(12 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = path;
		QVERIFY(dj.load(deck, media));
	}
	int ends[2];
	QVERIFY(::pipe(ends) == 0);
	auto close_writer = qScopeGuard([&ends] { ::close(ends[1]); });
	QVERIFY(dj.take_traktor_s4(ends[0]));
	auto send = [&ends](int type, int code, int value) {
		input_event event{};
		event.type = __u16(type);
		event.code = __u16(code);
		event.value = value;
		input_event sync{};
		sync.type = EV_SYN;
		QVERIFY(::write(ends[1], &event, sizeof event) == ssize_t(sizeof event));
		QVERIFY(::write(ends[1], &sync, sizeof sync) == ssize_t(sizeof sync));
	};
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	/* The crossfader, axis 7: all the way one way, then the other. */
	send(EV_ABS, ABS_HAT0X + 7, 0);
	QTRY_COMPARE_WITH_TIMEOUT(dj.crossfader(), -1.0, 2000);
	send(EV_ABS, ABS_HAT0X + 7, 0xfff);
	QTRY_COMPARE_WITH_TIMEOUT(dj.crossfader(), 1.0, 2000);
	/* Channel A's volume fader, axis 2, half way; its low EQ, axis 25,
	 * all the way down: killed. */
	send(EV_ABS, ABS_HAT0X + 2, 0x7ff);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->level() - 50) <= 1, 2000);
	send(EV_ABS, ABS_HAT0X + 25, 0);
	QTRY_VERIFY_WITH_TIMEOUT(a->state().eq.part_db(0) <= SNURRA_EQ_KILL, 2000);
	/* The left jog, axis 36: where it stands first, then a turn forward
	 * across its 10 bits' end at once moves deck A on, not back. */
	QTRY_VERIFY_WITH_TIMEOUT(a->deck()->length() > 0, 5000);
	a->seek_by(5000000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->state().position_us - 5000000) < 100000, 2000);
	/* Held by the hand, as a paused deck turned is: its sound's place. */
	auto place = [a] { return a->deck()->position_at(snurra_clock_us()); };
	const int64_t before = place();
	send(EV_ABS, ABS_HAT0X + 36, 1020);
	for (int at = 1030; at < 1024 + 300; at += 10) send(EV_ABS, ABS_HAT0X + 36, at % 1024);
	QTRY_VERIFY2_WITH_TIMEOUT(place() > before, qPrintable(QStringLiteral("%1 from %2").arg(place()).arg(before)), 2000);
#else
	QSKIP("no decks view, or no Linux input events");
#endif
}

void embed_test::each_deck_has_its_side_of_the_crossfader() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks")); });
	auto side_button = [](snurra_dj &dj, int deck) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))));
		for (QToolButton *button : place->findChild<QWidget *>(QStringLiteral("snurra-deck-tools"))->findChildren<QToolButton *>())
			if (button->accessibleName() == QLatin1String("Crossfader side")) return button;
		return static_cast<QToolButton *>(nullptr);
	};
	auto mix_of = [](snurra_dj &dj, int deck) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))));
		return place->findChild<snurra_tile *>()->deck()->mix();
	};
	{
		snurra_dj dj;
		dj.set_deck_count(4);
		for (int deck = 0; deck < 4; ++deck) {
			snurra_media media;
			media.path = QStringLiteral("tone:%1").arg(220 * (deck + 1));
			QVERIFY(dj.load(deck, media));
		}
		QVERIFY(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).childKeys().filter(QStringLiteral("decks")).isEmpty());
		QCOMPARE(side_button(dj, 2)->text(), QStringLiteral("C: left (default)"));
		for (int click = 0; click < 3; ++click) side_button(dj, 2)->click();   /* left, right, thru */
		QCOMPARE(side_button(dj, 2)->text(), QStringLiteral("C: thru"));
		side_button(dj, 3)->click();   /* left */
		dj.set_crossfader(-1);
		QCOMPARE(mix_of(dj, 0), 1.0f);
		QVERIFY(mix_of(dj, 1) < 1e-6f);
		QCOMPARE(mix_of(dj, 2), 1.0f);
		QCOMPARE(mix_of(dj, 3), 1.0f);
		dj.set_crossfader(1);
		QVERIFY(mix_of(dj, 0) < 1e-6f);
		QCOMPARE(mix_of(dj, 2), 1.0f);
		QVERIFY(mix_of(dj, 3) < 1e-6f);
	}
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QCOMPARE(settings.value(QStringLiteral("decks/C/crossfader")).toString(), QStringLiteral("thru"));
	QCOMPARE(settings.value(QStringLiteral("decks/D/crossfader")).toString(), QStringLiteral("left"));
	QVERIFY(!settings.contains(QStringLiteral("decks/A/crossfader")));
	snurra_dj again;
	again.set_deck_count(4);
	QCOMPARE(side_button(again, 2)->text(), QStringLiteral("C: thru"));
	for (int click = 0; click < 3; ++click) side_button(again, 3)->click();   /* right, thru, default */
	QCOMPARE(side_button(again, 3)->text(), QStringLiteral("D: right (default)"));
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/D/crossfader")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The decks arranged as the controller in front of the person (project.md
 * sec 3f): by default A B above C D; arranged "C A B D", one row in that
 * order, kept, and a deck view made again has it; back to the default,
 * nothing is kept.
 */
void embed_test::the_decks_sit_as_the_person_arranged_them() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks")); });
	auto where = [](snurra_dj &dj, int deck) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))));
		/* The deck grid, wherever it sits in the view's column (the
		 * player's timeline strip came above it, 2026-11-21). */
		QGridLayout *grid = nullptr;
		QLayout *view = place->parentWidget()->layout();
		/* Or the decks' slot's own layout (layout.h, 2026-12-08). */
		grid = qobject_cast<QGridLayout *>(view);
		for (int i = 0; view && i < view->count() && !grid; ++i) grid = qobject_cast<QGridLayout *>(view->itemAt(i)->layout());
		if (!grid) return QPoint(-1, -1);
		int row = -1, column = -1, rows = 0, columns = 0;
		grid->getItemPosition(grid->indexOf(place), &row, &column, &rows, &columns);
		/* Where the person put it: the mixer's column between the decks
		 * (sec 3f step 3) is not one of theirs. */
		if (QWidget *mixer = dj.findChild<QWidget *>(QStringLiteral("snurra-mixer"))) {
			int mixer_row = -1, mixer_column = -1;
			grid->getItemPosition(grid->indexOf(mixer), &mixer_row, &mixer_column, &rows, &columns);
			if (mixer_column >= 0 && column > mixer_column) --column;
		}
		return QPoint(column, row);
	};
	{
		snurra_dj dj;
		dj.set_deck_count(4);
		QCOMPARE(where(dj, 0), QPoint(0, 0));
		QCOMPARE(where(dj, 1), QPoint(1, 0));
		QCOMPARE(where(dj, 2), QPoint(0, 1));
		QCOMPARE(where(dj, 3), QPoint(1, 1));
		dj.arrange(QStringLiteral("C A B D"));
		QCOMPARE(where(dj, 2), QPoint(0, 0));
		QCOMPARE(where(dj, 0), QPoint(1, 0));
		QCOMPARE(where(dj, 1), QPoint(2, 0));
		QCOMPARE(where(dj, 3), QPoint(3, 0));
	}
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/arrangement")).toString(), QStringLiteral("C A B D"));
	snurra_dj again;
	again.set_deck_count(4);
	QCOMPARE(where(again, 2), QPoint(0, 0));
	/* Two decks of a four-deck arrangement: where they are named. */
	again.set_deck_count(2);
	QCOMPARE(where(again, 0), QPoint(0, 0));
	QCOMPARE(where(again, 1), QPoint(1, 0));
	again.arrange(QString());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/arrangement")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * snurra's own controls (controls.h; the holder, 2026-11-25: "Do not use
 * standard knobs, they are broken ... use the ones we fixed before. We
 * also need DJ-faders"). A knob: a press alone moves nothing -- Qt's dial
 * jumped to where it landed -- and held and moved up half its throw (six
 * lines), it turns half its range; a double-click puts it home. A fader:
 * pressed far from its cap it stays, dragged it moves by as much as the
 * hand, never to where the press landed, and a double-click puts it home.
 */
void embed_test::the_knob_and_the_fader_move_by_the_hand_not_the_press() {
	auto mouse = [](QWidget *on, QEvent::Type type, QPoint at, Qt::MouseButtons held) {
		QMouseEvent event(type, QPointF(at), on->mapToGlobal(QPointF(at)), Qt::LeftButton, held, Qt::NoModifier);
		QApplication::sendEvent(on, &event);
	};
	snurra_knob knob;
	knob.setRange(-100, 100);
	knob.set_home(0);
	knob.resize(40, 40);
	knob.show();
	QVERIFY(QTest::qWaitForWindowExposed(&knob));
	const int line = knob.fontMetrics().height();
	mouse(&knob, QEvent::MouseButtonPress, QPoint(2, 38), Qt::LeftButton);
	QCOMPARE(knob.value(), 0);
	mouse(&knob, QEvent::MouseMove, QPoint(2, 38 - 6 * line), Qt::LeftButton);
	mouse(&knob, QEvent::MouseButtonRelease, QPoint(2, 38 - 6 * line), Qt::NoButton);
	QVERIFY2(qAbs(knob.value() - 100) <= 2, qPrintable(QString::number(knob.value())));
	mouse(&knob, QEvent::MouseButtonDblClick, QPoint(20, 20), Qt::LeftButton);
	QCOMPARE(knob.value(), 0);

	snurra_fader fader(Qt::Vertical);
	fader.setRange(0, 100);
	fader.set_home(100);
	fader.setValue(50);
	fader.resize(3 * line, 20 * line);
	fader.show();
	QVERIFY(QTest::qWaitForWindowExposed(&fader));
	mouse(&fader, QEvent::MouseButtonPress, QPoint(line, 2), Qt::LeftButton);   /* at the top, far from the cap */
	QCOMPARE(fader.value(), 50);
	const int quarter = (fader.height() - line) / 4;
	mouse(&fader, QEvent::MouseMove, QPoint(line, 2 + quarter), Qt::LeftButton);   /* down a quarter of its travel */
	mouse(&fader, QEvent::MouseButtonRelease, QPoint(line, 2 + quarter), Qt::NoButton);
	QVERIFY2(qAbs(fader.value() - 25) <= 1, qPrintable(QString::number(fader.value())));
	mouse(&fader, QEvent::MouseButtonDblClick, QPoint(line, 2), Qt::LeftButton);
	QCOMPARE(fader.value(), 100);
}

/*
 * Key lock by default (the holder, 2026-11-25: "when speed is changed we
 * leave the pitch/tone unaltered by default, not needing to press the key
 * button first"): a new tile's state, and its deck, have it on, so a
 * tempo moved leaves the key heard where it was; taken off by hand, the
 * tempo carries the pitch, +20 % three semitones up.
 */
void embed_test::a_tempo_change_keeps_the_pitch_by_default() {
	QVERIFY(snurra_tile_state{}.key_lock);
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	snurra_tile *tile = node.add_tile(state);
	QVERIFY(tile->key_lock());
	QVERIFY(tile->deck()->key_lock());
	snurra_beat_grid grid{ 24000, 0, 10, 48000 };
	grid.key = 0;   /* C major */
	tile->set_beats(grid);
	tile->set_tempo(1.2f);
	QCOMPARE(tile->key_heard(), 0);
	tile->set_key_lock(false);
	QVERIFY(!tile->deck()->key_lock());
	QCOMPARE(tile->key_heard(), snurra_key_shifted(0, 3));
}

/*
 * The deck's tempo (project.md sec 3f, step 2b): a long fader at the
 * deck's edge, as Traktor's and a turntable's, slower at the top. Beside
 * the mixer it shows and the panel's tempo does not; pushed up 8 % the
 * deck slows to 0.92, toward the hand it speeds up; a tempo set on the
 * tile shows on it; at a phone's width it hides and the panel's returns.
 */
void embed_test::a_deck_has_its_tempo_fader_at_its_edge() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QSlider *fader = place->findChild<QSlider *>(QStringLiteral("snurra-deck-tempo"));
	QSlider *panels = tile->findChild<QSlider *>(QStringLiteral("snurra-tempo"));
	QVERIFY(fader && panels);
	QTRY_VERIFY_WITH_TIMEOUT(fader->isEnabled(), 2000);
	QVERIFY(fader->isVisibleTo(&dj));
	QVERIFY(!panels->isVisibleTo(&dj));
	fader->setValue(80);
	QCOMPARE(tile->tempo(), 0.92f);
	fader->setValue(-30);
	QCOMPARE(tile->tempo(), 1.03f);
	tile->set_tempo(1.05f);
	QTRY_COMPARE_WITH_TIMEOUT(fader->value(), -50, 1000);
	dj.resize(412, 915);
	QTRY_VERIFY_WITH_TIMEOUT(!fader->isVisibleTo(&dj), 2000);
	QVERIFY(panels->isVisibleTo(&dj));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * No control twice on the decks (the holder, 2026-11-25: "there are quite
 * a few duplicated controls, and if we want that expanded EQ on each
 * channel we should open it manually using an EQ? button"): beside the
 * mixer a deck's tile shows none of what the head and the strip hold --
 * play, cue, sync, level, the drawn EQ -- and keeps its tempo; the strip's
 * EQ button opens the drawn EQ and closes it again; with no room for the
 * mixer, a phone's width, the tile's own come back.
 */
void embed_test::no_control_shows_twice_on_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(tile);
	auto shown = [&](const QString &name) {
		for (QWidget *one : tile->findChildren<QWidget *>())
			if ((one->accessibleName() == name || one->objectName() == name) && one->isVisibleTo(&dj)) return true;
		return false;
	};
	QTRY_VERIFY_WITH_TIMEOUT(tile->on_mixer(), 2000);
	QVERIFY(!shown(QStringLiteral("Level")));
	QVERIFY(!shown(QStringLiteral("snurra-eq")));
	/* The tempo is the deck's own fader beside the mixer (step 2b). */
	QVERIFY(!shown(QStringLiteral("snurra-tempo")));
	QVERIFY(place->findChild<QWidget *>(QStringLiteral("snurra-deck-tempo"))->isVisibleTo(&dj));
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"));
#ifdef CONFIG_SNURRA_EQ_LINE
	QToolButton *eq = mixer->strip_of(0).eq;
	QTRY_VERIFY_WITH_TIMEOUT(eq->isEnabled(), 2000);
	QVERIFY(!shown(QStringLiteral("snurra-filter")));
	eq->click();
	QVERIFY(tile->eq_open());
	QVERIFY(shown(QStringLiteral("snurra-eq")));
	QVERIFY(!shown(QStringLiteral("snurra-filter")));   /* the strip's knob is the filter */
	eq->click();
	QVERIFY(!shown(QStringLiteral("snurra-eq")));
#endif
	dj.resize(412, 915);
	QTRY_VERIFY_WITH_TIMEOUT(mixer->isHidden(), 2000);
	QVERIFY(!tile->on_mixer());
	QVERIFY(shown(QStringLiteral("Level")));
	/* Its line, the EQ by default (2026-12-30). */
#ifdef CONFIG_SNURRA_EQ_LINE
	QVERIFY(!shown(QStringLiteral("EQ low")) && shown(QStringLiteral("snurra-eq")));
#else
	QVERIFY(shown(QStringLiteral("EQ low")));   /* knobs only */
#endif
	/* No strip: the tile's own filter, both ways. */
	QVERIFY(shown(QStringLiteral("snurra-filter")));
	QDial *filter = tile->findChild<QDial *>(QStringLiteral("snurra-filter"));
	filter->setValue(-40);
	QCOMPARE(tile->deck()->filter(), -0.4f);
	tile->set_filter(0.25f);
	QCOMPARE(filter->value(), 25);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The mixer between the decks (project.md sec 3f, step 3): a strip a
 * deck, in Traktor's order for four -- C A B D, facing their decks. Each
 * control is the deck's tile's own: the low knob at its end kills the low
 * part, the mid at its middle is 0 dB, the high fully up +6 dB, the gain
 * +6 dB doubles the deck's trim, the fader is its level; an EQ moved on
 * the tile shows on the knob; with no headphones the cue cannot be
 * pressed.
 */
void embed_test::the_mixer_strips_are_each_decks_own() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("strip.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	dj.set_deck_count(4);
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"));
	QVERIFY(mixer && mixer->isVisible());
	QCOMPARE(mixer->deck_count(), 4);
	QCOMPARE(mixer->place_of(2), 0);
	QCOMPARE(mixer->place_of(0), 1);
	QCOMPARE(mixer->place_of(1), 2);
	QCOMPARE(mixer->place_of(3), 3);
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	const snurra_mixer::strip &a = mixer->strip_of(0);
	QTRY_VERIFY_WITH_TIMEOUT(a.low->isEnabled(), 2000);
	QTest::qWait(300);   /* the level match settled */
#ifdef CONFIG_SNURRA_EQ_LINE
	/* The EQ drawn, unless knobs are chosen (the holder, 2026-12-30):
	 * pulled down at its low end the deck's lows go, and an EQ set
	 * elsewhere is drawn. */
	QVERIFY(a.line->isVisible() && !a.low->isVisible() && !a.high_name->isVisible() && a.filter->isVisible() && a.knobs->kill[0]->isVisible());
	QTest::mouseClick(a.line, Qt::LeftButton, Qt::NoModifier, QPoint(3, a.line->height() - 1));
	QCOMPARE(tile->state().eq.part[0], SNURRA_EQ_KILL);
	QCOMPARE(tile->state().eq.part[2], 0.0f);
	tile->set_eq(0, 0, 6);
	QTRY_COMPARE_WITH_TIMEOUT(a.line->step(2), snurra_eq_line::HIGHEST, 1000);
	QCOMPARE(a.line->step(0), 0);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("eq/shown"), QStringLiteral("knobs"));
	emit snurra_eq_view::changes().changed();
	auto line_back = qScopeGuard([] {
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("eq/shown"));
		emit snurra_eq_view::changes().changed();
	});
	QTRY_VERIFY_WITH_TIMEOUT(!a.line->isVisible() && a.low->isVisible() && a.high_name->isVisible(), 1000);
#endif
	a.low->setValue(snurra_mixer::KILL_STEP);
	a.mid->setValue(0);
	a.high->setValue(100);
	QCOMPARE(tile->state().eq.part[0], SNURRA_EQ_KILL);
	QCOMPARE(tile->state().eq.part[1], 0.0f);
	QCOMPARE(tile->state().eq.part[2], 6.0f);
	const float before = tile->deck()->trim();
	a.gain->setValue(6);
	QCOMPARE(tile->gain_db(), 6.0f);
	QVERIFY2(qAbs(tile->deck()->trim() / before - 1.995f) < 0.01f, qPrintable(QString::number(tile->deck()->trim() / before)));
	a.fader->setValue(40);
	QCOMPARE(tile->level(), 40);
	tile->set_eq(-6, 0, 0);
	QTRY_VERIFY_WITH_TIMEOUT(a.low->value() < 0 && a.low->value() > snurra_mixer::KILL_STEP, 1000);
	QCOMPARE(a.high->value(), 0);
	/* With no headphones the cue asks for some, and is plugged in nowhere. */
	QVERIFY(a.cue->isEnabled());
	a.cue->click();
	QPointer<QWidget> asked = dj.findChild<QWidget *>(QStringLiteral("snurra-headphones"));
	QVERIFY(asked && asked->isVisible());
	QTRY_VERIFY(!a.cue->isChecked());
	QCOMPARE(dj.headphones(), QString());
	asked->close();
	QVERIFY(!mixer->strip_of(3).fader->isEnabled());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A strip's spectrum, behind its EQ (the holder, 2026-12-14: "a spectrum
 * analyzer behind the EQ, it helps when adjusting the EQ"): a tune of two
 * sines, 100 Hz and 6 kHz, on deck A shows both, each near its -12 dBFS,
 * before the fader -- so a fader down leaves them shown -- the low one in
 * LOW's third, under MID's knob, the high one in HI's, over it; deck B,
 * empty, shows nothing; LOW killed takes the 100 Hz down and leaves the 6
 * kHz, HI killed the other way round. Light shows it on the strip's tick,
 * off hides it and the deck keeps nothing, and only a choice is kept.
 * On a phone, with no strips, the same spectrum is behind the tile's own
 * EQ line, on the line's axis.
 */
void embed_test::a_strips_spectrum_behind_its_eq_shows_the_eq_and_can_be_off() {
#ifdef CONFIG_SNURRA_EQ_LINE
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("mixer/spectrum"));
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("two.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(90 * 48000, [](int i) {
			return int(8200 * (std::sin(2 * M_PI * 100 * i / 48000.0) + std::sin(2 * M_PI * 6000 * i / 48000.0)));
		}));
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	dj.set_deck_count(2);
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"));
	QVERIFY(mixer && mixer->isVisible());
	QCOMPARE(mixer->spectrum_shown(), QStringLiteral("full"));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	const snurra_mixer::strip &a = mixer->strip_of(0);
	const snurra_mixer::strip &b = mixer->strip_of(1);
	/* Behind the EQ's knobs (eq_knobs.h), under them, low to high
	 * across them as behind a tile's line. */
	QTRY_VERIFY_WITH_TIMEOUT(a.spectrum->isVisible() && a.spectrum->height() > 0, 2000);
	auto in_strip = [&a](QWidget *one) { return QRect(one->mapTo(a.box, QPoint()), one->size()); };
	/* Behind the line, on its axis; and behind the knobs where they are
	 * chosen. */
	QTRY_COMPARE_WITH_TIMEOUT(a.spectrum->geometry(), a.line->geometry(), 1000);
	QVERIFY(a.box->children().indexOf(a.spectrum) < a.box->children().indexOf(static_cast<QObject *>(a.line)));
	auto choose_eq = [](const QString &mode) {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (mode.isEmpty()) kept.remove(QStringLiteral("eq/shown"));
		else kept.setValue(QStringLiteral("eq/shown"), mode);
		kept.sync();
		emit snurra_eq_view::changes().changed();
	};
	auto line_back = qScopeGuard([&] { choose_eq(QString()); });
	choose_eq(QStringLiteral("knobs"));
	QTRY_VERIFY_WITH_TIMEOUT(a.spectrum->geometry().contains(in_strip(a.low)) && a.spectrum->width() == a.box->width(), 1000);
	QVERIFY(a.spectrum->geometry().contains(in_strip(a.high)));
	QVERIFY(a.spectrum->geometry().contains(in_strip(a.low)));
	QVERIFY(a.spectrum->geometry().contains(in_strip(a.filter)));
	QVERIFY(!a.spectrum->geometry().contains(a.fader->geometry()));
	QVERIFY(a.box->children().indexOf(a.spectrum) < a.box->children().indexOf(static_cast<QObject *>(a.knobs)));   /* under them */
	QCOMPARE(a.spectrum->fraction_of(250), snurra_eq_fraction_of(250));
	a.fader->setValue(0);
	tile->set_playing(true);
	auto said = [&a] {
		return QStringLiteral("100 Hz %1 dB, 1 kHz %2, 6 kHz %3").arg(a.spectrum->level_at(100)).arg(a.spectrum->level_at(1000)).arg(a.spectrum->level_at(6000));
	};
	/* 8200 of 32768: -12 dB each. */
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->level_at(100) > -16 && a.spectrum->level_at(6000) > -16, qPrintable(said()), 15000);
	QVERIFY2(a.spectrum->level_at(100) < -8 && a.spectrum->level_at(6000) < -8, qPrintable(said()));
	QVERIFY2(a.spectrum->level_at(1000) < -40, qPrintable(said()));
	QCOMPARE(b.spectrum->level_at(100), snurra_spectrum::FLOOR_DB);
	/* LOW killed: the 100 Hz falls out, smoothly; the 6 kHz stays. */
	tile->set_eq(SNURRA_EQ_KILL, 0, 0);
	/* Both at once: the bars glide, and on a busy machine the one was read
	 * a tick before the other had settled (2026-12-17). */
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->level_at(100) < -40 && a.spectrum->level_at(6000) > -16, qPrintable(said()), 10000);
	tile->set_eq(0, 0, SNURRA_EQ_KILL);
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->level_at(6000) < -40 && a.spectrum->level_at(100) > -16, qPrintable(said()), 15000);
	tile->set_eq(0, 0, 0);
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->level_at(6000) > -16, qPrintable(said()), 15000);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("mixer/spectrum")));

	mixer->set_spectrum_mode(QStringLiteral("light"));
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("mixer/spectrum")).toString(), QStringLiteral("light"));
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->level_at(100) > -16, qPrintable(said()), 15000);

	mixer->set_spectrum_mode(QStringLiteral("off"));
	QTRY_VERIFY_WITH_TIMEOUT(a.spectrum->isHidden(), 1000);
	std::vector<float> kept(16);
	const uint32_t was = tile->deck()->scope(kept.data(), 16);
	QTest::qWait(300);
	QCOMPARE(tile->deck()->scope(kept.data(), 16), was);

	mixer->set_spectrum_mode(QString());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("mixer/spectrum")));
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->isVisible() && a.spectrum->level_at(100) > -16, qPrintable(said()), 15000);

	/* All that goes out, behind the master's line: with the deck playing,
	 * its two sines and nothing between. */
	a.fader->setValue(100);
	dj.findChild<QToolButton *>(QStringLiteral("snurra-master-toggle"))->click();
	QVERIFY(mixer->master_open());
	snurra_spectrum *out = mixer->master().spectrum;
	QTRY_VERIFY_WITH_TIMEOUT(out->isVisible() && out->geometry() == mixer->master().line->geometry(), 2000);
	QTRY_VERIFY2_WITH_TIMEOUT(out->level_at(100) > -30 && out->level_at(6000) > -30 && out->level_at(1000) < -40,
	                          qPrintable(QStringLiteral("out: %1, %2, %3").arg(out->level_at(100)).arg(out->level_at(1000)).arg(out->level_at(6000))), 15000);
	mixer->set_master_open(false);

	/* A phone: no strips, and the spectrum behind the tile's own knobs,
	 * where those are chosen, as on a strip; and behind its EQ line, where
	 * the line puts each frequency, by default. */
	dj.resize(412, 915);
	QTRY_VERIFY_WITH_TIMEOUT(mixer->isHidden(), 2000);
	snurra_spectrum *behind = static_cast<snurra_spectrum *>(tile->findChild<QWidget *>(QStringLiteral("snurra-spectrum")));
	QWidget *line = tile->findChild<QWidget *>(QStringLiteral("snurra-eq"));
	QWidget *eq_knobs = tile->findChild<snurra_eq_knobs *>();
	QVERIFY(behind && line && eq_knobs);
	QTRY_VERIFY_WITH_TIMEOUT(behind->isVisible() && behind->level_at(100) > -16 && behind->level_at(6000) > -16 && behind->geometry() == eq_knobs->geometry(), 15000);
	choose_eq(QString());
	QTRY_VERIFY_WITH_TIMEOUT(behind->isVisible() && behind->level_at(100) > -16 && behind->level_at(6000) > -16 && behind->geometry() == line->geometry(), 15000);
	QCOMPARE(behind->fraction_of(250), snurra_eq_fraction_of(250));
	QCOMPARE(behind->geometry(), line->geometry());
	QVERIFY(behind->parentWidget() == line->parentWidget());
	QVERIFY(behind->parentWidget()->children().indexOf(behind) < behind->parentWidget()->children().indexOf(line));   /* under it */
	/* The filter turned, drawn into the line (the holder, 2026-12-14:
	 * "show the LP/HP knob on the EQ-line when it is affected"): a low
	 * pass at some 770 Hz bends the highs and leaves the lows; back at
	 * none, the line as it was. */
	mixer->set_spectrum_mode(QStringLiteral("off"));
	QTRY_VERIFY_WITH_TIMEOUT(behind->isHidden(), 1000);
	const QImage flat = line->grab().toImage();
	tile->set_filter(-0.6f);
	const QImage cut = line->grab().toImage();
	auto differ = [](const QImage &a, const QImage &b, int from, int to) {
		int changed = 0;
		for (int y = 0; y < a.height(); ++y)
			for (int x = from; x < to; ++x) changed += a.pixel(x, y) != b.pixel(x, y);
		return changed;
	};
	const int w = flat.width(), lows = differ(flat, cut, 0, w / 6), highs = differ(flat, cut, w * 3 / 4, w);
	/* The lows a pixel's shading at most, the highs bent away. */
	QVERIFY2(highs > 10 * std::max(lows, 4), qPrintable(QStringLiteral("highs %1, lows %2").arg(highs).arg(lows)));
	tile->set_filter(0);
	QCOMPARE(differ(flat, line->grab().toImage(), 0, w), 0);
	mixer->set_spectrum_mode(QString());
	mixer->set_spectrum_mode(QStringLiteral("off"));
	QTRY_VERIFY_WITH_TIMEOUT(behind->isHidden(), 1000);
	mixer->set_spectrum_mode(QString());
	tile->set_playing(false);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without the drawn EQ (CONFIG_SNURRA_EQ_LINE)");
#endif
}

/*
 * A deck's head, as Traktor's (project.md sec 3f, step 2): a 4 s WAV whose
 * kept grid says 120 BPM in A major, on deck A, shows 120.0, its key, and
 * four seconds left; its play button starts and stops the deck, and its
 * tempo moved shows in the BPM; an empty deck's head shows none of it.
 */
void embed_test::a_decks_head_shows_its_tempo_key_and_time_left() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("head.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_beat_grid grid;
	grid.period = 24000;
	grid.first = 0;
	grid.confidence = 10;
	grid.rate = 48000;
	grid.key = 9;
	snurra_cache_beats(path, -1, grid);
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_deck_head *head = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_deck_head *>();
	snurra_deck_head *empty = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_deck_head *>();
	QVERIFY(head && empty);
	QTRY_COMPARE_WITH_TIMEOUT(head->bpm_text(), QStringLiteral("120.0"), 5000);
	QCOMPARE(head->key_text(), snurra_key_name(9));
	QTRY_COMPARE_WITH_TIMEOUT(head->left_text(), QStringLiteral("-0:04"), 5000);
	QVERIFY(empty->bpm_text().isEmpty() && empty->left_text().isEmpty());
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QToolButton *play = nullptr;
	for (QToolButton *button : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Play or pause")) play = button;
	QVERIFY(play && play->isEnabled());
	play->click();
	QVERIFY(tile->playing());
	QTRY_VERIFY_WITH_TIMEOUT(head->left_text() == QStringLiteral("-0:03"), 2500);
	play->click();
	QVERIFY(!tile->playing());
	tile->set_tempo(1.1f);
	QTRY_COMPARE_WITH_TIMEOUT(head->bpm_text(), QStringLiteral("132.0"), 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The end coming and the key against the deck heard, as Traktor's,
 * rekordbox's and Serato's heads say them: the time left red in its last
 * 30 seconds while it plays, and a deck being readied its key green where
 * it mixes with the deck heard, red where it clashes.
 */
void embed_test::a_decks_head_warns_of_the_end_and_says_if_its_key_mixes() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	auto made = [&](const QString &name, int seconds, int key) {
		const QString path = dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav_of(seconds * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
		file.close();
		snurra_beat_grid grid;
		grid.period = 24000;
		grid.first = 0;
		grid.confidence = 10;
		grid.rate = 48000;
		grid.key = key;
		snurra_cache_beats(path, -1, grid);
		return path;
	};
	const int key = 9, clash = 3;
	QVERIFY(snurra_keys_mix(key, key) && !snurra_keys_mix(key, clash));
	const QString shortly = made(QStringLiteral("short.wav"), 4, key);
	const QString longer = made(QStringLiteral("long.wav"), 40, key);
	const QString clashing = made(QStringLiteral("clash.wav"), 4, clash);
	QVERIFY(!shortly.isEmpty() && !longer.isEmpty() && !clashing.isEmpty());
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = longer;
	QVERIFY(dj.load(0, media));
	media.path = shortly;
	QVERIFY(dj.load(1, media));
	snurra_deck_head *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_deck_head *>();
	snurra_deck_head *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_deck_head *>();
	snurra_tile *tile_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *tile_b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(a && b && tile_a && tile_b);
	QTRY_COMPARE_WITH_TIMEOUT(a->bpm_text(), QStringLiteral("120.0"), 5000);
	QTRY_COMPARE_WITH_TIMEOUT(b->bpm_text(), QStringLiteral("120.0"), 5000);
	/* Standing still, neither warns, and with nothing heard no key is judged. */
	QVERIFY(!a->ending() && !b->ending());
	QCOMPARE(b->key_match(), -1);
	/* A plays: 40 s left is not its end; B, readied, mixes with it. */
	tile_a->set_playing(true);
	QTRY_COMPARE_WITH_TIMEOUT(b->key_match(), 1, 3000);
	QCOMPARE(a->key_match(), -1);   /* the leader is not judged against itself */
	QVERIFY(!a->ending());
	/* B with 4 s, playing: its end is near; paused, it says nothing. */
	tile_b->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(b->ending(), 2000);
	tile_b->set_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(!b->ending(), 2000);
	/* A clashing key readied on B. */
	media.path = clashing;
	QVERIFY(dj.load(1, media));
	b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_deck_head *>();
	QTRY_COMPARE_WITH_TIMEOUT(b->key_match(), 0, 5000);
	tile_a->set_playing(false);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The beat counter on a deck's head, as rekordbox's, Traktor's and
 * Engine's: bar.beat in a phrase of eight bars, or four where a click on
 * it chooses so, from the track's grid; and the beats to the next hot
 * cue, or to the loop's end while it loops.
 */
void embed_test::a_decks_head_counts_the_beat_in_its_phrase_and_to_what_comes() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/phrase"));
	auto clean = qScopeGuard([] { snurra_deck_head::choose_phrase_bars(8); });
	snurra_deck_head::choose_phrase_bars(8);
	QTemporaryDir dir;
	const QString path = made_with_grid(dir, QStringLiteral("count.wav"), 40, 120);
	QVERIFY(!path.isEmpty());
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_deck_head *head = place->findChild<snurra_deck_head *>();
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(head && tile);
	QTRY_COMPARE_WITH_TIMEOUT(head->bpm_text(), QStringLiteral("120.0"), 5000);
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("1.1"), 2000);
	QCOMPARE(head->ahead_text(), QString());   /* no cue, no loop: nothing comes */
	/* Half a second a beat: 10.6 s is beat 21 from 0, the sixth bar's
	 * second beat. */
	tile->deck()->seek(int64_t(10.6 * 48000));
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("6.2"), 2000);
	QCOMPARE(head->beat_counted(), int64_t(21));
	/* 17.6 s, beat 35: the ninth bar, the next phrase's first. */
	tile->deck()->seek(int64_t(17.6 * 48000));
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("1.4"), 2000);
	/* A hot cue at 15 s, then back to 10.6: 8.8 beats to it, the 9th. */
	tile->deck()->seek(15 * 48000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile->frame_now() - 15 * 48000) < 480, 2000);
	tile->hot_cue(0);
	QVERIFY(tile->hot_cue_us(0) >= 0);
	tile->deck()->seek(int64_t(10.6 * 48000));
	QTRY_COMPARE_WITH_TIMEOUT(head->ahead_text(), QStringLiteral("cue 9"), 2000);
	QCOMPARE(head->beats_ahead(), 9);
	/* A click on the count: phrases of four bars, every deck's, kept. */
	QLabel *count = place->findChild<QLabel *>(QStringLiteral("snurra-deck-count"));
	QVERIFY(count && count->isVisible());
	QVERIFY2(count->width() >= count->sizeHint().width(), qPrintable(QStringLiteral("%1 of %2").arg(count->width()).arg(count->sizeHint().width())));
	QTest::mouseClick(count, Qt::LeftButton);
	QCOMPARE(snurra_deck_head::phrase_bars(), 4);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/phrase")).toInt(), 4);
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("2.2"), 2000);
	/* Looping, what comes is the loop's end. */
	tile->set_loop(true);
	QVERIFY(tile->looping());
	QTRY_VERIFY_WITH_TIMEOUT(head->ahead_text().startsWith(QStringLiteral("loop ")), 2000);
	const int to_end = int(std::ceil(double(tile->loop_to() - tile->frame_now()) / 24000 - 1e-6));
	QCOMPARE(head->beats_ahead(), to_end);
	tile->set_loop(false);
	/* And eight again, the default, kept as no key. */
	QTest::mouseClick(count, Qt::LeftButton);
	QCOMPARE(snurra_deck_head::phrase_bars(), 8);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/phrase")));
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/head-count.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The beat counter by the track's parts where they are known, as
 * rekordbox's phrases count (project.md #decks-against-market): bar.beat
 * in the part playing, from its start, and the bars to the next part,
 * "breakdown in 7"; the grid's phrases of eight before the first part,
 * and where none is known. A drop four bars after the first beat had
 * been counted as the fifth bar of the grid's phrase.
 */
void embed_test::a_decks_head_counts_the_bars_of_the_part_playing_and_to_the_next() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/phrase"));
	auto clean = qScopeGuard([] { snurra_deck_head::choose_phrase_bars(8); });
	snurra_deck_head::choose_phrase_bars(8);
	QTemporaryDir dir;
	/* Half a second a beat: the first beat's part from 1 s, the drop at
	 * 9 s (beat 18), the breakdown at 25 s (beat 50). */
	const QString path = made_with_grid(dir, QStringLiteral("parts.wav"), 40, 120);
	QVERIFY(!path.isEmpty());
	snurra_structure made;
	made.made = SNURRA_TRACK_CLUB;
	made.parts.resize(3);
	made.parts[0].kind = SNURRA_FIRST_BEAT;
	made.parts[0].at_us = 1000000;
	made.parts[1].kind = SNURRA_DROP;
	made.parts[1].at_us = 9000000;
	made.parts[2].kind = SNURRA_BREAKDOWN;
	made.parts[2].at_us = 25000000;
	snurra_cache_structure(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 }, made);
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_deck_head *head = place->findChild<snurra_deck_head *>();
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(head && tile);
	QTRY_COMPARE_WITH_TIMEOUT(head->bpm_text(), QStringLiteral("120.0"), 5000);
	tile->want_parts();
	QTRY_COMPARE_WITH_TIMEOUT(tile->parts().size(), size_t(3), 5000);
	/* Before the first part, the grid's phrase: 0.6 s is beat 1. */
	tile->deck()->seek(int64_t(0.6 * 48000));
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("1.2"), 2000);
	QVERIFY(!head->counts_parts());
	/* 10.6 s, beat 21: the drop's first bar, its fourth beat -- in the
	 * grid's phrase the sixth bar's second -- and 29 beats to the
	 * breakdown, eight bars counting the one begun. */
	tile->deck()->seek(int64_t(10.6 * 48000));
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("1.4"), 2000);
	QVERIFY(head->counts_parts());
	QCOMPARE(head->ahead_text(), QStringLiteral("breakdown in 8"));
	QCOMPARE(head->beats_ahead(), 29);
	QLabel *count = place->findChild<QLabel *>(QStringLiteral("snurra-deck-count"));
	QLabel *ahead = place->findChild<QLabel *>(QStringLiteral("snurra-deck-ahead"));
	QVERIFY(count && ahead);
	QCOMPARE(count->accessibleDescription(), QStringLiteral("Bar 1 of the drop, beat 4"));
	QCOMPARE(ahead->accessibleDescription(), QStringLiteral("8 bar(s) to the breakdown"));
	/* 23.1 s, beat 46: the drop's eighth bar's first beat, a bar to the
	 * breakdown. */
	tile->deck()->seek(int64_t(23.1 * 48000));
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("8.1"), 2000);
	QCOMPARE(head->ahead_text(), QStringLiteral("breakdown in 1"));
	/* In the last part nothing comes but a hot cue: at 30 s, set on the
	 * last pad, the parts' own cues on the first three, then back to
	 * 26.1 s, beat 52, the breakdown's first bar's third beat. */
	tile->deck()->seek(30 * 48000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile->frame_now() - 30 * 48000) < 480, 2000);
	QCOMPARE(tile->hot_cue_us(snurra_tile::HOT_CUES - 1), qint64(-1));
	tile->hot_cue(snurra_tile::HOT_CUES - 1);
	QVERIFY(tile->hot_cue_us(snurra_tile::HOT_CUES - 1) >= 0);
	tile->deck()->seek(int64_t(26.1 * 48000));
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("1.3"), 2000);
	QCOMPARE(head->ahead_text(), QStringLiteral("cue 8"));
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/head-parts.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The sync's lead, Traktor's and rekordbox's MASTER: the deck heard most,
 * said on every head -- "LEAD" on it, "to A" on the rest -- and locked on
 * a deck by a click on its head, every sync then going there.
 */
void embed_test::every_head_says_which_deck_leads_the_sync_and_it_locks() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString slow = made_with_grid(dir, QStringLiteral("120.wav"), 30, 120);
	const QString middle = made_with_grid(dir, QStringLiteral("125.wav"), 30, 125);
	const QString fast = made_with_grid(dir, QStringLiteral("130.wav"), 30, 130);
	QVERIFY(!slow.isEmpty() && !middle.isEmpty() && !fast.isEmpty());
	const snurra_tile::sync_t was = snurra_tile::chosen_sync();
	auto back = qScopeGuard([was] { snurra_tile::choose_sync(was); });
	snurra_tile::choose_sync(snurra_tile::sync_tempo);
	snurra_dj dj;
	dj.resize(1600, 1000);
	dj.set_deck_count(4);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	const QString paths[3] = { slow, middle, fast };
	for (int i = 0; i < 3; ++i) {
		media.path = paths[i];
		QVERIFY(dj.load(i, media));
	}
	auto head_of = [&dj](int i) { return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))))->findChild<snurra_deck_head *>(); };
	auto tile_of = [&dj](int i) { return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))))->findChild<snurra_tile *>(); };
	for (int i = 0; i < 3; ++i) QTRY_VERIFY_WITH_TIMEOUT(!head_of(i)->bpm_text().isEmpty() && head_of(i)->bpm_text() != QStringLiteral("--"), 5000);
	/* Nothing heard, nothing leads. */
	QCOMPARE(dj.sync_lead(), -1);
	QCOMPARE(head_of(0)->lead_text(), QString());
	/* A and B playing: A heard first leads, every head says so. */
	tile_of(0)->set_playing(true);
	tile_of(1)->set_playing(true);
	QTRY_COMPARE_WITH_TIMEOUT(dj.sync_lead(), 0, 3000);
	QVERIFY(!dj.sync_lead_locked());
	QTRY_COMPARE_WITH_TIMEOUT(head_of(0)->lead_text(), QStringLiteral("LEAD"), 2000);
	for (int i = 1; i < 4; ++i) QCOMPARE(head_of(i)->lead_text(), QStringLiteral("to A"));
	QVERIFY(!head_of(0)->lead_framed());
	/* Locked on C, which stands: every head says C, and B's sync goes to
	 * C's tempo, not to A, which is heard. */
	QLabel *lead_c = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-c"))->findChild<QLabel *>(QStringLiteral("snurra-deck-lead"));
	QVERIFY(lead_c && lead_c->isVisible());
	QTest::mouseClick(lead_c, Qt::LeftButton);
	QCOMPARE(dj.sync_lead(), 2);
	QVERIFY(dj.sync_lead_locked());
	QCOMPARE(head_of(2)->lead_text(), QStringLiteral("LEAD"));
	QVERIFY(head_of(2)->lead_framed());
	for (int i : { 0, 1, 3 }) QCOMPARE(head_of(i)->lead_text(), QStringLiteral("to C"));
	QTest::qWait(300);   /* a tick of the matches: the lock holds over the deck heard */
	QCOMPARE(dj.sync_lead(), 2);
	tile_of(1)->request_sync();
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile_of(1)->tempo() - 130.0 / 125) < 0.002, 2000);
	/* Let go by a click on the locked one: the deck heard leads again,
	 * and B's sync goes to A. */
	QTest::mouseClick(lead_c, Qt::LeftButton);
	QVERIFY(!dj.sync_lead_locked());
	QTRY_COMPARE_WITH_TIMEOUT(dj.sync_lead(), 0, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(head_of(2)->lead_text(), QStringLiteral("to A"), 2000);
	tile_of(1)->request_sync();
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile_of(1)->tempo() - 120.0 / 125) < 0.002, 2000);
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/head-lead.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
	for (int i = 0; i < 2; ++i) tile_of(i)->set_playing(false);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* The tempo fader's reach and key lock on the head, as Traktor's and
 * rekordbox's say them: "+-16%" (the sign the plus-minus) by default,
 * a range chosen in its place; a padlock while key lock holds. */
void embed_test::a_decks_head_shows_its_tempo_range_and_key_lock() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = made_with_grid(dir, QStringLiteral("range.wav"), 10, 120, 9);
	QVERIFY(!path.isEmpty());
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_deck_head *head = place->findChild<snurra_deck_head *>();
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(head && tile);
	const int range_was = snurra_tile::chosen_tempo_range();
	auto back = qScopeGuard([range_was] { snurra_tile::choose_tempo_range(range_was); });
	tile->set_tempo_range(160);
	QTRY_COMPARE_WITH_TIMEOUT(head->range_text(), QStringLiteral("\u00b116%"), 2000);
	tile->set_tempo_range(60);
	QTRY_COMPARE_WITH_TIMEOUT(head->range_text(), QStringLiteral("\u00b16%"), 2000);
	QLabel *range = place->findChild<QLabel *>(QStringLiteral("snurra-deck-range"));
	QVERIFY(range && range->isVisible() && range->width() >= range->sizeHint().width());
	tile->set_key_lock(false);
	QTRY_VERIFY_WITH_TIMEOUT(!head->lock_shown(), 2000);
	tile->set_key_lock(true);
	QTRY_VERIFY_WITH_TIMEOUT(head->lock_shown(), 2000);
	QWidget *lock = place->findChild<QWidget *>(QStringLiteral("snurra-deck-key-lock"));
	QVERIFY(lock && lock->isVisible());
	tile->set_key_lock(false);
	QTRY_VERIFY_WITH_TIMEOUT(!head->lock_shown(), 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The time on a deck's head, played or left, as rekordbox's, Serato's and
 * Traktor's: a click on it switches every deck's, kept as the person's
 * choice, the time left (the default) kept as no key at all.
 */
void embed_test::a_decks_time_shows_played_or_left_as_chosen() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/time"));
	auto clean = qScopeGuard([] { snurra_deck_head::choose_elapsed(false); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("time.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.load(1, media));
	snurra_deck_head *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_deck_head *>();
	snurra_deck_head *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_deck_head *>();
	QVERIFY(a && b);
	QTRY_COMPARE_WITH_TIMEOUT(a->left_text(), QStringLiteral("-0:04"), 5000);
	QLabel *time = nullptr;
	for (QLabel *one : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<QLabel *>())
		if (one->accessibleName() == QLatin1String("Time left")) time = one;
	QVERIFY(time && time->isVisible());
	QTest::mouseClick(time, Qt::LeftButton);
	QTRY_COMPARE_WITH_TIMEOUT(a->left_text(), QStringLiteral("0:00"), 2000);
	QTRY_COMPARE_WITH_TIMEOUT(b->left_text(), QStringLiteral("0:00"), 2000);   /* every deck's */
	QCOMPARE(time->accessibleName(), QStringLiteral("Time played"));
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/time")).toString(), QStringLiteral("elapsed"));
	QTest::mouseClick(time, Qt::LeftButton);
	QTRY_COMPARE_WITH_TIMEOUT(a->left_text(), QStringLiteral("-0:04"), 2000);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/time")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Each built-in layout's deck shows its tempo, key and time left whole,
 * at a size it is made for: in Traktor's, at 1600 x 900, the BPM and the
 * key were not drawn at all (Xvfb, 2026-12-24), the time and the tempo
 * moved beside them -- the tunes loaded before the window was shown, as
 * main() does, their numbers' parts never laid out again.
 */
void embed_test::every_layouts_deck_shows_its_numbers_whole() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("numbers.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_beat_grid grid;
	grid.period = 24000;
	grid.first = 0;
	grid.confidence = 10;
	grid.rate = 48000;
	grid.key = 9;
	snurra_cache_beats(path, -1, grid);
	/* Each as a view opens with it chosen, and as it is switched to. */
	for (const bool at_start : { true, false })
		for (const QString &builtin : snurra_dj::builtin_layouts()) {
			const QSize size = builtin == QLatin1String("phone") ? QSize(412, 683) : builtin == QLatin1String("phone-wide") ? QSize(860, 364) : QSize(1600, 900);
			if (at_start) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("decks/layout"), builtin);
			else QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
			/* At the start as snurra's main() opens it: the tunes given
			 * loaded before the window is shown, and what the load asks
			 * of the layouts answered while it is not. */
			snurra_dj dj;
			dj.resize(size);
			snurra_media media;
			media.path = path;
			if (at_start) {
				QVERIFY(dj.load(0, media));
				QTest::qWait(300);
			}
			dj.show();
			QVERIFY(QTest::qWaitForWindowExposed(&dj));
			if (!at_start) {
				QVERIFY(dj.load(0, media));
				QString why;
				QVERIFY2(dj.set_layout(builtin, &why), qPrintable(builtin + QStringLiteral(": ") + why));
				dj.resize(size);
			}
			QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
			snurra_deck_head *head = deck->findChild<snurra_deck_head *>();
			QVERIFY(head);
			QTRY_COMPARE_WITH_TIMEOUT(head->bpm_text(), QStringLiteral("120.0"), 5000);
			QTest::qWait(300);
			for (const char *name : { "Tempo, beats a minute", "Key as heard", "Time left", "Tempo moved" }) {
				QLabel *label = nullptr;
				for (QLabel *one : deck->findChildren<QLabel *>())
					if (one->accessibleName() == QLatin1String(name)) label = one;
				QVERIFY2(label, name);
				const int needs = label->fontMetrics().horizontalAdvance(label->text());
				QVERIFY2(label->isVisible() && !label->text().isEmpty() && label->contentsRect().width() >= needs,
				         qPrintable(QStringLiteral("%1 in %2%7: \"%3\" %4 wide of %5, %6").arg(QLatin1String(name), builtin, label->text())
				                            .arg(label->contentsRect().width()).arg(needs).arg(label->isVisible() ? "shown" : "hidden")
				                            .arg(at_start ? " at start" : "")));
			}
		}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A title longer than its deck's room ends in an ellipsis, the whole kept
 * as its text: a plain label cut "An Extremely Long Ti" at the edge of a
 * letter (Xvfb at 1600 x 900, 2026-12-24), saying nothing of the rest.
 */
void embed_test::a_decks_long_title_is_cut_with_an_ellipsis() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("The Very Long Named Orchestra of Unreasonable Length - An Extremely Long Title That Will Not Fit.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(2 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1000, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QWidget *title = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<QWidget *>(QStringLiteral("snurra-deck-title"));
	QVERIFY(title);
	QLabel *named = nullptr;
	for (QLabel *one : title->findChildren<QLabel *>())
		if (one->text().contains(QLatin1String("Orchestra"))) named = one;
	QVERIFY(named);
	QTRY_VERIFY2_WITH_TIMEOUT(named->isVisible() && named->width() > 20,
	                          qPrintable(QStringLiteral("%1, %2 wide in %3").arg(named->isVisible() ? QStringLiteral("shown") : QStringLiteral("hidden")).arg(named->width()).arg(title->width())), 3000);
	QVERIFY2(named->fontMetrics().horizontalAdvance(named->text()) > named->contentsRect().width(), "the title is to be wider than its room");
	QImage drawn(named->size(), QImage::Format_ARGB32);
	/* What is drawn is the text cut with an ellipsis: a plain label
	 * given that cut text draws the same, pixel for pixel. */
	const QString cut = named->fontMetrics().elidedText(named->text().simplified(), Qt::ElideRight, named->contentsRect().width());
	QVERIFY(cut.endsWith(QChar(0x2026)));
	QLabel same(cut);
	same.setFont(named->font());
	same.setPalette(named->palette());
	same.setForegroundRole(named->foregroundRole());
	same.setAlignment(named->alignment());
	same.setTextFormat(Qt::PlainText);
	same.resize(named->size());
	QImage expected(named->size(), QImage::Format_ARGB32);
	expected.fill(Qt::transparent);
	same.render(&expected, QPoint(), QRegion(), QWidget::DrawChildren);
	drawn.fill(Qt::transparent);
	named->render(&drawn, QPoint(), QRegion(), QWidget::DrawChildren);
	QVERIFY2(drawn == expected, qPrintable(QStringLiteral("not drawn as \"%1\"").arg(cut)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The player's waveform maximized (the holder, 2026-11-25: "not readable
 * maximized is the waveform not being granular and still having poor
 * performance"): a window's tile, its track read at 4096 columns -- as
 * fine as a 4K screen's pixels, where 1024 were stretched four times --
 * and drawn 1900 wide, a frame timed.
 */
void embed_test::the_players_waveform_is_fine_and_cheap_maximized() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("maximized.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(30 * 48000, [](int i) { return int(12000 * std::sin(i * 0.001) * std::sin(i * 0.05)); }));
	}
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 30000000;
	snurra_tile *tile = node.add_tile(state);
	QWidget *waveform = nullptr;
	for (QWidget *one : tile->findChildren<QWidget *>())
		if (one->accessibleName() == QLatin1String("Waveform")) waveform = one;
	QVERIFY(waveform);
	const QString kept = qEnvironmentVariable("SNURRA_CACHE") + QStringLiteral("/peaks/") + snurra_kept_key(path, -1) + QStringLiteral("-4096b");
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(kept), 10000);
	waveform->resize(1900, 200);
	QImage shot(waveform->size(), QImage::Format_RGB32);
	waveform->render(&shot);
	QElapsedTimer took;
	took.start();
	constexpr int FRAMES = 20;
	for (int i = 0; i < FRAMES; ++i) waveform->render(&shot);
	const double each = double(took.nsecsElapsed()) / 1e6 / FRAMES;
	qInfo("the player's waveform at 1900 x 200: %.2f ms a frame", each);
	QVERIFY2(each < 4, qPrintable(QStringLiteral("%1 ms a frame").arg(each)));
}

/*
 * A lane's beats and bars over its track only: before its start and past
 * its end the lane is empty, and a grid drawn there read as beats to come
 * in silence -- half of every lane paused at its start (Xvfb, 2026-12-24).
 */
void embed_test::the_lanes_grid_stands_over_the_track_only() {
	snurra_wave_style::shared().choose_colours(QStringLiteral("deck"));
	auto plain = qScopeGuard([] { snurra_wave_style::shared().choose_colours(QString()); });
	snurra_deck_waves waves;
	waves.set_deck_count(1);
	waves.resize(400, 80);
	snurra_peak even;
	even.all = 0.5f;
	waves.set_peaks(0, 0, std::vector<snurra_peak>(size_t(4 * snurra_deck_waves::COLUMNS_A_SECOND), even));
	snurra_deck_waves::deck where;
	where.loaded = true;
	where.seconds = 1;
	where.length = 4;
	where.beat = 0.5;
	where.first = 0;
	waves.fill = [&where](int, snurra_deck_waves::deck &into) { into = where; };
	QImage shot(waves.size(), QImage::Format_RGB32);
	waves.render(&shot);
	/* Eight seconds across 400 pixels, the playhead at 200: the track from
	 * 150 to 350, a bar at 50 (-2 s) and 250 (2 s), a beat at 375 (4.5 s). */
	const QColor ground = waves.palette().color(QPalette::Base);
	auto said = [&shot](int x, int y) { return QStringLiteral("%1 at %2, %3").arg(shot.pixelColor(x, y).name()).arg(x).arg(y).toUtf8(); };
	QVERIFY2(shot.pixelColor(250, 40) != shot.pixelColor(255, 40), said(250, 40).constData());   /* a bar over the track */
	QVERIFY2(shot.pixelColor(50, 40) == ground, said(50, 40).constData());                        /* none before it */
	QVERIFY2(shot.pixelColor(100, 5) == ground, said(100, 5).constData());
	QVERIFY2(shot.pixelColor(375, 5) == ground, said(375, 5).constData());                        /* nor after it */
}

/*
 * The grid edit's buttons on a phone (project.md #decks-against-market):
 * drawn at the beat lights' height, some 11 px, they were a mouse's.
 * Laid out for a finger, GRID is as high as its lane and a finger wide,
 * and in the mode the buttons are a strip a finger high under the
 * lanes, each pressed at its middle doing what it says; the lane in the
 * mode stays as high as a lane of four on a desktop, and with four
 * decks has half the lanes' room. On the phone's own layout, the lanes
 * are told.
 */
void embed_test::the_grid_edits_buttons_are_a_fingers_on_a_phone() {
	constexpr int FINGER = 32;   /* as every_control_on_a_phone_is_whole_and_within_reach asks */
	for (const int decks : { 2, 4 }) {
		snurra_deck_waves waves;
		waves.set_deck_count(decks);
		waves.set_touch(true);
		snurra_peak even;
		even.all = 0.5f;
		snurra_deck_waves::deck where;
		where.loaded = true;
		where.seconds = 10;
		where.length = 60;
		where.beat = 0.5;
		where.first = 0.1;
		for (int i = 0; i < decks; ++i) waves.set_peaks(i, 0, std::vector<snurra_peak>(size_t(60 * snurra_deck_waves::COLUMNS_A_SECOND), even));
		waves.fill = [&where](int, snurra_deck_waves::deck &into) { into = where; };
		int changes = 0;
		waves.on_grid = [&](int, double first, double beat) {
			where.first = first;
			where.beat = beat;
			++changes;
		};
		waves.resize(412, 112);
		waves.show();
		QVERIFY(QTest::qWaitForWindowExposed(&waves));
		const QString in = QStringLiteral("%1 decks: ").arg(decks);
		/* Out of the mode, GRID on each lane. */
		for (int i = 0; i < decks; ++i) {
			const QRectF toggle = waves.grid_button_rect(i, snurra_deck_waves::grid_toggle);
			QVERIFY2(toggle.width() >= snurra_tile::TOUCH && toggle.height() >= std::min(FINGER * 2 / 3, waves.height() / decks - 2),
			         qPrintable(in + QStringLiteral("deck %1's GRID %2 x %3").arg(i).arg(toggle.width()).arg(toggle.height())));
		}
		QVERIFY(waves.strip_rect().isEmpty());
		const int was = waves.minimumHeight();
		/* Pressed: the strip, and the widget asks a finger more. */
		const int deck = decks - 1;
		QTest::mouseClick(&waves, Qt::LeftButton, {}, waves.grid_button_rect(deck, snurra_deck_waves::grid_toggle).center().toPoint());
		QCOMPARE(waves.grid_edit(), deck);
		QCOMPARE(waves.minimumHeight(), was + snurra_tile::TOUCH);
		waves.resize(412, std::max(112, waves.minimumHeight()));
		const QRectF strip = waves.strip_rect();
		QVERIFY2(strip.height() >= snurra_tile::TOUCH && QRectF(waves.rect()).contains(strip), qPrintable(in + QStringLiteral("the strip %1 high at %2").arg(strip.height()).arg(strip.top())));
		for (int b = 0; b < snurra_deck_waves::grid_buttons; ++b) {
			const QRectF box = waves.grid_button_rect(deck, b);
			QVERIFY2(box.height() >= snurra_tile::TOUCH - 1 && box.width() >= FINGER && strip.adjusted(-0.01, -0.01, 0.01, 0.01).contains(box),
			         qPrintable(in + QStringLiteral("button %1: %2 x %3 at %4, %5").arg(b).arg(box.width()).arg(box.height()).arg(box.left()).arg(box.top())));
			for (int other = 0; other < b; ++other) QVERIFY(!box.intersects(waves.grid_button_rect(deck, other)));
		}
		/* The other lanes' GRID gone while one is in the mode: theirs are
		 * a few pixels high then. */
		for (int i = 0; i < deck; ++i) QVERIFY(waves.grid_button_rect(i, snurra_deck_waves::grid_toggle).isEmpty());
		/* The lane in the mode readable over it, the others still there. */
		double along = 0;
		QCOMPARE(waves.lane_at(waves.grid_button_rect(deck, snurra_deck_waves::grid_here).center(), along), -1);
		int least = waves.height();
		for (int i = 0; i < decks; ++i) {
			int top = -1, foot = -1;
			for (int y = 0; y < int(strip.top()); ++y)
				if (waves.lane_at(QPointF(200, y), along) == i) {
					if (top < 0) top = y;
					foot = y;
				}
			QVERIFY2(top >= 0, qPrintable(in + QStringLiteral("deck %1 has no lane").arg(i)));
			if (i == deck) least = foot - top + 1;
		}
		QVERIFY2(least >= 26, qPrintable(in + QStringLiteral("the lane in the mode %1 high").arg(least)));
		/* Each pressed at its middle does its act. */
		QTest::mouseClick(&waves, Qt::LeftButton, {}, waves.grid_button_rect(deck, snurra_deck_waves::grid_faster).center().toPoint());
		QCOMPARE(changes, 1);
		QTest::mouseClick(&waves, Qt::LeftButton, {}, waves.grid_button_rect(deck, snurra_deck_waves::grid_here).center().toPoint());
		QCOMPARE(changes, 2);
		QTest::mouseClick(&waves, Qt::LeftButton, {}, waves.grid_button_rect(deck, snurra_deck_waves::grid_undo_button).center().toPoint());
		QTest::mouseClick(&waves, Qt::LeftButton, {}, waves.grid_button_rect(deck, snurra_deck_waves::grid_undo_button).center().toPoint());
		QCOMPARE(changes, 4);
		if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) waves.grab().save(QStringLiteral("%1/grid-strip-%2.png").arg(qEnvironmentVariable("SNURRA_SHOTS")).arg(decks));
		/* And out by its GRID: the strip gone, the height given back. */
		QTest::mouseClick(&waves, Qt::LeftButton, {}, waves.grid_button_rect(deck, snurra_deck_waves::grid_toggle).center().toPoint());
		QCOMPARE(waves.grid_edit(), -1);
		QVERIFY(waves.strip_rect().isEmpty());
		QCOMPARE(waves.minimumHeight(), was);
	}
	/* A mouse's lanes keep their small buttons on the lane. */
	{
		snurra_deck_waves waves;
		waves.set_deck_count(2);
		waves.resize(412, 112);
		waves.set_grid_edit(0);
		QVERIFY(waves.strip_rect().isEmpty());
		QVERIFY(waves.grid_button_rect(0, snurra_deck_waves::grid_here).height() < snurra_tile::TOUCH);
	}
#ifdef CONFIG_SNURRA_DJ
	/* The phone's layout tells its lanes. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	snurra_deck_waves *lanes = dj.findChild<snurra_deck_waves *>();
	QVERIFY(lanes && lanes->touch());
	dj.set_layout_by_screen(false);
	QVERIFY(dj.set_layout(QStringLiteral("snurra")));
	QTRY_VERIFY_WITH_TIMEOUT(!lanes->touch(), 1000);
#endif
}

/*
 * The grid edited by hand on a deck's lane (project.md
 * #decks-against-market, rekordbox's grid edit, Traktor's grid tools):
 * outside the mode a drag scratches; in it -- G, or its GRID button --
 * a drag slides the grid as far as the hand at the zoom's seconds a
 * pixel, D puts the bar's one at the playhead, four taps a beat apart
 * set the tempo heard at the deck's, + and - move it 0.01 BPM about the
 * beat at the playhead, and Z takes each change back in turn.
 */
void embed_test::the_grid_is_edited_by_hand_on_its_lane() {
	snurra_deck_waves waves;
	waves.set_deck_count(1);
	waves.resize(400, 80);
	snurra_peak even;
	even.all = 0.5f;
	waves.set_peaks(0, 0, std::vector<snurra_peak>(size_t(60 * snurra_deck_waves::COLUMNS_A_SECOND), even));
	snurra_deck_waves::deck where;
	where.loaded = true;
	where.seconds = 10;
	where.length = 60;
	where.beat = 0.5;
	where.first = 0.1;
	waves.fill = [&where](int, snurra_deck_waves::deck &into) { into = where; };
	int changes = 0;
	waves.on_grid = [&](int deck, double first, double beat) {
		QCOMPARE(deck, 0);
		where.first = first;
		where.beat = beat;
		++changes;
	};
	bool scratched = false;
	waves.on_hand = [&scratched](int, double) { scratched = true; };
	waves.show();
	QVERIFY(QTest::qWaitForWindowExposed(&waves));
	/* Eight seconds across 400 pixels: 50 a second. */
	QCOMPARE(waves.span(), 8.0);
	auto drag = [&waves](int from, int to) {
		QTest::mousePress(&waves, Qt::LeftButton, {}, QPoint(from, 50));
		QMouseEvent moved(QEvent::MouseMove, QPointF(to, 50), waves.mapToGlobal(QPointF(to, 50)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(&waves, &moved);
		QTest::mouseRelease(&waves, Qt::LeftButton, {}, QPoint(to, 50));
	};
	drag(200, 225);
	QVERIFY(scratched);
	QCOMPARE(changes, 0);
	/* Into the mode by its key, the lanes in focus. */
	waves.setFocus();
	QTest::keyClick(&waves, Qt::Key_G);
	QCOMPARE(waves.grid_edit(), 0);
	scratched = false;
	drag(200, 225);
	QVERIFY(!scratched);
	QCOMPARE(changes, 1);
	QVERIFY2(std::abs(where.first - 0.6) < 1e-9, qPrintable(QString::number(where.first)));
	drag(300, 290);
	QVERIFY2(std::abs(where.first - 0.4) < 1e-9, qPrintable(QString::number(where.first)));
	/* The bar's one at the playhead. */
	where.seconds = 10.3;
	QTest::keyClick(&waves, Qt::Key_D);
	QCOMPARE(where.first, 10.3);
	/* Four taps 0.4 s apart, the deck at its own tempo: 150 BPM, the
	 * beat at the playhead held; three set nothing. Heard at 1.25 times
	 * the track, the same taps are a beat of 0.5 s of it. */
	waves.grid_tap(100);
	waves.grid_tap(100.4);
	waves.grid_tap(100.8);
	QCOMPARE(where.beat, 0.5);
	waves.grid_tap(101.2);
	QVERIFY2(std::abs(where.beat - 0.4) < 1e-9, qPrintable(QString::number(where.beat)));
	QVERIFY(std::abs(where.first - 10.3) < 1e-9);
	waves.grid_tap(101.6);   /* more of the same run: one change still */
	QVERIFY(std::abs(where.beat - 0.4) < 1e-9);
	const int after_taps = changes;
	/* 0.01 BPM up, about the beat nearest the playhead: two beats on. */
	where.seconds = 11.1;
	QTest::keyClick(&waves, Qt::Key_Plus);
	QVERIFY2(std::abs(60 / where.beat - 150.01) < 1e-6, qPrintable(QString::number(60 / where.beat, 'f', 4)));
	QVERIFY2(std::abs(where.first + 2 * where.beat - 11.1) < 1e-9, qPrintable(QString::number(where.first + 2 * where.beat, 'f', 6)));
	QCOMPARE(changes, after_taps + 1);
	/* Undone in turn: the nudge, the taps, the downbeat, the drags. */
	QTest::keyClick(&waves, Qt::Key_Z);
	QVERIFY(std::abs(where.beat - 0.4) < 1e-9);
	QTest::keyClick(&waves, Qt::Key_Z);
	QCOMPARE(where.beat, 0.5);
	QCOMPARE(where.first, 10.3);
	QTest::keyClick(&waves, Qt::Key_Z);
	QVERIFY(std::abs(where.first - 0.4) < 1e-9);
	QTest::keyClick(&waves, Qt::Key_Z);
	QVERIFY(std::abs(where.first - 0.6) < 1e-9);
	QTest::keyClick(&waves, Qt::Key_Z);
	QCOMPARE(where.first, 0.1);
	QVERIFY(!waves.grid_undo());
	/* Out by Escape; in again by its button, and its buttons shown. */
	QTest::keyClick(&waves, Qt::Key_Escape);
	QCOMPARE(waves.grid_edit(), -1);
	QVERIFY(waves.grid_button_rect(0, snurra_deck_waves::grid_here).isEmpty());
	const QRectF toggle = waves.grid_button_rect(0, snurra_deck_waves::grid_toggle);
	QVERIFY(!toggle.isEmpty() && QRectF(waves.rect()).contains(toggle));
	QTest::mouseClick(&waves, Qt::LeftButton, {}, toggle.center().toPoint());
	QCOMPARE(waves.grid_edit(), 0);
	const QRectF here = waves.grid_button_rect(0, snurra_deck_waves::grid_here);
	QVERIFY(!here.isEmpty() && QRectF(waves.rect()).contains(here));
	where.seconds = 12;
	QTest::mouseClick(&waves, Qt::LeftButton, {}, here.center().toPoint());
	QCOMPARE(where.first, 12.0);
	/* What a screen reader hears says so. */
	QAccessibleInterface *heard = QAccessible::queryAccessibleInterface(&waves);
	QVERIFY(heard);
	QVERIFY2(heard->text(QAccessible::Value).contains(QLatin1String("grid")), qPrintable(heard->text(QAccessible::Value)));
}

/*
 * The grid edited on a deck's lane is the deck's, kept as a grid set by
 * hand is (beats.h), its keys the lanes' before the view's own: read
 * back for the file, and laid over the scans,
 * so a scan keeps it and what is written beside the music carries it.
 * The bar's one stays where it was put -- brought into the track's
 * first bar, not its first beat.
 */
void embed_test::a_grid_edited_on_a_lane_is_kept_for_the_file() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("grid.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 40, [](int i) { return i % 12000 < 200 ? 12000 : 0; }));
	file.close();
	snurra_cache_beats(file.fileName(), -1, snurra_beat_grid{ 12000, 0, 10, 48000 });
	snurra_dj dj;
	dj.resize(1400, 900);
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>(QStringLiteral("snurra-deck-waves"));
	QVERIFY(deck && waves);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(deck->beats().period, 12000.0, 10000);
	QTRY_VERIFY_WITH_TIMEOUT(waves->columns(0) > 0, 10000);   /* its lane told of it */
	deck->seek_by(7300000);
	QTest::qWait(300);
	const int64_t here = deck->frame_now();
	QVERIFY(here > 48000 * 7);
	dj.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&dj));
	waves->set_grid_edit(0);
	QCOMPARE(waves->grid_edit(), 0);
	QVERIFY(waves->hasFocus());
	/* D, deck A's play among the view's keys, is the grid edit's here:
	 * the bar's one at the playhead, brought into the first bar, and the
	 * deck still stopped. */
	QVERIFY(!deck->playing());
	QTest::keyClick(waves, Qt::Key_D);
	QVERIFY(!deck->playing());
	QTRY_VERIFY2(std::abs(deck->beats().first - double(here % 48000)) < 1.5, qPrintable(QStringLiteral("%1, not %2 (%3 at %4)").arg(deck->beats().first).arg(here % 48000).arg(deck->beats().period).arg(deck->beats().rate)));
	const double one = deck->beats().first;
	snurra_beat_grid kept;
	QVERIFY(snurra_cached_beats(file.fileName(), -1, 48000, kept));
	QVERIFY2(std::abs(kept.first - one) < 1e-6, qPrintable(QStringLiteral("%1 kept, %2 set").arg(kept.first).arg(one)));
	QCOMPARE(kept.period, 12000.0);
	/* A drag of 30 pixels slides it the zoom's seconds a pixel. */
	const QRect lane(0, 0, waves->width(), waves->height() / std::max(1, waves->deck_count()));
	const double moved = 30 * waves->span() / lane.width() * 48000;
	const QPoint from(lane.center().x() - 60, lane.center().y());
	QTest::mousePress(waves, Qt::LeftButton, {}, from);
	QMouseEvent dragged(QEvent::MouseMove, QPointF(from + QPoint(30, 0)), waves->mapToGlobal(QPointF(from + QPoint(30, 0))), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(waves, &dragged);
	QTest::mouseRelease(waves, Qt::LeftButton, {}, from + QPoint(30, 0));
	const double slid = std::fmod(one + moved, 48000);
	QVERIFY2(std::abs(deck->beats().first - slid) < 1.5, qPrintable(QStringLiteral("%1, not %2").arg(deck->beats().first).arg(slid)));
	/* The scans hold it as the hand's. */
	const snurra_scans known = snurra_known_scans(file.fileName());
	QVERIFY(known.value(QStringLiteral("beats")).value.value(QLatin1String("hand")).toBool());
	snurra_beat_grid scanned;
	QVERIFY(snurra_grid_of(known, 48000, scanned));
	QVERIFY2(std::abs(scanned.first - deck->beats().first) < 1e-6, qPrintable(QString::number(scanned.first)));
	/* Taken back: the downbeat's grid again, for the file too. */
	QVERIFY(waves->grid_undo());
	QTRY_VERIFY(std::abs(deck->beats().first - one) < 1.5);
	QVERIFY(snurra_cached_beats(file.fileName(), -1, 48000, kept));
	QVERIFY(std::abs(kept.first - one) < 1.5);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A track's parts on its lane (rekordbox's phrases): a band along the
 * lane's foot, each part in its kind's colour as its found cue has it --
 * the drop red, the breakdown purple -- standing 3 to 1 from the ground
 * on a light desktop and a dark one, nothing before the first part; the
 * part under the pointer in its tooltip, and the one playing in what a
 * screen reader hears.
 */
void embed_test::the_lanes_colour_a_tracks_parts_and_say_them() {
	const QPalette was = QApplication::palette();
	auto restore = qScopeGuard([was] { QApplication::setPalette(was); });
	snurra_wave_style::shared().choose_colours(QStringLiteral("deck"));
	auto plain = qScopeGuard([] { snurra_wave_style::shared().choose_colours(QString()); });
	std::vector<snurra_section> parts(3);
	parts[0].kind = SNURRA_FIRST_BEAT;
	parts[0].at_us = 4000000;
	parts[1].kind = SNURRA_DROP;
	parts[1].at_us = 8000000;
	parts[2].kind = SNURRA_BREAKDOWN;
	parts[2].at_us = 12000000;
	for (const bool dark : { false, true }) {
		QPalette palette = was;
		palette.setColor(QPalette::Base, dark ? QColor(0x1e, 0x1e, 0x1e) : QColor(0xff, 0xff, 0xff));
		palette.setColor(QPalette::Text, dark ? QColor(0xe0, 0xe0, 0xe0) : QColor(0x10, 0x10, 0x10));
		QApplication::setPalette(palette);
		snurra_deck_waves waves;
		waves.set_deck_count(1);
		waves.resize(400, 80);
		snurra_peak even;
		even.all = 0.2f;
		waves.set_peaks(0, 0, std::vector<snurra_peak>(size_t(20 * snurra_deck_waves::COLUMNS_A_SECOND), even));
		snurra_deck_waves::deck where;
		where.loaded = true;
		where.playing = true;
		where.seconds = 9;
		where.length = 16;
		where.parts = &parts;
		waves.fill = [&where](int, snurra_deck_waves::deck &into) { into = where; };
		QImage shot(waves.size(), QImage::Format_RGB32);
		waves.render(&shot);
		/* Eight seconds across 400 pixels, the playhead at 200 (9 s):
		 * 5 s at 0, the first beat to 150, the drop 150 to 350, the
		 * breakdown from 350. */
		const QColor ground = waves.palette().color(QPalette::Base);
		const QColor drop = snurra_mark_on(snurra_tile::colour_of_part(SNURRA_DROP), ground);
		const QColor breakdown = snurra_mark_on(snurra_tile::colour_of_part(SNURRA_BREAKDOWN), ground);
		const int foot = 78;
		auto said = [&shot](int x, int y) { return QStringLiteral("%1 at %2, %3").arg(shot.pixelColor(x, y).name()).arg(x).arg(y).toUtf8(); };
		QVERIFY2(shot.pixelColor(250, foot).rgb() == drop.rgb(), said(250, foot).constData());
		QVERIFY2(shot.pixelColor(380, foot).rgb() == breakdown.rgb(), said(380, foot).constData());
		const QColor blue = snurra_mark_on(snurra_tile::colour_of_part(SNURRA_FIRST_BEAT), ground);
		QVERIFY2(shot.pixelColor(100, foot).rgb() == blue.rgb(), said(100, foot).append(" not ").append(blue.name().toUtf8()).constData());
		QVERIFY(drop != breakdown);
		for (const QColor &mark : { drop, breakdown }) QVERIFY2(snurra_contrast(mark, ground) >= 3, qPrintable(mark.name()));
		/* Its tooltip's words, and the screen reader's. */
		QCOMPARE(waves.part_said(QPointF(250, 40)), QStringLiteral("the drop, 0:08 to 0:12"));
		QAccessibleInterface *heard = QAccessible::queryAccessibleInterface(&waves);
		QVERIFY(heard);
		QVERIFY2(heard->text(QAccessible::Value).startsWith(QLatin1String("deck A playing, the drop, 0:09 of 0:16")), qPrintable(heard->text(QAccessible::Value)));
		/* None known: no band, and nothing said of one. */
		where.parts = nullptr;
		waves.render(&shot);
		QVERIFY2(shot.pixelColor(250, foot).rgb() != drop.rgb(), said(250, foot).constData());
		QVERIFY2(heard->text(QAccessible::Value).startsWith(QLatin1String("deck A playing, 0:09 of 0:16")), qPrintable(heard->text(QAccessible::Value)));
	}
}

/*
 * The deck view's lanes as Traktor's (the holder, 2026-12-08): what has
 * played drawn as what is to come, the playhead red, and the deck's
 * marks on its lane as on its stripe -- the cue an orange point at the
 * top, a hot cue a blue line, a loop playing a green band -- drawn again
 * when a mark is set while the deck stands still.
 */
void embed_test::the_lanes_mark_cues_and_loops_as_traktors_do() {
	snurra_wave_style::shared().choose_colours(QStringLiteral("deck"));
	auto plain = qScopeGuard([] { snurra_wave_style::shared().choose_colours(QString()); });
	snurra_deck_waves waves;
	waves.set_deck_count(1);
	waves.resize(400, 80);
	snurra_peak even;
	even.all = 0.5f;
	waves.set_peaks(0, 0, std::vector<snurra_peak>(size_t(20 * snurra_deck_waves::COLUMNS_A_SECOND), even));
	snurra_deck_waves::deck marks;
	marks.loaded = true;
	marks.seconds = 5;
	waves.fill = [&marks](int, snurra_deck_waves::deck &where) { where = marks; };
	auto shot = [&waves] {
		QImage made(waves.size(), QImage::Format_RGB32);
		waves.render(&made);
		return made;
	};
	/* Eight seconds across 400 pixels: 50 a second, the playhead at 200. */
	QImage bare = shot();
	QCOMPARE(bare.pixelColor(100, 40), bare.pixelColor(300, 40));   /* played as bright as to come */
	QVERIFY2(bare.pixelColor(200, 40).red() > 200 && bare.pixelColor(200, 40).green() < 80, qPrintable(bare.pixelColor(200, 40).name()));
	marks.cue = 6;
	marks.hot[0] = 4;
	marks.loop_from = 2.5;
	marks.loop_to = 3.5;   /* pixels 75 to 125 */
	const QImage marked = shot();
	const QColor cue = marked.pixelColor(250, 1), hot = marked.pixelColor(150, 40), loop = marked.pixelColor(110, 40);
	QVERIFY2(cue.red() > 200 && cue.green() > 120 && cue.blue() < 100, qPrintable(cue.name()));
	QVERIFY2(hot.blue() > 200 && hot.red() < 100, qPrintable(hot.name()));
	QVERIFY2(loop.green() > bare.pixelColor(110, 40).green() && loop.blue() < bare.pixelColor(110, 40).blue(), qPrintable(loop.name() + QLatin1Char(' ') + bare.pixelColor(110, 40).name()));
	QCOMPARE(marked.pixelColor(320, 40), bare.pixelColor(320, 40));   /* and nothing elsewhere */

	/* Shown, a mark set while the deck stands still is drawn at the next
	 * frame. */
	marks = snurra_deck_waves::deck();
	marks.loaded = true;
	marks.seconds = 5;
	waves.show();
	QVERIFY(QTest::qWaitForWindowExposed(&waves));
	QTest::qWait(100);
	int painted = 0;
	struct counter : QObject {
		int *count;
		bool eventFilter(QObject *, QEvent *event) override {
			if (event->type() == QEvent::Paint) ++*count;
			return false;
		}
	} counting;
	counting.count = &painted;
	waves.installEventFilter(&counting);
	QTest::qWait(150);
	QCOMPARE(painted, 0);   /* still: nothing drawn */
	marks.hot[2] = 7;
	QTRY_VERIFY_WITH_TIMEOUT(painted > 0, 1000);
	waves.removeEventFilter(&counting);
}

/*
 * The panel's drums and its parts of the sound (2026-12-10): the effects
 * in groups, whose words cannot be chosen; a part turned off is off the
 * chosen effect and the pads both; a drum pad struck into the loop stays
 * there as the deck takes another track, muted by its pad while "mute" is
 * on and gone with the loop; and a controller reaches them, the pitch
 * over its own range.
 */
void embed_test::a_decks_drums_and_parts_are_on_its_panel() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_media media[2];
	for (int i = 0; i < 2; ++i) {
		media[i].path = dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(media[i].path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 20));
	}
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc30"), QStringLiteral("ch_1_drum_pitch"), snurra_control_kind::absolute);
		bindings.bind(QStringLiteral("pads/ch1/note60"), QStringLiteral("ch_1_fx_low"), snurra_control_kind::button);
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.load(0, media[0]));
	QVERIFY(dj.take_controllers());
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_fx_panel *panel = place->findChild<snurra_fx_panel *>();
	QVERIFY(panel);
	auto named = [panel](const QString &said) -> QToolButton * {
		for (QToolButton *one : panel->findChildren<QToolButton *>())
			if (one->accessibleName() == said) return one;
		return nullptr;
	};
	QComboBox *kind = nullptr;
	for (QComboBox *one : panel->findChildren<QComboBox *>())
		if (one->accessibleName() == QLatin1String("Effect")) kind = one;
	QVERIFY(kind);
	/* Each effect there once, but for the pads'; the groups' words not for
	 * choosing. */
	int effects = 0;
	for (int i = 0; i < kind->count(); ++i) {
		const bool chosen = kind->model()->flags(kind->model()->index(i, 0)) & Qt::ItemIsSelectable;
		QCOMPARE(chosen, kind->itemData(i).isValid());
		effects += chosen;
	}
	QCOMPARE(effects, snurra_fx::KINDS - 1 - 4);
	for (int k = 1; k < snurra_fx::KINDS; ++k)
		QVERIFY2((kind->findData(k) >= 0) != snurra_fx::replaces(snurra_fx::kind_t(k)), snurra_fx::word(snurra_fx::kind_t(k)));

	auto deck = [place] { return place->findChild<snurra_tile *>()->deck(); };
	/* Under a finger the list is menus, the groups and then one's own. */
	panel->set_touch(true);
	auto menu = []() -> QMenu * { return qobject_cast<QMenu *>(QApplication::activePopupWidget()); };
	auto pick = [](QMenu *from, const QString &said) {
		for (QAction *one : from->actions())
			if (one->text() == said) {
				one->trigger();
				from->close();
				return;
			}
		QFAIL(qPrintable(QStringLiteral("no %1").arg(said)));
	};
	kind->showPopup();
	QTRY_VERIFY(menu());
	QCOMPARE(menu()->actions().size(), 9);
	QVERIFY(menu()->actionGeometry(menu()->actions().first()).height() >= 32);
	pick(menu(), QStringLiteral("scenes, down"));
	QTRY_VERIFY(menu() && menu()->actions().size() == 5);
	pick(menu(), QStringLiteral("LPF echo"));
	QTRY_COMPARE(kind->currentData().toInt(), int(snurra_fx::lpf_echo));
	QTRY_VERIFY(!menu());
	panel->set_touch(false);
	named(QStringLiteral("Effect on"))->click();
	QCOMPARE(deck()->fx(0).bands(), unsigned(snurra_fx::ALL));
	auto knob = [panel](const QString &said) -> QDial * {
		for (QDial *one : panel->findChildren<QDial *>())
			if (one->accessibleName() == said) return one;
		return nullptr;
	};
	knob(QStringLiteral("Effects on the highs"))->setValue(40);
	QCOMPARE(deck()->fx(0).share(2), 0.4f);
	knob(QStringLiteral("Effects on the highs"))->setValue(100);
	knob(QStringLiteral("Effects on the lows"))->setValue(0);
	/* A scene's last knob, there for those that have one. */
	QVERIFY(knob(QStringLiteral("Effect last knob"))->isHidden());
	kind->setCurrentIndex(kind->findData(int(snurra_fx::noise_up)));
	QVERIFY(!knob(QStringLiteral("Effect last knob"))->isHidden());
	knob(QStringLiteral("Effect last knob"))->setValue(90);
	QCOMPARE(deck()->fx(0).extra(), 0.9f);
	QCOMPARE(deck()->fx(0).bands(), unsigned(snurra_fx::MID | snurra_fx::HIGH));
	QToolButton *roll = named(QStringLiteral("Roll 1/4"));
	emit roll->pressed();
	QCOMPARE(deck()->fx(1).bands(), unsigned(snurra_fx::MID | snurra_fx::HIGH));
	emit roll->released();
	/* Slid along the pads while held: the length under the finger, the
	 * hold its own until it is let go. */
	panel->show_pads(true);
	QTest::qWait(50);
	QToolButton *shorter = named(QStringLiteral("Roll 1/16"));
	const QPoint middle = roll->rect().center();
	QTest::mousePress(roll, Qt::LeftButton, Qt::NoModifier, middle);
	QVERIFY(deck()->fx(1).on());
	QCOMPARE(deck()->fx(1).beats(), 0.25f);
	QTest::mouseMove(roll, roll->mapFrom(panel, shorter->mapTo(panel, shorter->rect().center())));
	QCOMPARE(deck()->fx(1).beats(), 0.0625f);
	QVERIFY(deck()->fx(1).on() && shorter->isDown() && !roll->isDown());
	QTest::mouseRelease(roll, Qt::LeftButton, Qt::NoModifier, QPoint(-200, 5));
	QVERIFY(!deck()->fx(1).on() && !shorter->isDown() && !roll->isDown());
	/* A drum pad struck once, then slid: again and again, the shorter
	 * the further right, and let go. */
	QToolButton *hat = named(QStringLiteral("Hat"));
	QTest::mousePress(hat, Qt::LeftButton, Qt::NoModifier, QPoint(4, 8));
	QVERIFY(!deck()->fx(1).held(snurra_fx::hat));
	const int step = int(std::ceil(std::max(16.0, hat->width() * 0.6)));
	QTest::mouseMove(hat, QPoint(4 + 2 * step, 8));
	QVERIFY(deck()->fx(1).held(snurra_fx::hat));
	QCOMPARE(deck()->fx(1).hold_beats(), 0.5f);
	QTest::mouseMove(hat, QPoint(4 + 9 * step, 8));
	QCOMPARE(deck()->fx(1).hold_beats(), 0.0625f);
	QTest::mouseRelease(hat, Qt::LeftButton, Qt::NoModifier, QPoint(4 + 9 * step, 8));
	QVERIFY(!deck()->fx(1).held(snurra_fx::hat) && !hat->isDown());
	panel->show_pads(false);

	named(QStringLiteral("Drum loop"))->click();
	QVERIFY(deck()->fx(1).loop());
	QToolButton *kick = named(QStringLiteral("Kick"));
	emit kick->pressed();
	emit kick->released();
	QTRY_VERIFY_WITH_TIMEOUT(deck()->fx(1).steps(snurra_fx::kick) != 0, 2000);
	const uint32_t steps = deck()->fx(1).steps(snurra_fx::kick);
	named(QStringLiteral("Drum mute"))->click();
	emit kick->pressed();
	emit kick->released();
	QVERIFY(deck()->fx(1).muted(snurra_fx::kick) && kick->font().strikeOut());
	QCOMPARE(deck()->fx(1).steps(snurra_fx::kick), steps);
	/* Another track: the loop as it was. */
	snurra_deck *before = deck();
	QVERIFY(dj.load(0, media[1]));
	QTest::qWait(50);
	QVERIFY(deck() != before);
	QVERIFY(deck()->fx(1).loop() && deck()->fx(1).muted(snurra_fx::kick));
	QCOMPARE(deck()->fx(1).steps(snurra_fx::kick), steps);
	QCOMPARE(deck()->fx(0).bands(), unsigned(snurra_fx::MID | snurra_fx::HIGH));
	named(QStringLiteral("Drum loop"))->click();
	QVERIFY(!deck()->fx(1).loop() && !kick->font().strikeOut());
	QCOMPARE(deck()->fx(1).steps(snurra_fx::kick), 0u);

	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_midi_event event;
	event.port = QStringLiteral("pads");
	event.number = 30;
	event.at_us = snurra_clock_us() + 2000000;
	for (const auto &[value, pitch] : { std::pair{ 127, 12 }, { 0, -12 } }) {
		event.value = value;
		controller->take(event);
		for (QDial *knob : panel->findChildren<QDial *>())
			if (knob->accessibleName() == QLatin1String("Drum pitch")) QCOMPARE(knob->value(), pitch);
	}
	event.kind = snurra_midi_event::note_on;
	event.number = 60;
	event.value = 127;
	controller->take(event);
	QCOMPARE(deck()->fx(0).bands(), unsigned(snurra_fx::ALL));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A deck's effects on screen (fx_panel.h): nothing made for a deck
 * never touched; the effect chosen and turned on is its first unit, the
 * knobs its amount; a roll pad held is its second unit, let go off; a
 * brake ends with the deck stopped; each learnable on a controller by its
 * name; and the panel a part of the layout, compact's leaving it out.
 */
void embed_test::a_decks_effects_are_on_its_panel() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QWidget *panel = place->findChild<QWidget *>(QStringLiteral("snurra-fx"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(panel && tile);
	QTRY_VERIFY(panel->isVisible());
	snurra_deck *deck = tile->deck();
	QVERIFY(!deck->has_fx());
	auto named = [panel](const QString &said) -> QWidget * {
		for (QWidget *one : panel->findChildren<QWidget *>())
			if (one->accessibleName() == said) return one;
		return nullptr;
	};
	auto *kind = qobject_cast<QComboBox *>(named(QStringLiteral("Effect")));
	auto *on = qobject_cast<QToolButton *>(named(QStringLiteral("Effect on")));
	auto *amount = qobject_cast<QDial *>(named(QStringLiteral("Effect amount")));
	auto *roll = qobject_cast<QToolButton *>(named(QStringLiteral("Roll 1/4")));
	auto *brake = qobject_cast<QToolButton *>(named(QStringLiteral("Brake")));
	QVERIFY(kind && on && amount && roll && brake);
	kind->setCurrentIndex(kind->findData(int(snurra_fx::reverb)));
	QVERIFY(!deck->has_fx());   /* chosen, not yet on: still nothing */
	QTest::mouseClick(on, Qt::LeftButton);
	QVERIFY(deck->has_fx());
	QCOMPARE(deck->fx(0).kind(), snurra_fx::reverb);
	QVERIFY(deck->fx(0).on());
	amount->setValue(80);
	QCOMPARE(deck->fx(0).amount(), 0.8f);
	QTest::mouseClick(on, Qt::LeftButton);
	QVERIFY(!deck->fx(0).on());

	/* The pads folded away until opened, which every panel follows and
	 * the settings keep; closed again, the default, nothing kept. */
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	auto *pads = qobject_cast<QToolButton *>(named(QStringLiteral("Effect pads")));
	QVERIFY(pads && !roll->isVisible());
	QVERIFY(!kept.contains(QStringLiteral("decks/effect_pads")));
	const int folded = panel->height();
	QTest::mouseClick(pads, Qt::LeftButton);
	QTRY_VERIFY(roll->isVisible() && panel->height() > folded);
	kept.sync();
	QCOMPARE(kept.value(QStringLiteral("decks/effect_pads")).toBool(), true);
	auto *other = dynamic_cast<snurra_fx_panel *>(
	        dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<QWidget *>(QStringLiteral("snurra-fx")));
	QVERIFY(other && other->pads_shown());

	/* The master's, with the MASTER section; none in a layout with no
	 * place for them. */
	QWidget *over_all = dj.findChild<QWidget *>(QStringLiteral("snurra-master-fx"));
	QToolButton *master = dj.findChild<QToolButton *>(QStringLiteral("snurra-master-toggle"));
	QVERIFY(over_all && master && !over_all->isVisible());
	master->click();
	QTRY_VERIFY(over_all->isVisible());
	dj.choose_layout(QStringLiteral("compact"));
	QVERIFY(over_all->isHidden());
	dj.choose_layout(QString());
	QTRY_VERIFY(over_all->isVisible());
	master->click();
	QVERIFY(over_all->isHidden());

	QTest::mousePress(roll, Qt::LeftButton);
	QCOMPARE(deck->fx(1).kind(), snurra_fx::roll);
	QCOMPARE(deck->fx(1).beats(), 0.25f);
	QVERIFY(deck->fx(1).on());
	QTest::mouseRelease(roll, Qt::LeftButton);
	QVERIFY(!deck->fx(1).on());

	/* A brake: two beats -- a second, with no grid -- and stopped. */
	tile->set_playing(true);
	QVERIFY(tile->playing());
	QTest::mouseClick(brake, Qt::LeftButton);
	QCOMPARE(deck->fx(1).kind(), snurra_fx::brake);
	QVERIFY(deck->fx(1).on());
	QTest::qWait(500);
	QVERIFY(tile->playing());
	QTRY_VERIFY_WITH_TIMEOUT(!tile->playing(), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(!deck->fx(1).on(), 1000);

	/* A drum pad: a kick, sounding through the deck's pads' unit. */
	auto *kick = qobject_cast<QToolButton *>(named(QStringLiteral("Kick")));
	QVERIFY(kick);
	QTest::mouseClick(kick, Qt::LeftButton);
	QTRY_VERIFY_WITH_TIMEOUT(deck->fx(1).active(), 1000);
	QTRY_VERIFY_WITH_TIMEOUT(!deck->fx(1).active(), 2000);

	/* Learnable, by name. */
	if (dj.take_controllers()) {
		QCOMPARE(kick->property("snurra_control").toString(), QStringLiteral("ch_1_fx_kick"));
		QCOMPARE(on->property("snurra_control").toString(), QStringLiteral("ch_1_fx_on"));
		QCOMPARE(roll->property("snurra_control").toString(), QStringLiteral("ch_1_roll_1_4"));
		QCOMPARE(brake->property("snurra_control").toString(), QStringLiteral("ch_1_fx_brake"));
		QWidget *all_on = nullptr;
		for (QWidget *one : over_all->findChildren<QWidget *>())
			if (one->accessibleName() == QLatin1String("Effect on")) all_on = one;
		QVERIFY(all_on);
		QCOMPARE(all_on->property("snurra_control").toString(), QStringLiteral("master_fx_on"));
	}
	QTest::mouseClick(pads, Qt::LeftButton);
	QTRY_VERIFY(!roll->isVisible());
	kept.sync();
	QVERIFY(!kept.contains(QStringLiteral("decks/effect_pads")));

	dj.choose_layout(QStringLiteral("compact"));
	QTRY_VERIFY(!panel->isVisible());
	dj.choose_layout(QString());
	QTRY_VERIFY(panel->isVisible());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A tile dropped from its window goes at the event loop's next turn, and
 * its deck, retired at once, must not go before it: its tick reads the
 * deck ten times a second. The deck retired, half a second on the engine
 * still has it while the tile is there, and lets go of it after.
 */
void embed_test::a_deck_outlives_the_tile_that_reads_it() {
	snurra_engine engine(QStringLiteral("null"), nullptr);
	snurra_tile_state state = placed(QStringLiteral("tone:220"), 0, 0);
	snurra_deck *deck = engine.add(snurra_tile::start_for(state, engine.rate()));
	QVERIFY(deck);
	snurra_tile *tile = new snurra_tile(state, deck);
	engine.retire(deck);
	QTest::qWait(500);
	QVERIFY2(engine.busy(), "the deck was deleted under its tile");
	delete tile;
	QTRY_VERIFY_WITH_TIMEOUT(!engine.busy(), 2000);
}

/*
 * How every waveform looks (wave_style.h): nothing kept until chosen;
 * coloured by where its sound sits, a low column red and a high one blue
 * in the spectrum, a column's own colour in the plain look; and chosen,
 * kept and every waveform drawn again in it -- the deck view's lanes
 * and a tile's.
 */
/*
 * Peaks are drawn into a lane's image at most four times a second. Those
 * that came within the quarter second of the last drawing were left out,
 * and a deck standing still -- loaded, not played -- asked for no frame
 * after, so its scrolling waveform stayed empty until it played (seen in
 * Xvfb, 2026-12-13). The view asks again until they are drawn.
 */
void embed_test::a_deck_standing_still_shows_the_peaks_that_come() {
	snurra_deck_waves waves;
	waves.set_deck_count(1);
	waves.resize(400, 80);
	waves.fill = [](int, snurra_deck_waves::deck &where) {
		where.loaded = true;
		where.seconds = 5;
	};
	struct paints : QObject {
		QElapsedTimer since;
		int late = 0;
		bool eventFilter(QObject *, QEvent *event) override {
			if (event->type() == QEvent::Paint && since.isValid() && since.elapsed() > 100) ++late;
			return false;
		}
	} counted;
	waves.installEventFilter(&counted);
	waves.show();
	QVERIFY(QTest::qWaitForWindowExposed(&waves));
	QTest::qWait(60);   /* drawn once, with nothing */
	snurra_peak loud;
	loud.all = 0.9f;
	waves.set_peaks(0, 0, std::vector<snurra_peak>(size_t(20 * snurra_deck_waves::COLUMNS_A_SECOND), loud));
	counted.since.start();
	QTest::qWait(800);
	QVERIFY2(counted.late > 0, "no frame drawn once the quarter second was up: the peaks never shown");
	/* And then it is still again: no frame asked for ever after. */
	const int then = counted.late;
	QTest::qWait(300);
	QVERIFY2(counted.late - then <= 1, qPrintable(QString::number(counted.late - then)));
}

void embed_test::a_waveforms_look_is_chosen_and_kept() {
	snurra_wave_style &style = snurra_wave_style::shared();
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QVERIFY(!kept.contains(QStringLiteral("waveform/colours")) && !kept.contains(QStringLiteral("waveform/shape")));
	QCOMPARE(style.colours(), snurra_wave_style::spectrum);
	QCOMPARE(style.shape(), snurra_wave_style::filled);
	snurra_peak low, high;
	low.all = high.all = 0.5f;
	low.low = 200;
	high.high = 200;
	const QColor base(0x80, 0x80, 0x80), ground(Qt::black);
	auto said = [](const QColor &c) { return qPrintable(c.name()); };
	QVERIFY2(style.colour_of(low, base, ground).red() > 2 * style.colour_of(low, base, ground).blue(), said(style.colour_of(low, base, ground)));
	QVERIFY2(style.colour_of(high, base, ground).blue() > 2 * style.colour_of(high, base, ground).red(), said(style.colour_of(high, base, ground)));
	/* Played, dimmed toward the ground. */
	QVERIFY(style.colour_of(low, base, ground, 0.4).red() < style.colour_of(low, base, ground).red());

	/* A lane of low columns, then the look chosen: drawn again. */
	snurra_deck_waves waves;
	waves.set_deck_count(1);
	waves.resize(400, 80);
	waves.set_peaks(0, 0, std::vector<snurra_peak>(size_t(20 * snurra_deck_waves::COLUMNS_A_SECOND), low));
	waves.fill = [](int, snurra_deck_waves::deck &where) {
		where.loaded = true;
		where.seconds = 5;
	};
	auto lane_pixel = [&waves] {
		QImage shot(waves.size(), QImage::Format_RGB32);
		waves.render(&shot);
		return shot.pixelColor(300, 40);   /* to come, on the middle line */
	};
	const QColor spectrum = lane_pixel();
	QVERIFY2(spectrum.red() > 2 * spectrum.blue(), said(spectrum));
	style.choose_colours(QStringLiteral("deck"));
	QCOMPARE(kept.value(QStringLiteral("waveform/colours")).toString(), QStringLiteral("deck"));
	const QColor plain = lane_pixel();
	QVERIFY2(plain == snurra_deck_waves::colour_of(0), said(plain));
	style.choose_shape(QStringLiteral("half"));
	QCOMPARE(kept.value(QStringLiteral("waveform/shape")).toString(), QStringLiteral("half"));
	/* Half: nothing above the middle of the lane, colour at its foot. */
	{
		QImage shot(waves.size(), QImage::Format_RGB32);
		waves.render(&shot);
		QVERIFY2(shot.pixelColor(300, 8) != snurra_deck_waves::colour_of(0), said(shot.pixelColor(300, 8)));
		QVERIFY2(shot.pixelColor(300, 74) == snurra_deck_waves::colour_of(0), said(shot.pixelColor(300, 74)));
	}

	/* A tile's waveform, a low tone's, follows the look too. */
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("low.wav"));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 2, [](int i) { return int(12000 * std::sin(2 * M_PI * 80.0 * i / 48000)); }));
	file.close();
	style.choose_shape(QString());
	style.choose_colours(QString());
	QVERIFY(!kept.contains(QStringLiteral("waveform/colours")) && !kept.contains(QStringLiteral("waveform/shape")));
	snurra_node node;
	snurra_tile *tile = node.add_tile(placed(path, 0, 0));
	QWidget *wave = waveform_of(tile);
	QVERIFY(wave);
	const QString kept_peaks = qEnvironmentVariable("SNURRA_CACHE") + QStringLiteral("/peaks/") + snurra_kept_key(path, -1) + QStringLiteral("-4096b");
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(kept_peaks), 10000);
	/* Its own width, as its tile lays it out: three quarters along. */
	auto tile_pixel = [wave] {
		QImage shot(wave->size(), QImage::Format_ARGB32);
		shot.fill(Qt::black);
		wave->render(&shot);
		return shot.pixelColor(wave->width() * 3 / 4, wave->height() / 2);
	};
	QTRY_VERIFY_WITH_TIMEOUT(tile_pixel().red() > 2 * tile_pixel().blue(), 3000);
	style.choose_colours(QStringLiteral("ultraviolet"));
	const QColor violet = tile_pixel();
	QVERIFY2(violet.blue() > violet.green() && violet.red() > violet.green(), said(violet));
	style.choose_colours(QString());
	QVERIFY(!kept.contains(QStringLiteral("waveform/colours")));
}

/*
 * The waveforms' cost and reach (the holder, 2026-11-25: "they still have
 * bad performance, can't zoom out enough (we have following tracks)"):
 * four decks of a three hour set's peaks, a hundred columns a second,
 * drawn a maximized window wide, zoomed in to 8 s and out to 600 s --
 * ten minutes, the tracks that follow in view. Each frame is timed.
 */
void embed_test::the_waveforms_draw_cheaply_and_zoom_out_to_the_set() {
	snurra_deck_waves waves;
	waves.set_deck_count(4);
	const int columns = 3 * 3600 * snurra_deck_waves::COLUMNS_A_SECOND;
	std::vector<snurra_peak> peaks(static_cast<size_t>(columns));
	for (int i = 0; i < columns; ++i) {
		peaks[size_t(i)].all = float(0.5 + 0.5 * std::sin(i * 0.37));
		peaks[size_t(i)].low = snurra_peak::band(peaks[size_t(i)].all);
		peaks[size_t(i)].mid = uint8_t(i % 200);
		peaks[size_t(i)].high = uint8_t(i * 7 % 256);
	}
	for (int deck = 0; deck < 4; ++deck) waves.set_peaks(deck, 0, peaks);
	/* Playing: each frame drawn a sixtieth of a second later, as a
	 * screen at 60 Hz shows it. */
	int frame = 0;
	waves.fill = [&frame](int deck, snurra_deck_waves::deck &where) {
		where.loaded = true;
		where.seconds = 3600 + deck * 7 + frame / 60.0;
		where.beat = 0.5;
		where.playing = true;
	};
	waves.resize(1900, 400);
	QImage shot(waves.size(), QImage::Format_RGB32);
	for (double span : { 8.0, 600.0 }) {
		waves.set_span(span);
		QCOMPARE(waves.span(), span);
		waves.render(&shot);   /* the first, which may build what the rest reuse */
		QElapsedTimer took;
		took.start();
		constexpr int FRAMES = 20;
		for (int i = 0; i < FRAMES; ++i) {
			++frame;
			waves.render(&shot);
		}
		const double each = double(took.nsecsElapsed()) / 1e6 / FRAMES;
		qInfo("waveforms, 4 decks at 1900 x 400, %g s across: %.2f ms a frame", span, each);
		QVERIFY2(each < 16, qPrintable(QStringLiteral("%1 ms a frame at %2 s").arg(each).arg(span)));
	}
	/* What was kept and shifted frame by frame is what a fresh drawing at
	 * the same place shows: the same at all but a few pixels' edges. */
	waves.set_span(8);
	for (int i = 0; i < 90; ++i) {
		++frame;
		waves.render(&shot);
	}
	snurra_deck_waves fresh;
	fresh.set_deck_count(4);
	for (int deck = 0; deck < 4; ++deck) fresh.set_peaks(deck, 0, peaks);
	fresh.fill = waves.fill;
	fresh.resize(waves.size());
	fresh.set_span(8);
	QImage drawn(fresh.size(), QImage::Format_RGB32);
	fresh.render(&drawn);
	qint64 differ = 0;
	for (int y = 0; y < shot.height(); ++y)
		for (int x = 0; x < shot.width(); ++x)
			if (shot.pixel(x, y) != drawn.pixel(x, y)) ++differ;
	qInfo("kept against fresh: %lld pixels of %lld differ", differ, qint64(shot.width()) * shot.height());
	QVERIFY2(differ < qint64(shot.width()) * shot.height() / 100, qPrintable(QStringLiteral("%1 pixels differ").arg(differ)));
}

/*
 * The master in the player (the holder, 2026-11-25: "the player should
 * extend its tiles with different stuff downwards. And/or have them
 * separate into windows"): the window's bar has "master", which opens a
 * drawer under the panel, and closes it; its own button puts it in a
 * window of its own, which closed brings it back; a level turned there
 * reaches the engine, read back when it opens again; and effects over
 * all the player plays, a release effect stopping it.
 */
/*
 * The holder, 2026-12-12: "the player title is covered by buttons so it is
 * hard to figure out where to move a window around". Narrow, the bar keeps
 * its title's first sixteen characters or so and folds "decks", "master"
 * and "record" into "more", whose menu does what they did; wide, all are
 * on the bar and "more" is gone.
 */
/*
 * Android's fonts are sized in pixels, their point size -1: a word made
 * smaller as pointSizeF() * 0.8 was refused and never changed (the
 * Fold3's log, 2026-12-13). Scaled by pixels there, by points here.
 */
void embed_test::a_font_sized_in_pixels_is_scaled_too() {
	QFont pixels;
	pixels.setPixelSize(20);
	snurra_scale_font(pixels, 0.8);
	QCOMPARE(pixels.pixelSize(), 16);
	snurra_scale_font(pixels, 1.6);
	QCOMPARE(pixels.pixelSize(), 26);
	QFont points;
	points.setPointSizeF(10);
	snurra_scale_font(points, 0.8);
	QCOMPARE(points.pointSizeF(), 8.0);
}

void embed_test::a_narrow_players_bar_keeps_its_title_readable() {
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	for (const char *tone : { "tone:440", "tone:220" }) {
		snurra_tile_state state;
		state.source = QLatin1String(tone);
		state.duration_us = 4000000;
		node.add_tile(state);
	}
	QLabel *title = node.findChild<QLabel *>(QStringLiteral("snurra-bar-title"));
	QToolButton *more = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-more"));
	QToolButton *decks = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-decks"));
	QToolButton *master = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-master"));
	QVERIFY(title && more && decks && master);
	const int readable = std::min(title->fontMetrics().horizontalAdvance(title->text()),
	                              title->fontMetrics().averageCharWidth() * 16);
	node.resize(280, node.height());
	QTRY_VERIFY_WITH_TIMEOUT(node.width() <= 300, 2000);
	QTRY_VERIFY_WITH_TIMEOUT(title->width() >= readable, 2000);
	QVERIFY(more->isVisible());
	QVERIFY(!decks->isVisible());
	/* The menu has what was folded, and master there opens the master. */
	QAction *chosen = nullptr;   /* gone with the menu: only whether there was one */
	QString chosen_text;
	QStringList offered;
	QTimer::singleShot(200, [&] {
		if (QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
			for (QAction *action : menu->actions()) {
				offered << action->objectName();
				if (action->objectName() == QLatin1String("snurra-bar-master")) {
					chosen = action;
					chosen_text = action->text();
				}
			}
			if (chosen) chosen->trigger();
			menu->close();
		}
	});
	more->click();
	QVERIFY(offered.contains(QStringLiteral("snurra-bar-decks")));
	QVERIFY(chosen);
	/* By its name: its tip, a sentence, made the menu as wide as the screen. */
	QCOMPARE(chosen_text, master->accessibleName());
	QVERIFY(master->isChecked());
	master->setChecked(false);
	/* Wide, nothing folded. */
	node.resize(900, node.height());
	QTRY_VERIFY_WITH_TIMEOUT(decks->isVisible() && master->isVisible(), 2000);
	QVERIFY(!more->isVisible());
}

void embed_test::the_players_master_opens_from_its_bar() {
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	state.controls = true;
	node.add_tile(state);
	QToolButton *toggle = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-master"));
	QVERIFY(toggle);
	toggle->click();
	/* A drawer, downward from the panel, inside the window. */
	QWidget *drawer = node.findChild<QWidget *>(QStringLiteral("snurra-master-drawer"));
	QVERIFY(drawer && drawer->isVisible());
	QCOMPARE(drawer->window(), static_cast<QWidget *>(&node));
	QDial *level = nullptr;
	for (QDial *one : drawer->findChildren<QDial *>())
		if (one->accessibleName() == QLatin1String("Master level")) level = one;
	QVERIFY(level);
	level->setValue(50);
	/* A knob clicked keeps no keys: the arrows still go to the window,
	 * to seek, not to turn the master. Tab alone reaches it. */
	for (QWidget *one : drawer->findChildren<QWidget *>())
		QVERIFY2(!(one->focusPolicy() & Qt::ClickFocus), qPrintable(one->metaObject()->className() + QStringLiteral(" ") + one->accessibleName()));
	/* Apart: a window of its own; closed, back as the drawer. */
	QToolButton *apart = drawer->findChild<QToolButton *>(QStringLiteral("snurra-master-apart"));
	QVERIFY(apart);
	apart->click();
	QWidget *window = node.findChild<QWidget *>(QStringLiteral("snurra-master-window"));
	QVERIFY(window && window->isVisible());
	QCOMPARE(drawer->window(), window);
	window->close();
	QTRY_COMPARE_WITH_TIMEOUT(drawer->window(), static_cast<QWidget *>(&node), 1000);
	QVERIFY(drawer->isVisible());
	toggle->click();
	QVERIFY(!drawer->isVisible());
	level->blockSignals(true);
	level->setValue(100);
	level->blockSignals(false);
	toggle->click();
	QCOMPARE(level->value(), 50);   /* read back from the engine */
	level->setValue(100);

#ifdef CONFIG_SNURRA_FX
	/* Effects over all it plays: none made until one is turned on, then
	 * its engine's own; a brake ends with the player stopped. */
	snurra_engine *engine = node.findChild<snurra_engine *>();
	snurra_tile *tile = node.findChild<snurra_tile *>();
	QWidget *effects = drawer->findChild<QWidget *>(QStringLiteral("snurra-master-fx"));
	QVERIFY(engine && tile && effects && effects->isVisible());
	auto pad = [effects](const QString &said) -> QToolButton * {
		for (QToolButton *one : effects->findChildren<QToolButton *>())
			if (one->accessibleName() == said) return one;
		return nullptr;
	};
	QVERIFY(!engine->has_master_fx());
	QVERIFY(pad(QStringLiteral("Effect on")) && pad(QStringLiteral("Brake")));
	pad(QStringLiteral("Effect on"))->click();
	QVERIFY(engine->has_master_fx() && engine->master_fx(0).on());
	pad(QStringLiteral("Effect on"))->click();
	QVERIFY(!engine->master_fx(0).on());
	tile->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->playing(), 2000);
	pad(QStringLiteral("Brake"))->click();
	QVERIFY(engine->master_fx(1).on());
	QTRY_VERIFY_WITH_TIMEOUT(!tile->playing(), 3000);
	QTRY_VERIFY_WITH_TIMEOUT(!engine->master_fx(1).on(), 1000);
#endif
}

/*
 * The pads opened in a player's master drawer and closed again (the
 * holder, 2026-12-14: "Opening pads in player then closing it breaks the
 * layout"): the window as it was, its shape around what it shows.
 */
void embed_test::a_players_pads_opened_and_closed_leave_it_as_it_was() {
#ifdef CONFIG_SNURRA_FX
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	state.controls = true;
	node.add_tile(state);
	QToolButton *toggle = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-master"));
	QVERIFY(toggle);
	toggle->click();
	QWidget *drawer = node.findChild<QWidget *>(QStringLiteral("snurra-master-drawer"));
	QVERIFY(drawer && drawer->isVisible());
	QToolButton *pads = nullptr;
	for (QToolButton *one : drawer->findChildren<QToolButton *>())
		if (one->accessibleName() == QLatin1String("Effect pads")) pads = one;
	QVERIFY(pads);
	if (pads->isChecked()) pads->click();
	QTest::qWait(300);
	const QSize size = node.size();
	const QRect place = drawer->geometry();
	const QRect shape = node.mask().boundingRect();
	pads->click();
	QTRY_VERIFY_WITH_TIMEOUT(node.height() > size.height(), 1000);
	QVERIFY(drawer->geometry().bottom() < node.height());
	pads->click();
	QTRY_COMPARE_WITH_TIMEOUT(node.size(), size, 1000);
	QCOMPARE(drawer->geometry(), place);
	QCOMPARE(node.mask().boundingRect(), shape);
	/* The drawer itself closed: the window as before it was opened. */
	toggle->click();
	QTRY_VERIFY_WITH_TIMEOUT(node.height() < size.height() - place.height() + 4, 1000);
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * Names shown (names.h; the holder, 2026-12-14: "strip the download
 * stamp from displayed names as a default on option, everything about
 * displayed name should be configurable"): the holder's own kind of name
 * through each choice, and a choice made reaching a player's bar and
 * title, its tile and the library at once; the defaults followed again
 * keep nothing.
 */
void embed_test::names_are_shown_as_chosen_everywhere_at_once() {
	const QString theirs = QStringLiteral("20261002T140010Z_Groovix_-_CLASSIC_DISCO_FUNK_[ftQQAvj74KI].webm");
	snurra_name_rules rules;
	QCOMPARE(snurra_shown_name(theirs, rules), QStringLiteral("Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"));
	QCOMPARE(snurra_shown_name(QStringLiteral("/music/a/") + theirs, rules), QStringLiteral("Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"));
	rules.id = false;
	QCOMPARE(snurra_shown_name(theirs, rules), QStringLiteral("Groovix - CLASSIC DISCO FUNK"));
	QCOMPARE(snurra_shown_name(QStringLiteral("Song_Name-ftQQAvj74KI.opus"), rules), QStringLiteral("Song Name"));
	rules.ending = true;
	QCOMPARE(snurra_shown_name(theirs, rules), QStringLiteral("Groovix - CLASSIC DISCO FUNK.webm"));
	rules = snurra_name_rules();
	rules.stamp = false;
	QCOMPARE(snurra_shown_name(theirs, rules), QStringLiteral("20261002T140010Z Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"));
	rules.spaces = false;
	QCOMPARE(snurra_shown_name(theirs, rules), QStringLiteral("20261002T140010Z_Groovix_-_CLASSIC_DISCO_FUNK_[ftQQAvj74KI]"));
	rules = snurra_name_rules();
	QCOMPARE(snurra_shown_name(QStringLiteral("2026-10-02 Live set.flac"), rules), QStringLiteral("Live set"));
	QCOMPARE(snurra_shown_name(QStringLiteral("song.wav"), rules), QStringLiteral("song"));
	QCOMPARE(snurra_shown_name(QStringLiteral("song.stem.mka"), rules), QStringLiteral("song"));
	QCOMPARE(snurra_shown_name(QStringLiteral("1999 - remaster.mp3"), rules), QStringLiteral("1999 - remaster"));
	/* Nothing left but the stamp: shown whole. */
	QCOMPARE(snurra_shown_name(QStringLiteral("20261002T140010Z.webm"), rules), QStringLiteral("20261002T140010Z"));

	QTemporaryDir dir;
	const QString path = dir.filePath(theirs);
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	snurra_library library(dir.path());
	library.resize(400, 300);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QTreeView *view = library.findChild<QTreeView *>();
	QVERIFY(view);
	auto listed = [view] {
		for (int row = 0; row < view->model()->rowCount(); ++row) {
			const QString one = view->model()->index(row, 0).data().toString();
			if (one.contains(QLatin1String("Groovix"))) return one;
		}
		return QString();
	};
	QTRY_COMPARE_WITH_TIMEOUT(listed(), QStringLiteral("Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"), 2000);

	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = path;
	state.controls = true;
	node.add_tile(state);
	snurra_tile *tile = node.findChild<snurra_tile *>();
	QVERIFY(tile);
	QCOMPARE(tile->title(), QStringLiteral("Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"));
	QTRY_COMPARE_WITH_TIMEOUT(node.windowTitle(), tile->title(), 1000);

	QMenu menu;
	snurra_add_names_menu(&menu);
	QAction *stamp = menu.findChild<QAction *>(QStringLiteral("snurra-names-stamp"));
	QAction *defaults = menu.findChild<QAction *>(QStringLiteral("snurra-names-default"));
	QVERIFY(stamp && defaults && stamp->isChecked() && defaults->isChecked());
	stamp->trigger();
	const QString stamped = QStringLiteral("20261002T140010Z Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]");
	QCOMPARE(tile->title(), stamped);
	QTRY_COMPARE_WITH_TIMEOUT(node.windowTitle(), stamped, 1000);
	QCOMPARE(listed(), stamped);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("names/stamp")).toBool(), false);
	/* The defaults followed again: nothing kept, and shown as at first. */
	defaults->trigger();
	QCOMPARE(tile->title(), QStringLiteral("Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"));
	QTRY_COMPARE_WITH_TIMEOUT(node.windowTitle(), tile->title(), 1000);
	QCOMPARE(listed(), tile->title());
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.beginGroup(QStringLiteral("names"));
	QVERIFY(kept.allKeys().isEmpty());
}

/*
 * A tile's EQ as chosen (eq_knobs.h; the holder, 2026-12-14: "The eq
 * should be fully configurable to plain knobs or less features on the
 * line"): by default the line, with the filter's knob beside it (2026-12-30:
 * "we should try to have that one everywhere instead (configurable back to
 * knobs)"); the kill switches either way; "Knobs
 * only", the knobs and no line, a knob turned reaching the deck and the
 * EQ set elsewhere moving the knobs; both; "the filter drawn on the line"
 * off, the line flat however the filter is turned; the defaults followed
 * again keep nothing.
 */
void embed_test::a_tiles_eq_is_shown_as_chosen() {
#ifdef CONFIG_SNURRA_EQ_LINE
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	state.controls = true;
	node.add_tile(state);
	snurra_tile *tile = node.findChild<snurra_tile *>();
	QVERIFY(tile);
	/* In a window the controls are its drawer's. */
	QWidget *line = node.findChild<QWidget *>(QStringLiteral("snurra-eq"));
	auto *knobs = node.findChild<snurra_eq_knobs *>();
	QVERIFY(line);
	QVERIFY(knobs);
	QTRY_VERIFY_WITH_TIMEOUT(line->isVisible() && !knobs->high->isVisible() && !knobs->low->isVisible() && knobs->filter->isVisible(), 2000);
	{
		QMenu first;
		snurra_add_eq_menu(&first);
		first.findChild<QAction *>(QStringLiteral("snurra-eq-shown-knobs"))->trigger();
	}
	QTRY_VERIFY_WITH_TIMEOUT(knobs->high->isVisible() && knobs->low->isVisible() && knobs->filter->isVisible(), 2000);
	QVERIFY(!line->isVisible());
	/* A kill switch: the lows gone, the knob kept, and back. */
	QVERIFY(knobs->kill[0]->isVisible());
	tile->set_eq(-3, 0, 0);
	knobs->kill[0]->click();
	QVERIFY(tile->state().eq.killed(0) && tile->state().eq.level(0) <= SNURRA_EQ_KILL && tile->state().eq.part_db(0) == -3.0f);
	knobs->kill[0]->click();
	QVERIFY(!tile->state().eq.killed(0) && tile->state().eq.level(0) == -3.0f);
	tile->set_kill(2, true);
	QVERIFY(knobs->kill[2]->isChecked());
	tile->set_eq(snurra_eq());
	QVERIFY(!knobs->kill[2]->isChecked());

	QMenu menu;
	snurra_add_eq_menu(&menu);
	auto pick = [&menu](const char *name) {
		QAction *one = menu.findChild<QAction *>(QLatin1String(name));
		QVERIFY2(one, name);
		one->trigger();
	};
	pick("snurra-eq-shown-line");
	QTRY_VERIFY_WITH_TIMEOUT(line->isVisible() && knobs->filter->isVisible() && !knobs->high->isVisible() && !knobs->low->isVisible(), 1000);
	pick("snurra-eq-shown-knobs");
	QTRY_VERIFY_WITH_TIMEOUT(!line->isVisible() && knobs->high->isVisible() && knobs->mid->isVisible() && knobs->low->isVisible(), 1000);
	QVERIFY(knobs->filter->isVisible());
	knobs->low->setValue(snurra_mixer::KILL_STEP);
	QVERIFY(tile->state().eq.part_db(0) <= SNURRA_EQ_KILL);
	tile->set_eq(0, -12, 3);
	QCOMPARE(knobs->low->value(), snurra_eq_knobs::step_of(0));
	QCOMPARE(knobs->mid->value(), snurra_eq_knobs::step_of(-12));
	QCOMPARE(knobs->high->value(), snurra_eq_knobs::step_of(3));
	pick("snurra-eq-shown-both");
	QTRY_VERIFY_WITH_TIMEOUT(line->isVisible() && knobs->high->isVisible(), 1000);

	/* The filter off the line: turned, the line drawn as it was. */
	pick("snurra-eq-shown-line");
	QTRY_VERIFY_WITH_TIMEOUT(line->isVisible() && !knobs->high->isVisible(), 1000);
	tile->set_eq(0, 0, 0);
	const QImage flat = line->grab().toImage();
	pick("snurra-eq-line-filter");
	QVERIFY(!snurra_eq_line_filter());
	tile->set_filter(-0.6f);
	QCOMPARE(line->grab().toImage(), flat);
	tile->set_filter(0);

	pick("snurra-eq-line-default");
	pick("snurra-eq-shown-default");
	QVERIFY(snurra_eq_line_filter() && snurra_eq_line_bands());
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.beginGroup(QStringLiteral("eq"));
	QVERIFY2(kept.allKeys().isEmpty(), qPrintable(kept.allKeys().join(QLatin1Char(' '))));
#else
	/* Built without the line: the knobs, and no line to choose. */
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	state.controls = true;
	node.add_tile(state);
	auto *knobs = node.findChild<snurra_eq_knobs *>();
	QVERIFY(knobs && !node.findChild<QWidget *>(QStringLiteral("snurra-eq")));
	QTRY_VERIFY_WITH_TIMEOUT(knobs->high->isVisible() && knobs->low->isVisible() && knobs->filter->isVisible(), 2000);
	QMenu menu;
	snurra_add_eq_menu(&menu);
	QVERIFY(menu.isEmpty());
#endif
}

/*
 * The master section on the decks (2026-11-25: "make it open/close"):
 * closed at first, opened by MASTER at the right of the strips, closed
 * again; a level turned on it reaches the engine, read back when the
 * section is opened again.
 */
void embed_test::the_master_section_opens_and_closes() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"));
	QToolButton *toggle = dj.findChild<QToolButton *>(QStringLiteral("snurra-master-toggle"));
	QVERIFY(mixer && toggle && toggle->isVisible());
	QVERIFY(!mixer->master_open());
	toggle->click();
	QVERIFY(mixer->master_open());
	QVERIFY(mixer->master().box->isVisible());
	mixer->master().level->setValue(50);
	toggle->click();
	QVERIFY(!mixer->master_open());
	mixer->master().level->blockSignals(true);
	mixer->master().level->setValue(100);   /* as if shown stale: what is read back is the engine's */
	mixer->master().level->blockSignals(false);
	toggle->click();
	QTRY_COMPARE_WITH_TIMEOUT(mixer->master().level->value(), 50, 1000);
	mixer->master().level->setValue(100);
	toggle->click();
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The master section (project.md sec 3f, e; the holder, 2026-11-25: "make
 * it contain the controls we need"): what every deck's sum goes through.
 * A 440 Hz tone, captured: untouched, flat and at full with the limiter
 * on, it goes out as it is; at half the master level, half; a deck pushed
 * eight times over full scale is held at full by the limiter, and is not
 * without it; the mid part killed, the tone is gone, and so with its band
 * drawn down; the meter says its peak.
 */
void embed_test::the_master_shapes_all_that_goes_out() {
	QTemporaryDir captures;
	snurra_engine engine(QStringLiteral("capture:") + captures.path(), nullptr);
	snurra_deck::start_t start;
	start.source = QStringLiteral("tone:440");
	start.rate = engine.rate();
	start.fallback_length = int64_t(engine.rate()) * 60;
	start.playing = true;
	snurra_deck *deck = engine.add(start);
	QVERIFY(deck);
	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	auto heard = [&capture](double &rms, double &peak) {
		QFile file(capture);
		if (!file.open(QIODevice::ReadOnly)) return false;
		const QByteArray all = file.readAll();
		std::vector<float> left;
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		const size_t span = 12000;
		if (left.size() < span) return false;
		double sum = 0;
		peak = 0;
		for (size_t i = left.size() - span; i < left.size(); ++i) {
			sum += double(left[i]) * left[i];
			peak = std::max(peak, std::abs(double(left[i])));
		}
		rms = std::sqrt(sum / double(span));
		return true;
	};
	double rms = 0, peak = 0;
	QTest::qWait(600);
	QVERIFY(heard(rms, peak));
	const double plain = rms;
	QVERIFY2(qAbs(plain - 0.1414) < 0.01, qPrintable(QString::number(plain)));
	/* Measured as it went: the master's and the deck's own, the deck
	 * alone, both its RMS (0.1414, -17.0 dBFS) and a loudness. */
	for (const snurra_loudness &now : { engine.master_loudness(), deck->loudness() }) {
		qInfo("RMS %.2f dBFS, momentary %.2f LUFS", double(now.rms_db), double(now.momentary));
		QVERIFY2(qAbs(now.rms_db + 17.0) < 0.5, qPrintable(QString::number(double(now.rms_db))));
		QVERIFY(now.momentary > -30 && now.momentary < -10);
	}
	engine.set_master_level(0.5f);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(qAbs(rms - plain / 2) < 0.01, qPrintable(QStringLiteral("at half: %1 of %2").arg(rms).arg(plain)));
	engine.set_master_level(1.0f);
	deck->set_level(8.0f);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(peak <= 1.0001, qPrintable(QStringLiteral("limited, a peak of %1").arg(peak)));
	QVERIFY(engine.take_master_reduction() < 0.7f);
	engine.set_limiter(false);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(peak > 1.4, qPrintable(QStringLiteral("unlimited, a peak of %1").arg(peak)));
	engine.set_limiter(true);
	deck->set_level(1.0f);
	engine.set_master_eq(1, SNURRA_EQ_KILL);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(rms < 0.01, qPrintable(QStringLiteral("the mid killed, still %1").arg(rms)));
	engine.set_master_eq(1, 0);
	/* Drawn (the holder, 2026-12-18: "the main EQ is always a drawn
	 * EQ"): the band from 250 Hz to 1 kHz drawn down takes the tone; the
	 * one above it, nothing of it. And a kill switch, the knob kept. */
	snurra_eq drawn;
	drawn.split(5, true);
	const int tone_band = drawn.band_of(snurra_eq::fine_at(440));
	drawn.set_band_level(tone_band, SNURRA_EQ_KILL);
	engine.set_master_eq(drawn);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(rms < 0.01, qPrintable(QStringLiteral("its band drawn down, still %1").arg(rms)));
	drawn = snurra_eq();
	drawn.split(5, true);
	drawn.set_band_level(tone_band + 1, SNURRA_EQ_KILL);
	engine.set_master_eq(drawn);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(qAbs(rms - plain) < 0.02, qPrintable(QStringLiteral("the band above drawn down: %1 of %2").arg(rms).arg(plain)));
	QCOMPARE(engine.master_shape().splits, drawn.splits);
	engine.set_master_eq(snurra_eq());
	engine.set_master_eq(1, -6);
	snurra_eq killed = engine.master_shape();
	killed.set_kill(0, true);
	engine.set_master_eq(killed);
	QVERIFY(engine.master_shape().killed(0) && engine.master_eq(1) == -6.0f);
	engine.set_master_eq(snurra_eq());
	engine.take_master_peak();
	QTest::qWait(300);
	const float said = engine.take_master_peak();
	QVERIFY2(qAbs(said - 0.2f) < 0.02f, qPrintable(QString::number(said)));
#ifdef CONFIG_SNURRA_FX
	/* Its effects (fx.h), over the whole mix as an RMX-1000's: none made
	 * until asked; a gate open half of each step takes the level to a
	 * half's power, 1/sqrt(2) of it; off again, the tone as it was. */
	QVERIFY(!engine.has_master_fx());
	engine.set_master_beat(snurra_clock_us(), 0.5);
	snurra_fx &gate = engine.master_fx(0);
	QVERIFY(engine.has_master_fx());
	gate.set_kind(snurra_fx::gate);
	gate.set_beats(0.25f);
	gate.set_param(0.5f);
	gate.set_amount(1);
	gate.set_on(true);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(qAbs(rms - plain / std::sqrt(2.0)) < 0.015, qPrintable(QStringLiteral("gated: %1 of %2").arg(rms).arg(plain)));
	gate.set_on(false);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(qAbs(rms - plain) < 0.01, qPrintable(QStringLiteral("let go: %1 of %2").arg(rms).arg(plain)));
#endif
	engine.retire(deck);
}

/*
 * A scratch by hand (project.md sec 3f, c3 step 3; the holder, 2026-11-25:
 * "couldn't figure out how to do scratching at all"): a 4 s WAV on deck A,
 * playing, some two seconds in. Pressed on its lane in the waveforms, the
 * deck is held; dragged right a quarter of the lane -- two seconds at
 * eight across -- the record goes back with the hand; let go, it plays on
 * from there. The decks keep a history to scratch through.
 */
void embed_test::a_deck_is_scratched_on_its_waveform() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("scratch.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	tile->set_playing(true);
	QTest::qWait(2000);
	snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>(QStringLiteral("snurra-deck-waves"));
	QVERIFY(waves);
	const int rate = tile->deck()->rate();
	const double before = double(tile->deck()->position_at(snurra_clock_us())) / rate;
	QVERIFY2(before > 1.5, qPrintable(QString::number(before)));
	auto mouse = [waves](QEvent::Type type, QPoint at, Qt::MouseButtons held) {
		QMouseEvent event(type, QPointF(at), waves->mapToGlobal(QPointF(at)), Qt::LeftButton, held, Qt::NoModifier);
		QApplication::sendEvent(waves, &event);
	};
	const int y = waves->height() / 4;   /* deck A's row of two */
	const int x = waves->width() / 2;
	mouse(QEvent::MouseButtonPress, QPoint(x, y), Qt::LeftButton);
	QVERIFY(tile->deck()->held_by_hand());
	for (int step = 1; step <= 10; ++step) {
		mouse(QEvent::MouseMove, QPoint(x + waves->width() / 4 * step / 10, y), Qt::LeftButton);
		QTest::qWait(30);
	}
	QTest::qWait(400);
	const double back = double(tile->deck()->position_at(snurra_clock_us())) / rate;
	QVERIFY2(back < before - 1.5, qPrintable(QStringLiteral("held at %1, from %2").arg(back).arg(before)));
	mouse(QEvent::MouseButtonRelease, QPoint(x + waves->width() / 4, y), Qt::NoButton);
	QVERIFY(!tile->deck()->held_by_hand());
	QTest::qWait(500);
	const double on = double(tile->deck()->position_at(snurra_clock_us())) / rate;
	QVERIFY2(on > back + 0.3, qPrintable(QStringLiteral("let go at %1, then %2").arg(back).arg(on)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A controller's jog wheel (project.md sec 3f, c3 step 4), learned on deck
 * A's waveform over a real ALSA port: its touch, a note, binds beside its
 * turn, an encoder about 64, rather than in its place. A 4 s WAV playing
 * some two seconds in: touched, the deck is held, and a turn back of 128
 * ticks -- a whole turn, 1.8 s of the record -- takes it back; let go, it
 * plays on. Untouched, a turn forward of 64 ticks nudges it 0.09 s ahead
 * of where its clock would have it, played out over the next moments
 * rather than jumped.
 */
void embed_test::a_jog_wheel_scratches_and_nudges() {
#ifdef CONFIG_SNURRA_DJ
	snd_seq_t *sender = nullptr;
	if (snd_seq_open(&sender, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) QSKIP("no ALSA sequencer");
	auto close_sender = qScopeGuard([sender] { snd_seq_close(sender); });
	snd_seq_set_client_name(sender, "snurra test jog");
	const int out = snd_seq_create_simple_port(sender, "jog", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(out >= 0);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	auto send = [sender, out](snd_seq_event_type_t type, int number, int value) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, out);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		if (type == SND_SEQ_EVENT_CONTROLLER) snd_seq_ev_set_controller(&event, 0, number, value);
		else if (type == SND_SEQ_EVENT_NOTEON) snd_seq_ev_set_noteon(&event, 0, number, value);
		else snd_seq_ev_set_noteoff(&event, 0, number, 0);
		snd_seq_event_output_direct(sender, &event);
	};

	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("jog.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_midi_in *in = dj.findChild<snurra_midi_in *>();
	QVERIFY(in);
	QVERIFY(snd_seq_connect_to(sender, out, in->client(), in->port()) >= 0);
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(tile);
	QWidget *record = nullptr;
	for (QWidget *widget : tile->findChildren<QWidget *>())
		if (widget->accessibleName() == QLatin1String("Waveform")) record = widget;
	QVERIFY(record && record->isVisible());
	QCOMPARE(record->property("snurra_control").toString(), QStringLiteral("ch_1_jog"));

	/* Learned: the touch, then the turn. */
	const QString port = QStringLiteral("snurra test jog:jog/ch1/");
	QTest::mousePress(record, Qt::LeftButton, Qt::AltModifier, record->rect().center());
	send(SND_SEQ_EVENT_NOTEON, 54, 127);
	send(SND_SEQ_EVENT_NOTEOFF, 54, 0);
	QTest::qWait(50);
	QTest::mouseRelease(record, Qt::LeftButton, Qt::AltModifier, record->rect().center());
	QTest::mousePress(record, Qt::LeftButton, Qt::AltModifier, record->rect().center());
	for (int i = 0; i < 12; ++i) {
		send(SND_SEQ_EVENT_CONTROLLER, 16, i % 2 ? 65 : 66);
		QTest::qWait(10);
	}
	QTest::mouseRelease(record, Qt::LeftButton, Qt::AltModifier, record->rect().center());
	snurra_bindings kept;
	kept.load();
	QVERIFY2(kept.control_for(port + QStringLiteral("note54")) == QLatin1String("ch_1_jog_touch"),
	         qPrintable(kept.lines().join(QLatin1Char('|'))));
	snurra_control_kind kind = snurra_control_kind::absolute;
	QVERIFY2(kept.control_for(port + QStringLiteral("cc16"), &kind) == QLatin1String("ch_1_jog"),
	         qPrintable(kept.lines().join(QLatin1Char('|'))));
	QCOMPARE(kind, snurra_control_kind::relative);

	/* Learning turned the record a little; from where it is now. */
	tile->set_playing(true);
	QTest::qWait(2000);
	snurra_deck *sound = tile->deck();
	const int rate = sound->rate();
	auto at = [sound, rate] { return double(sound->position_at(snurra_clock_us())) / rate; };
	const double before = at();
	QVERIFY2(before > 1.5, qPrintable(QString::number(before)));
	send(SND_SEQ_EVENT_NOTEON, 54, 127);
	QTRY_VERIFY_WITH_TIMEOUT(sound->held_by_hand(), 2000);
	for (int i = 0; i < 128; ++i) send(SND_SEQ_EVENT_CONTROLLER, 16, 63);   /* one back, each */
	QTest::qWait(400);
	const double back = at();
	QVERIFY2(std::abs(back - (before - 1.8)) < 0.15, qPrintable(QStringLiteral("held at %1, from %2").arg(back).arg(before)));
	send(SND_SEQ_EVENT_NOTEOFF, 54, 0);
	QTRY_VERIFY_WITH_TIMEOUT(!sound->held_by_hand(), 2000);
	QTest::qWait(300);
	QVERIFY2(at() > back + 0.15, qPrintable(QStringLiteral("let go at %1, then %2").arg(back).arg(at())));

	/* Untouched and playing: a nudge, the hand never on it. */
	const qint64 from_us = snurra_clock_us();
	const double from = double(sound->position_at(from_us)) / rate;
	for (int i = 0; i < 64; ++i) send(SND_SEQ_EVENT_CONTROLLER, 16, 65);
	QTest::qWait(1500);
	const qint64 to_us = snurra_clock_us();
	const double ahead = double(sound->position_at(to_us)) / rate - from - double(to_us - from_us) / 1e6;
	QVERIFY(!sound->held_by_hand());
	QVERIFY2(std::abs(ahead - 0.09) < 0.02, qPrintable(QString::number(ahead)));

	/* A wheel of 256 ticks: counted over a turn of it, the deck left
	 * where it is; kept; and a turn is a record's turn again. */
	tile->set_playing(false);
	QTest::qWait(200);
	auto open_dialog = [&dj]() -> QDialog * {
		for (QToolButton *one : dj.findChildren<QToolButton *>())
			if (one->accessibleName() == QLatin1String("Learn controller bindings")) one->actions().first()->trigger();
		return dj.findChild<QDialog *>(QStringLiteral("snurra-jog-dialog"));
	};
	QDialog *dialog = open_dialog();
	QVERIFY(dialog);
	const double stood = at();
	for (int i = 0; i < 256; ++i) send(SND_SEQ_EVENT_CONTROLLER, 16, 65);
	QTRY_COMPARE_WITH_TIMEOUT(dialog->findChild<QSpinBox *>()->value(), 256, 2000);
	QVERIFY2(std::abs(at() - stood) < 0.01, qPrintable(QStringLiteral("%1 %2").arg(stood).arg(at())));
	dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
	QSettings jogs(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QCOMPARE(jogs.value(QStringLiteral("controllers/jog_ticks")).toInt(), 256);
	send(SND_SEQ_EVENT_NOTEON, 54, 127);
	QTRY_VERIFY_WITH_TIMEOUT(sound->held_by_hand(), 2000);
	const double held_at = at();
	const int way = held_at > 2 ? 63 : 65;
	for (int i = 0; i < 256; ++i) send(SND_SEQ_EVENT_CONTROLLER, 16, way);
	QTest::qWait(500);
	QVERIFY2(std::abs(std::abs(at() - held_at) - 1.8) < 0.15, qPrintable(QStringLiteral("from %1 to %2").arg(held_at).arg(at())));
	send(SND_SEQ_EVENT_NOTEOFF, 54, 0);
	/* The default is no choice: nothing kept. */
	QTRY_VERIFY_WITH_TIMEOUT(!dj.findChild<QDialog *>(QStringLiteral("snurra-jog-dialog")), 2000);
	dialog = open_dialog();
	QVERIFY(dialog);
	dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::RestoreDefaults)->click();
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("controllers/jog_ticks")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A DJ mixer's filter on the decks (snurra_deck::set_filter): the strip's
 * FILTER knob, learned there as ch_1_filter, turns deck A's; a controller's
 * knob bound to it does the same, its middle step caught as none.
 */
void embed_test::a_filter_is_turned_on_the_strip_or_a_controller() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc30"), QStringLiteral("ch_1_filter"), snurra_control_kind::absolute);
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QWidget *strip = dj.findChild<QWidget *>(QStringLiteral("snurra-strip-a"));
	QVERIFY(strip);
	QDial *knob = nullptr;
	for (QDial *dial : strip->findChildren<QDial *>())
		if (dial->accessibleName() == QLatin1String("Deck A filter")) knob = dial;
	QVERIFY(knob && knob->isVisible());
	QCOMPARE(knob->property("snurra_control").toString(), QStringLiteral("ch_1_filter"));
	knob->setValue(-50);
	QCOMPARE(tile->filter(), -0.5f);
	QCOMPARE(tile->deck()->filter(), -0.5f);

	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	qint64 at = snurra_clock_us();
	auto turn = [&](int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = snurra_midi_event::cc;
		made.number = 30;
		made.value = value;
		made.at_us = (at += 2000000);
		controller->take(made);
	};
	turn(127);
	QCOMPARE(tile->filter(), 1.0f);
	turn(0);
	QCOMPARE(tile->filter(), -1.0f);
	turn(64);
	QCOMPARE(tile->filter(), 0.0f);
	/* And the strip shows what the controller did. */
	turn(127);
	QTRY_COMPARE_WITH_TIMEOUT(knob->value(), 100, 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A controller's bytes as Android hands them on (snurra_midi_bytes): cut
 * anywhere, a status left out while it repeats, a clock's byte between
 * two of a message, another's system message in the middle.
 */
void embed_test::a_ports_bytes_are_read_as_messages() {
	const QByteArray bytes = QByteArray::fromHex("93367f"          /* channel 4, note 54 on */
	                                             "3600"            /* running: off, by its velocity */
	                                             "b010f841"        /* a controller, a clock in it */
	                                             "103f"            /* running again */
	                                             "f07e00f7"        /* a system message: nothing, and ends it */
	                                             "1041"            /* so this is no one's */
	                                             "c005" "d040"     /* a program, a pressure: no control */
	                                             "e10040" "833640" /* a bend, its middle; a note off */);
	snurra_midi_bytes port;
	QStringList read;
	for (const char byte : bytes) {
		snurra_midi_event event;
		if (port.next(uint8_t(byte), &event)) read << QStringLiteral("%1=%2 %3").arg(event.control()).arg(event.value).arg(int(event.kind));
	}
	QCOMPARE(read, (QStringList{ QStringLiteral("/ch4/note54=127 0"), QStringLiteral("/ch4/note54=0 1"), QStringLiteral("/ch1/cc16=65 2"),
	                             QStringLiteral("/ch1/cc16=63 2"), QStringLiteral("/ch2/bend=8192 3"), QStringLiteral("/ch4/note54=0 1") }));
}

/*
 * Everything on a phone's deck that a controller could move has a name to
 * be learned by: each section's buttons, faders and knobs, but for those
 * that set a deck up, and the key's two.
 */
void embed_test::what_a_phones_deck_shows_can_be_learned() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	if (!dj.take_controllers()) QSKIP("no MIDI here");
	/* And room for the narrowest phones sold, 360 wide. */
	QTest::qWait(100);
	QVERIFY2(dj.minimumSizeHint().width() <= 350, qPrintable(QString::number(dj.minimumSizeHint().width())));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	for (QToolButton *one : place->findChildren<QToolButton *>())
		if (one->accessibleName() == QLatin1String("Load on deck A")) QCOMPARE(one->property("snurra_control").toString(), QStringLiteral("ch_1_load"));
	QVERIFY(dj.load(0, media));
	QStringList unnamed;
	int seen = 0;
	for (QToolButton *section : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>()) {
		section->click();
		QTest::qWait(60);
		for (QWidget *one : place->findChildren<QWidget *>()) {
			if (!one->isVisible() || !(qobject_cast<QToolButton *>(one) || qobject_cast<QAbstractSlider *>(one))) continue;
			++seen;
			if (one->property("snurra_control").toString().isEmpty()) unnamed << one->accessibleName();
		}
	}
	unnamed.removeDuplicates();
	qInfo("%d seen, unnamed: %s", seen, qPrintable(unnamed.join(QStringLiteral(" | "))));
	QCOMPARE(unnamed, (QStringList{ QStringLiteral("Position"), QStringLiteral("Edit the envelope"), QStringLiteral("Key shift"), QStringLiteral("Key sync"),
	                                QStringLiteral("Crossfader side"), QStringLiteral("Drum sounds") }));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A file another program hands over (snurra_dj::open): played where
 * nothing plays, put on the free deck and left standing beside one that
 * does, and never in place of one playing.
 */
void embed_test::a_file_opened_from_elsewhere_waits_beside_one_playing() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	auto tile = [&dj](const char *deck) { return dj.findChild<QWidget *>(QLatin1String(deck))->findChild<snurra_tile *>(); };
	QCOMPARE(dj.open(media), 0);
	QVERIFY(tile("snurra-deck-a")->playing());
	media.path = QStringLiteral("tone:660");
	QCOMPARE(dj.open(media), 1);
	QVERIFY(!tile("snurra-deck-b")->playing());
	tile("snurra-deck-b")->set_playing(true);
	QCOMPARE(dj.open(media), -1);
	QVERIFY(tile("snurra-deck-a")->playing() && tile("snurra-deck-b")->playing());
	tile("snurra-deck-a")->set_playing(false);
	QCOMPARE(dj.open(media), 0);
	QTest::qWait(50);   /* the tile it replaced gone */
	QCOMPARE(tile("snurra-deck-a")->state().source, QStringLiteral("tone:660"));
	/* A playlist is its first, and its files stand in the browser. */
	tile("snurra-deck-b")->set_playing(false);
	QTemporaryDir lists;
	const QString list = lists.filePath(QStringLiteral("two.m3u")), nothing = lists.filePath(QStringLiteral("none.m3u"));
	for (const QString &name : { QStringLiteral("one.wav"), QStringLiteral("other.wav") }) write_wav(lists.filePath(name), std::vector<int>(48000 * 2, 3000));
	QFile file(list), empty(nothing);
	QVERIFY(file.open(QIODevice::WriteOnly) && empty.open(QIODevice::WriteOnly));
	file.write("#EXTM3U\nother.wav\none.wav\n");
	empty.write("#EXTM3U\n");
	file.close();
	empty.close();
	media.path = nothing;
	QCOMPARE(dj.open(media), -1);
	media.path = list;
	const int on = dj.open(media);
	QVERIFY(on >= 0);
	QTest::qWait(50);
	QCOMPARE(tile(on == 0 ? "snurra-deck-a" : "snurra-deck-b")->state().source, lists.filePath(QStringLiteral("other.wav")));
	QCOMPARE(dj.browser_folder(), list);
	/* One of an address alone plays that, a stream in pieces as it is by its
	 * name; the browser stays where it was. */
	const QString stream = QStringLiteral("http://127.0.0.1:9/live.m3u8");
	QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
	file.write(stream.toUtf8() + '\n');
	file.close();
	dj.set_browser_folder(lists.path());
	for (const char *deck : { "snurra-deck-a", "snurra-deck-b" }) tile(deck)->set_playing(false);
	const int streams = dj.open(media);
	QVERIFY(streams >= 0);
	QTest::qWait(50);
	QCOMPARE(tile(streams == 0 ? "snurra-deck-a" : "snurra-deck-b")->state().source, stream);
	QCOMPARE(dj.browser_folder(), lists.path());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The decks closed while a deck's waveform is still being read: the
 * reader stopped before the lanes it hands its pieces to are gone. Under
 * ASan it crashed within these rounds before that (2026-12-11).
 */
void embed_test::decks_closed_while_a_waveform_is_read() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("long.wav"));   /* ten minutes: never read whole here, so never kept */
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 600));
	}
	for (int i = 0; i < 15; ++i) {
		auto dj = std::make_unique<snurra_dj>();
		dj->resize(900, 700);
		dj->show();
		QVERIFY(dj->load(0, media));
		QTest::qWait(80 + i * 7);
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}
