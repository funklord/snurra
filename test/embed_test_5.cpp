#include "embed_test.h"

/*
 * "Auto DJ" (snurra_dj::mix_list): the browser's list from the chosen row
 * down, what is no tune passed over; the first plays, the next is cued at
 * the first's tempo, and so is the third, however far off it is; stepped on, the next comes in over the one that goes, which is cut
 * there, and the third is cued after it; stepped back near a beginning,
 * the one before, whole again. Stopped, what plays plays on.
 */
void embed_test::a_list_plays_and_mixes_itself() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 124, 90 });
	{
		QFile broken(dir.filePath(QStringLiteral("0 broken.wav")));
		QVERIFY(broken.open(QIODevice::WriteOnly));
		broken.write("no tune");
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 4, 5000);
	QPushButton *button = browser->findChild<QPushButton *>(QStringLiteral("snurra-auto-dj"));
	QVERIFY(button);
	browser->choose_row(0);
	button->click();
	QTRY_VERIFY_WITH_TIMEOUT(dj.mixing(), 5000);
	QVERIFY(button->isChecked());
	auto on = [&dj](const char *deck) -> snurra_tile * {
		for (snurra_tile *one : dj.findChild<QWidget *>(QLatin1String(deck))->findChildren<snurra_tile *>())
			if (one->isVisible()) return one;
		return nullptr;
	};
	const char *A = "snurra-deck-a", *B = "snurra-deck-b";
	QTRY_VERIFY_WITH_TIMEOUT(on(A) && on(B) && on(A)->playing(), 2000);
	QCOMPARE(on(A)->state().source, paths[0]);
	QCOMPARE(on(B)->state().source, paths[1]);
	QVERIFY(!on(B)->playing());
	QCOMPARE(on(A)->tempo(), 1.0f);
	QVERIFY2(std::abs(on(B)->tempo() - 120.0f / 124) < 1e-3f, qPrintable(QString::number(double(on(B)->tempo()))));

	QTest::qWait(1800);
	dj.step(1);
	QElapsedTimer asked;
	asked.start();
	QTRY_VERIFY_WITH_TIMEOUT(on(B) && on(B)->playing() && on(B)->frame_now() > 0, 2500);
	QVERIFY2(asked.elapsed() < 900, qPrintable(QString::number(asked.elapsed())));   /* now, not once it is convenient */
	QVERIFY(on(A)->playing());   /* crossing */
	QVERIFY2(on(A)->state().end_us > 0 && on(A)->state().end_us < 7000000, qPrintable(QString::number(on(A)->state().end_us)));
	QTRY_VERIFY_WITH_TIMEOUT(on(A) && on(A)->state().source == paths[2], 7000);
	QVERIFY2(std::abs(on(A)->tempo() - 120.0f / 90) < 1e-3f, qPrintable(QString::number(double(on(A)->tempo()))));   /* however far */
	QVERIFY(on(B)->playing() && !on(A)->playing());
	/* Back from well into it: to its own beginning; then, near that, to
	 * the first, which its own length is again. */
	QTRY_VERIFY_WITH_TIMEOUT(on(B)->frame_now() > 48000 * 9 / 2, 6000);
	dj.step(-1);
	QTRY_VERIFY_WITH_TIMEOUT(on(B)->playing() && on(B)->frame_now() < 48000, 2000);
	dj.step(-1);
	QTRY_VERIFY_WITH_TIMEOUT(on(A) && on(A)->state().source == paths[0] && on(A)->playing(), 2000);
	QCOMPARE(on(A)->state().end_us, -1);

	button->click();
	QVERIFY(!dj.mixing() && !button->isChecked());
	QVERIFY(on(A)->playing());
	QTest::qWait(400);
	const int64_t stood = on(A)->frame_now();
	QTRY_VERIFY_WITH_TIMEOUT(on(A)->frame_now() > stood + 4800, 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Auto DJ's two choices, on its button's menu and kept only when chosen:
 * round again, the first tune is cued on the other deck while the last
 * one plays, and comes in over it; shuffled, the chosen one first and
 * every other once.
 */
void embed_test::a_list_goes_round_again_and_is_shuffled_if_asked() {
#ifdef CONFIG_SNURRA_DJ
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	auto clean = qScopeGuard([&kept] {
		kept.remove(QStringLiteral("decks/auto_repeated"));
		kept.remove(QStringLiteral("decks/auto_shuffled"));
	});
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 120 });
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 2, 5000);
	QPushButton *button = browser->findChild<QPushButton *>(QStringLiteral("snurra-auto-dj"));
	QCOMPARE(button->actions().size(), 2);
	button->actions().at(1)->setChecked(true);
	kept.sync();
	QVERIFY(kept.value(QStringLiteral("decks/auto_repeated")).toBool() && !kept.contains(QStringLiteral("decks/auto_shuffled")));
	browser->choose_row(0);
	button->click();
	auto on = [&dj](const char *deck) -> snurra_tile * {
		for (snurra_tile *one : dj.findChild<QWidget *>(QLatin1String(deck))->findChildren<snurra_tile *>())
			if (one->isVisible()) return one;
		return nullptr;
	};
	const char *A = "snurra-deck-a", *B = "snurra-deck-b";
	QTRY_VERIFY_WITH_TIMEOUT(on(A) && on(A)->playing(), 5000);
	/* Two rounds and into the third, stepping on. */
	for (int i = 1; i <= 4; ++i) {
		const char *to = i % 2 ? B : A;
		QTRY_VERIFY2_WITH_TIMEOUT(on(to) && !on(to)->playing() && on(to)->state().source == paths[i % 2], qPrintable(QString::number(i)), 12000);
		QTest::qWait(700);
		dj.step(1);
		QTRY_VERIFY2_WITH_TIMEOUT(on(to)->playing(), qPrintable(QString::number(i)), 3000);
	}
	QVERIFY2(dj.mixed().size() >= 6 && dj.mixed().mid(0, 4) == paths + paths, qPrintable(dj.mixed().join(QLatin1Char(' '))));
	/* Not asked any more, it ends. */
	button->actions().at(1)->setChecked(false);
	kept.sync();
	QVERIFY(!kept.contains(QStringLiteral("decks/auto_repeated")));
	button->click();

	/* Twelve, shuffled: the third chosen is first, each is there once, and
	 * -- but for one time in some forty million -- not as listed. */
	QTemporaryDir many;
	const QStringList twelve = tunes_for_a_list(many, QList<double>(12, 120));
	dj.set_browser_folder(many.path());
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 12, 5000);
	button->actions().at(0)->setChecked(true);
	browser->choose_row(2);
	const QString chosen = browser->current();
	button->click();
	QTRY_VERIFY_WITH_TIMEOUT(dj.mixed().size() >= 12 && dj.mixed().contains(chosen) && dj.mixed().last().startsWith(many.path()), 8000);
	/* The tune still playing from before is its first. */
	QStringList order = dj.mixed().mid(dj.mixed().size() - 12);
	QCOMPARE(order.first(), chosen);
	QStringList rest = browser->shown();
	rest.removeAll(chosen);
	QVERIFY(order.mid(1) != rest);
	order.sort();
	QStringList all = twelve;
	all.sort();
	QCOMPARE(order, all);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Asked with a tune playing on deck B, moved on and with its gain up: it
 * goes on there from where it is, and the list, which begins with it,
 * goes on from it on the other deck.
 */
void embed_test::a_tune_playing_is_the_first_of_the_list() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 120 });
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	snurra_media media;
	media.path = paths[0];
	QVERIFY(dj.load(1, media));
	auto on = [&dj](const char *deck) -> snurra_tile * {
		for (snurra_tile *one : dj.findChild<QWidget *>(QLatin1String(deck))->findChildren<snurra_tile *>())
			if (one->isVisible()) return one;
		return nullptr;
	};
	snurra_tile *was = on("snurra-deck-b");
	was->set_gain_db(3);
	was->set_tempo(1.05f);
	was->set_playing(true);
	QTest::qWait(1500);
	dj.mix_list(paths);
	QTRY_VERIFY_WITH_TIMEOUT(dj.mixing(), 5000);
	QTest::qWait(400);
	snurra_tile *now = on("snurra-deck-b");
	QVERIFY(now && now->playing());
	QCOMPARE(now->state().source, paths[0]);
	QCOMPARE(now->gain_db(), 3.0f);
	QCOMPARE(now->tempo(), 1.05f);
	const double at = double(now->frame_now()) / now->deck()->rate();
	QVERIFY2(at > 1.8 && at < 5, qPrintable(QString::number(at)));
	QVERIFY(on("snurra-deck-a") && on("snurra-deck-a")->state().source == paths[1]);
	QVERIFY2(std::abs(on("snurra-deck-a")->tempo() - 1.05f) < 1e-3f, qPrintable(QString::number(double(on("snurra-deck-a")->tempo()))));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Added as it plays (2026-12-11): after the list's last, in the order the
 * decks would play them (mixed()), and into the list it goes round with;
 * with no Auto DJ playing, Auto DJ of them. The browser's right-click on
 * the chosen tunes offers it.
 */
void embed_test::tunes_are_added_to_auto_djs_list_as_it_plays() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 120, 120 });
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	dj.add_to_mix({ paths[0], paths[1] });
	QTRY_VERIFY_WITH_TIMEOUT(dj.mixing(), 5000);
	QVERIFY(dj.findChild<QPushButton *>(QStringLiteral("snurra-auto-dj"))->isChecked());
	QTRY_COMPARE_WITH_TIMEOUT(dj.mixed().size(), qsizetype(2), 3000);
	dj.add_to_mix({ paths[2], dir.filePath(QStringLiteral("not-there.wav")) });
	QTRY_COMPARE_WITH_TIMEOUT(dj.mixed().size(), qsizetype(3), 5000);
	QCOMPARE(dj.mixed().last(), paths[2]);
	QVERIFY(dj.mixing());
	/* The menu's entry, as a right-click on the list offers it. */
	snurra_library *browser = dj.findChild<snurra_library *>();
	QVERIFY(browser && browser->on_menu);
	QMenu menu;
	browser->on_menu(menu, { paths[0] });
	QAction *add = menu.findChild<QAction *>(QStringLiteral("snurra-add-to-auto-dj"));
	QVERIFY(add);
	QCOMPARE(add->text(), QStringLiteral("Add to Auto DJ"));
	add->trigger();
	QTRY_COMPARE_WITH_TIMEOUT(dj.mixed().size(), qsizetype(4), 5000);
	QCOMPARE(dj.mixed().last(), paths[0]);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The browser's right-click names each deck to load the tune on: a double
 * click took the free one, and otherwise only a drag chose (2026-12-13).
 * Not over a deck playing.
 */
void embed_test::a_tune_is_loaded_on_the_deck_its_menu_names() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 120 });
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	auto on = [&dj](const char *deck) -> snurra_tile * {
		for (snurra_tile *one : dj.findChild<QWidget *>(QLatin1String(deck))->findChildren<snurra_tile *>())
			if (one->isVisible()) return one;
		return nullptr;
	};
	snurra_library *browser = dj.findChild<snurra_library *>();
	QVERIFY(browser && browser->on_menu);
	{
		QMenu menu;
		browser->on_menu(menu, { paths[0] });
		QAction *onto = menu.findChild<QAction *>(QStringLiteral("snurra-load-on-B"));
		QVERIFY(onto && onto->isEnabled());
		QVERIFY(menu.findChild<QAction *>(QStringLiteral("snurra-load-on-A")));
		onto->trigger();
	}
	QTRY_VERIFY_WITH_TIMEOUT(on("snurra-deck-b") && on("snurra-deck-b")->state().source == paths[0], 5000);
	QVERIFY(!on("snurra-deck-a"));
	on("snurra-deck-b")->set_playing(true);
	QMenu menu;
	browser->on_menu(menu, { paths[1] });
	QAction *over = menu.findChild<QAction *>(QStringLiteral("snurra-load-on-B"));
	QVERIFY(over);
	QVERIFY2(!over->isEnabled(), "a playing deck was offered to load over");
	QVERIFY(menu.findChild<QAction *>(QStringLiteral("snurra-load-on-A"))->isEnabled());
	/* Several chosen: no one deck to put them on. */
	QMenu several;
	browser->on_menu(several, paths);
	QVERIFY(!several.findChild<QAction *>(QStringLiteral("snurra-load-on-A")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A deck view's height is shared by stretch, the whole of it, not what is
 * over: at 1 to the list's 3 the decks' share was under their least
 * height at any size a screen has, so with two tracks loaded at 1440 x
 * 900 the channel faders were some 45 px and the list 200 (seen in Xvfb,
 * 2026-12-13). At 6 a laptop's deck view is as before -- the list keeps
 * its rows, the faders their least -- and a taller one gives the faders
 * their throw.
 */
void embed_test::the_faders_have_their_throw_before_the_list_grows() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 120 });
	snurra_dj dj;
	dj.resize(1280, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	for (int i = 0; i < 2; ++i) {
		snurra_media media;
		media.path = paths[i];
		QVERIFY(dj.load(i, media));
	}
	QTest::qWait(500);
	/* A laptop's, under its panel: what each part has. */
	dj.resize(1366, 700);
	QTest::qWait(300);
	QSlider *laptop = nullptr;
	for (QSlider *one : dj.findChildren<QSlider *>())
		if (one->accessibleName() == QLatin1String("Deck A fader")) laptop = one;
	QAbstractItemView *list = dj.findChild<snurra_library *>()->findChild<QAbstractItemView *>();
	qInfo("at 1366 x 700: fader %d of %d, list %d, waves %d", laptop->height(), laptop->sizeHint().height(), list->height(),
	      dj.findChild<QWidget *>(QStringLiteral("snurra-deck-waves"))->height());
	QVERIFY2(list->height() >= list->fontMetrics().height() * 4, qPrintable(QString::number(list->height())));
	dj.resize(1280, 900);
	QTest::qWait(300);
	qInfo("at 1280 x 900: fader %d of %d, list %d, waves %d", laptop->height(), laptop->sizeHint().height(), list->height(),
	      dj.findChild<QWidget *>(QStringLiteral("snurra-deck-waves"))->height());
	for (const QString &name : { QStringLiteral("Deck A fader"), QStringLiteral("Deck B fader") }) {
		QSlider *fader = nullptr;
		for (QSlider *one : dj.findChildren<QSlider *>())
			if (one->accessibleName() == name) fader = one;
		QVERIFY2(fader, qPrintable(name));
		QTRY_VERIFY2_WITH_TIMEOUT(fader->height() >= fader->sizeHint().height(),
		                          qPrintable(QStringLiteral("%1 %2 high of %3").arg(name).arg(fader->height()).arg(fader->sizeHint().height())), 3000);
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A toggle's on in the highlight colour (snurra_show_on): Fusion's checked
 * button is a shade darker than its unchecked one, so a running Auto DJ
 * looked the same as one stopped (2026-12-13). The size stays.
 */
void embed_test::a_toggle_on_is_drawn_so() {
	for (bool tool : { false, true }) {
		QAbstractButton *button = tool ? static_cast<QAbstractButton *>(new QToolButton) : new QPushButton;
		std::unique_ptr<QAbstractButton> owned(button);
		button->setText(QStringLiteral("Auto DJ"));
		button->setCheckable(true);
		snurra_show_on(button);
		button->resize(button->sizeHint());
		button->show();
		QVERIFY(QTest::qWaitForWindowExposed(button));
		const QSize off_size = button->sizeHint();
		const QColor highlight = button->palette().color(QPalette::Highlight);
		auto middle = [button] {
			QImage shot(button->size(), QImage::Format_RGB32);
			button->render(&shot);
			return shot.pixelColor(4, button->height() / 2);
		};
		auto near = [](const QColor &a, const QColor &b) {
			return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue()) < 30;
		};
		QVERIFY2(!near(middle(), highlight), qPrintable(middle().name()));
		button->setChecked(true);
		QVERIFY2(near(middle(), highlight), qPrintable(middle().name() + QLatin1Char(' ') + highlight.name()));
		QCOMPARE(button->sizeHint(), off_size);
	}
}

/*
 * A finger held still on a label asks for its menu as a right-click does
 * (snurra_menu_on_hold), where it was pressed; a tap, or a finger that
 * moves, does not. A phone has no right button.
 */
void embed_test::a_finger_held_on_a_label_asks_for_its_menu() {
	QLabel label(QStringLiteral("120.0 BPM"));
	label.resize(200, 40);
	label.show();
	QVERIFY(QTest::qWaitForWindowExposed(&label));
	label.setContextMenuPolicy(Qt::CustomContextMenu);
	QList<QPoint> asked;
	connect(&label, &QWidget::customContextMenuRequested, &label, [&asked](const QPoint &at) { asked << at; });
	snurra_menu_on_hold(&label);
	snurra_menu_on_hold(&label);   /* once is enough: not twice the asking */
	QTest::mousePress(&label, Qt::LeftButton, Qt::NoModifier, QPoint(30, 20));
	QTest::qWait(800);
	QTest::mouseRelease(&label, Qt::LeftButton, Qt::NoModifier, QPoint(30, 20));
	QCOMPARE(asked, QList<QPoint>{ QPoint(30, 20) });
	QTest::mousePress(&label, Qt::LeftButton, Qt::NoModifier, QPoint(30, 20));
	QTest::qWait(200);
	QTest::mouseRelease(&label, Qt::LeftButton, Qt::NoModifier, QPoint(30, 20));
	QTest::qWait(700);
	QCOMPARE(asked.size(), 1);
	QTest::mousePress(&label, Qt::LeftButton, Qt::NoModifier, QPoint(30, 20));
	QTest::mouseMove(&label, QPoint(90, 20));
	QTest::qWait(800);
	QTest::mouseRelease(&label, Qt::LeftButton, Qt::NoModifier, QPoint(90, 20));
	QCOMPARE(asked.size(), 1);
}

/*
 * Tunes never analysed, as most are on a phone: the second's beats are
 * found while it waits, and it is put in the first's tempo then.
 */
void embed_test::a_tune_cued_is_put_in_tempo_once_its_beats_are_found() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QStringList paths;
	for (const int period : { 24000, 23400 }) {   /* 120 BPM, and 123 */
		paths << dir.filePath(QStringLiteral("%1.wav").arg(period));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 40, [period](int i) {
			const double t = (i % period) / 48000.0;
			return int(20000 * std::sin(2 * M_PI * 55 * t) * std::exp(-t / 0.09));
		}));
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	dj.mix_list(paths);
	QTRY_VERIFY_WITH_TIMEOUT(dj.mixing(), 5000);
	QWidget *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
	QTRY_VERIFY_WITH_TIMEOUT(b->findChild<snurra_tile *>(), 2000);
	snurra_tile *second = b->findChild<snurra_tile *>();
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(second->tempo() - 23400.0f / 24000) < 2e-3f, qPrintable(QString::number(double(second->tempo()))), 25000);
	QVERIFY(!second->playing());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The touch pad (touch_pad.h), after a Kaoss pad: on while a finger is on
 * it, across and up its program's two knobs; held, it stays; looped, what
 * was drawn goes round again in whole beats; on the deck chosen, over to
 * its next tune, or on all; in a window of its own on a desk, a section
 * of a phone's.
 */
void embed_test::a_touch_pad_plays_its_effect_where_it_is_touched() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	auto deck = [&dj] {
		snurra_tile *tile = nullptr;
		for (snurra_tile *one : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<snurra_tile *>())
			if (one->isVisible()) tile = one;
		return tile->deck();
	};
	snurra_touch_pad *pad = dj.findChild<snurra_touch_pad *>();
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-pad-toggle"));
	QVERIFY(pad && button && button->isVisible() && !pad->isVisible());
	button->click();
	QVERIFY(pad->isVisible());
	QTest::qWait(50);
	QWidget *surface = nullptr;
	for (QWidget *one : pad->findChildren<QWidget *>())
		if (one->accessibleName() == QLatin1String("X-Y effects")) surface = one;
	auto named = [pad](const char *said) -> QToolButton * {
		for (QToolButton *one : pad->findChildren<QToolButton *>())
			if (one->accessibleName() == QLatin1String(said)) return one;
		return nullptr;
	};
	QVERIFY(surface && named("X-Y hold") && named("X-Y loop") && named("X-Y on A") && named("X-Y on all"));
	auto at = [surface](double x, double y) { return QPoint(int(x * surface->width()), int((1 - y) * surface->height())); };
	/* A low pass: cutoff across, peak up. */
	QTest::mousePress(surface, Qt::LeftButton, Qt::NoModifier, at(0.25, 0.75));
	snurra_fx &fx = deck()->fx(2);
	QVERIFY(fx.on());
	QCOMPARE(fx.kind(), snurra_fx::low_pass);
	QVERIFY(std::abs(fx.param() - 0.25f) < 0.02f && std::abs(fx.extra() - 0.75f) < 0.02f);
	QTest::mouseMove(surface, at(0.5, 0.1));
	QVERIFY(std::abs(fx.param() - 0.5f) < 0.02f && std::abs(fx.extra() - 0.1f) < 0.02f);
	QTest::mouseRelease(surface, Qt::LeftButton, Qt::NoModifier, at(0.5, 0.1));
	QVERIFY(!fx.on());
	/* Held, and over to the next tune. */
	named("X-Y hold")->click();
	pad->touch(QPointF(0.4, 0.5));
	pad->lift();
	QVERIFY(fx.on());
	QVERIFY(dj.load(0, media));
	QTest::qWait(50);
	QVERIFY(deck()->fx(2).on());
	/* All that goes out instead; the deck let go. */
	named("X-Y on all")->click();
	QVERIFY(!deck()->fx(2).on());
	named("X-Y on A")->click();
	QVERIFY(deck()->fx(2).on());
	named("X-Y hold")->click();
	QVERIFY(!deck()->fx(2).on());
	/* A delay's time runs in steps of the beat. */
	for (int i = 0; i < snurra_touch_pad::programs(); ++i)
		if (snurra_touch_pad::program_name(i) == QLatin1String("Delay")) pad->set_program(i);
	pad->touch(QPointF(0, 0.5));
	QCOMPARE(deck()->fx(2).beats(), 2.0f);
	pad->touch(QPointF(1, 0.5));
	QCOMPARE(deck()->fx(2).beats(), 0.0625f);
	pad->lift();
	/* Looped: left for a quarter second, right for another, in a round of
	 * a beat -- no tune's known, so half a second. */
	pad->set_program(0);
	named("X-Y loop")->click();
	pad->touch(QPointF(0.1, 0.5));
	QTest::qWait(250);
	pad->touch(QPointF(0.9, 0.5));
	QTest::qWait(200);
	pad->lift();
	int left = 0, right = 0;
	for (int i = 0; i < 80; ++i) {
		QTest::qWait(20);
		(deck()->fx(2).param() < 0.5f ? left : right) += 1;
		QVERIFY(deck()->fx(2).on());
	}
	QVERIFY2(left > 15 && right > 15, qPrintable(QStringLiteral("%1 %2").arg(left).arg(right)));
	named("X-Y loop")->click();
	QVERIFY(!deck()->fx(2).on());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Android's Back (qtkit_back_key.h), sent as it comes there, twice over: a
 * menu closed by one and the dialog under it left for the next; with
 * nothing open it is not taken, so Qt puts the player behind.
 */
void embed_test::back_closes_what_is_open_and_then_is_not_taken() {
	QWidget player;
	player.resize(400, 600);
	player.show();
	qtkit_back_key back(*qApp, [&player] { return snurra_step_back(&player); });
	auto press = [&player] {
		bool taken = false;
		for (const QEvent::Type type : { QEvent::KeyPress, QEvent::KeyPress, QEvent::KeyRelease, QEvent::KeyRelease }) {
			QKeyEvent key(type, Qt::Key_Back, Qt::NoModifier);
			QCoreApplication::sendEvent(player.windowHandle(), &key);
			taken = taken || key.isAccepted();
		}
		return taken;
	};
	QDialog dialog(&player);
	dialog.open();
	QMenu menu(&dialog);
	menu.addAction(QStringLiteral("one"));
	menu.popup(QPoint(10, 10));
	QVERIFY(menu.isVisible() && dialog.isVisible());
	QVERIFY(press());
	QVERIFY(!menu.isVisible() && dialog.isVisible());
	QVERIFY(press());
	QVERIFY(!dialog.isVisible());
	QVERIFY(!press());
	QVERIFY(player.isVisible());
}

/*
 * A hold opens a place's menu (controls.h), and a tap whose release comes
 * late, as everything does while the phone is busy, does not: there a tap
 * was taken for a hold (qtkit, 2026-12-17).
 */
void embed_test::a_tap_heard_late_is_no_hold() {
	QLabel place(QStringLiteral("held"));
	place.resize(200, 60);
	snurra_menu_on_hold(&place);
	place.show();
	QSignalSpy asked(&place, &QWidget::customContextMenuRequested);
	const QPoint at(20, 20);
	auto event = [&](QEvent::Type type) {
		return new QMouseEvent(type, QPointF(at), QPointF(place.mapToGlobal(at)), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
	};
	/* Nothing is heard for 0.8 s, and the release a tenth after that. */
	QCoreApplication::postEvent(&place, event(QEvent::MouseButtonPress));
	QTimer::singleShot(100, &place, [&] {
		QThread::msleep(800);
		QTimer::singleShot(100, &place, [&] { QCoreApplication::postEvent(&place, event(QEvent::MouseButtonRelease)); });
	});
	QTest::qWait(1600);
	QCOMPARE(asked.size(), 0);
	QCoreApplication::postEvent(&place, event(QEvent::MouseButtonPress));
	QTRY_COMPARE_WITH_TIMEOUT(asked.size(), 1, 3000);
	QCoreApplication::postEvent(&place, event(QEvent::MouseButtonRelease));
	QTest::qWait(800);
	QCOMPARE(asked.size(), 1);
}

/*
 * A saved loop (rekordbox's memory loop, Serato's saved loop): a hot cue
 * set while a 2-beat loop plays keeps it -- at the loop's start, a second
 * long on a 120 BPM grid. Played on elsewhere, the cue goes into it
 * looping; kept with the track, a new deck view's cue does the same; a
 * cue set with no loop is plain, and a file kept before loops reads as
 * one.
 */
void embed_test::a_hot_cue_set_in_a_loop_saves_the_loop() {
#ifdef CONFIG_SNURRA_DJ
	snurra_tile::set_finds_hot_cues(false);   /* the pads empty, for the hand */
	auto finds = qScopeGuard([] { snurra_tile::set_finds_hot_cues(true); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("loops.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(20 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 0;
	snurra_cache_beats(path, -1, grid);
	snurra_media media;
	media.path = path;
	qint64 saved = -1;
	for (int round = 0; round < 2; ++round) {
		snurra_dj dj;
		dj.resize(1200, 900);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QVERIFY(dj.load(0, media));
		snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
		QVERIFY(tile);
		QTRY_VERIFY_WITH_TIMEOUT(tile->state().duration_us > 0 && tile->beats().valid(), 3000);
		const int rate = tile->deck()->rate();
		auto at = [tile, rate] { return double(tile->deck()->position_at(snurra_clock_us())) / rate; };
		tile->set_playing(true);
		if (round == 0) {
			QTest::qWait(1300);
			tile->set_loop_size(1);   /* two beats */
			tile->set_loop(true);
			QVERIFY(tile->looping());
			const int64_t from = tile->loop_from();
			tile->hot_cue(0);
			QCOMPARE(tile->hot_cue_us(0), qint64(from) * 1000000 / rate);
			QCOMPARE(tile->hot_loop_us(0), qint64(1000000));
			tile->set_loop(false);
			/* A cue with no loop playing is a plain one. */
			tile->hot_cue(1);
			QCOMPARE(tile->hot_loop_us(1), qint64(0));
			QTest::qWait(1500);
			QVERIFY(at() > tile->hot_cue_us(0) / 1e6 + 1.5);
			saved = tile->hot_cue_us(0);
		} else {
			QCOMPARE(tile->hot_cue_us(0), saved);   /* kept with the track */
			QCOMPARE(tile->hot_loop_us(0), qint64(1000000));
			QCOMPARE(tile->hot_loop_us(1), qint64(0));
		}
		QVERIFY(!tile->looping());
		tile->hot_cue(0);
		QVERIFY(tile->looping());
		QCOMPARE(tile->loop_from(), int64_t(saved * rate / 1000000));
		QCOMPARE(tile->loop_to() - tile->loop_from(), int64_t(rate));
		/* Two seconds on, still inside it. */
		QTest::qWait(300);
		for (int look = 0; look < 20; ++look) {
			const double now = at();
			QVERIFY2(now >= saved / 1e6 - 0.06 && now < saved / 1e6 + 1.06, qPrintable(QString::number(now)));
			/* Turned by the deck from the first pass, not caught by the
			 * tile a tick past its end. */
			QVERIFY2(!tile->deck()->loop_missed(), qPrintable(QStringLiteral("the deck missed the turn, round %1").arg(round)));
			QTest::qWait(100);
		}
		tile->set_playing(false);
		if (round == 1) {
			tile->clear_hot_cue(0);
			tile->clear_hot_cue(1);
		}
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Hot cues on a deck (snurra_tile::hot_cue): an 8 s WAV with a kept grid
 * at 120 BPM, playing; its first pad pressed sets a cue on the nearest
 * beat; played on, the controller's pad bound to it takes the track back
 * there, playing on; another clears it. A second pad set is kept: a deck
 * view opened afresh on the same file has it.
 */
void embed_test::hot_cues_are_set_gone_to_and_kept() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/note60"), QStringLiteral("ch_1_hotcue_1"), snurra_control_kind::button);
		bindings.bind(QStringLiteral("pads/ch1/note61"), QStringLiteral("ch_1_hotcue_1_clear"), snurra_control_kind::button);
		bindings.save();
	}
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("cues.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(8 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 0;
	snurra_cache_beats(path, -1, grid);
	snurra_media media;
	media.path = path;
	qint64 kept_second = -1;
	{
		snurra_dj dj;
		dj.resize(1200, 900);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QVERIFY(dj.load(0, media));
		QVERIFY(dj.take_controllers());
		snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
		QVERIFY(tile);
		QToolButton *first = nullptr, *second = nullptr;
		for (QToolButton *pad : tile->findChildren<QToolButton *>()) {
			if (pad->accessibleName() == QLatin1String("Hot cue 1")) first = pad;
			if (pad->accessibleName() == QLatin1String("Hot cue 2")) second = pad;
		}
		QVERIFY(first && second && first->isVisible());
		QCOMPARE(first->property("snurra_control").toString(), QStringLiteral("ch_1_hotcue_1"));
		QTRY_VERIFY_WITH_TIMEOUT(tile->state().duration_us > 0, 3000);
		tile->set_playing(true);
		QTest::qWait(1300);
		const int rate = tile->deck()->rate();
		auto at = [tile, rate] { return double(tile->deck()->position_at(snurra_clock_us())) / rate; };
		const double pressed = at();
		first->click();
		const qint64 set = tile->hot_cue_us(0);
		qInfo("pressed at %.3f s, set at %.3f s", pressed, set / 1e6);
		QVERIFY(set >= 0);
		QCOMPARE(set % 500000, 0);   /* on a beat */
		QVERIFY(std::abs(set / 1e6 - pressed) <= 0.26);
		QTest::qWait(1500);
		QVERIFY(at() > set / 1e6 + 1);

		snurra_controller *controller = dj.findChild<snurra_controller *>();
		QVERIFY(controller);
		qint64 when = snurra_clock_us();
		auto pad = [&](int number) {
			snurra_midi_event made;
			made.port = QStringLiteral("pads");
			made.kind = snurra_midi_event::note_on;
			made.number = number;
			made.value = 100;
			made.at_us = (when += 2000000);
			controller->take(made);
		};
		pad(60);
		QTRY_VERIFY_WITH_TIMEOUT(std::abs(at() - set / 1e6) < 0.3, 2000);
		QVERIFY(tile->playing());
		pad(61);
		QCOMPARE(tile->hot_cue_us(0), -1);
		second->click();
		kept_second = tile->hot_cue_us(1);
		QVERIFY(kept_second >= 0);
		/* Its menu: named, coloured, moved with both kept; one cleared
		 * takes its own along. */
		emit second->customContextMenuRequested(QPoint(2, 2));
		QMenu *menu = tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu"));
		QVERIFY(menu);
		for (QAction *one : menu->actions())
			if (one->text() == QLatin1String("Green")) one->trigger();
		menu->close();
		QCOMPARE(QColor::fromRgb(tile->hot_cue_colour(1)), QColor(0x2e, 0xa8, 0x4a));
		tile->set_hot_cue_name(1, QStringLiteral("the drop, again"));
		QVERIFY2(second->toolTip().contains(QLatin1String("the drop, again")), qPrintable(second->toolTip()));
		QVERIFY(tile->playing());
		QTest::qWait(800);
		tile->move_hot_cue(1);
		QVERIFY(tile->hot_cue_us(1) > kept_second);
		kept_second = tile->hot_cue_us(1);
		first->click();
		tile->set_hot_cue_name(0, QStringLiteral("gone"));
		tile->clear_hot_cue(0);
		QVERIFY(tile->hot_cue_name(0).isEmpty());
		/* Held by a finger: the menu, and not gone to. */
		dj.set_layout(QStringLiteral("phone"));
		tile->set_playing(false);
		QTest::qWait(100);
		const double stood = at();
		QTest::mousePress(second, Qt::LeftButton);
		QTRY_VERIFY_WITH_TIMEOUT(tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu")), 2000);
		tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu"))->close();
		QTest::mouseRelease(second, Qt::LeftButton);
		QTest::qWait(100);
		QVERIFY2(std::abs(at() - stood) < 0.01, qPrintable(QStringLiteral("%1 %2").arg(stood).arg(at())));
	}
	snurra_dj again;
	again.show();
	QVERIFY(QTest::qWaitForWindowExposed(&again));
	QVERIFY(again.load(0, media));
	snurra_tile *tile = again.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QCOMPARE(tile->hot_cue_us(1), kept_second);
	QCOMPARE(tile->hot_cue_us(0), -1);
	QCOMPARE(tile->hot_cue_name(1), QStringLiteral("the drop, again"));
	QCOMPARE(QColor::fromRgb(tile->hot_cue_colour(1)), QColor(0x2e, 0xa8, 0x4a));
	QCOMPARE(tile->hot_cue_colour(2), snurra_tile::HOT_CUE_COLOUR);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The set rendered from the decks (render.h; one set, two views): with
 * nothing unfolded there is nothing to render; a player of two tones
 * handed over and unfolded, the decks' render makes a file as long as
 * that player's own timeline.
 */
void embed_test::the_decks_render_the_player_unfolded_on_them() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.show();
	QVERIFY(dj.listen());
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("decks.flac"));
	QVERIFY(!dj.render_set(path));
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("by hand");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	std::vector<snurra_tile_state> player;
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 3000000;
		tone.column = i;
		tone.overlap_us = i == 1 ? 1000000 : -1;
		tone.sampled_at_us = now;
		offer.states << tone;
		player.push_back(tone);
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	QVERIFY(dj.render_set(path));
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path) && !dj.findChild<QProgressDialog *>(), 20000);
	std::unique_ptr<snurra_source> made = snurra_open_source(path, 48000, 0);
	QVERIFY(made);
	QCOMPARE(made->length(), snurra_open_timeline(player, 48000)->length());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The automation on the deck view (the register's (2) of 2026-12-28: the
 * decks played it and showed none of it): a player of two tones unfolded,
 * the first with a low curve, the decks shown that curve -- the level's
 * envelope, the fader's automation there, not offered -- each deck holding
 * a track shows it; a click on its waveform puts a point, a finger's tap
 * another; each is the player's, as the set kept from the decks says;
 * and none shown, the waveform seeks again.
 */
void embed_test::the_decks_show_and_edit_the_players_automation() {
#ifdef CONFIG_SNURRA_DJ
	struct reset {
		~reset() { qtkit_set_finger(-1); }
	} finger_back;
	qtkit_set_finger(0);
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(1100, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("by hand");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	const QList<QPair<qint64, float>> low{ { 1000000, -12.0f } };
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 8000000;
		tone.column = i;
		tone.overlap_us = i == 1 ? 1000000 : -1;
		tone.sampled_at_us = now;
		if (i == 0) tone.automation[SNURRA_AUTO_LOW] = low;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	snurra_tile *first = nullptr;
	QTRY_VERIFY_WITH_TIMEOUT([&] {
		for (snurra_tile *one : dj.findChildren<snurra_tile *>())
			if (one->state().source == QLatin1String("tone:330") && one->isVisible()) first = one;
		return first != nullptr;
	}(), 3000);
	QCOMPARE(first->automation(SNURRA_AUTO_LOW), low);
	dj.show_curve(snurra_tile::CURVE_LEVEL);
	QCOMPARE(dj.curve_shown(), int(snurra_tile::CURVE_NONE));
	dj.show_curve(SNURRA_AUTO_LOW);
	QCOMPARE(dj.curve_shown(), int(SNURRA_AUTO_LOW));
	QTRY_COMPARE_WITH_TIMEOUT(first->curve_shown(), int(SNURRA_AUTO_LOW), 2000);
	/* The deck's right-click menu chooses it too: the mid part, and no
	 * level offered. */
	QWidget *deck = first->parentWidget();
	while (deck && deck->contextMenuPolicy() != Qt::CustomContextMenu) deck = deck->parentWidget();
	QVERIFY(deck);
	auto offered = std::make_shared<QStringList>();
	QTimer::singleShot(200, [offered] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		QAction *mid = nullptr;
		for (QAction *action : menu->findChildren<QAction *>())
			if (action->objectName().startsWith(QLatin1String("snurra-decks-curve-"))) {
				*offered << action->objectName();
				if (action->objectName() == QStringLiteral("snurra-decks-curve-%1").arg(SNURRA_AUTO_MID + 2)) mid = action;
			}
		if (mid) mid->trigger();
		menu->close();
	});
	QContextMenuEvent asked(QContextMenuEvent::Mouse, QPoint(5, 5), deck->mapToGlobal(QPoint(5, 5)));
	QCoreApplication::sendEvent(deck, &asked);
	QTRY_COMPARE_WITH_TIMEOUT(dj.curve_shown(), int(SNURRA_AUTO_MID), 2000);
	QVERIFY(offered->contains(QStringLiteral("snurra-decks-curve-%1").arg(SNURRA_AUTO_MUTE + 2)));
	QVERIFY(!offered->contains(QStringLiteral("snurra-decks-curve-%1").arg(snurra_tile::CURVE_LEVEL + 2)));
	QCOMPARE(first->curve_shown(), int(SNURRA_AUTO_MID));
	dj.show_curve(SNURRA_AUTO_LOW);
	QWidget *wave = waveform_of(first);
	QVERIFY(wave && wave->width() > 40);
	QTest::qWait(50);
	/* A click at 6 s: a point, the player's. */
	QTest::mouseClick(wave, Qt::LeftButton, {}, QPoint(wave->width() * 3 / 4, wave->height() / 2));
	QTRY_COMPARE_WITH_TIMEOUT(first->automation(SNURRA_AUTO_LOW).size(), 2, 2000);
	QTemporaryDir dir;
	auto kept_low = [&](int count) {
		const QString path = dir.filePath(QStringLiteral("decks%1.snurraset").arg(count));
		if (!dj.save_set(path)) return -1;
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly)) return -2;
		const QJsonArray tracks = QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("tracks")).toArray();
		return int(tracks.at(0).toObject().value(QStringLiteral("automation")).toObject().value(QStringLiteral("low")).toArray().size());
	};
	QCOMPARE(kept_low(2), 2);
	/* A finger's tap at 4 s. */
	qtkit_set_finger(1);
	QTest::qWait(50);
	finger_along(wave, { QPoint(wave->width() / 2, wave->height() / 3) });
	QTRY_COMPARE_WITH_TIMEOUT(first->automation(SNURRA_AUTO_LOW).size(), 3, 2000);
	QCOMPARE(kept_low(3), 3);
	/* Taken back one at a time, and drawn again: the player's too. */
	qtkit_set_finger(0);
	QTest::qWait(50);
	QTest::keyClick(&dj, Qt::Key_Z, Qt::ControlModifier);
	QTRY_COMPARE_WITH_TIMEOUT(first->automation(SNURRA_AUTO_LOW).size(), 2, 2000);
	QCOMPARE(kept_low(2), 2);
	QVERIFY(dj.undo_curve());
	QCOMPARE(first->automation(SNURRA_AUTO_LOW), low);
	QVERIFY(!dj.undo_curve());
	QTest::keyClick(&dj, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
	QTRY_COMPARE_WITH_TIMEOUT(first->automation(SNURRA_AUTO_LOW).size(), 2, 2000);
	QVERIFY(dj.undo_curve(false));
	QVERIFY(!dj.undo_curve(false));
	QCOMPARE(kept_low(3), 3);
	/* On the track's beats, where it has them: a beat of half a second,
	 * and the pencil's square a cycle to each. Shift: freely. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap"));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap_grid"));
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 0;
	first->set_beats(grid);
	dj.show_curve(SNURRA_AUTO_HIGH);
	auto x_at = [wave](double s) { return int(std::lround(s / 8 * wave->width())); };
	QTest::mouseClick(wave, Qt::LeftButton, {}, QPoint(x_at(3.15), wave->height() / 2));
	QTRY_COMPARE_WITH_TIMEOUT(first->automation(SNURRA_AUTO_HIGH).size(), 1, 2000);
	QVERIFY2(std::abs(double(first->automation(SNURRA_AUTO_HIGH).first().first) / 1e6 - 3) < 0.001,
	         qPrintable(QString::number(first->automation(SNURRA_AUTO_HIGH).first().first)));
	QVERIFY(dj.undo_curve());
	QTest::mouseClick(wave, Qt::LeftButton, Qt::ShiftModifier, QPoint(x_at(3.2), wave->height() / 2));
	QTRY_COMPARE_WITH_TIMEOUT(first->automation(SNURRA_AUTO_HIGH).size(), 1, 2000);
	QVERIFY(std::abs(double(first->automation(SNURRA_AUTO_HIGH).first().first) / 1e6 - 3.2) < 0.05);
	QVERIFY(dj.undo_curve());
	dj.set_pencil(true, snurra_tile::PENCIL_SQUARE);
	QVERIFY(first->pencil());
	QTest::mousePress(wave, Qt::LeftButton, {}, QPoint(x_at(2.05), wave->height() - 2));
	QTest::mouseMove(wave, QPoint(x_at(3), wave->height() / 2));
	QTest::mouseMove(wave, QPoint(x_at(3.95), 1));
	QTest::mouseRelease(wave, Qt::LeftButton, {}, QPoint(x_at(3.95), 1));
	QTRY_COMPARE_WITH_TIMEOUT(first->automation(SNURRA_AUTO_HIGH).size(), 16, 2000);
	dj.set_pencil(false);
	QVERIFY(!first->pencil());
	/* None: no curve on it. */
	dj.show_curve(snurra_tile::CURVE_NONE);
	QCOMPARE(first->curve_shown(), int(snurra_tile::CURVE_NONE));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The deck view on a phone (the holder, 2026-12-10: "build the phone's
 * deck view as you guessed"): the default by the screen's size. Upright,
 * 412 x 683 as an app has of a common phone, and on its side, both decks
 * loaded, every section fits; what is played with is there in each, high
 * enough for a finger; and of the rest one section at a time. The tune
 * chosen goes on the deck whose "load" is pressed. Turned, the section
 * stays; on a larger screen it is snurra's own view with nothing missing;
 * and a layout chosen is kept whatever the size.
 */
/*
 * On a fold's cover screen, 317 wide, a deck's head showed ").0%" for its
 * tempo moved, cut between the BPM and the time (the emulator,
 * 2026-12-13); a BPM cut so would read 24.0 for 124.0. Each number is
 * drawn whole or not at all.
 */
void embed_test::a_decks_numbers_are_shown_whole_or_not_at_all() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 124, 124 });
	snurra_dj dj;
	/* Letters as large as a phone's, for its few pixels across. */
	QFont large = dj.font();
	large.setPointSizeF(large.pointSizeF() * 1.8);
	dj.setFont(large);
	dj.set_layout_by_screen(true);
	dj.resize(317, 892);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	for (int i = 0; i < 2; ++i) {
		snurra_media media;
		media.path = paths[i];
		QVERIFY(dj.load(i, media));
	}
	QTest::qWait(500);
	int cut = 0;
	for (QLabel *label : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<QLabel *>()) {
		const QString name = label->accessibleName();
		if (name != QLatin1String("Tempo, beats a minute") && name != QLatin1String("Key as heard") && name != QLatin1String("Tempo moved")
		    && name != QLatin1String("Time left"))
			continue;
		if (!label->isVisible() || label->text().isEmpty()) continue;
		if (label->fontMetrics().horizontalAdvance(label->text()) <= label->contentsRect().width()) continue;
		++cut;
		/* Too narrow for it: nothing of it drawn, the ground plain. */
		QImage shot(label->size(), QImage::Format_RGB32);
		shot.fill(Qt::magenta);
		label->render(&shot, QPoint(), QRegion(), QWidget::DrawChildren);
		QSet<QRgb> colours;
		for (int y = 0; y < shot.height(); ++y)
			for (int x = 0; x < shot.width(); ++x) colours.insert(shot.pixel(x, y));
		QVERIFY2(colours.size() == 1, qPrintable(QStringLiteral("%1 \"%2\" drawn in part, %3 wide").arg(name, label->text()).arg(label->width())));
	}
	QVERIFY2(cut > 0, "no number too narrow for its text: the test saw nothing");
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Every folder opens under a finger (the holder, 2026-12-17: "it is not
 * possible to select or open some dirs in the browser"): names of every
 * sort, far down the list, entered in the folder view and opened in the
 * tree, by touches -- and while the tunes are still being read, when the
 * list is remade under the finger.
 */
void embed_test::a_phones_browser_opens_every_folder_by_a_finger_data() {
	QTest::addColumn<int>("view");
	QTest::addColumn<bool>("busy");
	QTest::addColumn<QSize>("size");
	for (const QSize &size : { QSize(412, 683), QSize(317, 790), QSize(860, 364) }) {
		for (int view : { int(snurra_library::folder_view), int(snurra_library::tree_view) }) {
			for (bool busy : { false, true }) {
				QTest::newRow(qPrintable(QStringLiteral("%1 %2%3").arg(size.width()).arg(view == snurra_library::folder_view ? "folders" : "tree", busy ? ", still reading" : "")))
				        << view << busy << size;
			}
		}
	}
}

void embed_test::a_phones_browser_opens_every_folder_by_a_finger() {
#ifdef CONFIG_SNURRA_DJ
	QFETCH(int, view);
	QFETCH(bool, busy);
	QFETCH(QSize, size);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	QTemporaryDir dir;
	QStringList names{ "Abba", "abba", "Abba Gold", "2 Unlimited", "10cc", "#1 hits", "100% Dance", "[2004] Album", "a.b", "Sigur R\u00f3s", "\u00c4nglar",
		           "\u041a\u0438\u043d\u043e", " led by a space", "ends in a space ", "it's", "back\\slash", "Music", "~home", "deep", "one tune in each of many words so long that no phone is wide enough for it" };
	for (int i = 0; i < 25; ++i) names << QStringLiteral("filler %1").arg(i);
	const QByteArray wav = make_wav(4800);
	for (const QString &name : std::as_const(names)) {
		const QString inside = name == QLatin1String("deep") ? name + QStringLiteral("/er/still") : name;
		QVERIFY2(QDir(dir.path()).mkpath(inside), qPrintable(name));
		for (int i = 0; i < 3; ++i) {
			QFile file(dir.filePath(inside + QStringLiteral("/tune %1.wav").arg(i)));
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(wav);
		}
	}
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), size);
	QVERIFY(browser);
	browser->set_view(snurra_library::view_t(view));
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	QAbstractItemModel *rows = list->model();
	QTRY_COMPARE_WITH_TIMEOUT(rows->rowCount(list->rootIndex()), int(names.size()), 10000);
	/* Tunes arriving the while, as on a phone's first minutes. */
	std::vector<snurra_library_entry> more;
	QTimer arriving;
	connect(&arriving, &QTimer::timeout, this, [&] {
		snurra_library_entry one;
		one.name = QStringLiteral("snurra-test:%1").arg(more.size());
		one.title = QStringLiteral("arrived %1").arg(more.size());
		more.push_back(one);
		browser->set_entries(QStringLiteral("test"), more);
	});
	if (busy) arriving.start(120);
	QStringList failed;
	int tapped = 0;
	/* All the names once; elsewhere a few, the far end of the list too. */
	const bool all = size.width() == 412 && view == snurra_library::folder_view;
	const QStringList tried = all ? names.mid(0, 22) << names.last() : QStringList{ "abba", "back\\slash", "deep", "filler 2", names.last() };
	for (const QString &name : tried) {
		auto row = [&]() -> QModelIndex {
			for (int i = 0; i < rows->rowCount(); ++i)
				if (rows->index(i, 0).data().toString() == name) return rows->index(i, 0);
			return {};
		};
		if (!row().isValid()) {
			failed << name + QStringLiteral(" (not listed)");
			continue;
		}
		list->scrollTo(row(), QAbstractItemView::PositionAtCenter);
		QTest::qWait(QApplication::doubleClickInterval() + 50);   /* apart from the tap before */
		const QRect at = list->visualRect(row());
		const QPoint on(std::min(at.left() + 60, list->viewport()->width() - 4), at.center().y());
		/* One tap opens it; who taps twice gets the same, not the folder
		 * or tune that came under the finger. */
		const bool twice = ++tapped % 2;
		QElapsedTimer apart;
		for (;;) {
			apart.start();   /* before it: a tap ends by doing what waits */
			tap(list->viewport(), on);
			if (!twice) break;
			QTest::qWait(90);
			tap(list->viewport(), on);
			/* A machine held up made two taps of them: in the tree, open
			 * and closed. Again, then, from closed. */
			if (apart.elapsed() < QApplication::doubleClickInterval() || view == snurra_library::folder_view) break;
			list->collapse(row());
			QTest::qWait(QApplication::doubleClickInterval() + 50);
		}
		const auto here = [&] { return list->rootIndex().data().toString(); };
		const auto opened = [&] { return view == snurra_library::folder_view ? list->rootIndex().isValid() && here() == name : list->isExpanded(row()); };
		if (!QTest::qWaitFor(opened, 500)) failed << name + QStringLiteral(" (not opened, at \"%1\")").arg(here());
		if (view == snurra_library::folder_view) {
			/* Out again by its button, a finger's too. */
			QTest::qWait(QApplication::doubleClickInterval() + 50);
			QToolButton *up = browser->findChild<QToolButton *>(QStringLiteral("snurra-folder-up"));
			tap(up, up->rect().center());
			if (!QTest::qWaitFor([&] { return !list->rootIndex().isValid(); }, 500)) failed << name + QStringLiteral(" (not left)");
			while (list->rootIndex().isValid() && browser->go_back()) {}
		} else {
			list->collapse(row());
		}
	}
	/* And a tune in one, by its two taps, onto a deck. */
	{
		browser->set_view(snurra_library::list_view);
		QPersistentModelIndex tune;   /* the same one, whatever arrives above it */
		QVERIFY(QTest::qWaitFor([&] {
			tune = QPersistentModelIndex();
			for (int i = 0; i < rows->rowCount() && !tune.isValid(); ++i)
				if (rows->index(i, 0).data().toString().startsWith("tune")) tune = QPersistentModelIndex(rows->index(i, 0));
			return tune.isValid();
		}, 2000));
		list->scrollTo(tune, QAbstractItemView::PositionAtCenter);
		QTest::qWait(QApplication::doubleClickInterval() + 50);
		/* Two taps a machine held up came 394 ms apart where 100 were asked
		 * for, and were two taps and no double one: again, then. */
		QElapsedTimer apart;
		do {
			QTest::qWait(QApplication::doubleClickInterval() + 50);
			const QPoint on(60, list->visualRect(QModelIndex(tune)).center().y());
			apart.start();
			tap(list->viewport(), on);
			QTest::qWait(60);
			tap(list->viewport(), on);
		} while (apart.elapsed() >= QApplication::doubleClickInterval() && dj.loaded(0).isEmpty() && dj.loaded(1).isEmpty());
		const QString under = list->indexAt(QPoint(60, list->visualRect(QModelIndex(tune)).center().y())).data().toString();
		QTRY_VERIFY2_WITH_TIMEOUT(dj.loaded(0).startsWith("tune") || dj.loaded(1).startsWith("tune"),
		                          qPrintable(QStringLiteral("\"%1\", \"%2\" loaded; \"%3\" at %4 of %5 rows, scrolled %6; taps %7 ms apart").arg(dj.loaded(0), dj.loaded(1), under).arg(QModelIndex(tune).row())
		                                             .arg(rows->rowCount()).arg(list->verticalScrollBar()->value()).arg(apart.elapsed())), 5000);
	}
	QVERIFY2(failed.isEmpty(), qPrintable(failed.join(QStringLiteral("; "))));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Two quick taps on a folder open it once, however long after the window
 * hears of the second: a phone busy opening a large one took it 450 ms
 * after the first, as one more, and closed the folder again.
 */
void embed_test::a_second_tap_heard_late_closes_no_folder() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("folder")));
	QFile file(dir.filePath(QStringLiteral("folder/tune.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly) && file.write(make_wav(4800)) > 0);
	file.close();
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), QSize(412, 683));
	QVERIFY(browser);
	browser->set_view(snurra_library::tree_view);
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	QTRY_COMPARE_WITH_TIMEOUT(list->model()->rowCount(), 1, 10000);
	const QModelIndex folder = list->model()->index(0, 0);
	const auto tap_at = [&](quint64 ms) {
		const QPointF on = list->visualRect(folder).center(), there = list->viewport()->mapToGlobal(on);
		for (const QEvent::Type type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease }) {
			QMouseEvent event(type, on, there, Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
			event.setTimestamp(ms);
			QApplication::sendEvent(list->viewport(), &event);
		}
	};
	const quint64 between = quint64(QApplication::doubleClickInterval());
	tap_at(100000);
	QVERIFY(list->isExpanded(folder));
	QThread::msleep(between + 50);   /* the window busy */
	tap_at(100000 + between / 4);
	QVERIFY(list->isExpanded(folder));
	/* One made later is one more, however soon it is heard. */
	tap_at(100000 + 2 * between);
	QVERIFY(!list->isExpanded(folder));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The phone's view looked over as a person with a finger finds it (the
 * holder, 2026-12-17: "on mobile there are a lot of UI bugs, make more
 * tests"): in each section, two tunes on the decks, every control that is
 * shown is inside the screen, or scrolled to; not under another; some 7 mm
 * across the way a finger finds it; and its words whole. One list of all
 * that is wrong, rather than the first.
 */
/*
 * A second window ends the program on Android while a screen reader runs
 * (project.md #in-window). So every button of a phone's view is pressed,
 * every menu asked for and every "?" answered, and no window but the
 * player's is shown.
 */
void embed_test::nothing_on_a_phone_opens_a_window_of_its_own() {
#ifdef CONFIG_SNURRA_DJ
	class window_watch : public QObject {
	public:
		QWidget *player = nullptr;
		QString by;
		QStringList opened;
		int closed = 0;
		bool eventFilter(QObject *object, QEvent *event) override {
			QWidget *widget = qobject_cast<QWidget *>(object);
			if (event->type() == QEvent::Show && widget && widget->isWindow() && widget != player) {
				opened << QStringLiteral("%1 by %2").arg(widget->objectName().isEmpty() ? QString::fromLatin1(widget->metaObject()->className()) : widget->objectName(), by);
				/* Not left up: an exec() would wait in here for good. */
				QMetaObject::invokeMethod(widget, &QWidget::close, Qt::QueuedConnection);
			}
			return false;
		}
	} watch;
	QTemporaryDir dir;
	for (const char *name : { "a", "b" }) {
		QFile file(dir.filePath(QLatin1String(name) + ".wav"));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 12));
		file.close();
		snurra_cache_beats(file.fileName(), -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	}
	snurra_set_in_window(true);   /* before anything is made, as on Android */
	snurra_keep_in_window(*qApp);
	/* What is pressed is kept, followers taken out among it: put back as
	 * it was, or the tests after this one find it so. */
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QHash<QString, QVariant> kept;
	for (const QString &key : settings.allKeys()) kept.insert(key, settings.value(key));
	auto after = qScopeGuard([&] {
		snurra_set_in_window(false);
		settings.sync();
		for (const QString &key : settings.allKeys())
			if (!kept.contains(key)) settings.remove(key);
		for (auto one = kept.cbegin(); one != kept.cend(); ++one) settings.setValue(one.key(), one.value());
		settings.sync();
	});
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), QSize(412, 683));
	QVERIFY(browser);
	QTRY_VERIFY(!browser->scanning() && browser->shown().size() == 2);
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = browser->shown().at(deck);
		QVERIFY(dj.load(deck, media));
	}
	QTest::qWait(600);
	watch.player = &dj;
	qApp->installEventFilter(&watch);
	/* What opens is closed as Back would, from inside an exec() too. */
	int sheets = 0;
	QTimer shut;
	shut.setInterval(20);
	connect(&shut, &QTimer::timeout, &dj, [&sheets] {
		if (QWidget *over = snurra_open_over()) {
			++sheets;
			over->close();
		}
	});
	shut.start();
	int pressed = 0, asked = 0;
	QSet<QWidget *> done;
	for (QToolButton *section : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>()) {
		section->click();
		QTest::qWait(60);
		QList<QPointer<QWidget>> all;
		for (QWidget *one : dj.findChildren<QWidget *>()) all << one;
		for (const QPointer<QWidget> &one : all) {
			if (!one || !one->isVisible() || one->window() != &dj || done.contains(one)) continue;
			done << one;
			watch.by = QStringLiteral("%1 %2").arg(QString::fromLatin1(one->metaObject()->className()), one->accessibleName().isEmpty() ? one->objectName() : one->accessibleName());
			const QPoint middle = one->rect().center();
			QContextMenuEvent menu(QContextMenuEvent::Mouse, middle, one->mapToGlobal(middle));
			QCoreApplication::sendEvent(one, &menu);
			++asked;
			if (!one) continue;
			QHelpEvent what(QEvent::WhatsThis, middle, one->mapToGlobal(middle));
			QCoreApplication::sendEvent(one, &what);
			if (QComboBox *list = qobject_cast<QComboBox *>(one)) list->showPopup();
			QAbstractButton *button = qobject_cast<QAbstractButton *>(one);
			/* Not "record", which writes into the person's own music. */
			if (button && button->isEnabled() && !section->parentWidget()->isAncestorOf(button) && button != dj.findChild<QWidget *>(QStringLiteral("snurra-record"))) {
				button->click();
				++pressed;
				QTest::qWait(30);
				if (one && button->isCheckable() && button->isChecked() && button->isEnabled()) button->click();
			}
			QCoreApplication::processEvents();
		}
	}
	/* And those folded away behind "...", which have windows of their own. */
	for (const char *name : { "snurra-rating-toggle", "snurra-screen-toggle", "snurra-pad-toggle", "snurra-followers-toggle", "snurra-layout" }) {
		QToolButton *button = dj.findChild<QToolButton *>(QLatin1String(name));
		if (!button) continue;
		watch.by = QLatin1String(name);
		button->click();
		QTest::qWait(80);
		if (button->isChecked()) button->click();
		QTest::qWait(40);
	}
	qInfo("%d pressed, %d menus asked for, %d opened over the player", pressed, asked, sheets);
	qApp->removeEventFilter(&watch);
	QVERIFY2(watch.opened.isEmpty(), qPrintable(watch.opened.join(QStringLiteral("; "))));
	QVERIFY(pressed > 40 && sheets > 10);
#endif
}

/* The X-Y surface's window, inside a phone's: titled, closed by its own button
 * and by Back, its button on the row off with it, and shown again. */
void embed_test::a_dialog_over_a_phones_view_is_closed_by_its_button_and_by_back() {
#ifdef CONFIG_SNURRA_DJ
	snurra_set_in_window(true);
	auto after = qScopeGuard([] { snurra_set_in_window(false); });
	snurra_dj dj;
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QToolButton *toggle = dj.findChild<QToolButton *>(QStringLiteral("snurra-pad-toggle"));
	QDialog *pad = dj.findChild<QDialog *>(QStringLiteral("snurra-pad-window"));
	QVERIFY(toggle && pad);
	qtkit_back_key back(*qApp, [&dj] { return snurra_step_back(&dj); });
	for (int round = 0; round < 3; ++round) {
		toggle->setChecked(true);
		QVERIFY(pad->isVisible() && !pad->isWindow() && pad->window() == &dj);
		QCOMPARE(snurra_open_over()->objectName(), QStringLiteral("snurra-cover"));
		QCOMPARE(snurra_open_over()->geometry(), dj.rect());
		QVERIFY(dj.rect().contains(QRect(pad->mapTo(&dj, QPoint()), pad->size())));
		if (round == 1) {
			QKeyEvent key(QEvent::KeyPress, Qt::Key_Back, Qt::NoModifier);
			QVERIFY(QCoreApplication::sendEvent(dj.windowHandle(), &key) && key.isAccepted());
			QKeyEvent up(QEvent::KeyRelease, Qt::Key_Back, Qt::NoModifier);
			QCoreApplication::sendEvent(dj.windowHandle(), &up);
		} else {
			QToolButton *shut = snurra_open_over()->findChild<QToolButton *>(QStringLiteral("snurra-cover-close"));
			QVERIFY(shut && shut->accessibleName().contains(pad->windowTitle()));
			QTest::mouseClick(shut, Qt::LeftButton);
		}
		QTRY_VERIFY(!pad->isVisible());
		QVERIFY(!toggle->isChecked() && !snurra_open_over());
		/* At once the second time: the last one's not cleared away yet. */
		if (round == 0) QTest::qWait(50);
	}
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	QVERIFY(dj.findChildren<QWidget *>(QStringLiteral("snurra-cover")).size() <= 1);
	/* A screen reader's finger on a menu's row finds the row, and none of
	 * what is behind; with the menu gone, what was behind. */
	{
		snurra_keep_in_window(*qApp);
		snurra_dj read;
		read.resize(412, 683);
		read.show();
		QVERIFY(QTest::qWaitForWindowExposed(&read));
		QAccessibleInterface *window = QAccessible::queryAccessibleInterface(&read);
		QVERIFY(window && window->childCount() > 3);
		auto at = [window](const QPoint &place) {
			QAccessibleInterface *one = window;
			while (QAccessibleInterface *in = one->childAt(place.x(), place.y())) one = in;
			return one->text(QAccessible::Name);
		};
		QMenu menu;
		for (const char *row : { "first", "second" }) menu.addAction(QLatin1String(row));
		snurra_popup_menu(&menu, &read, QPoint());
		QListWidget *rows = snurra_open_over()->findChild<QListWidget *>();
		QVERIFY(rows && rows->count() == 2);
		const QPoint second = rows->viewport()->mapToGlobal(rows->visualItemRect(rows->item(1)).center());
		QCOMPARE(window->childCount(), 1);
		QCOMPARE(at(second), QStringLiteral("second"));
		snurra_open_over()->close();
		QVERIFY(window->childCount() > 3);
		QVERIFY(at(second) != QLatin1String("second"));
	}
	/* A message and a line asked for, the same. */
	QPointer<QMessageBox> said = snurra_say(&dj, QMessageBox::Information, QStringLiteral("Title"), QStringLiteral("Something said"));
	QVERIFY(said->isVisible() && !said->isWindow());
	QTest::mouseClick(said->button(QMessageBox::Ok), Qt::LeftButton);
	QTRY_VERIFY(!said);
	QString given;
	snurra_ask_line(&dj, QStringLiteral("Name"), QStringLiteral("Its name:"), QStringLiteral("old"), [&given](const QString &line) { given = line; });
	QInputDialog *line = dj.findChild<QInputDialog *>();
	QVERIFY(line && line->isVisible() && !line->isWindow());
	line->setTextValue(QStringLiteral("new"));
	line->accept();
	QTRY_COMPARE(given, QStringLiteral("new"));
	QTRY_VERIFY(!snurra_open_over());
#endif
}

/* As TalkBack's double tap: the row's cell toggled, which only selects. A
 * folder is entered by it, and a tune chosen and not more. */
void embed_test::a_screen_reader_opens_a_folder_on_a_phone() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("folder")));
	for (const char *name : { "folder/inside", "outside" }) {
		QFile file(dir.filePath(QLatin1String(name) + ".wav"));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	qApp->setProperty("snurra_read_aloud", true);
	auto after = qScopeGuard([] { qApp->setProperty("snurra_read_aloud", QVariant()); });
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), QSize(412, 683));
	QVERIFY(browser);
	browser->set_view(snurra_library::folder_view);
	QTreeView *list = browser->findChild<QTreeView *>();
	auto names = [list] {
		QStringList all;
		for (int row = 0; row < list->model()->rowCount(list->rootIndex()); ++row) all << list->model()->index(row, 0, list->rootIndex()).data().toString();
		return all;
	};
	QTRY_COMPARE(names(), (QStringList{ QStringLiteral("folder"), QStringLiteral("outside") }));
	QTest::qWait(300);
	auto reader_taps = [list](int row) {
		QAccessibleInterface *table = QAccessible::queryAccessibleInterface(list);
		QAccessibleInterface *cell = table && table->tableInterface() ? table->tableInterface()->cellAt(row, 0) : nullptr;
		if (!cell || !cell->actionInterface()) return false;
		cell->actionInterface()->doAction(QAccessibleActionInterface::toggleAction());
		return true;
	};
	QVERIFY(reader_taps(1));
	QTRY_COMPARE(browser->chosen().size(), 1);
	QCOMPARE(browser->current(), dir.filePath(QStringLiteral("outside.wav")));
	QTest::qWait(QApplication::doubleClickInterval());
	QCOMPARE(names().size(), 2);
	QVERIFY(reader_taps(0));
	QTRY_COMPARE(names(), QStringList{ QStringLiteral("inside") });
	/* Back, and in once more. */
	QVERIFY(browser->go_back());
	QTRY_COMPARE(names().size(), 2);
	QTest::qWait(QApplication::doubleClickInterval() + 50);
	QVERIFY(reader_taps(0));
	QTRY_COMPARE(names(), QStringList{ QStringLiteral("inside") });
	/* And in the tree: opened, and closed again. */
	QVERIFY(browser->go_back());
	browser->set_view(snurra_library::tree_view);
	const QPersistentModelIndex folder = list->model()->index(0, 0);
	QTRY_COMPARE(folder.data().toString(), QStringLiteral("folder"));
	list->collapse(folder);
	QTest::qWait(QApplication::doubleClickInterval());
	QVERIFY(reader_taps(0));
	QTRY_VERIFY(list->isExpanded(folder));
	QTest::qWait(QApplication::doubleClickInterval() + 50);
	QVERIFY(reader_taps(0));
	QTRY_VERIFY(!list->isExpanded(folder));
#endif
}

void embed_test::every_control_on_a_phone_is_whole_and_within_reach_data() {
	QTest::addColumn<QSize>("size");
	QTest::addColumn<int>("decks");
	QTest::addColumn<bool>("phones");
	for (const QSize &size : { QSize(412, 683), QSize(360, 640), QSize(317, 790), QSize(860, 364), QSize(780, 360) })
		QTest::newRow(qPrintable(QStringLiteral("%1 x %2").arg(size.width()).arg(size.height()))) << size << 2 << false;
	/* Four, two at a time (project.md #decks-against-market): four at
	 * once had left the cues' pads a few pixels high. */
	for (const QSize &size : { QSize(412, 683), QSize(360, 640), QSize(860, 364) })
		QTest::newRow(qPrintable(QStringLiteral("%1 x %2, four decks").arg(size.width()).arg(size.height()))) << size << 4 << false;
	/* And with headphones, a deck's "listen" one control more. */
	for (const QSize &size : { QSize(360, 640), QSize(317, 790), QSize(780, 360) })
		QTest::newRow(qPrintable(QStringLiteral("%1 x %2, headphones").arg(size.width()).arg(size.height()))) << size << 2 << true;
	QTest::newRow("360 x 640, four decks, headphones") << QSize(360, 640) << 4 << true;
}

/* The folders' column hidden, their order looked like none; and a playlist
 * is no tune, which Android's Qt takes it for. */
void embed_test::a_phones_list_goes_by_name_and_has_no_playlists() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	for (const char *name : { "a/zebra.wav", "b/ant.wav", "c/moth.wav", "b/empty.m3u", "b/mix.M3U8", "b/radio.pls" }) {
		const QString path = dir.filePath(QLatin1String(name));
		QVERIFY(QDir().mkpath(QFileInfo(path).path()));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		if (path.endsWith(QLatin1String(".wav"))) file.write(make_wav(48000));
		else QVERIFY(!snurra_playable_by_name(path));
	}
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), QSize(412, 683));
	QVERIFY(browser);
	browser->set_view(snurra_library::list_view);
	QTRY_VERIFY(!browser->scanning() && browser->shown().size() == 3);
	QStringList names;
	for (const QString &path : browser->shown()) names << QFileInfo(path).completeBaseName();
	QCOMPARE(names, QStringList({ "ant", "moth", "zebra" }));
#endif
}

/* It waits for its reader as it closes, so the reader has to stop within a
 * folder and not only between them. Where the disk is fast it stops anyway:
 * SNURRA_PHOTOS=20000 with strace's -e inject=access:delay_enter=1000 is a
 * phone's. */
void embed_test::a_browser_closes_while_a_folder_of_photos_is_read() {
	QTemporaryDir dir;
	const int photos = qEnvironmentVariableIsSet("SNURRA_PHOTOS") ? qEnvironmentVariableIntValue("SNURRA_PHOTOS") : 2000;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("camera")));
	auto photo = [&](int n) {
		QFile file(dir.filePath(QStringLiteral("camera/%1.jpg").arg(n)));
		return file.open(QIODevice::WriteOnly);
	};
	QFile tune(dir.filePath(QStringLiteral("tune.wav")));
	QVERIFY(tune.open(QIODevice::WriteOnly));
	tune.write(make_wav(48000));
	tune.close();
	{
		snurra_library first;
		first.set_folder(dir.path());
		QTRY_VERIFY(!first.scanning() && first.shown().size() == 1);
	}
	for (int n = 0; n < photos; ++n) QVERIFY(photo(n));
	auto again = std::make_unique<snurra_library>();
	again->set_folder(dir.path());
	QTRY_VERIFY(!again->scanning() && again->shown().size() == 1);
	QTest::qWait(200);   /* its reader in the photos */
	QElapsedTimer took;
	took.start();
	again.reset();
	QVERIFY2(took.elapsed() < 1500, qPrintable(QStringLiteral("%1 ms to close").arg(took.elapsed())));
}

/* A list still being read looks like one with no music (the holder,
 * 2026-12-20): its bar is there from the first moment, says how far where
 * that is known, only goes on, and is away once all is read, given up or
 * found to be nothing. */
void embed_test::the_list_says_how_far_it_is_read() {
	QTemporaryDir dir, empty;
	for (int n = 0; n < 300; ++n) {
		QFile tune(dir.filePath(QStringLiteral("%1.wav").arg(n)));
		QVERIFY(tune.open(QIODevice::WriteOnly));
		tune.write(make_wav(480));
	}
	for (const bool kept : { false, true }) {
		snurra_library browser;
		browser.resize(600, 400);
		browser.show();
		QProgressBar *bar = browser.findChild<QProgressBar *>(QStringLiteral("snurra-library-loading"));
		QVERIFY(bar && QTest::qWaitForWindowExposed(&browser));
		QTRY_VERIFY(bar->isHidden());
		std::vector<int> seen;
		connect(bar, &QProgressBar::valueChanged, bar, [&] { if (bar->maximum() > 0) seen.push_back(bar->value() * 100 / bar->maximum()); });
		browser.set_folder(dir.path());
		QVERIFY(!bar->isHidden());
		QTRY_VERIFY2(bar->isHidden(), kept ? "kept" : "new");
		QCOMPARE(browser.shown().size(), 300);
		/* Kept, all of it is there at once, and nothing to count. */
		QVERIFY((kept || seen.size() > 1) && std::is_sorted(seen.begin(), seen.end()));
		browser.set_folder(dir.path());
		browser.set_folder(empty.path());
		QVERIFY(!bar->isHidden());
		QTRY_VERIFY(bar->isHidden());
		QCOMPARE(browser.shown().size(), 0);
	}
}

/* The holder, 2026-12-20: "browser keeps losing its position after loading
 * something, this happens very often." What follows a load -- the tune
 * scanned, its finds written beside it, marked as played, what mixes with it
 * tinted, the decks' parts coming and going -- leaves the same tune at the
 * same height, the same one chosen and the same folder open. */
void embed_test::the_list_stays_where_it_is_as_a_tune_is_loaded_data() {
	QTest::addColumn<int>("view");
	QTest::addColumn<QString>("search");
	QTest::addColumn<QSize>("size");
	QTest::addColumn<int>("column");
	for (const QSize size : { QSize(1400, 900), QSize(412, 683) }) {
		for (const int view : { snurra_library::list_view, snurra_library::folder_view, snurra_library::tree_view }) {
			for (const char *search : { "", "tune" }) {
				for (const int column : { 0, 2 })
					QTest::addRow("%d view %d '%s' by %d", size.width(), view, search, column) << view << QString::fromLatin1(search) << size << column;
			}
		}
	}
}

void embed_test::the_list_stays_where_it_is_as_a_tune_is_loaded() {
#ifdef CONFIG_SNURRA_DJ
	QFETCH(int, view);
	QFETCH(QString, search);
	QFETCH(QSize, size);
	QFETCH(int, column);
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.setValue(QStringLiteral("scan/quick"), true);
	const auto back = qScopeGuard([&] { settings.setValue(QStringLiteral("scan/quick"), false); });
	QTemporaryDir dir;
	const QByteArray sound = make_wav(48000 * 4);
	for (int n = 0; n < 120; ++n) {
		const QString path = dir.filePath(QStringLiteral("%1/inside/tune %2.wav").arg(n < 60 ? QStringLiteral("one") : QStringLiteral("two")).arg(n));
		QVERIFY(QDir().mkpath(QFileInfo(path).path()));
		QFile tune(path);
		QVERIFY(tune.open(QIODevice::WriteOnly) && tune.write(sound) > 0);
	}
	snurra_dj dj;
	snurra_library *browser = nullptr;
	if (size.width() < 600) browser = phone_browser(dj, dir.path(), size);
	else {
		browser = dj.findChild<snurra_library *>();
		dj.resize(size);
		dj.show();
		QVERIFY(browser && QTest::qWaitForWindowExposed(&dj));
		browser->set_folder(dir.path());
	}
	QVERIFY(browser);
	QTRY_VERIFY(!browser->scanning() && browser->shown().size() == 120);
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	list->sortByColumn(column, Qt::AscendingOrder);
	browser->set_view(snurra_library::view_t(view));
	if (!search.isEmpty()) browser->set_search(search);
	/* Down to the tunes, under folders. */
	if (view == snurra_library::tree_view) {
		list->expandAll();
	} else if (view == snurra_library::folder_view) {
		for (int deep = 0; deep < 2; ++deep) {
			const QModelIndex folder = list->model()->index(0, 0, list->rootIndex());
			if (size.width() < 600) QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualRect(folder).center());
			else emit list->doubleClicked(folder);
			QTest::qWait(QApplication::doubleClickInterval() + 50);   /* apart from the tap after */
		}
		QVERIFY(list->rootIndex().isValid());
	}
	QTest::qWait(300);
	QScrollBar *bar = list->verticalScrollBar();
	QVERIFY(bar->maximum() > 4);
	bar->setValue(bar->maximum() / 2);
	QTest::qWait(1200);   /* what is in sight glanced at */
	const auto seen = [&] {
		const QModelIndex row = list->indexAt(QPoint(4, 1));
		return QStringLiteral("%1 at %2 in %3").arg(row.data().toString()).arg(list->visualRect(row).top()).arg(list->rootIndex().data().toString());
	};
	const QModelIndex wanted = list->indexBelow(list->indexBelow(list->indexAt(QPoint(4, 1))));
	const QPoint at = list->visualRect(wanted).center();
	const QString tune = wanted.data().toString();
	const QString before = seen();
	QStringList moved;
	const auto watch = [&](int ms, const char *when) {
		for (QElapsedTimer took = [] { QElapsedTimer t; t.start(); return t; }(); took.elapsed() < ms;) {
			QTest::qWait(20);
			const QString now = seen(), chosen = list->currentIndex().siblingAtColumn(0).data().toString();
			if (now == before && chosen == tune) continue;
			moved << QStringLiteral("%1 +%2 ms: %3, chosen %4; was %5, %6").arg(QLatin1String(when)).arg(took.elapsed()).arg(now, chosen, before, tune);
			return;
		}
	};
	QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, at);
	QTest::mouseDClick(list->viewport(), Qt::LeftButton, {}, at);
	QTRY_VERIFY(!dj.loaded(0).isEmpty());
	watch(2500, "loaded");
	if (moved.isEmpty()) {
		const QList<snurra_tile *> tiles = dj.findChildren<snurra_tile *>();
		for (snurra_tile *one : tiles) one->set_playing(true);
		watch(1500, "playing");
		QApplication::sendEvent(browser->window(), new QEvent(QEvent::WindowActivate));
		watch(1500, "come back to");
	}
	QVERIFY2(moved.isEmpty(), qPrintable(moved.join(QLatin1Char('\n'))));
#endif
}

/* And the same as what is in the background comes in: the list's own tunes
 * and their names while it fills, and new ones in their folders after. */
void embed_test::the_list_stays_where_it_is_as_it_is_filled_data() {
	QTest::addColumn<int>("view");
	QTest::addColumn<bool>("kept");
	for (const int view : { snurra_library::list_view, snurra_library::folder_view, snurra_library::tree_view })
		for (const bool kept : { false, true }) QTest::addRow("view %d %s", view, kept ? "kept" : "new") << view << kept;
}

void embed_test::the_list_stays_where_it_is_as_it_is_filled() {
	QFETCH(int, view);
	QFETCH(bool, kept);
	QTemporaryDir dir;
	const QByteArray sound = make_wav(480);
	const auto make = [&](const QString &name) {
		const QString path = dir.filePath(name);
		QFile tune(path);
		return QDir().mkpath(QFileInfo(path).path()) && tune.open(QIODevice::WriteOnly) && tune.write(sound) > 0;
	};
	for (int n = 0; n < 6000; ++n) QVERIFY(make(QStringLiteral("f%1/tune %2.wav").arg(n % 4).arg(n)));
	if (kept) {
		snurra_library first;
		first.set_folder(dir.path());
		QTRY_VERIFY_WITH_TIMEOUT(!first.loading() && first.shown().size() == 6000, 60000);
	}
	snurra_library browser;
	browser.resize(700, 500);
	browser.show();
	QVERIFY(QTest::qWaitForWindowExposed(&browser));
	QTreeView *list = qobject_cast<QTreeView *>(browser.list());
	list->sortByColumn(0, Qt::AscendingOrder);
	browser.set_view(snurra_library::view_t(view));
	browser.set_folder(dir.path());
	QTRY_VERIFY(list->model()->rowCount() > 0);
	if (view == snurra_library::folder_view) {
		QTRY_VERIFY(list->model()->rowCount() > 1);
		emit list->doubleClicked(list->model()->index(1, 0, list->rootIndex()));
	}
	if (view == snurra_library::tree_view) {
		QTRY_VERIFY(list->model()->rowCount() > 1);
		list->expand(list->model()->index(1, 0));
	}
	QTest::qWait(1);
	QScrollBar *bar = list->verticalScrollBar();
	QTRY_VERIFY(bar->maximum() > 60);
	bar->setValue(40);
	const auto seen = [&] {
		const QModelIndex row = list->indexAt(QPoint(4, 1));
		return QStringLiteral("%1 at %2 in %3").arg(row.data().toString()).arg(list->visualRect(row).top()).arg(list->rootIndex().data().toString());
	};
	/* Clicked as rows come in, on a busy machine it can fall between two:
	 * again, then. What is held to its place is the one chosen. */
	QVERIFY(QTest::qWaitFor([&] {
		/* A tune's row: in the tree the next may be a folder's, by which of
		 * them was read first. */
		QModelIndex row = list->indexBelow(list->indexAt(QPoint(4, 1)));
		while (view == snurra_library::tree_view && row.isValid() && !row.parent().isValid()) row = list->indexBelow(row);
		QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualRect(row).center());
		return !browser.current().isEmpty();
	}, 5000));
	const QString before = seen(), chosen = browser.current();
	QStringList moved;
	const auto watch = [&](const char *when, const std::function<bool()> &until) {
		for (QElapsedTimer took = [] { QElapsedTimer t; t.start(); return t; }(); moved.isEmpty() && !until() && took.elapsed() < 60000;) {
			QTest::qWait(2);
			if (seen() != before || browser.current() != chosen)
				moved << QStringLiteral("%1 +%2 ms: %3, chosen %4; was %5, %6").arg(QLatin1String(when)).arg(took.elapsed()).arg(seen(), browser.current(), before, chosen);
		}
	};
	watch("filling", [&] { return !browser.loading(); });
	const qsizetype listed = browser.shown().size();
	QVERIFY(make(QStringLiteral("f1/aaa.wav")) && make(QStringLiteral("f0/aaa.wav")) && make(QStringLiteral("a new one/tune.wav")));
	QApplication::sendEvent(&browser, new QEvent(QEvent::WindowActivate));
	watch("new ones", [&] { return browser.shown().size() > listed; });
	QElapsedTimer more;
	more.start();
	watch("after", [&] { return more.elapsed() > 2500; });
	QVERIFY2(moved.isEmpty(), qPrintable(moved.join(QLatin1Char('\n'))));
}

void embed_test::every_control_on_a_phone_is_whole_and_within_reach() {
#ifdef CONFIG_SNURRA_DJ
	QFETCH(QSize, size);
	QFETCH(int, decks);
	QFETCH(bool, phones);
	QTemporaryDir dir;
	for (const char *name : { "A long name of a tune by somebody", "b", "c" }) {
		QDir().mkpath(dir.filePath(QLatin1String("folder")));
		for (const char *in : { "", "folder/" }) {
			QFile file(dir.filePath(QLatin1String(in) + QLatin1String(name) + ".wav"));
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(make_wav(48000 * 12));
		}
		snurra_cache_beats(dir.filePath(QLatin1String(name) + ".wav"), -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	}
	{
		/* With words, whose line takes its height from the rest. */
		QFile lrc(dir.filePath(QStringLiteral("b.lrc")));
		QVERIFY(lrc.open(QIODevice::WriteOnly));
		lrc.write("[00:00.00]the first line of it\n[00:09.00]\n");
	}
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), size);
	QVERIFY(browser);
	browser->set_view(snurra_library::folder_view);
	QTRY_VERIFY(!browser->scanning() && browser->shown().size() == 3);
	/* With headphones a deck has one control more. */
	if (phones) QVERIFY(dj.set_headphones(QStringLiteral("split:right")));
	dj.set_deck_count(decks);
	for (int deck = 0; deck < decks; ++deck) {
		snurra_media media;
		media.path = browser->shown().at(deck % 3);
		QVERIFY(dj.load(deck, media));
	}
	QTest::qWait(600);
	if (phones) {
		/* What "listen" took the place of is on its menu, held. */
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
		QToolButton *onward = place->findChild<QToolButton *>(QStringLiteral("snurra-deck-continuous")), *listen = nullptr;
		for (QToolButton *one : place->findChild<QWidget *>(QStringLiteral("snurra-deck-tools"))->findChildren<QToolButton *>())
			if (one->accessibleName() == QLatin1String("Listen here")) listen = one;
		QVERIFY(onward && listen && listen->isVisibleTo(listen->parentWidget()) && !onward->isVisibleTo(onward->parentWidget()) && !onward->isChecked());
		QTimer::singleShot(300, &dj, [] {
			QMenu *menu = nullptr;
			for (QWidget *one : QApplication::allWidgets())
				if (QMenu *open = qobject_cast<QMenu *>(one); open && open->isVisible()) menu = open;
			if (!menu) return;
			for (QAction *one : menu->actions())
				if (one->text() == QLatin1String("Continuous play")) one->trigger();
			menu->close();
		});
		emit listen->customContextMenuRequested(QPoint(2, 2));
		QTRY_VERIFY_WITH_TIMEOUT(onward->isChecked(), 3000);
		onward->setChecked(false);
	}
	constexpr int FINGER = 32;   /* the least either way; TOUCH, 42, is what the main ones have */
	QStringList wrong;
	auto name_of = [](const QWidget *one) {
		const QString text = one->property("text").toString();
		return (one->accessibleName().isEmpty() ? one->objectName().isEmpty() ? QString::fromLatin1(one->metaObject()->className()) : one->objectName() : one->accessibleName())
		       + (text.isEmpty() ? QString() : QStringLiteral(" \"%1\"").arg(text));
	};
	/* Until nothing in it moves: a section's height goes up to the view a
	 * layout at a time, and a set wait of 150 ms ended before it on a
	 * loaded machine, one run in four, the effects' rows 32 px of 42. */
	auto settle = [&dj] {
		QTest::qWait(150);
		auto places = [&dj] {
			QList<QRect> all;
			for (const QWidget *one : dj.findChildren<QWidget *>())
				if (one->isVisible()) all << one->geometry();
			return all;
		};
		QList<QRect> before = places();
		for (int still = 0, i = 0; still < 4 && i < 100; ++i) {
			QTest::qWait(30);
			const QList<QRect> now = places();
			still = now == before ? still + 1 : 0;
			before = now;
		}
	};
	for (int behind = 0; behind < (decks > 2 ? 2 : 1); ++behind) {
		/* The other two brought forward, by the left deck's and the right's
		 * buttons. */
		for (const char *letter : { "a", "b" }) {
			if (!behind) break;
			QToolButton *layer = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-") + QLatin1String(letter))->findChild<QToolButton *>(QStringLiteral("snurra-deck-layer"));
			if (layer && layer->isVisible()) {
				layer->click();
			} else {
				wrong << QStringLiteral("deck %1: no button to the deck behind it").arg(QString(QLatin1String(letter)).toUpper());
			}
		}
		for (QToolButton *section : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>()) {
			const QString in = section->text() + (decks > 2 ? behind ? QStringLiteral(", C and D") : QStringLiteral(", A and B") : QString());
			section->click();
			settle();
			if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/all-%2x%3-%4.png").arg(qEnvironmentVariable("SNURRA_SHOTS")).arg(size.width()).arg(size.height()).arg(in));
			/* Two decks shown side by side, whichever two. */
			if (decks > 2) {
				int shown = 0;
				for (int deck = 0; deck < decks; ++deck)
					shown += dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))))->isVisible() ? 1 : 0;
				if (shown != 2) wrong << QStringLiteral("%1: %2 decks shown").arg(in).arg(shown);
			}
			QSet<QString> said;
			auto tell = [&](const QWidget *one, const QString &what) {
				const QString line = QStringLiteral("%1: %2 %3").arg(in, name_of(one), what);
				if (!said.contains(line)) wrong << line;
				said.insert(line);
			};
			if (dj.size() != size) wrong << QStringLiteral("%1: the view is %2 x %3").arg(in).arg(dj.width()).arg(dj.height());
			for (QWidget *one : dj.findChildren<QWidget *>()) {
				const bool control = qobject_cast<QAbstractButton *>(one) || qobject_cast<QAbstractSlider *>(one) || qobject_cast<QComboBox *>(one) || qobject_cast<QLineEdit *>(one);
				const QLabel *label = qobject_cast<QLabel *>(one);
				if (!one->isVisible() || (!control && !label) || one->window() != &dj || qobject_cast<QScrollBar *>(one)) continue;
				if (one->parentWidget() && (qobject_cast<QComboBox *>(one->parentWidget()) || qobject_cast<QLineEdit *>(one->parentWidget()))) continue;
				/* In a scrolling part, brought into sight first. */
				bool scrolled = false;
				for (QWidget *up = one->parentWidget(); up && up != &dj; up = up->parentWidget())
					if (QScrollArea *area = qobject_cast<QScrollArea *>(up)) {
						/* Of a text field Qt brings the cursor alone. */
						area->ensureWidgetVisible(one, 0, qobject_cast<QLineEdit *>(one) ? one->height() : 0);
						scrolled = true;
					}
				if (scrolled) QCoreApplication::processEvents();
				const QRect at(one->mapTo(&dj, QPoint(0, 0)), one->size());
				if (label) {
					if (label->text().isEmpty() || label->wordWrap() || label->sizePolicy().horizontalPolicy() == QSizePolicy::Ignored) continue;
					if (label->textFormat() != Qt::RichText && label->fontMetrics().horizontalAdvance(label->text()) > label->width()) tell(one, QStringLiteral("cut: %1 wide").arg(label->width()));
					continue;
				}
				if (!dj.rect().contains(at)) tell(one, QStringLiteral("outside: %1,%2 %3x%4").arg(at.x()).arg(at.y()).arg(at.width()).arg(at.height()));
				/* A fader longer than the part it scrolls in is pulled where it shows. */
				const bool longer = scrolled && one->height() > dj.height() / 3;
				if (!longer && one->visibleRegion().boundingRect() != one->rect()) tell(one, QStringLiteral("clipped: %1x%2 shown of %3x%4").arg(one->visibleRegion().boundingRect().width()).arg(one->visibleRegion().boundingRect().height()).arg(one->width()).arg(one->height()));
				QWidget *hit = dj.childAt(at.center());
				while (hit && hit != one) hit = hit->parentWidget();
				if (hit != one) {
					QWidget *over = dj.childAt(at.center());
					tell(one, QStringLiteral("covered by %1").arg(over ? name_of(over) : QStringLiteral("nothing")));
				}
				if (std::max(one->width(), one->height()) < FINGER || std::min(one->width(), one->height()) < FINGER * 2 / 3) tell(one, QStringLiteral("small: %1x%2").arg(one->width()).arg(one->height()));
				if (QAbstractButton *button = qobject_cast<QAbstractButton *>(one); button && !button->text().isEmpty() && !(qobject_cast<QToolButton *>(one) && qobject_cast<QToolButton *>(one)->toolButtonStyle() == Qt::ToolButtonIconOnly && !button->icon().isNull())
				    && button->fontMetrics().horizontalAdvance(button->text()) > button->width())
					tell(one, QStringLiteral("cut: %1 wide of %2").arg(button->width()).arg(button->fontMetrics().horizontalAdvance(button->text())));
				if (QComboBox *box = qobject_cast<QComboBox *>(one); box && box->fontMetrics().horizontalAdvance(box->currentText()) > box->width() - 8)
					tell(one, QStringLiteral("cut: \"%1\" in %2").arg(box->currentText()).arg(box->width()));
			}
		}
	}
	/* And the music's list long enough to look through. */
	for (QToolButton *section : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>())
		if (section->text() == QLatin1String("music")) section->click();
	QTest::qWait(150);
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	const int rows = list->viewport()->height() / std::max(1, list->sizeHintForRow(0));
	if (rows < (size.width() > size.height() ? 3 : 6)) wrong << QStringLiteral("music: the list shows %1 rows").arg(rows);
	QVERIFY2(wrong.isEmpty(), qPrintable(QLatin1Char('\n') + wrong.join(QLatin1Char('\n'))));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A phone's browser in the deck view scrolls under a finger, and stays
 * where it was left while a deck plays (the holder on the Fold3,
 * 2026-12-15: "scrolling the browser is broken"): two hundred tunes, one
 * playing on deck A, a finger drawn up the list; it has moved, and two
 * seconds on it is still there.
 */
void embed_test::a_phones_browser_scrolls_under_a_finger_and_stays() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	for (int i = 0; i < 200; ++i) {
		QFile file(dir.filePath(QStringLiteral("tune%1.wav").arg(i, 3, 10, QLatin1Char('0'))));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * (i == 0 ? 20 : 1)));
	}
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(317, 790);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 200, 10000);
	browser->choose_row(0);
	QToolButton *load = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<QToolButton *>(QStringLiteral("snurra-deck-load"));
	QVERIFY(load);
	load->click();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(deck && deck->deck()->length() > 0, 5000);
	deck->set_playing(true);
	QWidget *bar = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"));
	for (QToolButton *one : bar->findChildren<QToolButton *>())
		if (one->text() == QLatin1String("music")) one->click();
	QTRY_VERIFY(browser->isVisible());
	QTest::qWait(300);
	QTreeView *view = browser->findChild<QTreeView *>();
	QVERIFY(view && view->isVisible());
	QWidget *port = view->viewport();
	QVERIFY2(port->height() > 100, qPrintable(QStringLiteral("the list %1 high").arg(port->height())));
	view->verticalScrollBar()->setValue(0);
	QCOMPARE(view->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
	/* Pulled down past the top, and across: the list's frame stays where
	 * it is -- Qt's overshoot moved it, any way the finger went. */
	const QRect frame = port->geometry();
	{
		bool still = true;
		QTimer watch;
		connect(&watch, &QTimer::timeout, &watch, [&] { still = still && port->geometry() == frame; });
		watch.start(5);
		finger_along(port, drawn(QPoint(port->width() / 2, 20), QPoint(4, 12), 20));
		watch.stop();
		QVERIFY2(still && port->geometry() == frame, "the list's frame moved under the finger");
		QTRY_VERIFY_WITH_TIMEOUT(QScroller::scroller(port)->state() == QScroller::Inactive, 5000);
		QCOMPARE(view->verticalScrollBar()->value(), 0);
		QCOMPARE(view->horizontalScrollBar()->value(), 0);
	}
	finger_along(port, drawn(QPoint(port->width() / 2, port->height() - 10), QPoint(0, -std::max(1, (port->height() - 20) / 20)), 20));
	QTRY_VERIFY_WITH_TIMEOUT(view->verticalScrollBar()->value() > 0, 2000);
	QTRY_VERIFY_WITH_TIMEOUT(QScroller::scroller(port)->state() == QScroller::Inactive, 5000);
	const int left = view->verticalScrollBar()->value();
	QTest::qWait(2000);
	QVERIFY2(view->verticalScrollBar()->value() == left && deck->playing(),
	         qPrintable(QStringLiteral("left at %1, now at %2").arg(left).arg(view->verticalScrollBar()->value())));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* Four decks on a phone: C and D, made after the layout was applied,
 * show the section the others do and are laid out for a finger --
 * they had every section at once and buttons of a mouse's size
 * (2026-12-24). */
void embed_test::a_phones_four_decks_show_a_section_at_a_time_each_for_a_finger() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	for (const char *name : { "a.wav", "b.wav" }) {
		QFile file(dir.filePath(QLatin1String(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	QWidget *bar = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"));
	auto choose = [bar](const QString &section) {
		for (QToolButton *one : bar->findChildren<QToolButton *>())
			if (one->text() == section) {
				one->click();
				return one->isChecked();
			}
		return false;
	};
	auto named = [](QWidget *in, const QString &name) -> QWidget * {
		for (QWidget *one : in->findChildren<QWidget *>())
			if (one->accessibleName() == name) return one;
		return nullptr;
	};
	/* The EQ chosen with two, then two more: C and D, empty, show the EQ
	 * alone, and their load is a finger's. */
	QVERIFY(choose(QStringLiteral("EQ")));
	dj.set_deck_count(4);
	QTest::qWait(60);
	for (const char *letter : { "c", "d" }) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-") + QLatin1String(letter));
		QVERIFY(place);
		QToolButton *load = place->findChild<QToolButton *>(QStringLiteral("snurra-deck-load"));
		QVERIFY2(load && load->minimumHeight() >= snurra_tile::TOUCH, qPrintable(QStringLiteral("deck %1's load asks %2 high").arg(QLatin1String(letter)).arg(load ? load->minimumHeight() : -1)));
		for (const char *part : { "cues_part", "eq_part", "fx_part", "drums_part" }) {
			QWidget *one = place->findChild<QWidget *>(QLatin1String(part));
			/* Behind A and B, as each would show brought forward. */
			QVERIFY2(one && one->isVisibleTo(place) == (QByteArray(part) == "eq_part"), qPrintable(QStringLiteral("deck %1, the EQ chosen: its %2 %3").arg(QLatin1String(letter), QLatin1String(part), one && one->isVisibleTo(place) ? QStringLiteral("shown") : QStringLiteral("hidden"))));
		}
	}
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 2, 5000);
	for (int deck = 0; deck < 4; ++deck) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))));
		QVERIFY(place);
		snurra_media media;
		media.path = dir.filePath(deck % 2 ? QStringLiteral("b.wav") : QStringLiteral("a.wav"));
		QVERIFY(dj.load(deck, media));
	}
	QTRY_VERIFY_WITH_TIMEOUT(!dj.loaded(3).isEmpty(), 5000);
	/* Loaded, still the EQ alone; then the cues, chosen. */
	for (const char *section : { "", "cues" }) {
		if (*section) QVERIFY(choose(QLatin1String(section)));
		else section = "EQ";
		QTest::qWait(60);
		for (int deck = 0; deck < 4; ++deck) {
			const QString letter(QChar(QLatin1Char(char('a' + deck))));
			QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-") + letter);
			QWidget *cue = named(place, QStringLiteral("Hot cue 1"));
			QWidget *lock = named(place, QStringLiteral("Key lock"));
			QVERIFY2(cue && lock, qPrintable(letter));
			QVERIFY2(cue->isVisibleTo(place) == (QByteArray(section) == "cues"), qPrintable(QStringLiteral("deck %1, %2: its hot cues %3").arg(letter, QLatin1String(section), cue->isVisibleTo(place) ? QStringLiteral("shown") : QStringLiteral("hidden"))));
			QVERIFY2(lock->isVisibleTo(place) == (QByteArray(section) == "EQ"), qPrintable(QStringLiteral("deck %1, %2: its key lock %3").arg(letter, QLatin1String(section), lock->isVisibleTo(place) ? QStringLiteral("shown") : QStringLiteral("hidden"))));
			QToolButton *load = place->findChild<QToolButton *>(QStringLiteral("snurra-deck-load"));
			QVERIFY2(load->minimumHeight() >= snurra_tile::TOUCH, qPrintable(QStringLiteral("deck %1's load asks %2 high").arg(letter).arg(load->minimumHeight())));
		}
	}
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/phone-four-decks.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* A section's button in the reader's language, and still the section it
 * names: the layout's word had been shown as it is in the file. */
void embed_test::a_sections_name_is_in_the_readers_language() {
#ifdef CONFIG_SNURRA_DJ
	class shouting : public QTranslator {
	public:
		QString translate(const char *context, const char *source, const char *, int) const override {
			if (QByteArray(context) == "snurra_dj" && (QByteArray(source) == "cues" || QByteArray(source) == "EQ"))
				return QString::fromLatin1(source).toUpper() + QStringLiteral("!");
			return {};
		}
		bool isEmpty() const override { return false; }
	};
	shouting translator;
	QVERIFY(QCoreApplication::installTranslator(&translator));
	auto out = qScopeGuard([&translator] { QCoreApplication::removeTranslator(&translator); });
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	QWidget *bar = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"));
	QStringList names;
	QToolButton *cues = nullptr, *eq = nullptr;
	for (QToolButton *one : bar->findChildren<QToolButton *>()) {
		names << one->text();
		if (one->text() == QLatin1String("CUES!")) cues = one;
		if (one->text() == QLatin1String("EQ!")) eq = one;
	}
	QVERIFY2(cues && eq, qPrintable(names.join(QStringLiteral(", "))));
	/* What has no translation, as the file says it. */
	QVERIFY2(names.contains(QStringLiteral("FX")), qPrintable(names.join(QStringLiteral(", "))));
	QCOMPARE(cues->accessibleName(), QStringLiteral("Show CUES!"));
	cues->click();
	QVERIFY(cues->isChecked() && !eq->isChecked());
	eq->click();
	QVERIFY(eq->isChecked() && !cues->isChecked());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* The deck's tools -- continuous, tone, the crossfader side -- whole
 * in their row in compact, however they flow: at 1024 x 600 they went
 * under one another onto a line the row had no height for, "tone" and
 * the side cut off (2026-12-24). */
void embed_test::a_compact_decks_tools_stand_whole_in_their_row() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("tools.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	for (const int count : { 2, 4 }) {
		snurra_dj dj;
		dj.set_deck_count(count);
		dj.choose_layout(QStringLiteral("compact"));
		dj.resize(1024, 600);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		snurra_media media;
		media.path = path;
		for (int i = 0; i < count; ++i) QVERIFY(dj.load(i, media));
		QTest::qWait(200);
		if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/compact-%2-decks.png").arg(qEnvironmentVariable("SNURRA_SHOTS")).arg(count));
		for (int i = 0; i < count; ++i) {
			QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))));
			QWidget *right = place->findChild<QWidget *>(QStringLiteral("snurra-deck-tools-right"));
			QVERIFY(right && right->isVisible());
			const QString where = QStringLiteral("%1 decks, deck %2 at %3 x %4").arg(count).arg(QChar(QLatin1Char(char('A' + i)))).arg(dj.width()).arg(dj.height());
			QVERIFY2(right->height() >= right->heightForWidth(right->width()),
			         qPrintable(QStringLiteral("%1: its tools %2 high of the %3 their flow asks at %4 wide").arg(where).arg(right->height()).arg(right->heightForWidth(right->width())).arg(right->width())));
			for (QToolButton *one : right->findChildren<QToolButton *>()) {
				if (!one->isVisibleTo(right)) continue;
				const QRect at(one->mapTo(place, QPoint()), one->size());
				QVERIFY2(place->rect().contains(at) && right->rect().contains(one->geometry()),
				         qPrintable(QStringLiteral("%1: \"%2\" at %3,%4 %5x%6, its row %7 high, the deck %8 x %9").arg(where, one->text()).arg(at.x()).arg(at.y()).arg(at.width()).arg(at.height()).arg(right->height()).arg(place->width()).arg(place->height())));
			}
		}
		/* And the crossfader whole in the window. */
		QWidget *fader = dj.findChild<QWidget *>(QStringLiteral("snurra-crossfader"));
		if (fader) QVERIFY2(dj.rect().contains(QRect(fader->mapTo(&dj, QPoint()), fader->size())), qPrintable(QStringLiteral("%1 decks: the crossfader past the window").arg(count)));
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* Four decks in snurra's own layout on a 1600 x 900 screen, its window a
 * title bar less: the window was 1072 high, and the crossfader and the
 * music under the screen's edge (2026-12-24). Every deck's controls whole
 * there, and the crossfader in sight. */
void embed_test::four_decks_fit_a_900_high_screen_in_snurras_layout() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	const QString path = made_with_grid(dir, QStringLiteral("four.wav"), 20, 124, 4);
	QVERIFY(!path.isEmpty());
	snurra_dj dj;
	dj.set_deck_count(4);
	dj.choose_layout(QStringLiteral("snurra"));
	const QSize screen(1600, 900 - 30);
	dj.resize(screen);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	for (int i = 0; i < 4; ++i) QVERIFY(dj.load(i, media));
	QTest::qWait(300);
	/* Sized again once loaded, as a person's window manager would: what
	 * is asked is the window's least, not what it was first given. */
	dj.resize(screen);
	QTest::qWait(100);
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/four-decks-1600.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
	QVERIFY2(dj.minimumSizeHint().height() <= screen.height() && dj.size() == screen,
	         qPrintable(QStringLiteral("four decks ask %1 x %2 and are %3 x %4").arg(dj.minimumSizeHint().width()).arg(dj.minimumSizeHint().height()).arg(dj.width()).arg(dj.height())));
	QWidget *fader = dj.findChild<QWidget *>(QStringLiteral("snurra-crossfader"));
	QVERIFY(fader && fader->isVisible());
	QVERIFY2(dj.rect().contains(QRect(fader->mapTo(&dj, QPoint()), fader->size())), "the crossfader past the window's foot");
	for (int i = 0; i < 4; ++i) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))));
		for (QToolButton *one : place->findChildren<QToolButton *>()) {
			if (!one->isVisibleTo(&dj) || !one->isVisible()) continue;
			QVERIFY2(one->height() >= one->minimumSizeHint().height() && QRect(QPoint(), place->size()).contains(QRect(one->mapTo(place, QPoint()), one->size())),
			         qPrintable(QStringLiteral("deck %1: \"%2\" (%3) %4 x %5, asking %6 high").arg(QChar(QLatin1Char(char('A' + i)))).arg(one->text(), one->accessibleName()).arg(one->width()).arg(one->height()).arg(one->minimumSizeHint().height())));
		}
	}
	/* And the music under them, a row of it at least. */
	snurra_library *browser = dj.findChild<snurra_library *>();
	QVERIFY(browser && browser->isVisible() && browser->mapTo(&dj, QPoint(0, browser->height())).y() <= dj.height());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::a_phones_decks_fit_and_show_a_section_at_a_time() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	for (const char *name : { "a.wav", "b.wav" }) {
		QFile file(dir.filePath(QLatin1String(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 2, 5000);
	QWidget *places[2] = { dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a")), dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b")) };
	for (int deck = 0; deck < 2; ++deck) {
		QToolButton *load = places[deck]->findChild<QToolButton *>(QStringLiteral("snurra-deck-load"));
		QVERIFY(load && load->isVisible());
		browser->choose_row(1 - deck);
		QCOMPARE(browser->chosen().size(), 1);
		load->click();
		QCOMPARE(dj.loaded(deck), snurra_shown_name(browser->shown().at(1 - deck)));
	}
	QTest::qWait(200);
	QWidget *bar = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"));
	auto named = [](QWidget *in, const QString &name) -> QWidget * {
		for (QWidget *one : in->findChildren<QWidget *>())
			if (one->accessibleName() == name) return one;
		return nullptr;
	};
	/* Each section by a control only it has. */
	QList<QPair<QString, QString>> sections{ { QStringLiteral("music"), QString() },
		                                 { QStringLiteral("cues"), QStringLiteral("Hot cue 1") },
		                                 { QStringLiteral("EQ"), QStringLiteral("Key lock") },
		                                 { QStringLiteral("FX"), QStringLiteral("Roll 1/4") },
		                                 { QStringLiteral("drums"), QStringLiteral("Drum loop") },
		                                 { QStringLiteral("pad"), QString() },
		                                 { QStringLiteral("followers"), QString() },
		                                 { QStringLiteral("master"), QString() } };
#ifndef CONFIG_SNURRA_FOLLOWERS
	/* Built without the followers, no section for them. */
	sections.removeAt(6);
	for (QToolButton *one : bar->findChildren<QToolButton *>())
		QVERIFY2(one->text() != QLatin1String("followers"),
		         qPrintable(one->text()));
#endif
	auto choose = [bar](const QString &section) {
		for (QToolButton *one : bar->findChildren<QToolButton *>())
			if (one->text() == section) {
				one->click();
				return one->isChecked();
			}
		return false;
	};
	/* And with letters 15 % larger, as Android's "large" text has them:
	 * the Fold3's cover screen asked 3 px more than it has under a font a
	 * little wider than this machine's, and more with large text
	 * (2026-12-18). */
	const QFont usual = QApplication::font();
	auto put_back = qScopeGuard([usual] { QApplication::setFont(usual); });
	const std::initializer_list<std::pair<QSize, double>> sizes{ { QSize(412, 683), 1 },    { QSize(860, 364), 1 },    { QSize(317, 790), 1 },
		                                                      { QSize(317, 790), 1.15 }, { QSize(412, 683), 1.15 }, { QSize(860, 364), 1.15 } };
	for (const auto &[size, larger] : sizes) {
		QFont font = usual;
		font.setPointSizeF(usual.pointSizeF() * larger);
		QApplication::setFont(font);
		dj.resize(size);
		const bool wide = size.width() > size.height();
		QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), wide ? QStringLiteral("phone-wide") : QStringLiteral("phone"), 1000);
		if (wide) {
			/* Turned, the section it had. */
			QVERIFY(dj.findChild<QWidget *>(QStringLiteral("snurra-master-fx"))->isVisible());
		}
		/* Every section's name readable: ten in one row at 412 were
		 * squeezed to a few letters each (the Fold3, 2026-12-15). */
		QTest::qWait(60);
		for (QToolButton *one : bar->findChildren<QToolButton *>())
			QVERIFY2(one->width() >= one->sizeHint().width(),
			         qPrintable(QStringLiteral("\"%1\" %2 wide of %3, at %4").arg(one->text()).arg(one->width()).arg(one->sizeHint().width()).arg(size.width())));
		for (const auto &section : sections) {
			QVERIFY2(choose(section.first), qPrintable(section.first));
			QTest::qWait(60);
			const QSize least = dj.minimumSizeHint();
			/* Too large: what in deck A asks it, part by part. */
			auto asking = [&dj, &places]() {
				QStringList said;
				for (QWidget *one : places[0]->findChildren<QWidget *>()) {
					if (!one->isVisible()) continue;
					const QSize wants = one->minimumSizeHint().expandedTo(one->minimumSize());
					if (wants.width() * 2 > places[0]->width() || wants.height() > 60)
						said << QStringLiteral("%1 %2 '%3' %4x%5 least %6x%7").arg(QLatin1String(one->metaObject()->className()), one->objectName(), one->accessibleName().left(20)).arg(one->width()).arg(one->height()).arg(wants.width()).arg(wants.height());
				}
				return QStringLiteral("; deck A %1x%2 least %3x%4: ").arg(places[0]->width()).arg(places[0]->height()).arg(places[0]->minimumSizeHint().width()).arg(places[0]->minimumSizeHint().height()) + said.join(QStringLiteral(", ")) + QStringLiteral(" (the view's least %1x%2)").arg(dj.minimumSizeHint().width()).arg(dj.minimumSizeHint().height());
			};
			QVERIFY2(least.width() <= size.width() && least.height() <= size.height() && dj.size() == size,
			         qPrintable(QStringLiteral("%1 asks %2 x %3 and is %4 x %5").arg(section.first).arg(least.width()).arg(least.height()).arg(dj.width()).arg(dj.height()) + QStringLiteral(", letters x%1").arg(larger) + asking()));
			QCOMPARE(browser->isVisible(), section.first == QLatin1String("music"));
			QCOMPARE(dj.findChild<QWidget *>(QStringLiteral("snurra-master-fx"))->isVisible(), section.first == QLatin1String("master"));
			/* Continuous play, beside the EQ on both decks, its word whole. */
			if (section.first == QLatin1String("EQ"))
				for (QToolButton *onward : dj.findChildren<QToolButton *>(QStringLiteral("snurra-deck-continuous")))
					if (onward->isVisible())
						QVERIFY2(onward->width() >= onward->sizeHint().width(),
						         qPrintable(QStringLiteral("\"%1\" %2 wide of %3, at %4").arg(onward->text()).arg(onward->width()).arg(onward->sizeHint().width()).arg(size.width())));
			if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/phone-%2-%3.png").arg(qEnvironmentVariable("SNURRA_SHOTS")).arg(size.width()).arg(section.first));
			/* The EQ's row whole in its deck: at 317, the Fold3's cover,
			 * its knobs beside the line ran 18 past a deck's 155. */
			if (section.first == QLatin1String("EQ"))
				for (QWidget *place : places)
					for (QWidget *row : place->findChildren<QWidget *>(QStringLiteral("snurra-row-eq"))) {
						if (!row->isVisible()) continue;
						QVERIFY2(row->mapTo(place, QPoint(row->width(), 0)).x() <= place->width(), qPrintable(QStringLiteral("the EQ row past its deck at %1").arg(size.width())));
						/* What the row lays out: the spectrum behind the line
						 * follows the line's place a tick later. */
						for (QWidget *part : row->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
							if (!part->isVisible() || row->layout()->indexOf(part) < 0) continue;
							/* The line grows and may be given its least; the
							 * name and the knobs, what they ask. */
							const bool grows = part->sizePolicy().horizontalPolicy() & QSizePolicy::ExpandFlag;
							const int needs = grows ? std::max(part->minimumWidth(), part->minimumSizeHint().width()) : part->sizeHint().width();
							for (QWidget *other : row->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
								if (other != part && other->isVisible() && row->layout()->indexOf(other) >= 0)
									QVERIFY2(!other->geometry().intersects(part->geometry()), qPrintable(QStringLiteral("%1 over %2 at %3").arg(part->objectName(), other->objectName()).arg(size.width())));
							QVERIFY2(row->rect().contains(part->geometry()) && part->width() >= needs,
							         qPrintable(QStringLiteral("%1 %6 %7,%8 %9x%10 at %2 of a row %3 wide, asking %4, at %5")
							                            .arg(part->metaObject()->className())
							                            .arg(part->geometry().right())
							                            .arg(row->width())
							                            .arg(needs)
							                            .arg(size.width()).arg(part->objectName()).arg(part->x()).arg(part->y()).arg(part->width()).arg(part->height())));
						}
					}
#ifdef CONFIG_SNURRA_FOLLOWERS
			/* The followers a section of their own, never a window. */
			QCOMPARE(dj.findChild<QWidget *>(QStringLiteral("snurra-follower-rack"))->isVisible(), section.first == QLatin1String("followers"));
			QVERIFY(!dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"))->isVisible());
			QVERIFY(!dj.findChild<QWidget *>(QStringLiteral("snurra-followers-toggle"))->isVisible());
#endif
			for (QWidget *place : places) {
				for (const auto &other : sections) {
					if (other.second.isEmpty()) continue;
					QWidget *one = named(place, other.second);
					QVERIFY2(one && one->isVisible() == (other.first == section.first), qPrintable(section.first + QLatin1Char('/') + other.second));
				}
				for (const char *always : { "Play or pause", "Cue: set it paused, back to it playing", "Waveform", "Level", "Tempo" }) {
					QWidget *one = named(place, QLatin1String(always));
					/* But where a section needs the room more (the layouts'
					 * `not_in`): the music's list and the followers' rack the
					 * tempo, and on its side the level too; upright, the FX
					 * the tempo. */
					const bool tempo = QByteArray(always) == "Tempo", level = QByteArray(always) == "Level";
					const bool roomy = section.first == QLatin1String("music") || section.first == QLatin1String("followers");
					if ((tempo && (roomy || (!wide && section.first == QLatin1String("FX")))) || (level && wide && roomy)) {
						QVERIFY2(one && !one->isVisible(), always);
						continue;
					}
					QVERIFY2(one && one->isVisible(), always);
					QVERIFY2(one->height() >= 34, qPrintable(QStringLiteral("%1 %2 high").arg(QLatin1String(always)).arg(one->height())));
					if (one->inherits("QToolButton")) QVERIFY2(one->width() >= 34, qPrintable(QStringLiteral("%1 %2 wide").arg(QLatin1String(always)).arg(one->width())));
					const QRect at(one->mapTo(&dj, QPoint()), one->size());
					QVERIFY2(dj.rect().contains(at), always);
				}
				/* The jumps, in every section (the holder, 2026-12-12: on a
				 * phone they "sometimes don't exist, they are important"). */
				for (const char *jump : { "snurra-back", "snurra-forward" }) {
					QToolButton *one = place->findChild<QToolButton *>(QLatin1String(jump));
					QVERIFY2(one && one->isVisible(), qPrintable(section.first + QLatin1Char('/') + QLatin1String(jump)));
					QVERIFY2(one->height() >= 34 && one->width() >= one->fontMetrics().horizontalAdvance(one->text()), jump);
					QVERIFY2(dj.rect().contains(QRect(one->mapTo(&dj, QPoint()), one->size())), jump);
				}
				/* Not twice: the tile's own play is the head's here. */
				QVERIFY(!place->findChild<QWidget *>(QStringLiteral("snurra-play"))->isVisible());
			}
		}
	}
	/* A fold's cover screen, 317 wide: the jumps there, each face whole --
	 * "4b" where "4 bars" has not the room, never cut. */
	dj.resize(317, 820);
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	QVERIFY(choose(QStringLiteral("FX")));
	/* A beat known, the step is bars: "4 bars", wider than "10 s". */
	for (QWidget *place : places)
		for (snurra_tile *tile : place->findChildren<snurra_tile *>()) tile->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	QTest::qWait(60);
	QCOMPARE(places[0]->findChild<QToolButton *>(QStringLiteral("snurra-back"))->accessibleName(), QStringLiteral("Back 4 bars"));
	/* And the position there half the deck or more, its time whole: beside
	 * the time and the loop it had a few pixels. */
	QVERIFY(choose(QStringLiteral("cues")));
	QTest::qWait(60);
	for (QWidget *place : places) {
		QWidget *position = named(place, QStringLiteral("Position"));
		QLabel *time = place->findChild<QLabel *>(QStringLiteral("snurra-time"));
		QVERIFY2(position && position->isVisible() && position->width() * 2 >= place->width(), qPrintable(QString::number(position ? position->width() : -1)));
		QVERIFY2(time && time->width() >= time->sizeHint().width(), qPrintable(time ? time->text() : QString()));
	}
	/* The effects' and drums' words whole there too, the decks' and the
	 * master's: five or ten across cut "brake" to "b...e". */
	for (const char *section : { "FX", "drums", "master" }) {
		QVERIFY(choose(QLatin1String(section)));
		QTest::qWait(100);
		QStringList cut;
		for (snurra_fx_panel *panel : dj.findChildren<snurra_fx_panel *>())
			for (QToolButton *one : panel->findChildren<QToolButton *>())
				if (one->isVisibleTo(&dj) && !one->text().isEmpty() && one->width() < one->fontMetrics().horizontalAdvance(one->text()) + 4)
					cut << QStringLiteral("%1 in %2").arg(one->text()).arg(one->width());
		QVERIFY2(cut.isEmpty(), qPrintable(QLatin1String(section) + QStringLiteral(": ") + cut.join(QStringLiteral(", "))));
	}
	QVERIFY(choose(QStringLiteral("FX")));
	QTest::qWait(60);
	for (QWidget *place : places)
		for (const char *jump : { "snurra-back", "snurra-forward" }) {
			QToolButton *one = place->findChild<QToolButton *>(QLatin1String(jump));
			QVERIFY2(one && one->isVisible(), jump);
			QVERIFY2(!one->icon().isNull() && one->width() >= one->fontMetrics().horizontalAdvance(one->text()) + one->iconSize().width(),
			         qPrintable(QStringLiteral("%1 \"%2\" in %3").arg(QLatin1String(jump), one->text()).arg(one->width())));
		}
	/* A larger screen -- a fold opened. */
	dj.resize(1200, 900);
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("snurra"), 1000);
	QTest::qWait(60);
	QVERIFY(browser->isVisible());
	QVERIFY(dj.findChild<QWidget *>(QStringLiteral("snurra-mixer"))->isVisible());
	for (const char *name : { "snurra-player-view", "snurra-master-toggle", "snurra-render" })
		QVERIFY2(dj.findChild<QWidget *>(QLatin1String(name))->isVisible(), name);
	for (QWidget *place : places) {
		QVERIFY(named(place, QStringLiteral("Hot cue 1"))->isVisible() && named(place, QStringLiteral("Key lock"))->isVisible());
		QVERIFY(named(place, QStringLiteral("Hot cue 1"))->height() < 40);
		QVERIFY(!place->findChild<QWidget *>(QStringLiteral("snurra-deck-load"))->isVisible());
	}
	/* And one chosen stays. */
	dj.choose_layout(QStringLiteral("traktor"));
	dj.resize(1100, 800);
	QTest::qWait(60);
	QCOMPARE(dj.layout_name(), QStringLiteral("traktor"));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A phone is played with more than one finger: a roll held while another
 * pulls the crossfader, two drum pads at a time. Qt makes the mouse of
 * the first finger alone, so each takes its own; one finger still presses
 * as it did, once.
 */
void embed_test::two_fingers_play_two_things_at_once() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 20));
	}
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	auto section = [&dj](const QString &name) {
		for (QToolButton *one : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>())
			if (one->text() == name) one->click();
		QTest::qWait(60);
	};
	auto named = [place](const QString &said) -> QToolButton * {
		for (QToolButton *one : place->findChildren<QToolButton *>())
			if (one->accessibleName() == said) return one;
		return nullptr;
	};
	std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice());
	section(QStringLiteral("FX"));
	QToolButton *roll = named(QStringLiteral("Roll 1/4"));
	QSlider *crossfader = dj.findChild<QSlider *>(QStringLiteral("snurra-crossfader"));
	QVERIFY(roll && roll->isVisible() && crossfader);
	snurra_deck *deck = place->findChild<snurra_tile *>()->deck();
	const QPoint on_roll = roll->rect().center(), on_fader = crossfader->rect().center();
	QTest::touchEvent(&dj, screen.get()).press(0, on_roll, roll);
	QVERIFY(roll->isDown());
	QVERIFY(deck->fx(1).on());
	QTest::touchEvent(&dj, screen.get()).stationary(0).press(1, on_fader, crossfader);
	QTest::touchEvent(&dj, screen.get()).stationary(0).move(1, on_fader + QPoint(30, 0), crossfader);
	QVERIFY2(dj.crossfader() > 0.2, qPrintable(QString::number(dj.crossfader())));
	QVERIFY(deck->fx(1).on());
	QTest::touchEvent(&dj, screen.get()).stationary(0).release(1, on_fader + QPoint(30, 0), crossfader);
	QVERIFY(deck->fx(1).on());
	QTest::touchEvent(&dj, screen.get()).release(0, on_roll, roll);
	QVERIFY(!deck->fx(1).on() && !roll->isDown());

	/* Tapped twice, the crossfader is in its middle again. */
	for (int tap = 0; tap < 2; ++tap) {
		QTest::touchEvent(&dj, screen.get()).press(0, on_fader, crossfader);
		QTest::touchEvent(&dj, screen.get()).release(0, on_fader, crossfader);
	}
	QCOMPARE(dj.crossfader(), 0.0);

	/* Two pads of the drums, into the loop together. */
	section(QStringLiteral("drums"));
	named(QStringLiteral("Drum loop"))->click();
	QToolButton *kick = named(QStringLiteral("Kick")), *hat = named(QStringLiteral("Hat"));
	QTest::touchEvent(&dj, screen.get()).press(0, kick->rect().center(), kick).press(1, hat->rect().center(), hat);
	QTest::touchEvent(&dj, screen.get()).release(0, kick->rect().center(), kick).release(1, hat->rect().center(), hat);
	QTRY_VERIFY_WITH_TIMEOUT(deck->fx(1).steps(snurra_fx::kick) != 0 && deck->fx(1).steps(snurra_fx::hat) != 0, 2000);

	/* One finger, one press: play, and it plays. */
	QToolButton *play = named(QStringLiteral("Play or pause"));
	QTest::touchEvent(&dj, screen.get()).press(0, play->rect().center(), play);
	QTest::touchEvent(&dj, screen.get()).release(0, play->rect().center(), play);
	QVERIFY(place->findChild<snurra_tile *>()->playing());
	/* A press that takes the decks back to a mouse's, its own finger's
	 * handling with them; then a phone's again. */
	{
		QObject once;
		bool taken = false;
		connect(play, &QToolButton::pressed, &once, [&dj, &taken] { taken = dj.set_layout(QStringLiteral("snurra")); });
		QTest::touchEvent(&dj, screen.get()).press(0, play->rect().center(), play);
		QTest::touchEvent(&dj, screen.get()).release(0, play->rect().center(), play);
		QTest::qWait(50);
		QVERIFY(taken && dj.layout_name() != QLatin1String("phone"));
		QVERIFY(!play->testAttribute(Qt::WA_AcceptTouchEvents));
	}
	dj.set_layout_by_screen(true);
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	if (!place->findChild<snurra_tile *>()->playing()) play->click();
	QVERIFY(place->findChild<snurra_tile *>()->playing());
	/* Slid off before it is let go, a button is not pressed, as with a
	 * mouse. */
	QTest::touchEvent(&dj, screen.get()).press(0, play->rect().center(), play);
	QTest::touchEvent(&dj, screen.get()).move(0, QPoint(play->width() * 3, 300), play);
	QTest::touchEvent(&dj, screen.get()).release(0, QPoint(play->width() * 3, 300), play);
	QVERIFY(place->findChild<snurra_tile *>()->playing());

	/* A hot cue's menu by a finger held, and again: the menu takes the
	 * finger's letting go, which the pad then never hears of. */
	section(QStringLiteral("cues"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	tile->hot_cue(1);
	QToolButton *pad = named(QStringLiteral("Hot cue 2"));
	QVERIFY(pad && pad->isVisible() && tile->hot_cue_us(1) >= 0);
	for (int time = 0; time < 3; ++time) {
		QTest::touchEvent(&dj, screen.get()).press(0, pad->rect().center(), pad);
		QTRY_VERIFY2_WITH_TIMEOUT(tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu")), qPrintable(QString::number(time)), 2000);
		QMenu *menu = tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu"));
		QTest::touchEvent(menu, screen.get()).release(0, QPoint(-5, -5), menu);
		menu->close();
		QTRY_VERIFY_WITH_TIMEOUT(!tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu")), 2000);
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A file for a drum pad is every deck's, is remembered as that and
 * nothing else, and one with no sound in it says so and leaves snurra's
 * own.
 */
void embed_test::a_drum_pad_is_given_a_file_on_every_deck() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString file = dir.filePath(QStringLiteral("stab.wav")), broken = dir.filePath(QStringLiteral("not a sound.wav"));
	for (const auto &[path, bytes] : { std::pair{ file, make_wav(4800) }, { broken, QByteArray("nothing of the kind") } }) {
		QFile out(path);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(bytes);
	}
	snurra_media media;
	media.path = file;
	snurra_drum_sounds &all = snurra_drum_sounds::all();
	auto clean = qScopeGuard([&all] { all.choose(snurra_fx::snare, QString()); });
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QVERIFY(!kept.contains(QStringLiteral("drums/snare")));
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QToolButton *pads[2];
	for (int i = 0; i < 2; ++i) {
		QVERIFY(dj.load(i, media));
		for (QToolButton *one : dj.findChild<QWidget *>(i ? QStringLiteral("snurra-deck-b") : QStringLiteral("snurra-deck-a"))->findChildren<QToolButton *>()) {
			if (one->accessibleName() == QLatin1String("Snare")) pads[i] = one;
			/* Chosen from its menu, a line a pad. */
			if (one->accessibleName() != QLatin1String("Drum sounds")) continue;
			emit one->menu()->aboutToShow();
			/* And two a pad sampled from the deck (its sampler), apart. */
			QCOMPARE(one->menu()->actions().size(), snurra_fx::HITS + 2 + 2 * snurra_fx::HITS);
			QCOMPARE(one->menu()->actions().at(snurra_fx::HITS + 1)->text(), QStringLiteral("Kick: the last bar played"));
		}
	}
	all.choose(snurra_fx::snare, file);
	QTRY_VERIFY_WITH_TIMEOUT(all.sound(snurra_fx::snare), 5000);
	QCOMPARE(all.sound(snurra_fx::snare)->frames.size(), size_t(4800 * 2));
	kept.sync();
	QCOMPARE(kept.value(QStringLiteral("drums/snare")).toString(), file);
	QVERIFY(!kept.contains(QStringLiteral("drums/kick")));
	for (QToolButton *pad : pads) QVERIFY2(pad->toolTip().startsWith(QLatin1String("stab.wav")), qPrintable(pad->toolTip()));
	/* Struck, and on the deck's unit; on one already made, at once. */
	auto unit = [&dj](int i) -> snurra_fx & {
		return dj.findChild<QWidget *>(i ? QStringLiteral("snurra-deck-b") : QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>()->deck()->fx(1);
	};
	for (int i = 0; i < 2; ++i) {
		emit pads[i]->pressed();
		emit pads[i]->released();
		QCOMPARE(unit(i).sample(snurra_fx::snare), all.sound(snurra_fx::snare).get());
		QVERIFY(!unit(i).sample(snurra_fx::kick));
	}
	all.choose(snurra_fx::snare, broken);
	QVERIFY(!unit(0).sample(snurra_fx::snare));
	QTRY_VERIFY_WITH_TIMEOUT(all.failed(snurra_fx::snare), 5000);
	QVERIFY(!all.sound(snurra_fx::snare) && pads[0]->toolTip().startsWith(QLatin1String("A snare")));
	all.choose(snurra_fx::snare, QString());
	kept.sync();
	QVERIFY(!kept.contains(QStringLiteral("drums/snare")) && !all.failed(snurra_fx::snare));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * And as it stood by 2026-12-16 a render had neither: a stem taken off a
 * track was back in the file, and the followers playing along were not.
 * A track whose stems are a 220 Hz and a 660 Hz tone, the 220 off, is
 * rendered without it; and over a silent track, a bass and drums turned on
 * in the window's rack are in its file, on the track's beats, and not in
 * one rendered with them off.
 */
void embed_test::a_render_has_the_stems_off_and_the_followers_on() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	auto samples = [](const QString &path) {
		std::vector<float> all;
		std::unique_ptr<snurra_source> source = snurra_open_source(path, 48000, 0);
		std::vector<float> some(2 * 4096);
		while (source && !source->stand_in()) {
			const int n = source->read(some.data(), 4096);
			if (n <= 0) break;
			for (int i = 0; i < n; ++i) all.push_back(some[size_t(2 * i)]);
		}
		return all;
	};
#ifdef CONFIG_SNURRA_STEMS
	{
		auto tone = [](const std::vector<float> &all, double hz) {
			double c = 0, s = 0;
			const size_t from = 48000, frames = 48000;
			if (all.size() < from + frames) return -1.0;
			for (size_t i = 0; i < frames; ++i) {
				c += all[from + i] * std::cos(2 * M_PI * hz * double(i) / 48000);
				s += all[from + i] * std::sin(2 * M_PI * hz * double(i) / 48000);
			}
			return 2 * std::sqrt(c * c + s * s) / double(frames);
		};
		const QString path = dir.filePath(QStringLiteral("tones.stem.mka"));
		QProcess encode;
		encode.start(ffmpeg, { "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
		                       "aevalsrc=0.2*sin(2*PI*220*t)+0.2*sin(2*PI*660*t)|0.2*sin(2*PI*220*t)+0.2*sin(2*PI*660*t):s=48000:d=4", "-f", "lavfi", "-i",
		                       "aevalsrc=0.2*sin(2*PI*220*t)|0.2*sin(2*PI*220*t):s=48000:d=4", "-f", "lavfi", "-i", "aevalsrc=0|0:s=48000:d=4", "-f", "lavfi", "-i",
		                       "aevalsrc=0.2*sin(2*PI*660*t)|0.2*sin(2*PI*660*t):s=48000:d=4", "-map", "0", "-map", "1", "-map", "2", "-map", "3", "-map", "2",
		                       "-metadata:s:a:1", "title=drums", "-metadata:s:a:2", "title=bass", "-metadata:s:a:3", "title=other", "-metadata:s:a:4", "title=vocals",
		                       "-c:a", "flac", path });
		QVERIFY(encode.waitForFinished(60000));
		QVERIFY2(encode.exitCode() == 0, encode.readAllStandardError().constData());
		QCOMPARE(snurra_stem_names(path).size(), 4);
		snurra_tile_state state;
		state.source = path;
		state.duration_us = 4000000;
		const QString whole = dir.filePath(QStringLiteral("whole.flac")), without = dir.filePath(QStringLiteral("without.flac")),
		              none = dir.filePath(QStringLiteral("none.flac"));
		QString why;
		QVERIFY2(snurra_render_set({ state }, whole, {}, 48000, nullptr, &why), qPrintable(why));
		state.stem_levels = { 0.0f, 1.0f, 1.0f, 1.0f };
		QVERIFY2(snurra_render_set({ state }, without, {}, 48000, nullptr, &why), qPrintable(why));
		state.stem_levels = { 0.0f, 0.0f, 0.0f, 0.0f };
		QVERIFY2(snurra_render_set({ state }, none, {}, 48000, nullptr, &why), qPrintable(why));
		const double high = tone(samples(whole), 660);
		QVERIFY2(high > 0.05 && std::abs(tone(samples(whole), 220) - high) < 0.01 * high, qPrintable(QString::number(high)));
		QVERIFY2(tone(samples(without), 220) < 0.001 * high, qPrintable(QString::number(tone(samples(without), 220))));
		QVERIFY(std::abs(tone(samples(without), 660) - high) < 0.01 * high);
		QVERIFY(tone(samples(none), 660) < 0.001 * high && tone(samples(none), 660) >= 0);
	}
#endif
#ifdef CONFIG_SNURRA_FOLLOWERS
	{
		auto forget = [] {
			for (const char *group : { "followers", "bass", "drum" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
		};
		forget();
		auto clean = qScopeGuard(forget);
		/* Silent but for a step no one hears, its beats told. */
		const QString path = dir.filePath(QStringLiteral("still.wav"));
		{
			QFile file(path);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(make_wav_of(12 * 48000, [](int) { return 0; }));
		}
		snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 6000, 10, 48000 });
		snurra_node node;
		node.set_stays_open(true);
		node.show();
		snurra_tile_state state;
		state.source = path;
		state.duration_us = 12000000;
		node.add_tile(state);
		QTRY_VERIFY_WITH_TIMEOUT(node.findChild<snurra_tile *>()->beats().valid(), 10000);
		auto rendered = [&](const QString &name) {
			const QString to = dir.filePath(name);
			node.render_set(to);
			QElapsedTimer waited;
			waited.start();
			do QTest::qWait(50);
			while (node.findChild<QProgressDialog *>() && waited.elapsed() < 30000);
			return samples(to);
		};
		auto loudest = [](const std::vector<float> &all, size_t from, size_t to) {
			float most = 0;
			for (size_t i = from; i < std::min(to, all.size()); ++i) most = std::max(most, std::abs(all[i]));
			return most;
		};
		snurra_follower_rack *rack = node.followers();
		const std::vector<float> off = rendered(QStringLiteral("off.flac"));
		QVERIFY(off.size() == 12 * 48000 && loudest(off, 0, off.size()) < 1e-4f);
		rack->panel(QStringLiteral("drum"))->findChild<QDial *>(QStringLiteral("snurra-drum-follow"))->setValue(0);
		for (const char *word : { "drum", "bass" }) rack->panel(QLatin1String(word))->set_on(true);
		const std::vector<float> on = rendered(QStringLiteral("on.flac"));
		QVERIFY2(on.size() >= 12 * 48000, qPrintable(QString::number(on.size())));
		/* In every bar, and the first hit of one on the beats the track
		 * has: a kick on a beat rises within its first 20 ms. */
		int struck = 0;
		for (int bar = 0; bar < 5; ++bar) {
			const size_t at = size_t(6000 + 96000 * bar);
			QVERIFY2(loudest(on, at, at + 96000) > 0.02f, qPrintable(QStringLiteral("bar %1").arg(bar)));
			for (int beat = 0; beat < 4; ++beat) {
				const size_t here = at + size_t(24000 * beat);
				struck += loudest(on, here, here + 960) > 2 * loudest(on, here - 960, here) + 0.01f;
			}
		}
		QVERIFY2(struck >= 5, qPrintable(QString::number(struck)));
		/* And it ends: their last notes died away, not cut or endless. */
		QVERIFY2(on.size() < 23 * 48000 && loudest(on, on.size() - 480, on.size()) < 2e-3f, qPrintable(QString::number(on.size())));
	}
#endif
}

/*
 * A render is the main output (the holder, 2026-12-10: "shouldn't a
 * render sound exactly like what you play on the main output?"): a train
 * of two with beats -- so they cross on the bars, not over the plain
 * 3 s -- one under an EQ and an envelope, through a master turned down,
 * cut in the lows and with an echo on; played by a window whose output
 * is captured, and rendered by it. From the first sound to the echo's
 * last, the two are the same samples.
 */
void embed_test::a_render_is_what_the_main_output_plays() {
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	std::vector<snurra_tile_state> player = two_with_beats(dir.path());
	QCOMPARE(int(player.size()), 2);
	player[0].eq.set_part(2, -6);
	player[0].envelope << qMakePair(qint64(500000), 1.0f) << qMakePair(qint64(1500000), 0.6f);
	player[1].level = 70;
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	for (const snurra_tile_state &one : player) node.add_tile(one);
	const QList<snurra_tile *> tiles = node.findChildren<snurra_tile *>();
	QCOMPARE(tiles.size(), 2);
	for (snurra_tile *tile : tiles) QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() == 6 * 48000 && tile->beats().valid(), 10000);
	const snurra_timeline timeline = snurra_timeline_from(node.set_states(), 48000);
	QVERIFY2(timeline.overlap(0) > 0 && timeline.overlap(0) != 3 * 48000, qPrintable(QString::number(timeline.overlap(0))));

	snurra_engine *engine = node.findChild<snurra_engine *>();
	QVERIFY(engine);
	engine->set_master_level(0.8f);
	engine->set_master_eq(0, -4);
#ifdef CONFIG_SNURRA_FX
	snurra_fx_settings echo;
	echo.kind = snurra_fx::echo;
	echo.on = true;
	echo.beats = 0.75f;
	echo.amount = 0.6f;
	echo.param = 0.4f;
	engine->master_fx(0).set(echo);
	/* Its pads are a hand's: what they are set to is in no render. */
	engine->master_fx(1).set_kind(snurra_fx::crush);
#endif

	const QString path = dir.filePath(QStringLiteral("set.flac"));
	node.render_set(path);
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path) && !node.findChild<QProgressDialog *>(), 20000);
	const std::vector<float> made = frames_of(path);
	const int64_t length = timeline.end(1);
	qInfo("a set of %.3f s rendered as %.3f s, its echo's tail in it", double(length) / 48000, double(made.size() / 2) / 48000);
#ifdef CONFIG_SNURRA_FX
	QVERIFY(int64_t(made.size() / 2) > length + 24000);
#endif

	snurra_tile *first = tiles.at(0)->column() == 0 ? tiles.at(0) : tiles.at(1);
	first->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(first->playing(), 2000);
	const std::vector<float> heard = captured_as_long_as(captures.path(), made);
	size_t where = 0;
	const double worst = apart(heard, made, where);
	qInfo("the render is at worst %.3g from the main output, at %.3f s", worst, double(where) / 48000);
	QVERIFY2(worst < 2e-4, qPrintable(QStringLiteral("%1 at %2 s").arg(worst).arg(double(where) / 48000)));
}

/*
 * And from the decks (the same day): the two unfolded, the crossfader a
 * little toward A, A's gain knob up and its filter closed some way, a
 * gate on B on its beat and a reverb on the master. What the decks play
 * from the start, captured, is what their render holds.
 */
void embed_test::the_decks_render_is_what_they_play() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, dir, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto as_it_was = qScopeGuard([] {
		qunsetenv("SNURRA_RUNTIME_DIR");
		qputenv("SNURRA_OUTPUT", "null");
	});
	const std::vector<snurra_tile_state> player = two_with_beats(dir.path());
	QCOMPARE(int(player.size()), 2);
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("as played");
	offer.deck = 0;
	for (snurra_tile_state one : player) {
		one.sampled_at_us = snurra_clock_us();
		offer.states << one;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	QTest::qWait(300);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(a && b);
	for (snurra_tile *tile : { a, b }) QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->opened() && tile->beats().valid(), 10000);
	dj.set_crossfader(-0.3);
	a->set_gain_db(3);
	a->set_filter(-0.5f);
	snurra_fx_settings gate;
	gate.kind = snurra_fx::gate;
	gate.on = true;
	gate.beats = 0.25f;
	gate.amount = 1;
	b->deck()->fx(0).set(gate);
	/* The master's by its own panel, as a hand sets it. */
	QWidget *panel = dj.findChild<QWidget *>(QStringLiteral("snurra-master-fx"));
	QVERIFY(panel);
	for (QComboBox *box : panel->findChildren<QComboBox *>())
		if (box->accessibleName() == QLatin1String("Effect")) box->setCurrentIndex(box->findData(int(snurra_fx::reverb)));
	for (QToolButton *button : panel->findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Effect on")) button->click();

	const QString path = dir.filePath(QStringLiteral("decks.flac"));
	QVERIFY(dj.render_set(path));
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path) && !dj.findChild<QProgressDialog *>(), 20000);
	const std::vector<float> made = frames_of(path);
	QVERIFY(!made.empty());
	a->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(a->playing(), 2000);
	const std::vector<float> heard = captured_as_long_as(captures.path(), made);
	size_t where = 0;
	const double worst = apart(heard, made, where);
	qInfo("%.3f s of the decks: the render is at worst %.3g from the main output, at %.3f s", double(made.size() / 2) / 48000, worst,
	      double(where) / 48000);
	QVERIFY2(worst < 2e-4, qPrintable(QStringLiteral("%1 at %2 s").arg(worst).arg(double(where) / 48000)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A deck's echo is the channel's, as a mixer's: the next track loaded on
 * the deck -- a silent one here -- does not cut off what still rings of
 * the one before.
 */
void embed_test::an_echo_rings_on_as_its_deck_takes_another_track() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	snurra_media tune, silence;
	tune.path = dir.filePath(QStringLiteral("tune.wav"));
	silence.path = dir.filePath(QStringLiteral("silence.wav"));
	for (const snurra_media &one : { tune, silence }) {
		const bool sounds = one.path == tune.path;
		QFile file(one.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(6 * 48000, [sounds](int i) { return sounds ? int(12000 * std::sin(i * 0.05)) : 0; }));
	}
	snurra_dj dj;
	dj.show();
	QVERIFY(dj.load(0, tune));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(tile);
	snurra_fx_settings echo;
	echo.kind = snurra_fx::echo;
	echo.on = true;
	echo.amount = 1;
	echo.param = 0.8f;
	tile->deck()->fx(0).set(echo);
	tile->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->frame_now() > 43200, 20000);
	const size_t before = captured(captures.path()).size();
	QVERIFY(dj.load(0, silence));
	QTRY_VERIFY_WITH_TIMEOUT(captured(captures.path()).size() > before + 2 * 48000, 20000);
	const std::vector<float> heard = captured(captures.path());
	float first = 0, later = 0;
	for (size_t i = before - 2 * 4800; i < before; ++i) first = std::max(first, std::abs(heard[i]));
	for (size_t i = before + 2 * 24000; i < before + 2 * 48000; ++i) later = std::max(later, std::abs(heard[i]));
	QVERIFY2(first > 0.3f, qPrintable(QString::number(first)));
	QVERIFY2(later > 0.1f, qPrintable(QStringLiteral("%1 of the echo half a second on").arg(later)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A crossfade by hand on the mixer's channel faders (project.md sec 3f,
 * step 5; the holder, 2026-12-10: "cut the silent tail"): two tracks
 * conducted, the second in, the first's fader pulled to nothing before
 * its end. The first ends there, the crossing that much shorter and the
 * second where it was; and the set rendered is what the decks played, to
 * what a fader sampled fifty times a second can say. Handed to a window,
 * the first plays no further than it was let.
 */
void embed_test::a_crossfade_by_hand_ends_the_track_it_faded_out() {
#ifdef CONFIG_SNURRA_DJ
	/* Three tries: on a machine with other work what is played has gaps
	 * now and then, which are no render's fault; a wrong render has them
	 * every time. */
	double worst = 1;
	for (int tried = 0; tried < 3 && worst >= 0.012; ++tried) {
		cross_by_hand(worst);
		if (QTest::currentTestFailed()) return;
	}
	QVERIFY2(worst < 0.012, qPrintable(QStringLiteral("a track %1 from what was heard").arg(worst)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::cross_by_hand(double &worst) {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, dir, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto as_it_was = qScopeGuard([] {
		qunsetenv("SNURRA_RUNTIME_DIR");
		qputenv("SNURRA_OUTPUT", "null");
	});
	const std::vector<snurra_tile_state> player = two_with_beats(dir.path());
	QCOMPARE(int(player.size()), 2);
	const snurra_timeline before = snurra_timeline_from(player, 48000);
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("by hand");
	offer.deck = 0;
	for (snurra_tile_state one : player) {
		one.sampled_at_us = snurra_clock_us();
		offer.states << one;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	dj.set_crossfader(0);
	QTest::qWait(300);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	QTRY_VERIFY_WITH_TIMEOUT(a->deck()->opened(), 10000);
	QSlider *fader = nullptr;
	for (QSlider *slider : dj.findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Deck A fader")) fader = slider;
	QVERIFY(fader && fader->isVisible());
	a->request_playing(true);
	/* The second in for 0.8 s, then the first out over some 0.8 s: well
	 * short of its own end. */
	const int64_t second_in = before.start(1);
	QTRY_VERIFY_WITH_TIMEOUT(a->frame_now() > second_in + 48000 * 8 / 10, 10000);
	/* By where the track is, so a busy machine moves it in fewer steps,
	 * not later. */
	const int64_t from_frame = a->frame_now();
	while (fader->value() > 0 && a->frame_now() < 6 * 48000 - 12000) {
		fader->setValue(int(std::lround(100 - 100 * std::min(1.0, double(a->frame_now() - from_frame) / 38400))));
		QTest::qWait(10);
	}
	const int64_t let_go = a->frame_now();
	dj.set_crossfader(0.6);   /* further to B, after: A was heard at the middle */
	worst = 1;
	if (fader->value() > 0) return;   /* this thread held up: the track all but over first */
	QTest::qWait(200);

	const QString path = dir.filePath(QStringLiteral("hand.flac"));
	QVERIFY(dj.render_set(path));
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path) && !dj.findChild<QProgressDialog *>(), 20000);
	const std::vector<float> made = frames_of(path);
	QVERIFY(std::abs(int64_t(made.size() / 2) - before.end(1)) <= 2);   /* the second ends where it did */
	const std::vector<float> heard = captured_as_long_as(captures.path(), made);
	size_t h = 0, m = 0;
	while (h < heard.size() && std::abs(heard[h]) < 1e-5f) ++h;
	while (m < made.size() && std::abs(made[m]) < 1e-5f) ++m;
	QVERIFY(heard.size() - h + 4800 >= made.size() - m);
	/* By tenths of a second, how loud each track is: its own tone. */
	double at = 0;
	worst = 0;
	for (size_t from = 0; m + from + 9600 < made.size(); from += 9600) {
		for (const double hz : { 220.0, 311.0 }) {
			auto level = [from, hz](const std::vector<float> &v, size_t first) {
				double real = 0, imaginary = 0;
				for (size_t i = 0; i < 4800; ++i) {
					const double turn = 2 * M_PI * hz * double(i) / 48000;
					real += double(v[first + from + 2 * i]) * std::cos(turn);
					imaginary += double(v[first + from + 2 * i]) * std::sin(turn);
				}
				return std::hypot(real, imaginary) / 2400;
			};
			const double off = std::abs(level(heard, h) - level(made, m));
			if (off <= worst) continue;
			worst = off;
			at = double(from) / 96000;
		}
	}
	qInfo("let go at %.3f s; a track at worst %.4f apart, at %.1f s", double(let_go) / 48000, worst, at);
	if (worst >= 0.012) return;

	QVERIFY(dj.fold());
	QTest::qWait(300);
	snurra_tile *folded = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(folded && folded->state().player.size() == 2);
	const std::vector<snurra_tile_state> kept = folded->state().player;
	const int64_t end = snurra_us_to_frames(kept[0].end_us, 48000);
	QVERIFY2(kept[0].end_us > 0 && std::abs(end - let_go) < 48000 / 10, qPrintable(QStringLiteral("ends at %1, let go at %2").arg(end).arg(let_go)));
	QVERIFY(kept[1].hand_faded);
	const snurra_timeline after = snurra_timeline_from(kept, 48000);
	QVERIFY2(std::abs(after.start(1) - second_in) <= 2, qPrintable(QStringLiteral("%1, was %2").arg(after.start(1)).arg(second_in)));
	QCOMPARE(after.end(0), end);
	QVERIFY(after.overlap(0) < before.overlap(0));
	QVERIFY(kept[0].envelope.size() <= snurra_deck::ENVELOPE_POINTS && kept[1].envelope.size() <= snurra_deck::ENVELOPE_POINTS);

	/* In a window: as long as it was let be, stopping there, and whole
	 * again when asked. */
	qputenv("SNURRA_OUTPUT", "null");
	snurra_node node;
	node.set_stays_open(true);
	for (const snurra_tile_state &one : kept) node.add_tile(one);
	snurra_tile *first = nullptr;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->column() == 0) first = tile;
	QVERIFY(first);
	QTRY_COMPARE_WITH_TIMEOUT(first->deck()->whole_length(), int64_t(6 * 48000), 5000);
	QCOMPARE(first->length_frames(), end);
	QTest::qWait(150);
	QVERIFY(std::abs(first->state().duration_us - kept[0].end_us) <= 21);
	first->deck()->seek(end - 12000);
	first->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(!first->playing(), 2000);
	QVERIFY2(std::abs(first->frame_now() - end) <= 480, qPrintable(QStringLiteral("%1, not %2").arg(first->frame_now()).arg(end)));
	node.own_end(first);
	QCOMPARE(first->length_frames(), int64_t(6 * 48000));
	QVERIFY(first->state().envelope.isEmpty());
	for (const snurra_tile_state &one : node.set_states()) QVERIFY(!one.hand_faded && one.end_us < 0);
#else
	(void)worst;
#endif
}

/*
 * A player handed to an empty window while two of its tracks cross: its
 * tiles go on along the crossing, the first falling and the second rising
 * on a quarter circle, where both played full until the first one ended.
 */
void embed_test::a_player_taken_mid_crossfade_goes_on_crossing() {
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(node.listen());
	snurra_tile_state holder;
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 10000000;
		tone.column = i;
		tone.overlap_us = i ? 5000000 : -1;
		holder.player.push_back(tone);
	}
	holder.source = QStringLiteral("2 tracks");
	holder.duration_us = 15000000;
	holder.position_us = 6000000;   /* a second into the crossing */
	holder.sampled_at_us = snurra_clock_us();
	holder.playing = true;
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("crossing");
	offer.states << holder;
	{
		QLocalSocket giver;
		giver.connectToServer(node.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	}
	/* The giver gone, what was taken fades in by itself. */
	snurra_tile *tiles[2] = {};
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) tiles[tile->column()] = tile;
	QVERIFY(tiles[0] && tiles[1] && tiles[0]->playing() && tiles[1]->playing());
	QTest::qWait(1000);
	for (int sample = 0; sample < 3; ++sample) {
		const double into = std::clamp(double(tiles[1]->frame_now()) / (5.0 * 48000), 0.0, 1.0) * M_PI_2;
		const double first = double(tiles[0]->deck()->heard_gain()), second = double(tiles[1]->deck()->heard_gain());
		QVERIFY2(std::abs(first - std::cos(into)) < 0.04 && std::abs(second - std::sin(into)) < 0.04,
		         qPrintable(QStringLiteral("%1 and %2, where the crossing has %3 and %4").arg(first).arg(second).arg(std::cos(into)).arg(std::sin(into))));
		QTest::qWait(500);
	}
	/* Over, the second goes on at full and the first is done -- the
	 * controls out on the first as it ends, as a hand on it has them. */
	tiles[0]->set_controls(true);
	QVERIFY(!tiles[1]->controls());
	QTRY_VERIFY_WITH_TIMEOUT(!tiles[0]->playing(), 5000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tiles[1]->deck()->heard_gain() - 1) < 0.001f, 1000);
	QTest::qWait(300);
	QVERIFY(tiles[1]->playing() && tiles[1]->controls());
}

/*
 * The other side of it: decks folded while two tracks cross. Each fades
 * out from where it is in the crossing -- from full, the two were heard
 * jumping up for the tenth of a second before -- so no stretch of the
 * output is louder than the crossing was, both tones at equal power.
 */
void embed_test::decks_folded_mid_crossfade_do_not_jump_up() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto as_it_was = qScopeGuard([] {
		qunsetenv("SNURRA_RUNTIME_DIR");
		qputenv("SNURRA_OUTPUT", "null");
	});
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("fold");
	offer.deck = 0;
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 10000000;
		tone.column = i;
		tone.overlap_us = i ? 5000000 : -1;
		tone.sampled_at_us = snurra_clock_us();
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	dj.set_crossfader(0);
	QTest::qWait(300);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	/* Straight to the middle of the crossing, and play. */
	emit a->seek_requested(a, 7500000);
	a->request_playing(true);
	QTest::qWait(700);
	QVERIFY(dj.fold());
	const size_t folded = captured(captures.path()).size();
	QTRY_VERIFY_WITH_TIMEOUT(captured(captures.path()).size() > folded + 2 * 14400, 10000);
	const std::vector<float> heard = captured(captures.path());
	/* Over ten whole beats of the two, 110 Hz apart: their power, however
	 * their phases stand. */
	auto loudest = [&heard](size_t from, size_t to) {
		double most = 0;
		for (size_t at = from; at + 2 * 4364 < to; at += 2 * 480) {
			double sum = 0;
			for (size_t i = 0; i < 4364; ++i) sum += double(heard[at + 2 * i]) * heard[at + 2 * i];
			most = std::max(most, std::sqrt(sum / 4364));
		}
		return most;
	};
	const double before = loudest(folded - 2 * 19200, folded), during = loudest(folded, folded + 2 * 14400);
	qInfo("crossing %.4f, as it was folded %.4f", before, during);
	QVERIFY(before > 0.05);
	QVERIFY2(during < before * 1.08, qPrintable(QStringLiteral("%1 over %2").arg(during).arg(before)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}
