#include "embed_test.h"

#include <QAbstractProxyModel>
#include <QLineEdit>
#include <QSortFilterProxyModel>

/*
 * A lane's M, S and level for a finger where there is one (the evaluation
 * of 2026-12-24: some 16 px, less than half a fingertip): whole, in the
 * window, not covered, and as large as the phone's own controls ask
 * (every_control_on_a_phone_is_whole_and_within_reach) -- and as compact
 * as they were under a mouse.
 */
void embed_test::a_lanes_strip_is_a_fingers_size_where_there_is_one() {
	struct reset {
		~reset() { qtkit_set_finger(-1); }
	} finger_back;
	for (const bool finger : { true, false }) {
		qtkit_set_finger(finger ? 1 : 0);
		snurra_node node;
		node.add_tile(placed(QStringLiteral("a"), 0, 0));
		node.add_tile(placed(QStringLiteral("b"), 1, 0));
		node.add_tile(placed(QStringLiteral("c"), 2, 0));
		node.resize(finger ? 380 : 700, 500);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 3, 3000);
		QTest::qWait(100);
		if (qEnvironmentVariableIsSet("SNURRA_SHOTS"))
			node.grab().save(QStringLiteral("%1/strips-%2.png").arg(qEnvironmentVariable("SNURRA_SHOTS"), finger ? QStringLiteral("finger") : QStringLiteral("mouse")));
		constexpr int FINGER = 32;   /* as the phone's test asks */
		QStringList wrong;
		for (QWidget *strip : lane_strips(&node)) {
			for (const char *name : { "snurra-lane-mute", "snurra-lane-solo", "snurra-lane-level" }) {
				QWidget *one = strip->findChild<QWidget *>(QLatin1String(name));
				QVERIFY(one && one->isVisible());
				const QRect at(one->mapTo(&node, QPoint()), one->size());
				const QString said = QStringLiteral("%1 %2x%3 at %4,%5").arg(QLatin1String(name)).arg(at.width()).arg(at.height()).arg(at.x()).arg(at.y());
				if (finger) {
					if (std::max(at.width(), at.height()) < FINGER || std::min(at.width(), at.height()) < FINGER * 2 / 3) wrong << said + QStringLiteral(": small");
					if (!node.rect().contains(at)) wrong << said + QStringLiteral(": outside");
					if (one->visibleRegion().boundingRect() != one->rect()) wrong << said + QStringLiteral(": clipped");
					QWidget *hit = node.childAt(at.center());
					while (hit && hit != one) hit = hit->parentWidget();
					if (hit != one) wrong << said + QStringLiteral(": covered");
				} else if (qobject_cast<QToolButton *>(one) && at.height() >= 30) {
					wrong << said + QStringLiteral(": a finger's under a mouse");
				}
			}
		}
		QVERIFY2(wrong.isEmpty(), qPrintable((finger ? QStringLiteral("finger:\n") : QStringLiteral("mouse:\n")) + wrong.join(QLatin1Char('\n'))));
	}
}

/*
 * The ruler's "snap" a finger's size where there is one (the evaluation of
 * 2026-12-24: 18 px high on a phone, where the menu was the only way to
 * it): the ruler as high as a finger presses and the button as large, in
 * sight, uncovered and uncut; under a mouse as small as it was. A tap
 * turns snapping off and on, and its menu of grids is held open by one.
 */
void embed_test::the_rulers_snap_button_is_a_fingers_size_where_there_is_one() {
	struct reset {
		~reset() { qtkit_set_finger(-1); }
	} finger_back;
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap"));
	for (const bool finger : { true, false }) {
		qtkit_set_finger(finger ? 1 : 0);
		snurra_node node;
		node.add_tile(placed(QStringLiteral("a"), 0, 0));
		node.add_tile(placed(QStringLiteral("b"), 1, 0));
		node.resize(finger ? 380 : 700, 400);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QToolButton *snap = node.findChild<QToolButton *>(QStringLiteral("snurra-snap-button"));
		QVERIFY(snap);
		QTRY_VERIFY_WITH_TIMEOUT(snap->isVisible(), 2000);
		QTest::qWait(100);
		const QRect at(snap->mapTo(&node, QPoint()), snap->size());
		const QString said = QStringLiteral("snap %1x%2 at %3,%4").arg(at.width()).arg(at.height()).arg(at.x()).arg(at.y());
		if (!finger) {
			QVERIFY2(at.height() < 30, qPrintable(said + QStringLiteral(": a finger's under a mouse")));
			continue;
		}
		constexpr int FINGER = 32;   /* as the phone's test asks */
		QVERIFY2(at.width() >= FINGER && at.height() >= FINGER, qPrintable(said + QStringLiteral(": small")));
		QVERIFY2(node.rect().contains(at), qPrintable(said + QStringLiteral(": outside")));
		QVERIFY2(snap->visibleRegion().boundingRect() == snap->rect(), qPrintable(said + QStringLiteral(": clipped")));
		QWidget *hit = node.childAt(at.center());
		while (hit && hit != snap) hit = hit->parentWidget();
		QVERIFY2(hit == snap, qPrintable(said + QStringLiteral(": covered")));
		/* A finger's tap: off, and on again. */
		static QPointingDevice *touch = QTest::createTouchDevice();
		auto tap_it = [&](int held_ms) {
			const QPoint there = snap->mapTo(&node, snap->rect().center());
			QTest::touchEvent(node.windowHandle(), touch).press(0, there);
			QTest::qWait(held_ms);
			QTest::touchEvent(node.windowHandle(), touch).release(0, there);
			QCoreApplication::processEvents();
		};
		QVERIFY(node.snaps());
		tap_it(30);
		QTRY_VERIFY_WITH_TIMEOUT(!node.snaps(), 1000);
		tap_it(30);
		QTRY_VERIFY_WITH_TIMEOUT(node.snaps(), 1000);
		/* Held, its grids. */
		auto shown = std::make_shared<bool>(false);
		QTimer::singleShot(900, [shown] {
			if (QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
				*shown = menu->findChild<QAction *>(QStringLiteral("snurra-snap-grid-bar")) != nullptr;
				menu->close();
			}
		});
		tap_it(1100);
		QVERIFY2(*shown, "held by a finger, the snap button showed no grids");
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap"));
	}
}

/*
 * The timeline zoomed and scrolled inside the window (the evaluation of
 * 2026-12-24): Ctrl and the wheel over a lane zoom about the pointer --
 * the time under it stays there, the window keeps its width, the tracks
 * and the ruler's bars widen alike; the wheel then scrolls it, later to
 * the right. A Ctrl-drag at the zoom moves the lane by the pixels it is
 * dragged at the zoom's scale, and lands where it is shown; a drop's time
 * is read where the tracks are. Double-click on the ruler, or Ctrl+F,
 * fits it again.
 */
void embed_test::the_timeline_zooms_about_the_pointer_and_scrolls() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	b_state.lane_start_us = 10000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	/* On the screen whole, at its left: a window left where the test
	 * before put one, part off the screen, was moved and narrowed by it
	 * at the drag's release, and the scale with it. */
	node.move(0, 0);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	const int rate = a->deck()->rate();
	a->set_beats(snurra_beat_grid{ rate * 0.5, 0, 2, rate });
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	auto bar_gap = [&] {
		ruler->repaint();
		const QVariantList bars = ruler->property("bars").toList();
		return bars.size() >= 2 ? bars.at(1).toDouble() - bars.at(0).toDouble() : -1.0;
	};
	QTRY_VERIFY_WITH_TIMEOUT(bar_gap() > 0, 2000);
	const double gap = bar_gap();
	const int width = node.width(), a_width = a->width();
	auto wheel = [&](const QPoint &at, int notches, Qt::KeyboardModifiers held) {
		/* The window's to take: a waveform leaves the wheel to it (tried
		 * through the tile on Xvfb, where the window system's events go
		 * up from the waveform; a sent one is not passed on). */
		QWheelEvent event(QPointF(at), QPointF(node.mapToGlobal(at)), QPoint(), QPoint(0, 120 * notches), Qt::NoButton, held, Qt::NoScrollPhase, false);
		QCoreApplication::sendEvent(&node, &event);
	};
	/* A third of the way along A, at its middle's height. */
	const QPoint at(a->geometry().left() + a->width() / 3, a->geometry().center().y());
	const int64_t under = node.time_at_x(at.x());
	const int64_t pixel = node.time_at_x(at.x() + 1) - under;
	wheel(at, 3, Qt::ControlModifier);
	QCOMPARE(node.width(), width);
	QVERIFY2(a->width() > a_width * 1.8, qPrintable(QStringLiteral("%1 then %2").arg(a_width).arg(a->width())));
	QVERIFY2(std::abs(node.time_at_x(at.x()) - under) <= 2 * pixel, qPrintable(QStringLiteral("%1 under it, not %2").arg(node.time_at_x(at.x())).arg(under)));
	/* The ruler follows: its bars as much further apart as the tracks. */
	const double zoomed_gap = bar_gap();
	QVERIFY2(std::abs(zoomed_gap / gap - double(a->width()) / a_width) < 0.05, qPrintable(QStringLiteral("bars %1 then %2").arg(gap).arg(zoomed_gap)));
	/* A track scrolled left goes under the strips, not over them. */
	const int left_before = a->geometry().left();
	QWidget *strip = lane_strips(&node).first();
	QVERIFY(left_before < strip->geometry().right());
	QWidget *on_top = node.childAt(strip->geometry().center());
	QVERIFY(on_top == strip || strip->isAncestorOf(on_top));
	/* The wheel scrolls it: down, later. */
	const int64_t before_scroll = node.time_at_x(at.x());
	wheel(at, -2, {});
	QVERIFY(node.time_at_x(at.x()) > before_scroll);
	QCOMPARE(node.width(), width);
	/* A Ctrl-drag at the zoom: so many pixels, at the zoom's scale. */
	QWidget *wave = waveform_of(b);
	QVERIFY(wave && b->isVisible());
	const double us_a_pixel = 20000000.0 / b->width();
	const int x_before = b->mapTo(&node, QPoint(0, 0)).x();
	const int from_a = x_before - a->x();   /* against A, which stays: a scroll moves both */
	const qint64 start_before = b->lane_start_us();
	const QPointF from(std::min(wave->width() / 2.0, double(node.width() - x_before) / 2), wave->height() / 2.0);
	/* On the screen, as the hand: the waveform moves under it. */
	const QPoint global_from = wave->mapToGlobal(from).toPoint();
	auto send = [&](QEvent::Type type, int dx) {
		const QPoint global = global_from + QPoint(dx, 0);
		const QPointF local = wave->mapFromGlobal(QPointF(global));
		QMouseEvent event(type, local, QPointF(global), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ControlModifier | Qt::ShiftModifier);
		QCoreApplication::sendEvent(wave, &event);
	};
	send(QEvent::MouseButtonPress, 0);
	for (int dx = 30; dx <= 120; dx += 30) {
		send(QEvent::MouseMove, dx);
		QTest::qWait(30);
	}
	send(QEvent::MouseButtonRelease, 120);
	QVERIFY2(std::abs(b->lane_start_us() - start_before - 120 * us_a_pixel) < 3 * us_a_pixel,
	         qPrintable(QStringLiteral("moved %1 us for 120 px of %2 us").arg(b->lane_start_us() - start_before).arg(us_a_pixel)));
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(b->x() - a->x() - from_a - 120) <= 3,
	                          qPrintable(QStringLiteral("B %1 px from A, was %2; at %3, was %4; A %5 wide").arg(b->x() - a->x()).arg(from_a).arg(b->x()).arg(x_before).arg(a->width())),
	                          2000);
	/* A drop's time where the tracks are: under a place on B in sight,
	 * B's own time there, within a few pixels' time. */
	const int on_b = std::clamp(b->geometry().center().x(), lane_strips(&node).first()->geometry().right() + 10, node.width() - 10);
	const double b_us = double(b->lane_start_us()) + (on_b - b->geometry().left()) * us_a_pixel;
	QVERIFY2(std::abs(snurra_frames_to_us(node.time_at_x(on_b), rate) - b_us) <= 3 * us_a_pixel,
	         qPrintable(QStringLiteral("%1 us read, %2 on B").arg(snurra_frames_to_us(node.time_at_x(on_b), rate)).arg(b_us)));
	/* Fitted again: by a double-click on the ruler, then by Ctrl+F. */
	QTest::mouseDClick(ruler, Qt::LeftButton, {}, ruler->rect().center());
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->width() - a_width) <= 2, 2000);
	QCOMPARE(node.width(), width);
	wheel(at, 2, Qt::ControlModifier);
	QVERIFY(a->width() > a_width * 1.3);
	QTest::keyClick(&node, Qt::Key_F, Qt::ControlModifier);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->width() - a_width) <= 2, 2000);
	/* Fitted, the plain wheel moves nothing. */
	const int64_t fitted = node.time_at_x(at.x());
	wheel(at, -2, {});
	QCOMPARE(node.time_at_x(at.x()), fitted);
}

/*
 * Undo and redo of the arrangement (the evaluation of 2026-12-24): a lane
 * Ctrl-dragged later, then a fade in pulled on it that crosses the lane
 * above, then a track taken out of a train into a lane of its own. Ctrl+Z
 * takes each back in turn -- the fade with the crossing it made --
 * Ctrl+Shift+Z puts them back, and an edit after an undo leaves nothing
 * to redo.
 */
void embed_test::a_lanes_move_a_fade_and_a_lane_change_undo_and_redo() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state c_state = placed(QStringLiteral("c"), 0, 1);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	c_state.duration_us = 10000000;
	b_state.duration_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *c = node.add_tile(c_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0 && c->length_frames() > 0, 3000);
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking(), 2000);
	auto send = [&](QEvent::Type type, const QPointF &local, Qt::KeyboardModifiers held) {
		QMouseEvent event(type, local, wave->mapToGlobal(local), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, held);
		QCoreApplication::sendEvent(wave, &event);
	};
	/* B along by 150 px, with Ctrl (and Shift: where it is put). */
	const QPointF middle(wave->width() / 2.0, wave->height() / 2.0);
	send(QEvent::MouseButtonPress, middle, Qt::ControlModifier | Qt::ShiftModifier);
	send(QEvent::MouseMove, middle + QPointF(150, 0), Qt::ControlModifier | Qt::ShiftModifier);
	send(QEvent::MouseButtonRelease, middle + QPointF(150, 0), Qt::ControlModifier | Qt::ShiftModifier);
	const qint64 moved = b->lane_start_us();
	QVERIFY(moved > 1000000);
	/* Its fade in, pulled a quarter in: A, sounding there, crossed. */
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(b->mapTo(&node, QPoint()).x() - a->mapTo(&node, QPoint()).x()) > 100, 2000);
	const int w = wave->width();
	send(QEvent::MouseButtonPress, QPointF(3, 4), {});
	send(QEvent::MouseMove, QPointF(0.25 * w, 4), {});
	send(QEvent::MouseButtonRelease, QPointF(0.25 * w, 4), {});
	QVERIFY(!b->envelope().isEmpty());
	QVERIFY(!a->envelope().isEmpty());
	/* C out of A's train, into a lane of its own under B. */
	emit c->touched(c);
	const QPoint below = node.mapToGlobal(QPoint(b->geometry().center().x(), b->geometry().center().y() + b->height() / 3));
	emit c->handle_moved(c, node.mapToGlobal(c->geometry().center()));
	emit c->handle_moved(c, below);
	emit c->handle_released(c, below);
	QCOMPARE(c->row(), 2);
	auto undo = [&](bool back) { QTest::keyClick(&node, Qt::Key_Z, back ? Qt::ControlModifier : Qt::ControlModifier | Qt::ShiftModifier); };
	undo(true);
	QCOMPARE(c->row(), 0);
	QCOMPARE(c->column(), 1);
	QVERIFY(!b->envelope().isEmpty());
	undo(true);
	QVERIFY(b->envelope().isEmpty());
	QVERIFY2(a->envelope().isEmpty(), "the crossing went with the fade");
	QCOMPARE(b->lane_start_us(), moved);
	undo(true);
	QCOMPARE(b->lane_start_us(), qint64(0));
	undo(true);   /* nothing further back: nothing moves */
	QCOMPARE(b->lane_start_us(), qint64(0));
	undo(false);
	QCOMPARE(b->lane_start_us(), moved);
	undo(false);
	QVERIFY(!b->envelope().isEmpty() && !a->envelope().isEmpty());
	/* An edit now: what was undone is not redone after it. */
	undo(true);
	QVERIFY(b->envelope().isEmpty());
	send(QEvent::MouseButtonPress, middle, Qt::ControlModifier | Qt::ShiftModifier);
	send(QEvent::MouseMove, middle + QPointF(-50, 0), Qt::ControlModifier | Qt::ShiftModifier);
	send(QEvent::MouseButtonRelease, middle + QPointF(-50, 0), Qt::ControlModifier | Qt::ShiftModifier);
	const qint64 again = b->lane_start_us();
	QVERIFY(again < moved);
	undo(false);
	QCOMPARE(b->lane_start_us(), again);
	QVERIFY(b->envelope().isEmpty());
	QCOMPARE(c->row(), 0);
}

/*
 * Zoomed, the timeline still ends where its tracks do (the review of
 * 2026-12-24): at four times, scrolled to its start, a library play into
 * the window comes in at the end, not a quarter along where the window's
 * edge is. The zoom is kept to what the tracks allow: the long ones taken
 * out, the short one left is no closer than some 400 px a second; emptied
 * and filled again, the window is fitted.
 */
void embed_test::a_zoomed_timeline_ends_where_its_tracks_do() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("played.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 5));
	}
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QTest::qWait(100);
	const int fitted = a->width();
	QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QTRY_VERIFY_WITH_TIMEOUT(a->width() > fitted * 3.5, 2000);
	/* Back to the start: the wheel up, far enough. */
	for (int i = 0; i < 40; ++i) {
		const QPoint at(node.width() / 2, a->geometry().center().y());
		QWheelEvent wheel(QPointF(at), QPointF(node.mapToGlobal(at)), QPoint(), QPoint(0, 120), Qt::NoButton, {}, Qt::NoScrollPhase, false);
		QCoreApplication::sendEvent(&node, &wheel);
	}
	QCOMPARE(node.time_at_x(a->geometry().left() + 1) < 48000, true);
	node.play_file(path);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 3, 3000);
	snurra_tile *played = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one->state().source == path) played = one;
	QVERIFY(played);
	QVERIFY2(std::abs(played->lane_start_us() - 60000000) < 100000, qPrintable(QStringLiteral("came in at %1 us").arg(played->lane_start_us())));
	/* As close as it goes, then the long tracks out. */
	for (int i = 0; i < 12; ++i) QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	emit a->close_requested(a);
	emit played->close_requested(played);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 1, 2000);
	QTRY_VERIFY2_WITH_TIMEOUT(b->width() <= 20 * 400 * 1.1, qPrintable(QStringLiteral("20 s over %1 px").arg(b->width())), 2000);
	/* Emptied and filled again: fitted. Kept open, as the library keeps
	 * it, rather than ending the process. */
	node.set_stays_open(true);
	emit b->close_requested(b);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 0, 2000);
	snurra_tile *again = node.add_tile(placed(QStringLiteral("c"), 0, 0));
	snurra_tile *beside = node.add_tile(placed(QStringLiteral("d"), 1, 0));
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(again->isVisible() && again->width() > 0, 2000);
	QTRY_VERIFY2_WITH_TIMEOUT(again->geometry().right() < node.width() && again->width() == beside->width(),
	                          qPrintable(QStringLiteral("%1 wide in %2").arg(again->width()).arg(node.width())), 2000);
}

/*
 * Undo leaves the strips alone and does not go back across tracks come
 * or gone (the review of 2026-12-24): B moved, then muted -- undone, B is
 * back where it was and still muted. Moved again and a track added: there
 * is nothing to undo (restored beside it, two tracks shared one cell of
 * the grid). And the mplayer keys Ctrl now takes over still work plain:
 * z is not an undo, f still asks for the picture full screen.
 */
void embed_test::undo_leaves_the_strips_and_forgets_across_tracks_come() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	auto move_b = [&](int by) {
		const QPointF from(wave->width() / 2.0, wave->height() / 2.0);
		const QPoint global = wave->mapToGlobal(from).toPoint();
		auto send = [&](QEvent::Type type, int dx) {
			const QPointF local = wave->mapFromGlobal(QPointF(global + QPoint(dx, 0)));
			QMouseEvent event(type, local, QPointF(global + QPoint(dx, 0)), Qt::LeftButton,
			                  type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::ControlModifier | Qt::ShiftModifier);
			QCoreApplication::sendEvent(wave, &event);
		};
		send(QEvent::MouseButtonPress, 0);
		send(QEvent::MouseMove, by);
		send(QEvent::MouseButtonRelease, by);
	};
	move_b(120);
	const qint64 moved = b->lane_start_us();
	QVERIFY(moved > 1000000);
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 2000);
	QToolButton *mute = lane_strips(&node).at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-mute"));
	QVERIFY(mute);
	QTest::mouseClick(mute, Qt::LeftButton);
	QVERIFY(b->lane_muted());
	/* Plain z: a subtitle's delay, as mplayer's, not an undo. */
	QTest::keyClick(&node, Qt::Key_Z);
	QCOMPARE(b->lane_start_us(), moved);
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QCOMPARE(b->lane_start_us(), qint64(0));
	QVERIFY2(b->lane_muted(), "the strip was undone with the move");
	QCOMPARE(b->deck()->mix(), 0.0f);
	/* Moved again, then a track comes: nothing to undo across it. */
	move_b(80);
	const qint64 again = b->lane_start_us();
	QVERIFY(again > 1000000);
	snurra_tile *c = node.add_tile(placed(QStringLiteral("c"), 2, 0));
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QCOMPARE(b->lane_start_us(), again);
	QCOMPARE(c->row(), 2);
	QCOMPARE(b->row(), 1);
	/* Plain f: full screen asked of the track the keys are on, as before;
	 * Ctrl+F fits the timeline and asks nothing of it. */
	snurra_tile *keyed = a;
	emit keyed->touched(keyed);
	QVERIFY(!keyed->full_screen_wanted());
	QTest::keyClick(&node, Qt::Key_F, Qt::ControlModifier);
	QVERIFY(!keyed->full_screen_wanted());
	QTest::keyClick(&node, Qt::Key_F);
	QVERIFY(keyed->full_screen_wanted());
}

/*
 * The strips' column gives back what it took (the review of 2026-12-24):
 * a file dragged over a lone track brings the column with its preview,
 * the window growing to the right -- a drag and drop's target is not
 * moved under it; the drag gone, the window is where it was, its right
 * edge no further -- each time, not walking right. A
 * track arriving as a lane of its own comes with its strip as it comes:
 * muted where it was, it is heard here. The margins' covers, zoomed, take
 * a press themselves rather than passing it to a track under them.
 */
void embed_test::the_strips_column_gives_back_what_it_took() {
	const as_for_a_mouse mouse;
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("over.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 20));
	}
	snurra_node node;
	QVERIFY(node.listen());
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 60000000;
	snurra_tile *a = node.add_tile(a_state);
	node.move(100, 100);   /* room on the screen to either side */
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 3000);
	QTest::qWait(300);
	const QRect before = node.geometry();
	QRect after_first;
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(path) });
	for (int round = 0; round < 2; ++round) {
		const QPoint at(a->geometry().center().x(), node.height() - 4);
		QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &enter);
		QDragMoveEvent move(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &move);
		QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 1, 3000);
		/* A drag and drop's: not moved under it. */
		QCOMPARE(node.geometry().left(), before.left());
		QDragLeaveEvent leave;
		QCoreApplication::sendEvent(&node, &leave);
		QTRY_VERIFY_WITH_TIMEOUT(lane_strips(&node).isEmpty(), 3000);
		QTest::qWait(200);
		/* Its left edge back, its right no further than it was -- the
		 * preview given up may fit it narrower -- and the same each time. */
		QVERIFY2(node.geometry().right() <= before.right() + 2 && std::abs(node.geometry().left() - before.left()) <= 2
		                 && (round == 0 || node.geometry() == after_first),
		         qPrintable(QStringLiteral("round %1: %2..%3, was %4..%5").arg(round).arg(node.geometry().left()).arg(node.geometry().right())
		                            .arg(before.left()).arg(before.right())));
		after_first = node.geometry();
	}
	/* A track muted where it was, joining as a lane: heard here. */
	snurra_tile_state muted;
	muted.source = path;
	muted.duration_us = 20000000;
	muted.sampled_at_us = snurra_clock_us();
	muted.lane_muted = true;
	muted.lane_level = 30;
	QLocalSocket giver;
	giver.connectToServer(node.socket_path());
	QVERIFY(giver.waitForConnected(2000));
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("strip-test");
	offer.states << muted;
	giver.write(snurra_wire::encode(offer));
	giver.flush();
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	snurra_tile *came = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one != a) came = one;
	QVERIFY(came);
	QVERIFY(!came->lane_muted() && came->lane_level() == 100);
	QCOMPARE(came->deck()->mix(), 1.0f);
	/* Zoomed: the cover over the left margin is what a press there finds. */
	QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QTest::keyClick(&node, Qt::Key_3, Qt::ControlModifier);
	QWidget *cover = nullptr;
	for (QWidget *one : node.findChildren<QWidget *>(QStringLiteral("snurra-margin-cover")))
		if (one->isVisible() && one->width() > 0 && (!cover || one->x() < cover->x())) cover = one;
	QVERIFY(cover);
	QCOMPARE(node.childAt(cover->geometry().center()), cover);
}

void embed_test::a_file_dragged_over_a_player_is_shown_where_it_will_land() {
	QTemporaryDir dir;
	auto file_of = [&](const QString &name, int seconds) {
		const QString path = dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav(48000 * seconds));
		return path;
	};
	const QString a_path = file_of(QStringLiteral("a.wav"), 60), b_path = file_of(QStringLiteral("dropped.wav"), 20);
	snurra_node node;
	snurra_tile_state a_state;
	a_state.source = a_path;
	a_state.duration_us = 60000000;
	a_state.sampled_at_us = snurra_clock_us();
	snurra_tile *a = node.add_tile(a_state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 5000);
	QTest::qWait(300);
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(b_path) });
	/* Below A, where a drop adds: a fifth of the window from its bottom. */
	const QPoint at(a->geometry().left() + a->width() / 3, node.height() - 4);
	QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &enter);
	QDragMoveEvent move(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &move);
	QLabel *shown = node.findChild<QLabel *>(QStringLiteral("snurra-join-preview"));
	QVERIFY(shown && shown->isVisible());
	/* As it stands once the window has fitted itself to it. */
	QRect place = shown->geometry();
	for (int still = 0, i = 0; still < 6 && i < 60; ++i) {
		QTest::qWait(50);
		still = shown->geometry() == place ? still + 1 : 0;
		place = shown->geometry();
	}
	QCOMPARE(shown->text(), QStringLiteral("dropped"));
	QVERIFY(place.top() > a->geometry().bottom());
	const double per_px = 60.0 / a->width();
	QVERIFY2(std::abs(place.width() * per_px - 20) < 1.0, qPrintable(QString::number(place.width() * per_px)));
	QDropEvent drop(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &drop);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	snurra_tile *came = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one != a && one->state().source == b_path) came = one;
	QVERIFY(came);
	QVERIFY(!shown->isVisible());
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(came->geometry().left() - place.left()) <= 6 && std::abs(came->geometry().width() - place.width()) <= 6
	                                  && std::abs(came->geometry().top() - place.top()) <= 8,
	                          qPrintable(QStringLiteral("came at %1,%2 %3x%4, shown at %5,%6 %7x%8")
	                                             .arg(came->geometry().x()).arg(came->geometry().y()).arg(came->geometry().width()).arg(came->geometry().height())
	                                             .arg(place.x()).arg(place.y()).arg(place.width()).arg(place.height())),
	                          3000);
	/* Over a track's middle: that track is taken, outlined; no lane. */
	const QPoint over = came->geometry().center();
	QDragMoveEvent on_it(over, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &on_it);
	QVERIFY(!shown->isVisible());
	QDragLeaveEvent leave;
	QCoreApplication::sendEvent(&node, &leave);
}

/*
 * One rule for where a lane comes in (2026-12-24): the time under the
 * pointer, let go below the window the time it is over, past its right the
 * timeline's end, before its left the start. The old snap's right-or-below
 * sent one let go below to the start and one beside to the end, whatever
 * it was over.
 */
void embed_test::a_track_let_go_outside_a_window_comes_in_at_the_time_it_is_over() {
	QTemporaryDir dir;
	auto wav = [&dir](const char *name, int seconds) {
		QFile file(dir.filePath(QLatin1String(name)));
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav(48000 * seconds));
		return file.fileName();
	};
	const QString a_path = wav("a.wav", 20);
	snurra_node node;
	QVERIFY(node.listen());
	snurra_tile_state a_state;
	a_state.source = a_path;
	a_state.duration_us = 20000000;
	a_state.sampled_at_us = snurra_clock_us();
	snurra_tile *a = node.add_tile(a_state);
	node.move(300, 100);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 5000);
	QTest::qWait(200);
	int count = 1;
	auto let_go = [&](const char *name, const QPoint &local) -> qint64 {
		snurra_tile_state b;
		b.source = wav(name, 4);
		b.duration_us = 4000000;
		b.sampled_at_us = snurra_clock_us();
		QLocalSocket giver;
		giver.connectToServer(node.socket_path());
		if (!giver.waitForConnected(2000)) return -2;
		snurra_wire::message offer;
		offer.type = snurra_wire::OFFER;
		offer.token = QString::fromLatin1(name);
		offer.states << b;
		offer.frame = QRect(node.mapToGlobal(local), QSize(1, 1));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		++count;
		if (!QTest::qWaitFor([&] { return node.tile_count() == count; }, 3000)) return -3;
		for (snurra_tile *one : node.findChildren<snurra_tile *>())
			if (one->state().source == b.source) return one->lane_start_us();
		return -4;
	};
	const int x = a->geometry().left() + a->geometry().width() / 4;
	const qint64 expected = qint64(snurra_frames_to_us(node.time_at_x(x), 48000));
	const qint64 below = let_go("below.wav", QPoint(x, node.height() + 40));
	QVERIFY2(qAbs(below - expected) < 300000, qPrintable(QStringLiteral("let go below at %1 us, over %2 us").arg(below).arg(expected)));
	QVERIFY(expected > 2000000);   /* a quarter in, not the start */
	const qint64 right = let_go("right.wav", QPoint(node.width() + 40, a->geometry().center().y()));
	QVERIFY2(right >= 19000000, qPrintable(QStringLiteral("let go past the right at %1 us").arg(right)));
	const qint64 left = let_go("left.wav", QPoint(-40, a->geometry().center().y()));
	QCOMPARE(left, qint64(0));
}

/*
 * A window at the screen's left edge, a window dragged over it (sec 3b,
 * "A strip at each lane's left"): the strips' column coming with the
 * preview stands past the edge rather than move the lanes right under the
 * pointer; given up, the window stands where it stood; let go, the second
 * lane in, the column is on the screen again, nothing pointed at then.
 */
void embed_test::at_the_screens_left_edge_the_strips_leave_the_lanes_where_they_are() {
	QTemporaryDir dir;
	QStringList paths;
	for (int i = 0; i < 2; ++i) {
		paths << dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * (i == 0 ? 40 : 15), [i](int at) { return int(6000 * std::sin(at * 0.01 * (i + 1))); }));
	}
	snurra_node node;
	QVERIFY(node.listen());
	snurra_tile_state a_state;
	a_state.source = paths.at(0);
	a_state.duration_us = 40000000;
	a_state.sampled_at_us = snurra_clock_us();
	snurra_tile *a = node.add_tile(a_state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	node.move(node.screen()->availableGeometry().left() + (node.x() - node.frameGeometry().x()), 100);
	QTRY_COMPARE_WITH_TIMEOUT(node.frameGeometry().left(), node.screen()->availableGeometry().left(), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 5000);
	QTest::qWait(300);
	QWidget *column = node.findChild<QWidget *>(QStringLiteral("snurra-strip-room"));
	QVERIFY(column && column->isHidden());
	const int a_left = a->mapToGlobal(QPoint()).x();
	const QRect before = node.geometry();
	snurra_tile_state b;
	b.source = paths.at(1);
	b.duration_us = 15000000;
	b.sampled_at_us = snurra_clock_us();
	snurra_wire::message preview;
	preview.type = snurra_wire::PREVIEW;
	preview.path = QStringLiteral("/nowhere");
	preview.states << b;
	preview.frame = QRect(node.mapToGlobal(QPoint(a->geometry().left() + a->width() / 4, a->geometry().center().y())), QSize(1, 1));
	QLocalSocket giver;
	giver.connectToServer(node.socket_path());
	QVERIFY(giver.waitForConnected(2000));
	giver.write(snurra_wire::encode(preview));
	giver.flush();
	QTRY_VERIFY_WITH_TIMEOUT(!column->isHidden(), 3000);
	QTest::qWait(300);
	QVERIFY2(std::abs(a->mapToGlobal(QPoint()).x() - a_left) <= 1,
	         qPrintable(QStringLiteral("A at %1 on the screen, was at %2; the column %3 wide").arg(a->mapToGlobal(QPoint()).x()).arg(a_left).arg(column->width())));
	/* Given up: where it stood. */
	snurra_wire::message gone;
	gone.type = snurra_wire::PREVIEW;
	gone.path = preview.path;
	giver.write(snurra_wire::encode(gone));
	giver.flush();
	QTRY_VERIFY_WITH_TIMEOUT(column->isHidden(), 3000);
	QTRY_COMPARE_WITH_TIMEOUT(node.geometry().topLeft(), before.topLeft(), 3000);
	QCOMPARE(a->mapToGlobal(QPoint()).x(), a_left);
	/* Shown again and let go: the column on the screen, beside two lanes. */
	giver.write(snurra_wire::encode(preview));
	giver.flush();
	QTRY_VERIFY_WITH_TIMEOUT(!column->isHidden(), 3000);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("left-edge");
	offer.states << b;
	offer.frame = preview.frame;
	giver.write(snurra_wire::encode(offer));
	giver.flush();
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	QTRY_VERIFY2_WITH_TIMEOUT(node.frameGeometry().left() >= node.screen()->availableGeometry().left(),
	                          qPrintable(QStringLiteral("the window at %1").arg(node.frameGeometry().left())), 3000);
	QVERIFY(column->mapToGlobal(QPoint()).x() >= node.screen()->availableGeometry().left());
}

/*
 * A window dragged over a player is shown there before it is let go (the
 * holder, 2026-12-23: "the initial view before dropping the other process
 * should show where the waveform is going to end up and exactly what it
 * would look like. So almost nothing changes after it is dropped"): B,
 * 125 BPM and 20 s, over A's window -- the window as wide as it will be
 * with B, B below A from a beat of A's by the pointer, as long as its 20 s
 * last at A's tempo. Then let go there, B's tile is where its preview
 * was; and a preview that ends gives the window back as it was.
 */
void embed_test::a_window_dragged_over_a_player_is_shown_where_it_will_land() {
	QTemporaryDir dir;
	auto clicks = [&](const QString &name, int period, int seconds) {
		const QString path = dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav_of(48000 * seconds, [period](int i) { return i % period < 96 ? 20000 : 0; }));
		file.close();
		snurra_cache_beats(path, -1, snurra_beat_grid{ double(period), 0, 10, 48000 });
		return path;
	};
	const QString a_path = clicks(QStringLiteral("a.wav"), 24000, 60), b_path = clicks(QStringLiteral("b.wav"), 23040, 20);
	snurra_node node;
	QVERIFY(node.listen());
	snurra_tile_state a_state;
	a_state.source = a_path;
	a_state.duration_us = 60000000;
	a_state.sampled_at_us = snurra_clock_us();
	snurra_tile *a = node.add_tile(a_state);
	/* As a window stands by itself: fitted to its timeline, not to a
	 * width a hand gave it -- and off the screen's left edge, so the
	 * lanes' strips, coming with the preview, grow it to the left and
	 * leave A under the pointer (at the edge A moves right by them). */
	node.move(500, 100);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid() && a->length_frames() > 0, 5000);
	QTest::qWait(300);
	const int x = a->geometry().left() + int(std::lround(10.1 / 60 * (a->geometry().width() - 1)));
	snurra_tile_state b;
	b.source = b_path;
	b.duration_us = 20000000;
	b.sampled_at_us = snurra_clock_us();
	snurra_wire::message preview;
	preview.type = snurra_wire::PREVIEW;
	preview.path = QStringLiteral("/nowhere");
	preview.states << b;
	preview.frame = QRect(node.mapToGlobal(QPoint(x, a->geometry().center().y())), QSize(1, 1));
	{
		QImage picture(200, 50, QImage::Format_RGB32);
		picture.fill(Qt::red);
		QBuffer png(&preview.image);
		png.open(QIODevice::WriteOnly);
		picture.save(&png, "PNG");
	}
	QLocalSocket giver;
	giver.connectToServer(node.socket_path());
	QVERIFY(giver.waitForConnected(2000));
	snurra_wire::message gone;
	gone.type = snurra_wire::PREVIEW;
	gone.path = preview.path;
	/* Once shown and gone, as a window stands once it has fitted itself
	 * to its timeline: what it comes back to. */
	giver.write(snurra_wire::encode(preview));
	giver.write(snurra_wire::encode(gone));
	giver.flush();
	QTest::qWait(500);
	const int height_before = node.height();
	const QRect a_place = a->geometry();
	giver.write(snurra_wire::encode(preview));
	giver.flush();
	QLabel *shown = nullptr;
	QTRY_VERIFY_WITH_TIMEOUT((shown = node.findChild<QLabel *>(QStringLiteral("snurra-join-preview"))) && shown->isVisible(), 3000);
	const QRect place = shown->geometry();
	/* The window as wide as it will be with B: A at that scale already. */
	const QRect a_now = a->geometry();
	const double per_px = 60.0 / a_now.width();
	qInfo("previewed at %d,%d %dx%d; A %d,%d %dx%d", place.x(), place.y(), place.width(), place.height(), a_place.x(), a_place.y(), a_place.width(),
	      a_place.height());
	/* From a beat of A's (every half second), within half a beat of the
	 * time the pointer is over at that scale. */
	const double starts = (place.left() - a_now.left()) * per_px, pointed = (node.mapFromGlobal(preview.frame.topLeft()).x() - a_now.left()) * per_px;
	QVERIFY2(std::abs(starts - pointed) < 0.25 + 2 * per_px, qPrintable(QStringLiteral("from %1 s, the pointer over %2 s").arg(starts).arg(pointed)));
	QVERIFY2(std::abs(starts * 2 - std::round(starts * 2)) < 2 * 2 * per_px, qPrintable(QStringLiteral("from %1 s").arg(starts)));
	QVERIFY2(std::abs(place.width() * per_px - 20.0 / 0.96) < 0.8, qPrintable(QString::number(place.width() * per_px)));
	QVERIFY(place.top() > a_now.bottom());
	QVERIFY2(place.bottom() < node.height(), qPrintable(QStringLiteral("%1 of %2").arg(place.bottom()).arg(node.height())));   /* room for it */
	QVERIFY(!shown->pixmap().isNull());
	/* It goes: the room given back. */
	giver.write(snurra_wire::encode(gone));
	giver.flush();
	/* Within a few pixels: the window's fit to its timeline settles so. */
	QTRY_VERIFY2_WITH_TIMEOUT(!shown->isVisible() && std::abs(node.height() - height_before) <= 4 && std::abs(a->width() - a_place.width()) <= 8,
	                          qPrintable(QStringLiteral("%1 high (was %2), A %3 wide (was %4)").arg(node.height()).arg(height_before).arg(a->width()).arg(a_place.width())),
	                          3000);
	/* Shown again, and let go there: B is where it was shown. */
	giver.write(snurra_wire::encode(preview));
	giver.flush();
	QTRY_VERIFY_WITH_TIMEOUT(shown->isVisible(), 3000);
	QTest::qWait(200);
	const QRect last = shown->geometry();   /* the preview as it stands when let go */
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("preview-test");
	offer.states << b;
	offer.frame = preview.frame;
	giver.write(snurra_wire::encode(offer));
	giver.flush();
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	snurra_tile *came = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one != a && one->state().source == b_path) came = one;
	QVERIFY(came);
	QTest::qWait(2000);

	QTRY_VERIFY_WITH_TIMEOUT(std::abs(came->tempo() - 0.96f) < 0.001f, 5000);
	/* Within a few pixels: the window's least width, a little other with
	 * the track in it than reckoned before. */
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(came->geometry().left() - last.left()) <= 6 && std::abs(came->geometry().width() - last.width()) <= 6
	                                  && std::abs(came->geometry().top() - last.top()) <= 8,
	                          qPrintable(QStringLiteral("came at %1,%2 %3x%4, shown at %5,%6 %7x%8")
	                                             .arg(came->geometry().x()).arg(came->geometry().y()).arg(came->geometry().width()).arg(came->geometry().height())
	                                             .arg(last.x()).arg(last.y()).arg(last.width()).arg(last.height())),
	                          5000);
	QVERIFY(!shown->isVisible());
}

/*
 * Lanes in time (the holder, 2026-12-23: "the tracks aren't exactly
 * playing aligned"): A clicks at 120 BPM, B at 125, put in as a lane four
 * seconds in, as a drop or the library's play puts one. It comes in on a
 * beat of A, and plays at A's tempo, so its clicks stay on A's all the
 * way -- in what goes out, within a few milliseconds. Its first beat on
 * one of A's and its tempo left, they part by a beat in 25 s.
 */
void embed_test::a_lane_put_in_plays_in_time_with_the_one_it_comes_in_on() {
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	auto clicks = [&](const QString &name, int period, double hz) {
		const QString path = dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav_of(48000 * 30, [period, hz](int i) {
			const int into = i % period;
			return into < 96 ? int(20000 * std::sin(2 * M_PI * hz * into / 48000.0)) : 0;
		}));
		file.close();
		snurra_cache_beats(path, -1, snurra_beat_grid{ double(period), 0, 10, 48000 });
		return path;
	};
	const QString a_path = clicks(QStringLiteral("a.wav"), 24000, 1000), b_path = clicks(QStringLiteral("b.wav"), 23040, 6000);
	QVERIFY(!a_path.isEmpty() && !b_path.isEmpty());
	snurra_node node;
	snurra_tile_state state;
	state.source = a_path;
	state.duration_us = 30000000;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *a = node.add_tile(state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid() && a->length_frames() > 0, 5000);
	/* In 4.1 s: off A's beats by a tenth, which the snap takes away. */
	node.add_lanes({ b_path }, 4100 * 48);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	snurra_tile *b = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one != a && one->state().source == b_path) b = one;
	QVERIFY(b);
	QTRY_VERIFY_WITH_TIMEOUT(b->beats().valid() && b->lane_start_us() != 4100000, 5000);
	qInfo("B in at %.3f s, tempo %.4f", double(b->lane_start_us()) / 1e6, double(b->tempo()));
	a->request_playing(true);
	QTest::qWait(14000);
	a->request_playing(false);
	QFile file(QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid())));
	QVERIFY(file.open(QIODevice::ReadOnly));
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
	/* Each click's onset by its band: a Goertzel's power over 1 ms windows. */
	auto onsets = [&left](double hz) {
		std::vector<double> at;
		const int n = 48;
		const double c = 2 * std::cos(2 * M_PI * hz / 48000);
		double last = -1;
		for (size_t from = 0; from + n <= left.size(); from += n) {
			double s1 = 0, s2 = 0;
			for (size_t i = from; i < from + n; ++i) {
				const double v = left[i] + c * s1 - s2;
				s2 = s1;
				s1 = v;
			}
			const double power = s1 * s1 + s2 * s2 - c * s1 * s2;
			const double t = double(from) / 48000;
			if (power > 5 && (last < 0 || t - last > 0.2)) {
				at.push_back(t);
				last = t;
			}
		}
		return at;
	};
	const std::vector<double> as = onsets(1000), bs = onsets(6000);
	QVERIFY2(as.size() > 20 && bs.size() > 15, qPrintable(QStringLiteral("%1 and %2 clicks").arg(as.size()).arg(bs.size())));
	double worst = 0;
	QStringList said;
	for (double t : bs) {
		double nearest = 1e9;
		for (double u : as) nearest = std::abs(t - u) < std::abs(nearest) ? t - u : nearest;
		worst = std::max(worst, std::abs(nearest));
		if (said.size() < 30) said << QString::number(nearest * 1000, 'f', 1);
	}
	qInfo("B's clicks from A's, ms: %s", qPrintable(said.join(QLatin1Char(' '))));
	QVERIFY2(worst < 0.004, qPrintable(QStringLiteral("at worst %1 ms: %2").arg(worst * 1000).arg(said.join(QLatin1Char(' ')))));
}

/*
 * A track pulled out of a window (the evaluation of 2026-12-23): the
 * panel that was out on it stays out on another of the window it left;
 * and where it comes alone into a window of its own, it begins at that
 * timeline's start, not at the "+0:43.0" it came in at in the other.
 */
void embed_test::a_track_pulled_out_leaves_the_panel_and_starts_at_its_start() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.controls = true;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->controls(), 2000);
	emit a->close_requested(a);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 1, 2000);
	QVERIFY2(b->controls(), "the window it left has no panel");

	snurra_node alone;
	QVERIFY(alone.listen());
	snurra_tile_state late = placed(QStringLiteral("late"), 3, 0);
	late.lane_start_us = 43000000;
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("pulled-out");
	offer.states << late;
	QLocalSocket giver;
	giver.connectToServer(alone.socket_path());
	QVERIFY(giver.waitForConnected(2000));
	giver.write(snurra_wire::encode(offer));
	giver.flush();
	QTRY_COMPARE_WITH_TIMEOUT(alone.tile_count(), 1, 3000);
	QCOMPARE(alone.findChildren<snurra_tile *>().first()->lane_start_us(), qint64(0));
}

/*
 * A crossfade's other lane (the evaluation of 2026-12-23): A on top and C
 * under it both sound where B, below them, comes in at 20 s; B's fade in
 * crosses C, the nearest above, and leaves A as it was. B's lane moved 5 s
 * on, C's fade moves with it -- full again where it fell before.
 */
void embed_test::a_crossfade_takes_the_nearest_lane_and_moves_with_its_own() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), c_state = placed(QStringLiteral("c"), 1, 0), b_state = placed(QStringLiteral("b"), 2, 0);
	a_state.duration_us = c_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	b_state.lane_start_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *c = node.add_tile(c_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0 && c->length_frames() > 0, 3000);
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking(), 2000);
	auto gain_at = [](const QList<QPair<qint64, float>> &points, qint64 us) {
		if (points.isEmpty()) return 1.0;
		if (us <= points.first().first) return double(points.first().second);
		for (int i = 1; i < points.size(); ++i)
			if (us <= points.at(i).first) {
				const double t = double(us - points.at(i - 1).first) / double(std::max<qint64>(1, points.at(i).first - points.at(i - 1).first));
				return points.at(i - 1).second + t * (points.at(i).second - points.at(i - 1).second);
			}
		return double(points.last().second);
	};
	const QPointF from(3, 4), to(0.25 * wave->width(), 4);
	QMouseEvent press(QEvent::MouseButtonPress, from, wave->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, {});
	QCoreApplication::sendEvent(wave, &press);
	QMouseEvent move(QEvent::MouseMove, to, wave->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, {});
	QCoreApplication::sendEvent(wave, &move);
	QMouseEvent release(QEvent::MouseButtonRelease, to, wave->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, {});
	QCoreApplication::sendEvent(wave, &release);
	QVERIFY(a->envelope().isEmpty());   /* the top lane left as it was */
	QVERIFY2(std::abs(gain_at(c->envelope(), 22500000) - std::cos(M_PI / 4)) < 0.05, qPrintable(QString::number(gain_at(c->envelope(), 22500000))));
	/* B's lane on by 5 s: C falls from 25 s now, and is full at 22.5. */
	{
		/* Ctrl and Shift: where it is put, 5 s at the timeline's scale. */
		const double px = 5.0 * b->width() / 20.0;
		const QPoint global = wave->mapToGlobal(QPoint(wave->width() / 2, wave->height() / 2));
		auto ctrl = [&](QEvent::Type type, double dx) {
			const QPointF g(global.x() + dx, global.y());
			QMouseEvent event(type, wave->mapFromGlobal(g), g, Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
			                  Qt::ControlModifier | Qt::ShiftModifier);
			QCoreApplication::sendEvent(wave, &event);
		};
		ctrl(QEvent::MouseButtonPress, 0);
		ctrl(QEvent::MouseMove, px);
		ctrl(QEvent::MouseButtonRelease, px);
	}
	QVERIFY2(std::abs(b->lane_start_us() - 25000000) < 300000, qPrintable(QString::number(b->lane_start_us())));
	QVERIFY2(std::abs(gain_at(c->envelope(), 22500000) - 1) < 0.01, qPrintable(QString::number(gain_at(c->envelope(), 22500000))));
	QVERIFY2(std::abs(gain_at(c->envelope(), 27500000) - std::cos(M_PI / 4)) < 0.05, qPrintable(QString::number(gain_at(c->envelope(), 27500000))));
	QVERIFY(a->envelope().isEmpty());
}

/*
 * Fades by hand (the holder, 2026-12-23: "No way to do envelopes and
 * crossfades"): each track of a window has a handle at its top corners.
 * B, a lane coming in 20 s into A, its fade in pulled a quarter of the
 * way: B rises from silence over 5 s, and A, sounding there, falls to it
 * over the same 5 s and stays down; B's fade out pulled in at its end;
 * the fade in pushed back to nothing gives A its level back.
 */
void embed_test::a_fade_handle_fades_a_lane_and_crosses_the_one_under_it() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	b_state.lane_start_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking(), 2000);   /* its handles shown */
	auto pull = [&](QPointF from, double to_x) {
		const QPointF to(to_x, from.y());
		QMouseEvent press(QEvent::MouseButtonPress, from, wave->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, {});
		QCoreApplication::sendEvent(wave, &press);
		QMouseEvent move(QEvent::MouseMove, to, wave->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, {});
		QCoreApplication::sendEvent(wave, &move);
		QMouseEvent release(QEvent::MouseButtonRelease, to, wave->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, {});
		QCoreApplication::sendEvent(wave, &release);
	};
	auto gain_at = [](const QList<QPair<qint64, float>> &points, qint64 us) {
		if (points.isEmpty()) return 1.0;
		if (us <= points.first().first) return double(points.first().second);
		for (int i = 1; i < points.size(); ++i)
			if (us <= points.at(i).first) {
				const double t = double(us - points.at(i - 1).first) / double(std::max<qint64>(1, points.at(i).first - points.at(i - 1).first));
				return points.at(i - 1).second + t * (points.at(i).second - points.at(i - 1).second);
			}
		return double(points.last().second);
	};
	const int w = wave->width();
	pull(QPointF(3, 4), 0.25 * w);
	const qint64 fade = qint64(0.25 * 20000000);
	QVERIFY2(std::abs(gain_at(b->envelope(), 0)) < 0.01, qPrintable(QString::number(gain_at(b->envelope(), 0))));
	QVERIFY(std::abs(gain_at(b->envelope(), fade + 100000) - 1) < 0.01);
	QVERIFY(std::abs(gain_at(b->envelope(), fade / 2) - std::sin(M_PI / 4)) < 0.05);
	/* A, under it: full before, falling over the same five seconds, down after. */
	QVERIFY(std::abs(gain_at(a->envelope(), 19000000) - 1) < 0.01);
	QVERIFY2(std::abs(gain_at(a->envelope(), 20000000 + fade / 2) - std::cos(M_PI / 4)) < 0.05, qPrintable(QString::number(gain_at(a->envelope(), 22500000))));
	QVERIFY(gain_at(a->envelope(), 20000000 + fade + 100000) < 0.01);
	QVERIFY(gain_at(a->envelope(), 50000000) < 0.01);
	/* B's fade out, its last tenth. */
	pull(QPointF(w - 3, 4), 0.9 * w);
	QVERIFY(std::abs(gain_at(b->envelope(), 17000000) - 1) < 0.01);
	QVERIFY(gain_at(b->envelope(), 20000000) < 0.01);
	QVERIFY(std::abs(gain_at(b->envelope(), fade / 2) - std::sin(M_PI / 4)) < 0.05);   /* the fade in kept */
	/* The fade in pushed back to nothing: A as it was. */
	pull(QPointF(0.25 * w, 4), 0);
	QVERIFY(std::abs(gain_at(b->envelope(), 0) - 1) < 0.01);
	QVERIFY(std::abs(gain_at(a->envelope(), 30000000) - 1) < 0.01);
}

/*
 * A lane dragged along the timeline moves with the pointer as it goes
 * (the holder, 2026-12-23: "when dragging tracks against each other it
 * doesn't show anything while dragging"): its tile is where the pointer
 * has taken it before the release, the pointer and the waveform keep
 * together however the layout moves it under them, and the release keeps
 * where it was let go.
 */
void embed_test::a_lane_moves_with_the_pointer_as_it_is_dragged() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QTRY_VERIFY_WITH_TIMEOUT(b->width() > 0 && b->width() < a->width(), 3000);
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	const int x_before = b->mapTo(&node, QPoint(0, 0)).x();
	/* The timeline's scale: B's twenty seconds over its width. */
	const double us_a_pixel = 20000000.0 / b->width();
	const QPointF from(wave->width() / 2.0, wave->height() / 2.0);
	const QPoint global_from = wave->mapToGlobal(from).toPoint();
	auto send = [&](QEvent::Type type, int dx) {
		const QPoint global = global_from + QPoint(dx, 0);
		const QPointF local = wave->mapFromGlobal(QPointF(global));
		QMouseEvent event(type, local, QPointF(global), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ControlModifier | Qt::ShiftModifier);
		QCoreApplication::sendEvent(wave, &event);
	};
	send(QEvent::MouseButtonPress, 0);
	/* Along by 40 pixels at a time, the event loop let run between. */
	for (int dx = 40; dx <= 200; dx += 40) {
		send(QEvent::MouseMove, dx);
		QTest::qWait(30);
	}
	const qint64 held = b->lane_start_us();
	QVERIFY2(std::abs(held - 200 * us_a_pixel) < 3 * us_a_pixel, qPrintable(QStringLiteral("%1 us for 200 px").arg(held)));
	/* Shown where it is, before the release. */
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(b->mapTo(&node, QPoint(0, 0)).x() - x_before - 200) <= 3,
	                          qPrintable(QStringLiteral("at %1, from %2").arg(b->mapTo(&node, QPoint(0, 0)).x()).arg(x_before)), 2000);
	/* The pointer where it was, the waveform moved under it: no further. */
	send(QEvent::MouseMove, 200);
	QTest::qWait(30);
	QCOMPARE(b->lane_start_us(), held);
	send(QEvent::MouseButtonRelease, 200);
	QCOMPARE(b->lane_start_us(), held);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(b->mapTo(&node, QPoint(0, 0)).x() - x_before - 200) <= 3, 2000);
}

/*
 * Connecting on the beat (the holder, 2026-11-18): B after A in one lane,
 * both 60 s at 120 BPM, B's first beat 0.1 s in. B's waveform dragged
 * with Ctrl comes in where it is put, its first beat moved onto the
 * nearest of A's; with Shift exactly where it is put. Kept by a handover.
 */
void embed_test::a_trains_next_tile_dragged_comes_in_on_the_beat() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 0, 1);
	a_state.duration_us = b_state.duration_us = 60000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(1000, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	const int rate = a->deck()->rate();
	a->set_beats(snurra_beat_grid{ rate * 0.5, 0, 2, rate });
	b->set_beats(snurra_beat_grid{ rate * 0.5, rate * 0.1, 2, rate });
	QCOMPARE(b->state().overlap_us, qint64(-1));   /* the train's own until dragged */
	QWidget *wave_b = waveform_of(b);
	QVERIFY(wave_b);
	auto drag = [&](qint64 by_us, Qt::KeyboardModifiers held) {
		/* The waveform's own scale: its track over its width. */
		const int w = wave_b->width();
		const QPointF from(w / 2.0, wave_b->height() / 2.0);
		const QPointF to = from + QPointF(double(by_us) / 60000000.0 * w, 0);
		QMouseEvent press(QEvent::MouseButtonPress, from, wave_b->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, held);
		QCoreApplication::sendEvent(wave_b, &press);
		QMouseEvent move(QEvent::MouseMove, to, wave_b->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, held);
		QCoreApplication::sendEvent(wave_b, &move);
		QMouseEvent release(QEvent::MouseButtonRelease, to, wave_b->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, held);
		QCoreApplication::sendEvent(wave_b, &release);
		return qint64(60000000.0 / w) + 1;   /* a pixel's time */
	};
	/* B's first beat, as a time in A: A's length less the overlap, plus
	 * B's first beat; a beat of A is a multiple of 0.5 s. */
	auto off_beat_us = [&] {
		const double at = 60.0 - b->state().overlap_us / 1e6 + 0.1;
		return std::abs(at / 0.5 - std::round(at / 0.5)) * 500000;
	};
	/* Dragged 4.13 s earlier than it came in by itself -- not a whole
	 * number of beats from where it was, which was on one: a longer crossing. */
	drag(-4130000, Qt::ControlModifier);
	QVERIFY2(b->state().overlap_us > 5000000, qPrintable(QString::number(b->state().overlap_us)));
	QVERIFY2(off_beat_us() < 25, qPrintable(QStringLiteral("%1 us off the beat").arg(off_beat_us())));
	const qint64 snapped = b->state().overlap_us;
	/* With Shift, where it is put: 0.13 s later is not on a beat. */
	const qint64 pixel_us = drag(130000, Qt::ControlModifier | Qt::ShiftModifier);
	QVERIFY2(std::abs(b->state().overlap_us - (snapped - 130000)) <= pixel_us,
	         qPrintable(QStringLiteral("%1, not %2").arg(b->state().overlap_us).arg(snapped - 130000)));
	QVERIFY(off_beat_us() > 25);
	/* Kept by a handover. */
	QByteArray bytes;
	QDataStream out(&bytes, QIODevice::WriteOnly);
	out << b->state();
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.overlap_us, b->state().overlap_us);
	/* And the lane, Ctrl-dragged on its first tile, still moves as a lane. */
	QWidget *wave_a = waveform_of(a);
	const int wa = wave_a->width();
	const QPointF from(wa / 2.0, wave_a->height() / 2.0), to = from + QPointF(wa / 6.0, 0);
	QMouseEvent press(QEvent::MouseButtonPress, from, wave_a->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier);
	QCoreApplication::sendEvent(wave_a, &press);
	QMouseEvent move(QEvent::MouseMove, to, wave_a->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, Qt::ControlModifier);
	QCoreApplication::sendEvent(wave_a, &move);
	QMouseEvent release(QEvent::MouseButtonRelease, to, wave_a->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, Qt::ControlModifier);
	QCoreApplication::sendEvent(wave_a, &release);
	QVERIFY2(a->lane_start_us() > 5000000, qPrintable(QString::number(a->lane_start_us())));
}

/*
 * A train's head Ctrl-dragged along the timeline (the evaluation of
 * 2026-12-24: "the next tile jumps"): the lane is the train, so its later
 * tiles move with it, by as much, crossing as they did -- on the screen
 * while the pointer moves and in time once let go. A lane below keeps
 * the timeline from starting where the train does.
 */
void embed_test::a_trains_head_dragged_takes_the_train_with_it() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 0, 1);
	snurra_tile_state c_state = placed(QStringLiteral("c"), 1, 0);
	a_state.duration_us = 40000000;
	b_state.duration_us = 30000000;
	c_state.duration_us = 20000000;
	c_state.lane_start_us = 5000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	snurra_tile *c = node.add_tile(c_state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0 && c->length_frames() > 0, 3000);
	const int rate = a->deck()->rate();
	a->set_beats(snurra_beat_grid{ rate * 0.5, rate * 0.05, 2, rate });
	b->set_beats(snurra_beat_grid{ rate * 0.5, rate * 0.1, 2, rate });
	c->set_beats(snurra_beat_grid{ rate * 0.5, 0, 2, rate });
	QTest::qWait(300);   /* laid out with its beats */
	QWidget *wave_a = waveform_of(a);
	QVERIFY(wave_a);
	auto left_of = [&node](QWidget *tile) { return tile->mapTo(&node, QPoint(0, 0)).x(); };
	const int a_x = left_of(a), b_x = left_of(b), b_w = b->width();
	const qint64 overlap_us = b->state().overlap_us;
	/* The timeline's scale: C's twenty seconds over its width. */
	const double us_a_pixel = 20000000.0 / c->width();
	const QPointF from(wave_a->width() / 2.0, wave_a->height() / 2.0);
	const QPoint global_from = wave_a->mapToGlobal(from).toPoint();
	auto send = [&](QEvent::Type type, int dx) {
		const QPoint global = global_from + QPoint(dx, 0);
		const QPointF local = wave_a->mapFromGlobal(QPointF(global));
		QMouseEvent event(type, local, QPointF(global), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ControlModifier);
		QCoreApplication::sendEvent(wave_a, &event);
	};
	send(QEvent::MouseButtonPress, 0);
	for (int dx = 20; dx <= 100; dx += 20) {
		send(QEvent::MouseMove, dx);
		/* As the pointer goes, A with it and B with A: no jump on the
		 * screen. Laid out by the event loop, which under load took
		 * longer than a fixed 30 ms: waited for, not slept. */
		QTRY_VERIFY2_WITH_TIMEOUT(std::abs(left_of(a) - a_x - dx) <= 3,
		                          qPrintable(QStringLiteral("at %1 px: A moved %2").arg(dx).arg(left_of(a) - a_x)), 2000);
		const int moved = left_of(a) - a_x;
		QVERIFY2(std::abs(left_of(b) - b_x - moved) <= 3 && std::abs(b->width() - b_w) <= 3,
		         qPrintable(QStringLiteral("at %1 px: A moved %2, B moved %3, B %4 px wide, was %5")
		                            .arg(dx).arg(moved).arg(left_of(b) - b_x).arg(b->width()).arg(b_w)));
	}
	send(QEvent::MouseButtonRelease, 100);
	QTest::qWait(300);
	const int moved = left_of(a) - a_x;
	QVERIFY2(moved > 50, qPrintable(QString::number(moved)));
	QVERIFY2(std::abs(left_of(b) - b_x - moved) <= 3 && std::abs(b->width() - b_w) <= 3,
	         qPrintable(QStringLiteral("let go: A moved %1, B moved %2, B %3 px wide, was %4").arg(moved).arg(left_of(b) - b_x).arg(b->width()).arg(b_w)));
	/* In time: the crossing as it was, and the head as late as the
	 * pointer went at the scale the drag began at -- on a beat of C's,
	 * within half a beat of it. */
	QCOMPARE(b->state().overlap_us, overlap_us);
	QVERIFY2(std::abs(a->lane_start_us() - 100 * us_a_pixel) < 250000 + 3 * us_a_pixel,
	         qPrintable(QStringLiteral("%1 us for 100 px of %2 us").arg(a->lane_start_us()).arg(us_a_pixel)));
}

/*
 * The holder, 2026-11-18: "keep my width if I set it". A window left to
 * itself fits the timeline, a tile closed included -- not its tiles' least
 * widths. One resized from outside, as the grip or a window manager does,
 * keeps that width through a tile added, a lane moved and a tile closed.
 */
void embed_test::a_width_the_person_set_is_kept() {
	auto timed = [](const QString &name, int row, int column, qint64 seconds) {
		snurra_tile_state state = placed(name, row, column);
		state.duration_us = seconds * 1000000;
		return state;
	};
	{
		snurra_node node;
		snurra_tile *a = node.add_tile(timed(QStringLiteral("a"), 0, 0, 200));
		snurra_tile *b = node.add_tile(timed(QStringLiteral("b"), 0, 1, 20));
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
		QTest::qWait(300);
		const int fitted = node.width();
		QVERIFY2(fitted > a->minimumSizeHint().width() + b->minimumSizeHint().width() + 20, qPrintable(QString::number(fitted)));
		snurra_tile *c = node.add_tile(timed(QStringLiteral("c"), 0, 2, 20));
		QTRY_VERIFY_WITH_TIMEOUT(c->length_frames() > 0, 3000);
		QTest::qWait(300);
		emit c->close_requested(c);
		QTest::qWait(300);
		QVERIFY2(node.width() >= fitted - 2, qPrintable(QStringLiteral("%1 after a close, %2 fitted").arg(node.width()).arg(fitted)));
	}
	snurra_node node;
	snurra_tile *a = node.add_tile(timed(QStringLiteral("a"), 0, 0, 200));
	snurra_tile *b = node.add_tile(timed(QStringLiteral("b"), 0, 1, 20));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QTest::qWait(300);
	const int chosen = std::max(node.minimumSizeHint().width() + 40, node.width() / 2);
	node.resize(chosen, node.height());   /* the person's */
	QCOMPARE(node.width(), chosen);
	snurra_tile *c = node.add_tile(timed(QStringLiteral("c"), 0, 2, 600));
	QTRY_VERIFY_WITH_TIMEOUT(c->length_frames() > 0, 3000);
	QTest::qWait(300);
	QVERIFY2(node.width() == chosen, qPrintable(QStringLiteral("%1 after a tile came, %2 chosen").arg(node.width()).arg(chosen)));
	b->set_tempo(0.5f);   /* twice as long on the timeline */
	QTest::qWait(300);
	QCOMPARE(node.width(), chosen);
	emit c->close_requested(c);
	QTest::qWait(300);
	QCOMPARE(node.width(), chosen);
}

/*
 * A window fitting itself is a third of the screen wide, at least 32 lines
 * of its text, at most two thirds (the evaluation of 2026-12-24: one with
 * one or two tracks opened at its tiles' least widths, too narrow to
 * use): fresh with one track or a train of two, and after a track is
 * taken out, which narrows it only that far.
 */
void embed_test::a_fresh_window_is_wide_enough_to_use() {
	auto timed = [](const QString &name, int row, int column, qint64 seconds) {
		snurra_tile_state state = placed(name, row, column);
		state.duration_us = seconds * 1000000;
		return state;
	};
	for (int tracks = 1; tracks <= 2; ++tracks) {
		snurra_node node;
		snurra_tile *a = node.add_tile(timed(QStringLiteral("a"), 0, 0, 40));
		snurra_tile *b = tracks > 1 ? node.add_tile(timed(QStringLiteral("b"), 0, 1, 30)) : nullptr;
		node.adjustSize();   /* as a launch does, before it is shown */
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && (!b || b->length_frames() > 0), 3000);
		QTest::qWait(300);
		const int screen = node.screen()->availableGeometry().width();
		const int least = std::min(screen * 2 / 3, std::max(screen / 3, 32 * node.fontMetrics().height()));
		QVERIFY2(node.width() >= least && node.width() <= screen,
		         qPrintable(QStringLiteral("%1 tracks: %2 px wide, least %3, the screen %4").arg(tracks).arg(node.width()).arg(least).arg(screen)));
		if (!b) continue;
		const int was = node.width();
		emit b->close_requested(b);
		QTest::qWait(300);
		QVERIFY2(node.width() >= least && node.width() <= was,
		         qPrintable(QStringLiteral("a track closed: %1 px wide, least %2, was %3").arg(node.width()).arg(least).arg(was)));
	}
}

void embed_test::a_lane_dragged_later_starts_later_on_the_beat() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 1, 0));
	/* Some 400 px of timeline beside the lanes' strips: the times below
	 * are read off tiles that wide, a waveform's margins a small share
	 * of them (at 250 px they moved a lane's begin by 70 ms). */
	node.resize(560, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *wave_a = waveform_of(a);
	QWidget *wave_b = waveform_of(b);
	QVERIFY(wave_a && wave_b);
	/* Its width as it is at each drag: a lane begun later is laid out
	 * further along the timeline, and its tile narrower. */
	const int w = wave_b->width();
	auto drag = [&](double fraction, Qt::KeyboardModifiers held) {
		const int w = wave_b->width();
		const QPointF from(w / 4.0, wave_b->height() / 2.0);
		const QPointF to = from + QPointF(fraction * w, 0);
		QMouseEvent press(QEvent::MouseButtonPress, from, wave_b->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, held);
		QCoreApplication::sendEvent(wave_b, &press);
		QMouseEvent move(QEvent::MouseMove, to, wave_b->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, held);
		QCoreApplication::sendEvent(wave_b, &move);
		QMouseEvent release(QEvent::MouseButtonRelease, to, wave_b->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, held);
		QCoreApplication::sendEvent(wave_b, &release);
	};
	const qint64 pixel_us = 4000000 / w + 1;
	/* Pixels as the timeline's time: its four seconds over the tile's
	 * width, a little wider than its waveform. */
	const qint64 wanted_us = qint64(0.5 * w * 4000000.0 / b->width());
	drag(0.5, Qt::ControlModifier);
	QVERIFY2(qAbs(b->lane_start_us() - wanted_us) <= pixel_us, qPrintable(QStringLiteral("%1, not %2").arg(b->lane_start_us()).arg(wanted_us)));
	QCOMPARE(a->lane_start_us(), qint64(0));

	auto seek_a = [&](double fraction) {
		QTest::mouseClick(wave_a, Qt::LeftButton, {}, QPoint(int(fraction * wave_a->width()), wave_a->height() / 2));
	};
	seek_a(0.25);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(a->state().position_us - 1000000) < 50000, 2000);
	QCOMPARE(b->state().position_us, qint64(0));
	seek_a(0.75);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(b->state().position_us - 1000000) < 50000, 2000);

	seek_a(0);
	QTRY_VERIFY_WITH_TIMEOUT(b->state().position_us == 0 && a->state().position_us < 50000, 2000);
	a->request_playing(true);
	QTest::qWait(1000);
	QVERIFY2(b->playing(), "the late lane is not on its way");
	/* Said as how long before its start: a second, of the two. */
	QVERIFY2(qAbs(b->state().position_us + 1000000) < 150000, qPrintable(QString::number(b->state().position_us)));
	QTest::qWait(1600);
	QVERIFY2(qAbs(b->state().position_us - 600000) < 250000, qPrintable(QString::number(b->state().position_us)));
	a->request_playing(false);

	const int rate = b->deck()->rate();
	a->set_beats(snurra_beat_grid{ rate * 0.5, 0, 2, rate });
	b->set_beats(snurra_beat_grid{ rate * 0.5, rate * 0.1, 2, rate });
	b->set_lane_start_us(0);
	drag(0.325, Qt::ControlModifier);
	QVERIFY2(qAbs(b->lane_start_us() - 1400000) <= 25, qPrintable(QString::number(b->lane_start_us())));
	b->set_lane_start_us(0);
	QTest::qWait(250);   /* laid out again where it now begins */
	const qint64 put_us = qint64(0.325 * wave_b->width() * 4000000.0 / b->width());
	drag(0.325, Qt::ControlModifier | Qt::ShiftModifier);
	QVERIFY2(qAbs(b->lane_start_us() - put_us) <= pixel_us, qPrintable(QStringLiteral("%1, not %2").arg(b->lane_start_us()).arg(put_us)));

	/* A handover keeps it. */
	QByteArray bytes;
	QDataStream out(&bytes, QIODevice::WriteOnly);
	out << b->state();
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.lane_start_us, b->lane_start_us());

	/* The lane's first closed: the next keeps the lane's begin. */
	snurra_tile_state after = placed(QStringLiteral("c"), 1, 1);
	snurra_tile *c = node.add_tile(after);
	const qint64 begin = b->lane_start_us();
	QVERIFY(begin > 0);
	emit b->close_requested(b);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 2000);
	QCOMPARE(c->lane_start_us(), begin);
}

/*
 * mplayer's -loop: a 1 s tile, looped twice, plays again from its start
 * as it ends and then stops; for ever (0), it is still playing after
 * three of its lengths; paused by hand, it stays paused.
 */
void embed_test::loop_plays_again_from_the_start() {
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.duration_us = 1000000;
	snurra_tile *a = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	node.set_loop(2);
	a->request_playing(true);
	QTest::qWait(1500);
	QVERIFY2(a->playing(), "the second play did not begin");
	QVERIFY2(a->state().position_us < 700000, qPrintable(QString::number(a->state().position_us)));
	QTRY_VERIFY_WITH_TIMEOUT(!a->playing(), 2000);
	QTest::qWait(600);
	QVERIFY2(!a->playing(), "played a third time");
	/* Played at its end, it plays from the start. */
	node.set_loop(1);
	a->request_playing(true);
	QTest::qWait(400);
	QVERIFY2(a->playing() && a->state().position_us < 500000, "a play at the end did not start again");
	QTRY_VERIFY_WITH_TIMEOUT(!a->playing(), 2000);

	node.set_loop(0);
	QTest::mouseClick(waveform_of(a), Qt::LeftButton, {}, QPoint(0, 5));
	QTRY_COMPARE_WITH_TIMEOUT(a->state().position_us, qint64(0), 2000);
	a->request_playing(true);
	QTest::qWait(3300);
	QVERIFY2(a->playing(), "for ever ended");
	a->request_playing(false);
	QTest::qWait(1500);
	QVERIFY2(!a->playing(), "a pause was taken for an end");
}

/*
 * The set's own clock (the evaluation of 2026-12-24: no clock said where
 * the set was, only each track's its own): on the ruler, its time and its
 * length -- from 0 to the last lane's end -- where there is more than one
 * track. Played to its end, the group stops there and its clock stands at
 * the end, not where the track touched last stopped; played again, it
 * plays from the start.
 */
void embed_test::the_set_has_a_clock_and_stands_at_its_end() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 2000000;
	b_state.duration_us = 2000000;
	b_state.lane_start_us = 1000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	auto clock = [ruler] {
		ruler->repaint();
		return ruler->property("clock").toString();
	};
	QCOMPARE(clock(), QStringLiteral("0:00 / 0:03"));
	a->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(b->playing(), 3000);
	QTRY_VERIFY_WITH_TIMEOUT(!a->playing() && !b->playing(), 6000);
	QTest::qWait(300);
	QCOMPARE(clock(), QStringLiteral("0:03 / 0:03"));
	a->request_playing(true);
	QTest::qWait(400);
	QVERIFY2(a->playing() && a->state().position_us < 900000, qPrintable(QString::number(a->state().position_us)));
	a->request_playing(false);
}

/*
 * The library's three views (sec 3b; the holder, 2026-12-12: folders "a
 * first class citizen, easily switchable", entered and left, and a
 * tree): a button or Ctrl+1, 2, 3 switches; a folder is entered by a
 * double-click and left by Backspace or the arrow, the one come out of
 * chosen; the search narrows the folders to those with a tune found;
 * the tree lists every tune under its folders; the view chosen is the
 * next library's.
 */

/*
 * The holder, 2026-12-13, on the Fold3: "snurra can't play most songs".
 * A finger's swipe on the list started a drag, which Qt cannot do on
 * Android, so the list never scrolled and only the first screen of some
 * 15,000 tunes could be reached. For a finger it scrolls, and no row is
 * dragged; the status no longer offers dragging out.
 */
void embed_test::a_fingers_library_scrolls_rather_than_drags() {
	QTemporaryDir dir;
	for (int i = 0; i < 60; ++i) {
		QFile file(dir.filePath(QStringLiteral("tune%1.wav").arg(i, 2, 10, QLatin1Char('0'))));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	snurra_library library(dir.path());
	library.resize(400, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	library.set_touch(true);
	QTreeView *view = library.findChild<QTreeView *>();
	QVERIFY(view && !view->dragEnabled());
	QWidget *port = view->viewport();
	QCOMPARE(view->verticalScrollBar()->value(), 0);
	/* A finger drawn up the list: qtkit scrolls it (main.cpp's
	 * qtkit_start, test/main.cpp here). */
	finger_along(port, drawn(QPoint(port->width() / 2, port->height() - 20), QPoint(0, -15), 20));
	QTRY_VERIFY_WITH_TIMEOUT(view->verticalScrollBar()->value() > 0, 2000);
	QLabel *status = library.findChild<QLabel *>(QStringLiteral("snurra-library-status"));
	QVERIFY(status);
	QVERIFY2(status->text().contains(QLatin1String("double-tap to play")) && !status->text().contains(QLatin1String("drag")), qPrintable(status->text()));
	/* A tap chooses at once, and a double tap plays, through the
	 * scroller as without it. */
	{
		QTRY_VERIFY_WITH_TIMEOUT(QScroller::scroller(port)->state() == QScroller::Inactive, 5000);
		QSignalSpy played(&library, &snurra_library::play_requested);
		const QPoint row(port->width() / 2, port->height() / 2);
		QVERIFY(view->indexAt(row).isValid());
		const QString before = library.current();
		QVERIFY(view->indexAt(row).siblingAtColumn(0) != view->currentIndex().siblingAtColumn(0));
		QElapsedTimer tapped;
		tapped.start();
		finger_along(port, { row });
		QTRY_VERIFY_WITH_TIMEOUT(library.current() != before, 2000);
		qInfo("a tap chose its row after %lld ms", tapped.elapsed());
		QTest::qWait(QApplication::doubleClickInterval() + 100);
		finger_along(port, { row });
		finger_along(port, { row });
		QTRY_COMPARE_WITH_TIMEOUT(played.size(), 1, 2000);
	}
	/* In the deck view a double tap loads a deck, and says so. */
	library.set_double_click_loads(true);
	QVERIFY2(status->text().contains(QLatin1String("double-tap to load onto a deck")), qPrintable(status->text()));
	/* A finger held on a tune asks its menu, as a right-click does: on a
	 * phone it was out of reach (2026-12-13). The menu is shut once seen. */
	QStringList offered;
	QString styled;
	bool shut = false;
	auto held = [&](bool by_finger) {
		offered.clear();
		styled.clear();
		/* Once the list has stopped gliding: a press while it glides
		 * only stops it. */
		QTRY_VERIFY_WITH_TIMEOUT(!QScroller::hasScroller(port) || QScroller::scroller(port)->state() == QScroller::Inactive, 5000);
		/* Shut once it is open, however late: a busy machine's hold
		 * comes late on purpose (controls.cpp), and a menu opened after
		 * a closer that had already looked was never shut, the test
		 * waiting in it until killed (2026-12-24). Looked for until the
		 * library goes, for a mouse's too, where none should come. */
		shut = false;
		QTimer *closer = new QTimer(&library);
		closer->setInterval(20);
		connect(closer, &QTimer::timeout, closer, [closer, &offered, &styled, &shut] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu || !menu->isVisible()) return;
			styled = menu->styleSheet();
			for (QAction *action : menu->actions()) offered << action->objectName();
			closer->stop();
			shut = true;
			menu->close();
		});
		closer->start();
		const QPoint row(port->width() / 2, 10);
		QTest::qWait(QApplication::doubleClickInterval() + 100);
		if (by_finger) {
			/* Its press comes from qtkit after half a second still, and
			 * the menu 600 ms after the touch (controls.cpp). */
			finger_along(port, { row }, 1100);
			return;
		}
		QTest::mousePress(port, Qt::LeftButton, {}, row);
		QTest::qWait(1100);
		QTest::mouseRelease(port, Qt::LeftButton, {}, row);
	};
	held(true);
	/* The menu shut, as late as it may have come. */
	QTRY_VERIFY_WITH_TIMEOUT(shut, 10000);
	QVERIFY2(offered.contains(QStringLiteral("snurra-mark-played")), qPrintable(offered.join(QLatin1Char(' '))));
	QVERIFY2(styled.contains(QLatin1String("padding")), "the menu's rows too small for a finger");
	library.set_touch(false);
	QVERIFY(view->dragEnabled());
	QVERIFY2(status->text().contains(QLatin1String("double-click to load onto a deck")), qPrintable(status->text()));
	/* For a mouse a held press is the start of a drag: no menu. */
	held(false);
	QVERIFY2(offered.isEmpty(), qPrintable(offered.join(QLatin1Char(' '))));
}

/*
 * The holder, 2026-12-25, on the Fold3: "often keep selecting instead of
 * scrolling". Qt's LeftMouseButtonGesture, which the library's list had,
 * waits 5 mm before it scrolls, and a finger that went less far chose the
 * row it was put down on. qtkit's scrolls from 8 px, as Android's own
 * lists, also where the finger begins sideways, and chooses nothing.
 */
void embed_test::a_finger_drawn_a_little_on_the_library_scrolls_and_chooses_nothing() {
	QTemporaryDir dir;
	for (int i = 0; i < 60; ++i) {
		QFile file(dir.filePath(QStringLiteral("tune%1.wav").arg(i, 2, 10, QLatin1Char('0'))));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	snurra_library library(dir.path());
	library.resize(400, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	library.set_touch(true);
	/* The touch layout done before a point is worked out. */
	QTest::qWait(50);
	QTreeView *view = library.findChild<QTreeView *>();
	QVERIFY(view);
	QWidget *port = view->viewport();
	QScrollBar *bar = view->verticalScrollBar();
	QVERIFY(bar->maximum() > 100);
	library.choose_row(0);
	const QString chosen = library.current();
	QVERIFY(!chosen.isEmpty());
	const QModelIndexList rows = view->selectionModel()->selectedRows();
	auto unchosen = [&] { return library.current() == chosen && view->selectionModel()->selectedRows() == rows; };
	/* 24 px up, 2 at a time, as a slow finger goes: past Android's 8, and
	 * the list moves. */
	bar->setValue(0);
	finger_along(port, drawn(QPoint(port->width() / 2, port->height() / 2), QPoint(0, -2), 12));
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	/* All but the 8 px a drag begins with, as Android's own lists. */
	QVERIFY2(bar->value() >= 14, qPrintable(QStringLiteral("the list went %1 px under a finger drawn 24 px up it").arg(bar->value())));
	QVERIFY2(unchosen(), qPrintable(QStringLiteral("%1 chosen, %2 before").arg(library.current(), chosen)));
	/* Begun sideways, 30 px where the list cannot go, then up: Qt's
	 * gesture gave such a finger up and chose the row; once the list
	 * stands still, as a finger on one that runs on only stops it. */
	QTRY_VERIFY_WITH_TIMEOUT(QScroller::scroller(port)->state() == QScroller::Inactive, 5000);
	const int was = bar->value();
	QList<QPoint> bow = drawn(QPoint(port->width() / 3, port->height() / 2), QPoint(6, 0), 5);
	bow << drawn(bow.last(), QPoint(0, -6), 6).mid(1);
	finger_along(port, bow);
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	QVERIFY2(bar->value() > was, qPrintable(QStringLiteral("at %1 after a bow, %2 before").arg(bar->value()).arg(was)));
	QVERIFY2(unchosen(), qPrintable(QStringLiteral("%1 chosen, %2 before").arg(library.current(), chosen)));
	/* And a tap still chooses. */
	QTRY_VERIFY_WITH_TIMEOUT(QScroller::scroller(port)->state() == QScroller::Inactive, 5000);
	const QPoint row(port->width() / 2, port->height() / 2);
	QVERIFY(view->indexAt(row).isValid());
	finger_along(port, { row });
	QTRY_VERIFY_WITH_TIMEOUT(library.current() != chosen, 2000);
}

/*
 * Tags read as a folder is shown, under folders: the list is not made
 * anew for them -- no reset, a folder open stays open and the tune chosen
 * stays chosen -- and sorted by name, each folder's tunes come into the
 * order of their titles. Made anew for each batch, ten thousand tunes were reset 79
 * times in the first two minutes (the holder, 2026-12-18: "the huge dir
 * loading slowdown when snurra is started").
 */
void embed_test::tags_coming_in_move_tunes_within_their_folders() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/view")); });
	QTemporaryDir dir;
	/* Named in one order, titled in the other. */
	const QStringList files{ QStringLiteral("a/1.mp3"), QStringLiteral("a/2.mp3"), QStringLiteral("a/3.mp3"), QStringLiteral("b/4.mp3") };
	const QStringList titles{ QStringLiteral("zulu"), QStringLiteral("yankee"), QStringLiteral("xray"), QStringLiteral("whiskey") };
	for (int i = 0; i < files.size(); ++i) {
		QVERIFY(QDir(dir.path()).mkpath(QFileInfo(files[i]).path()));
		QCOMPARE(QProcess::execute(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
		                                     QStringLiteral("sine=440:d=1"), QStringLiteral("-metadata"), QStringLiteral("title=") + titles[i], dir.filePath(files[i]) }),
		         0);
	}
	snurra_library library;
	library.resize(900, 500);
	library.set_view(snurra_library::tree_view);
	library.set_folder(dir.path());
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning() && model->rowCount() == 2, 5000);
	const QModelIndex a = model->index(0, 0);
	QCOMPARE(a.data().toString(), QStringLiteral("a"));
	view->expand(a);
	view->sortByColumn(0, Qt::AscendingOrder);   /* by name, as its header pressed */
	QSignalSpy reset(model, &QAbstractItemModel::modelAboutToBeReset);
	auto in_a = [&] {
		QStringList seen;
		for (int row = 0; row < model->rowCount(model->index(0, 0)); ++row) seen << model->index(row, 0, model->index(0, 0)).data().toString();
		return seen;
	};
	/* The tune of 1.mp3 chosen, wherever its tags have put it by now. */
	for (int row = 0; row < model->rowCount(a); ++row)
		if (model->index(row, 0, a).data(Qt::ToolTipRole).toString().endsWith(QLatin1String("1.mp3")) || model->index(row, 0, a).data().toString() == QLatin1String("zulu")
		    || model->index(row, 0, a).data().toString() == QLatin1String("1"))
			view->setCurrentIndex(model->index(row, 0, a));
	const QString chosen = view->currentIndex().data().toString();
	QVERIFY2(chosen == QLatin1String("1") || chosen == QLatin1String("zulu"), qPrintable(chosen));
	QTRY_COMPARE_WITH_TIMEOUT(in_a(), (QStringList{ "xray", "yankee", "zulu" }), 10000);
	QCOMPARE(reset.size(), 0);
	QVERIFY(view->isExpanded(model->index(0, 0)));
	QCOMPARE(view->currentIndex().data().toString(), QStringLiteral("zulu"));
}

/*
 * A search's rows made afresh outside a hold, with a tune gone from them,
 * comes to the folders as a sort that lost a tune: the folder open and the
 * one chosen are found again in the tree made anew, and not looked for in
 * the one taken down (read by the address of a folder no longer there).
 */
void embed_test::a_sort_that_loses_a_tune_keeps_the_folder_open() {
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/view")); });
	QTemporaryDir dir;
	for (const QString &name : { QStringLiteral("a/hit one.wav"), QStringLiteral("b/c/hit two.wav"), QStringLiteral("b/c/hit three.wav"), QStringLiteral("b/hit four.wav") }) {
		QVERIFY(QDir(dir.path()).mkpath(QFileInfo(name).path()));
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	snurra_library library(dir.path());
	library.resize(900, 500);
	library.set_view(snurra_library::tree_view);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning() && model->rowCount() == 2, 5000);
	QLineEdit *search = library.findChild<QLineEdit *>();
	QVERIFY(search);
	search->setText(QStringLiteral("hit"));
	QTRY_COMPARE_WITH_TIMEOUT(library.shown().size(), 4, 5000);
	view->expand(model->index(1, 0));
	view->expand(model->index(0, 0, model->index(1, 0)));
	view->setCurrentIndex(model->index(0, 0, model->index(1, 0)));
	QCOMPARE(view->currentIndex().data().toString(), QStringLiteral("c"));
	const QPersistentModelIndex chosen = view->currentIndex();
	/* "a" left with nothing the search finds, and every row after it moved. */
	QSortFilterProxyModel *rows = qobject_cast<QSortFilterProxyModel *>(static_cast<QAbstractProxyModel *>(model)->sourceModel());
	QVERIFY(rows);
	QAbstractItemModel *tunes = rows->sourceModel();
	for (int row = 0; row < tunes->rowCount(); ++row)
		if (tunes->index(row, 0).data().toString().contains(QLatin1String("one"))) QVERIFY(tunes->setData(tunes->index(row, 0), QStringLiteral("gone")));
	rows->invalidate();
	QCOMPARE(library.shown().size(), 3);
	QCOMPARE(model->rowCount(), 1);
	QCOMPARE(model->index(0, 0).data().toString(), QStringLiteral("b"));
	QVERIFY(chosen.isValid());
	QCOMPARE(chosen.data().toString(), QStringLiteral("c"));
	QCOMPARE(chosen.parent().data().toString(), QStringLiteral("b"));
	QCOMPARE(view->currentIndex(), QModelIndex(chosen));
	QVERIFY(view->isExpanded(model->index(0, 0)));
}

/*
 * A folder opened again is shown as it was kept (store.h), its titles with
 * it, and only then each file looked at; one changed since is read again
 * in its place, and does not move though its new title sorts it elsewhere
 * (the holder, 2026-12-18: "It should not move or jump around if a file
 * is updated").
 */
void embed_test::a_folder_opened_again_is_shown_as_kept_and_holds_still() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	if (!snurra_store_ready()) QSKIP("no SQLite store");
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/view")); });
	QTemporaryDir dir;
	auto make = [&](const QString &name, const QString &title) {
		return QProcess::execute(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
		                                   QStringLiteral("sine=440:d=1"), QStringLiteral("-metadata"), QStringLiteral("title=") + title, dir.filePath(name) });
	};
	QCOMPARE(make(QStringLiteral("1.mp3"), QStringLiteral("alpha")), 0);
	QCOMPARE(make(QStringLiteral("2.mp3"), QStringLiteral("bravo")), 0);
	QCOMPARE(make(QStringLiteral("3.mp3"), QStringLiteral("charlie")), 0);
	const QStringList order{ dir.filePath(QStringLiteral("1.mp3")), dir.filePath(QStringLiteral("2.mp3")), dir.filePath(QStringLiteral("3.mp3")) };
	auto title_of = [](snurra_library &library, int row) {
		QTreeView *view = library.findChild<QTreeView *>();
		return view->model()->index(row, 0).data().toString();
	};
	{
		snurra_library first;
		first.set_view(snurra_library::list_view);
		first.set_folder(dir.path());
		first.show();
		QTRY_VERIFY_WITH_TIMEOUT(!first.scanning() && first.shown().size() == 3, 5000);
		first.findChild<QTreeView *>()->sortByColumn(0, Qt::AscendingOrder);
		QTRY_COMPARE_WITH_TIMEOUT(title_of(first, 0), QStringLiteral("alpha"), 5000);
		QCOMPARE(first.shown(), order);
		QTest::qWait(300);   /* the listing kept as the reading ends */
	}
	/* Changed while no list was open: its title now last of all. */
	QTest::qWait(1100);   /* a new time, whatever the file system's grain */
	QCOMPARE(make(QStringLiteral("1.mp3"), QStringLiteral("zulu")), 0);
	snurra_library again;
	again.set_view(snurra_library::list_view);
	again.findChild<QTreeView *>()->sortByColumn(0, Qt::AscendingOrder);
	QSignalSpy moved(again.findChild<QTreeView *>()->model(), &QAbstractItemModel::layoutChanged);
	again.set_folder(dir.path());
	again.show();
	/* As kept: the old title, in the kept order. */
	QTRY_VERIFY_WITH_TIMEOUT(again.shown().size() == 3 && !title_of(again, 0).isEmpty(), 5000);
	QCOMPARE(again.shown(), order);
	/* Read again in its place: zulu where alpha was, nothing moved. */
	QTRY_COMPARE_WITH_TIMEOUT(title_of(again, 0), QStringLiteral("zulu"), 5000);
	const int sorts = int(moved.size());
	QTest::qWait(2000);
	QCOMPARE(again.shown(), order);
	QCOMPARE(int(moved.size()), sorts);
	/* Sorted when asked: now last. */
	again.findChild<QTreeView *>()->sortByColumn(0, Qt::AscendingOrder);
	QCOMPARE(again.shown().last(), order.first());
}

/*
 * A genre given by hand (the holder, 2026-12-18: the Genre column "not
 * filled in or manually filled in"): shown at once over the file's own,
 * kept beside the tune, there in a list opened after; and the file's own
 * again when taken away. The file itself is not written.
 */
void embed_test::a_genre_given_by_hand_is_kept_beside_and_shown_over_the_files() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	auto clean = qScopeGuard([beside] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
		back.remove(QStringLiteral("library/view"));
	});
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("one.mp3"));
	QCOMPARE(QProcess::execute(ffmpeg, { "-v", "error", "-y", "-f", "lavfi", "-i", "sine=440:d=1", "-metadata", "title=one", "-metadata", "genre=Pop", path }), 0);
	const QByteArray before = [&path] {
		QFile file(path);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	}();
	auto genre_shown = [](snurra_library &library) {
		QTreeView *view = library.findChild<QTreeView *>();
		return view->model()->index(0, 8).data().toString();   /* GENRE */
	};
	{
		snurra_library library;
		library.set_view(snurra_library::list_view);
		library.set_folder(dir.path());
		library.show();
		QTRY_COMPARE_WITH_TIMEOUT(genre_shown(library), QStringLiteral("Pop"), 5000);
		library.set_genre({ path }, QStringLiteral("Deep House"));
		QCOMPARE(genre_shown(library), QStringLiteral("Deep House"));
		QCOMPARE(snurra_read_genre_beside(path), QStringLiteral("Deep House"));
		/* Something made for it by the scanner leaves the genre as it is. */
		emit snurra_scanner::shared().made(path, { QStringLiteral("genre") });
		QCOMPARE(genre_shown(library), QStringLiteral("Deep House"));
	}
	{
		snurra_library again;
		again.set_view(snurra_library::list_view);
		again.set_folder(dir.path());
		again.show();
		QTRY_COMPARE_WITH_TIMEOUT(genre_shown(again), QStringLiteral("Deep House"), 5000);
		again.set_genre({ path }, QString());
		QCOMPARE(genre_shown(again), QStringLiteral("Pop"));
		QVERIFY(snurra_read_genre_beside(path).isEmpty());
	}
	QFile file(path);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), before);
}

/*
 * What Discogs says of the tunes (discogs.h), taken in from a file: shown
 * over the file's own tag where found on its artist's release, and only
 * told where on a compilation; for one with no tags at all, and one moved
 * since; under a genre given by hand. A file that is not one is refused,
 * and what was there stays.
 */
void embed_test::discogs_genre_is_shown_over_the_files_and_under_the_persons() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	const QString kept = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/discogs.jsonl");
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);   /* a genre by hand is kept there */
	auto clean = qScopeGuard([kept, beside] {
		QFile::remove(kept);
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
		back.remove(QStringLiteral("library/view"));
	});
	auto tune = [&](const char *name, const QStringList &tags) {
		const QString path = dir.filePath(QLatin1String(name));
		return QProcess::execute(ffmpeg, QStringList{ "-v", "error", "-y", "-f", "lavfi", "-i", "sine=440:d=0.3" } + tags + QStringList{ path }) == 0 ? path : QString();
	};
	const QString own = tune("a own.mp3", { "-metadata", "genre=Pop" }), bare = tune("b bare.wav", {}), mixed = tune("c mixed.mp3", { "-metadata", "genre=Pop" }), moved = tune("d moved.wav", {});
	QVERIFY(!own.isEmpty() && !bare.isEmpty() && !mixed.isEmpty() && !moved.isEmpty());
	auto line = [](const QString &path, const char *by, const char *genre) {
		return QStringLiteral("{\"path\": \"%1\", \"by\": \"%2\", \"genre\": \"%3\", \"year\": 1997, \"styles\": {\"Electronic---%3\": 0.75, \"Electronic---Dub\": 0.25}}\n").arg(path, QLatin1String(by), QLatin1String(genre)).toUtf8();
	};
	auto written = [&dir](const QByteArray &what) {
		QFile file(dir.filePath(QStringLiteral("labels.jsonl")));
		return file.open(QIODevice::WriteOnly) && file.write(what) == what.size() ? file.fileName() : QString();
	};
	QString why;
	/* Asked just before, when nothing was known: what comes in is read. */
	QCOMPARE(int(snurra_discogs_of(own).by), int(snurra_discogs_said::NONE));
	QCOMPARE(snurra_import_discogs(written(line(own, "own", "UK Garage") + line(bare, "own", "Ambient") + line(mixed, "compiled", "Trance") + line(QStringLiteral("/gone/d moved.wav"), "own", "Electro")), why), 4);
	QCOMPARE(snurra_import_discogs(written(line(own, "own", "Jazz") + "nothing of the kind\n"), why), -1);
	QVERIFY2(why.contains(QLatin1String("line 2")), qPrintable(why));
	QCOMPARE(snurra_import_discogs(written(QByteArray()), why), -1);

	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.show();
	auto cell = [&library](const QString &path, int role, int column = 8) {
		const QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
		for (int row = 0; row < model->rowCount(); ++row)
			if (model->index(row, 0).data().toString().contains(QFileInfo(path).completeBaseName())) return model->index(row, column).data(role).toString();
		return QStringLiteral("no row");
	};
	QTRY_COMPARE_WITH_TIMEOUT(cell(own, Qt::DisplayRole), QStringLiteral("UK Garage"), 10000);
	QTRY_COMPARE_WITH_TIMEOUT(cell(bare, Qt::DisplayRole), QStringLiteral("Ambient"), 10000);
	QTRY_COMPARE_WITH_TIMEOUT(cell(moved, Qt::DisplayRole), QStringLiteral("Electro"), 10000);
	QTRY_COMPARE_WITH_TIMEOUT(cell(mixed, Qt::DisplayRole), QStringLiteral("Pop"), 10000);
	const QString told = cell(own, Qt::ToolTipRole);
	QVERIFY2(told.contains(QLatin1String("UK Garage 75 %, Dub 25 %")) && told.contains(QLatin1String("1997")), qPrintable(told));
	QVERIFY2(cell(mixed, Qt::ToolTipRole).contains(QLatin1String("Trance 75 %")), qPrintable(cell(mixed, Qt::ToolTipRole)));
	library.set_genre({ own }, QStringLiteral("Deep House"));
	QCOMPARE(cell(own, Qt::DisplayRole), QStringLiteral("Deep House"));
	library.set_genre({ own }, QString());
	QCOMPARE(cell(own, Qt::DisplayRole), QStringLiteral("UK Garage"));

	/* Its own field too, whoever else has said what; one of a compilation
	 * says so. Searched by its name. */
	constexpr int FIELD = 23;
	library.set_genre({ own }, QStringLiteral("Deep House"));
	QCOMPARE(cell(own, Qt::DisplayRole, FIELD), QStringLiteral("UK Garage"));
	QCOMPARE(cell(mixed, Qt::DisplayRole, FIELD), QStringLiteral("Trance (compilation)"));
	QLineEdit *search = library.findChild<QLineEdit *>();
	QVERIFY(search);
	search->setText(QStringLiteral("discogs-genre:garage"));
	QTRY_COMPARE(library.shown(), QStringList{ own });
	search->clear();
	library.set_genre({ own }, QString());

	/* Beside the tunes, all of what it said, under its source's name and
	 * apart from the person's. */
	snurra_write_beside_now();
	auto field = [&dir](const QString &path) {
		QFile file(dir.filePath(QLatin1String(SNURRA_BESIDE_NAME)));
		if (!file.open(QIODevice::ReadOnly)) return QJsonObject();
		const QJsonObject tune = QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String("tunes")).toObject().value(QFileInfo(path).fileName()).toObject();
		return tune.contains(QLatin1String("genre")) ? QJsonObject() : tune.value(QLatin1String("discogs-genre")).toObject();
	};
	QCOMPARE(field(own).value(QLatin1String("genre")).toString(), QStringLiteral("UK Garage"));
	QCOMPARE(field(own).value(QLatin1String("by")).toString(), QStringLiteral("own"));
	QCOMPARE(field(own).value(QLatin1String("year")).toInt(), 1997);
	QCOMPARE(field(own).value(QLatin1String("styles")).toObject().value(QLatin1String("Electronic---Dub")).toDouble(), 0.25);
	QCOMPARE(field(mixed).value(QLatin1String("by")).toString(), QStringLiteral("compiled"));
	/* Which family, and what else it may be, where that was said. */
	QByteArray doubted = line(bare, "own", "Speed Garage");
	doubted.replace("\"year\"", "\"family\": \"UK Garage\", \"unsure\": [\"House\"], \"year\"");
	QCOMPARE(snurra_import_discogs(written(line(own, "own", "UK Garage") + doubted), why), 2);
	library.set_rating({ bare }, 3);   /* its row told again */
	QCOMPARE(cell(bare, Qt::DisplayRole, FIELD), QStringLiteral("Speed Garage, or House"));
	QCOMPARE(cell(bare, Qt::DisplayRole), QStringLiteral("Speed Garage"));
	snurra_write_beside_now();
	QCOMPARE(field(bare).value(QLatin1String("family")).toString(), QStringLiteral("UK Garage"));
	QCOMPARE(field(bare).value(QLatin1String("unsure")).toArray(), (QJsonArray{ QStringLiteral("House") }));
	/* Taken in anew without one of them: its field goes. */
	QCOMPARE(snurra_import_discogs(written(line(own, "own", "UK Garage")), why), 1);
	QVERIFY(field(bare).isEmpty() && !field(own).isEmpty());
	/* Another machine, where nothing was taken in, reads the folder's. */
	QVERIFY(QFile::remove(kept));
	QTRY_COMPARE_WITH_TIMEOUT(int(snurra_discogs_of(bare).by), int(snurra_discogs_said::NONE), 10000);
	QCOMPARE(snurra_discogs_of(own).genre, QStringLiteral("UK Garage"));
	QVERIFY(snurra_discogs_of(own).shares.contains(QLatin1String("Dub 25 %")));
}

/*
 * A tune moved and renamed outside snurra, as a library is sorted (moved.h):
 * listed where it is now, its cues, its marks, the bar set by hand, its
 * genre and stars and its place in a playlist are there, the playlist's
 * file as it was; moved back with other cues since, those. One of two as
 * large and as old as each other is not guessed at, unless by its name; and
 * one copied, its first still there, is another tune.
 */
void embed_test::a_tune_moved_and_renamed_keeps_what_is_known_of_it() {
	QTemporaryDir dir;
	const QDir root(dir.path());
	QVERIFY(root.mkpath("unsorted") && root.mkpath("sorted/deep"));
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	const QString list = QStringLiteral("moved test");
	auto clean = qScopeGuard([beside, list] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
		back.remove(QStringLiteral("library/view"));
		QFile::remove(snurra_library::crates_folder() + QLatin1Char('/') + list + QStringLiteral(".m3u8"));
	});
	const QDateTime old = QDateTime::currentDateTime().addDays(-3);
	auto tune = [&](const char *name, double seconds) {
		const QString path = root.filePath(QLatin1String(name));
		write_wav(path, std::vector<int>(size_t(48000 * seconds), 1000));
		QFile file(path);
		return file.open(QIODevice::ReadWrite) && file.setFileTime(old, QFileDevice::FileModificationTime) ? path : QString();
	};
	const QString was = tune("unsorted/track 1.wav", 1), other = tune("unsorted/other.wav", 1.5), twin_a = tune("unsorted/twin a.wav", 2), twin_b = tune("unsorted/twin b.wav", 2);
	QVERIFY(!was.isEmpty() && !other.isEmpty() && !twin_a.isEmpty() && !twin_b.isEmpty());
	auto listed = [&root](const char *folder, int tunes) {
		snurra_library library(root.filePath(QLatin1String(folder)));
		library.set_view(snurra_library::list_view);
		library.show();
		if (!QTest::qWaitFor([&] { return library.shown().size() == tunes; }, 10000)) return false;
		/* Its tags read, which comes after the list. */
		return QTest::qWaitFor([&] {
			const QHash<QString, QString> known = snurra_stored_stamps();
			for (const QString &path : library.shown())
				if (!known.contains(path)) return false;
			return true;
		}, 10000);
	};
	QVERIFY(listed("unsorted", 4));
	snurra_hot_cues cues;
	cues[0].at_us = 250000;
	cues[0].name = QStringLiteral("drop");
	snurra_keep_hot_cues(was, -1, cues);
	snurra_mark_played(was);
	snurra_keep_one(was, -1, 0.125);
	snurra_put_genre_beside(was, QStringLiteral("Dub"));
	snurra_put_rating_beside(was, 4);
	snurra_write_beside_now();
	{
		snurra_library library(root.filePath("unsorted"));
		QVERIFY(library.add_to_crate(list, { other, was }));
	}
	const QString file = snurra_library::crates_folder() + QLatin1Char('/') + list + QStringLiteral(".m3u8");

	const QString now = root.filePath("sorted/deep/A - Name.wav");
	QVERIFY(QFile::rename(was, now));
	QCOMPARE(snurra_playlist(file), (QStringList{ other, was }));   /* nobody has seen it yet */
	QVERIFY(listed("sorted", 1));
	QCOMPARE(snurra_kept_hot_cues(now, -1)[0].at_us, qint64(250000));
	QCOMPARE(snurra_kept_hot_cues(now, -1)[0].name, QStringLiteral("drop"));
	QCOMPARE(snurra_plays_of(snurra_marks_of(now)), 1);
	QVERIFY(snurra_played_at(now).isValid());
	QCOMPARE(snurra_kept_one(now, -1), 0.125);
	QCOMPARE(snurra_read_genre_beside(now), QStringLiteral("Dub"));
	QCOMPARE(snurra_read_rating_beside(now), 4);
	QCOMPARE(snurra_playlist(file), (QStringList{ other, now }));
	QCOMPARE(snurra_moved_from(now), was);

	/* Back where it was, with a cue moved meanwhile. */
	cues[0].at_us = 500000;
	snurra_keep_hot_cues(now, -1, cues);
	QVERIFY(QFile::rename(now, was));
	QVERIFY(listed("unsorted", 4));
	QCOMPARE(snurra_kept_hot_cues(was, -1)[0].at_us, qint64(500000));
	QCOMPARE(snurra_playlist(file), (QStringList{ other, was }));

	/* Twins: renamed, either; by its name, that one. */
	cues[0].at_us = 750000;
	snurra_keep_hot_cues(twin_b, -1, cues);
	const QString renamed = root.filePath("sorted/renamed.wav"), named = root.filePath("sorted/twin b.wav");
	QVERIFY(QFile::rename(twin_a, renamed) && QFile::rename(twin_b, named));
	QVERIFY(listed("sorted", 2));
	QCOMPARE(snurra_kept_hot_cues(named, -1)[0].at_us, qint64(750000));
	QCOMPARE(snurra_moved_from(named), twin_b);

	/* A copy, the first still there. */
	const QString copy = root.filePath("sorted/copy.wav");
	QVERIFY(QFile::copy(was, copy));
	QFile copied(copy);
	QVERIFY(copied.open(QIODevice::ReadWrite) && copied.setFileTime(old, QFileDevice::FileModificationTime));
	copied.close();
	QVERIFY(listed("sorted", 3));
	QCOMPARE(snurra_kept_hot_cues(copy, -1)[0].at_us, qint64(-1));
	QCOMPARE(snurra_moved_from(copy), QString());
	QCOMPARE(snurra_playlist(file), (QStringList{ other, was }));
}

void embed_test::the_library_shows_its_folders_entered_or_as_a_tree() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/view")); });
	settings.remove(QStringLiteral("library/view"));
	QTemporaryDir dir;
	const QStringList names{ QStringLiteral("top.wav"), QStringLiteral("live/one.wav"), QStringLiteral("live/2024/two.wav"),
		                 QStringLiteral("studio/three.wav") };
	for (const QString &name : names) {
		QVERIFY(QDir(dir.path()).mkpath(QFileInfo(name).path()));
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	auto at = [&](int i) { return dir.filePath(names[i]); };
	snurra_library library(dir.path());
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QCOMPARE(library.view(), snurra_library::list_view);
	QCOMPARE(library.shown().size(), 4);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QWidget *bar = library.findChild<QWidget *>(QStringLiteral("snurra-folder-bar"));
	QVERIFY(bar && !bar->isVisible());

	/* Folders: the top folder's own, its folders first. */
	library.findChild<QToolButton *>(QStringLiteral("snurra-view-folders"))->click();
	QCOMPARE(library.view(), snurra_library::folder_view);
	QVERIFY(bar->isVisible());
	QCOMPARE(library.shown(), QStringList{ at(0) });
	auto row_names = [&] {
		QStringList seen;
		for (int row = 0; row < model->rowCount(view->rootIndex()); ++row) seen << model->index(row, 0, view->rootIndex()).data().toString();
		return seen;
	};
	QCOMPARE(row_names(), (QStringList{ "live", "studio", "top" }));
	auto double_click = [&](const QString &name) {
		const QModelIndex row = model->index(int(row_names().indexOf(name)), 0, view->rootIndex());
		QVERIFY(row.isValid());
		const QRect place = view->visualRect(row);
		/* A press first: the view counts a double-click on what it saw pressed. */
		QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, place.center());
		QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, place.center());
	};
	double_click(QStringLiteral("live"));
	QCOMPARE(library.open_folder(), QStringLiteral("live"));
	QCOMPARE(row_names(), (QStringList{ "2024", "one" }));
	QCOMPARE(library.shown(), QStringList{ at(1) });
	double_click(QStringLiteral("2024"));
	QCOMPARE(library.open_folder(), QStringLiteral("live/2024"));
	QCOMPARE(library.shown(), QStringList{ at(2) });
	QToolButton *up = library.findChild<QToolButton *>(QStringLiteral("snurra-folder-up"));
	up->click();
	QCOMPARE(library.open_folder(), QStringLiteral("live"));
	QCOMPARE(view->currentIndex().data().toString(), QStringLiteral("2024"));   /* the one come out of */
	view->setFocus();
	QTest::keyClick(view, Qt::Key_Backspace);
	QCOMPARE(library.open_folder(), QString());
	QVERIFY(!up->isEnabled());
	QCOMPARE(view->currentIndex().data().toString(), QStringLiteral("live"));
	/* The way out reads as a button (the holder, 2026-12-13: "the folder
	 * view has no back entry/button?"): a word beside its icon. */
	QCOMPARE(up->text(), QStringLiteral("Up"));
	QVERIFY(!up->icon().isNull() && !up->autoRaise());
	/* A mouse's back button out, as a file manager's. */
	library.enter_folder(QStringLiteral("live/2024"));
	QTest::mouseClick(view->viewport(), Qt::BackButton, {}, QPoint(5, 5));
	QCOMPARE(library.open_folder(), QStringLiteral("live"));
	/* And a phone's Back, sent as it comes there: out of the folder, and
	 * at the top not taken, so Android puts the player behind. */
	{
		qtkit_back_key back(*qApp, [&library] { return snurra_step_back(&library); });
		library.activateWindow();
		QTRY_VERIFY_WITH_TIMEOUT(QApplication::activeWindow() == &library, 2000);
		auto press = [&library] {
			bool taken = false;
			for (const QEvent::Type type : { QEvent::KeyPress, QEvent::KeyRelease }) {
				QKeyEvent key(type, Qt::Key_Back, Qt::NoModifier);
				QCoreApplication::sendEvent(library.windowHandle(), &key);
				taken = taken || key.isAccepted();
			}
			return taken;
		};
		QVERIFY(press());
		QCOMPARE(library.open_folder(), QString());
		QVERIFY(!press());
	}
	/* Enter on a folder goes in, on a tune asks to play it. */
	QSignalSpy asked(&library, &snurra_library::play_requested);
	QTest::keyClick(view, Qt::Key_Return);
	QCOMPARE(library.open_folder(), QStringLiteral("live"));
	library.choose_row(1);
	QTest::keyClick(view, Qt::Key_Return);
	QCOMPARE(asked.size(), 1);
	QCOMPARE(asked.first().first().toString(), at(1));
	QCOMPARE(library.chosen(), QStringList{ at(1) });
	library.leave_folder();

	/* The search: only folders with a tune found, and in them. */
	library.set_search(QStringLiteral("two"));
	QCOMPARE(row_names(), QStringList{ "live" });
	QVERIFY(library.shown().isEmpty());
	library.enter_folder(QStringLiteral("live/2024"));
	QCOMPARE(library.shown(), QStringList{ at(2) });
	library.set_search(QString());
	QCOMPARE(library.open_folder(), QStringLiteral("live/2024"));   /* stays where it was */
	library.leave_folder();
	library.leave_folder();

	/* The tree, by its key: every tune, under its folders, folders first. */
	view->setFocus();
	QTest::keyClick(view, Qt::Key_3, Qt::ControlModifier);
	QCOMPARE(library.view(), snurra_library::tree_view);
	QVERIFY(!bar->isVisible());
	QCOMPARE(library.shown(), (QStringList{ at(2), at(1), at(3), at(0) }));
	QCOMPARE(row_names(), (QStringList{ "live", "studio", "top" }));
	const QModelIndex live = model->index(0, 0);
	QVERIFY(!view->isExpanded(live));
	view->setCurrentIndex(live);
	QTest::keyClick(view, Qt::Key_Return);   /* opened in place, and closed */
	QVERIFY(view->isExpanded(live));
	QTest::keyClick(view, Qt::Key_Return);
	QVERIFY(!view->isExpanded(live));
	QTest::keyClick(view, Qt::Key_Return);
	QCOMPARE(library.view(), snurra_library::tree_view);
	/* Kept open as the rows are remade, by a search and back. */
	library.set_search(QStringLiteral("o"));
	library.set_search(QString());
	QVERIFY(view->isExpanded(model->index(0, 0)));
	/* The browse knob goes down the rows as they are seen. */
	library.choose_row(0);
	library.step_choice(1);
	QCOMPARE(view->currentIndex().data().toString(), QStringLiteral("2024"));

	/* Back to the list, by its key; the next library opens as chosen. */
	QTest::keyClick(view, Qt::Key_2, Qt::ControlModifier);
	QCOMPARE(library.view(), snurra_library::folder_view);
	{
		snurra_library next(dir.path());
		QCOMPARE(next.view(), snurra_library::folder_view);
	}
	QTest::keyClick(view, Qt::Key_1, Qt::ControlModifier);
	QCOMPARE(library.view(), snurra_library::list_view);
	QCOMPARE(library.shown().size(), 4);
	QCOMPARE(model->rowCount(), 4);   /* no folder rows */
	/* For a finger, the three are the first lines of "more", the one
	 * shown ticked. */
	library.set_touch(true);
	QVERIFY(!library.findChild<QToolButton *>(QStringLiteral("snurra-view-tree"))->isVisible());
	QPushButton *more = library.findChild<QPushButton *>(QStringLiteral("snurra-library-more"));
	QVERIFY(more && more->isVisible());
	emit more->menu()->aboutToShow();
	QAction *list_line = more->menu()->findChild<QAction *>(QStringLiteral("snurra-view-list-line"));
	QVERIFY(list_line && list_line->isChecked());
	more->menu()->findChild<QAction *>(QStringLiteral("snurra-view-tree-line"))->trigger();
	QCOMPARE(library.view(), snurra_library::tree_view);
	/* Android's storage is "Phone" above the list, not its last part "0"
	 * (2026-12-13). */
	library.set_view(snurra_library::folder_view);
	library.set_folder(QStringLiteral("/storage/emulated/0"));
	QCOMPARE(library.findChild<QLabel *>(QStringLiteral("snurra-folder-where"))->text(), QStringLiteral("Phone"));
}

/*
 * Every column dragged wider or narrower by the person, and kept so:
 * through the list's resizes, which fitted them again, and for the next
 * start (the holder, 2026-12-12: "the columns to be resizable, there are
 * bugs now" -- Name was Qt's Stretch, which cannot be dragged).
 */
void embed_test::the_librarys_columns_keep_the_widths_dragged() {
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/columns")); });
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/columns"));
	QTemporaryDir dir;
	snurra_library library(dir.path());
	library.resize(900, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QHeaderView *header = library.findChild<QTreeView *>()->header();
	for (int column = 0; column < header->count(); ++column) QCOMPARE(header->sectionResizeMode(column), QHeaderView::Interactive);
	/* Fitted: the name the most room. */
	QVERIFY(header->sectionSize(0) > header->sectionSize(1));
	/* Name's border dragged, as a hand does it: pressed, moved, let go. */
	const int border = header->sectionViewportPosition(0) + header->sectionSize(0) - 1;
	const int y = header->height() / 2;
	QTest::mousePress(header->viewport(), Qt::LeftButton, {}, QPoint(border, y));
	QMouseEvent moved(QEvent::MouseMove, QPointF(200, y), header->viewport()->mapToGlobal(QPointF(200, y)), Qt::NoButton, Qt::LeftButton, {});
	QCoreApplication::sendEvent(header->viewport(), &moved);
	QTest::mouseRelease(header->viewport(), Qt::LeftButton, {}, QPoint(200, y));
	const int dragged = header->sectionSize(0);
	QVERIFY2(std::abs(dragged - 200) < 8, qPrintable(QString::number(dragged)));
	const int artist = header->sectionSize(1);
	library.resize(1000, 400);
	QTRY_COMPARE_WITH_TIMEOUT(library.findChild<QTreeView *>()->viewport()->width() > 900, true, 2000);
	QCOMPARE(header->sectionSize(0), dragged);
	QCOMPARE(header->sectionSize(1), artist);
	snurra_library next(dir.path());
	next.resize(700, 400);
	next.show();
	QVERIFY(QTest::qWaitForWindowExposed(&next));
	QCOMPARE(next.findChild<QTreeView *>()->header()->sectionSize(0), dragged);
}

/*
 * The header's menu, opened by a right press, takes the release: the header
 * stayed held, and the next resize of the window was kept as widths the
 * person had dragged -- fitted no more, the name cut beside an empty
 * Released (Xvfb, 2026-12-24).
 */
void embed_test::a_right_click_on_the_librarys_header_drags_no_width() {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/columns")); });
	kept.remove(QStringLiteral("library/columns"));
	QTemporaryDir dir;
	snurra_library library(dir.path());
	library.resize(700, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QHeaderView *header = library.findChild<QTreeView *>()->header();
	const int y = header->height() / 2;
	/* A right press, its release gone to a menu as Qt's is. */
	QTest::mousePress(header->viewport(), Qt::RightButton, {}, QPoint(header->sectionSize(0) + 10, y));
	/* A width Qt changes itself meanwhile -- the last column stretched
	 * to a window made wider -- is not the person's. */
	header->resizeSection(1, header->sectionSize(1) + 30);
	QVERIFY2(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("library/columns")), "a width Qt set kept as one dragged");
	const int name = header->sectionSize(0);
	library.resize(1300, 400);
	QTRY_VERIFY_WITH_TIMEOUT(library.findChild<QTreeView *>()->viewport()->width() > 1200, 2000);
	QCoreApplication::processEvents();
	QVERIFY2(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("library/columns")), "a resize kept as widths dragged");
	QVERIFY2(header->sectionSize(0) > name + 200, qPrintable(QStringLiteral("the name %1 wide, was %2").arg(header->sectionSize(0)).arg(name)));
}

/*
 * A window of its own made narrow: what has no room goes into "More", and
 * whatever the width it lands at, each button is either in the row or
 * behind "More" -- narrowed from wide, the row's least width put the window
 * back at 682 px with the buttons hidden and "More" not shown (Xvfb,
 * 2026-12-24).
 */
void embed_test::the_librarys_buttons_fold_into_more_as_its_window_narrows() {
	QTemporaryDir dir;
	snurra_library library(dir.path());
	library.resize(1300, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QPushButton *more = library.findChild<QPushButton *>(QStringLiteral("snurra-library-more"));
	QPushButton *scan = library.findChild<QPushButton *>(QStringLiteral("snurra-find-tempos"));
	QVERIFY(more && scan);
	QTRY_VERIFY(scan->isVisible() && !more->isVisible());
	for (const int wide : { 1000, 700, 600, 500, 420, 900 }) {
		library.resize(wide, 400);
		QTest::qWait(50);
		QCoreApplication::processEvents();
		const QString at = QStringLiteral("asked %1, %2 wide").arg(wide).arg(library.width());
		QVERIFY2(scan->isVisible() != more->isVisible(), qPrintable(at + QStringLiteral(": Scan and More both ") + (scan->isVisible() ? "shown" : "hidden")));
		/* What is shown is inside the window. */
		for (QPushButton *one : library.findChildren<QPushButton *>())
			if (one->isVisible())
				QVERIFY2(library.rect().contains(QRect(one->mapTo(&library, QPoint(0, 0)), one->size())), qPrintable(at + QStringLiteral(": ") + one->text() + QStringLiteral(" cut off")));
		/* Narrower than the row unfolded is folded, not held wide. */
		if (wide <= 600) QVERIFY2(library.width() <= 600, qPrintable(at));
	}
}

/*
 * One word for one thing (code-style.md): "Playlists" on the button, so
 * the status says playlist too, not crate; and "More" as the other buttons
 * are written, and as the player's bar calls its own.
 */
void embed_test::the_librarys_words_are_one_for_each_thing() {
	QTemporaryDir dir;
	snurra_library library(dir.path());
	library.resize(500, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QPushButton *more = library.findChild<QPushButton *>(QStringLiteral("snurra-library-more"));
	QVERIFY(more);
	QCOMPARE(more->text(), QStringLiteral("More"));
	const QString name = QStringLiteral("snurra-test-%1").arg(QCoreApplication::applicationPid());
	auto clean = qScopeGuard([&] { QFile::remove(snurra_library::crate_file(name)); });
	QVERIFY(library.add_to_crate(name, {}));
	library.set_folder(snurra_library::crate_file(name));
	QLabel *status = library.findChild<QLabel *>(QStringLiteral("snurra-library-status"));
	QTRY_VERIFY(status->text().contains(name));
	QVERIFY2(!status->text().contains(QStringLiteral("crate"), Qt::CaseInsensitive), qPrintable(status->text()));
	QVERIFY2(status->text().contains(QStringLiteral("playlist")), qPrintable(status->text()));
	/* Under a mouse, "More"'s rows are a menu's: no finger's padding. */
	QMenu *menu = more->findChild<QMenu *>();
	QVERIFY(menu);
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QVERIFY2(menu->styleSheet().isEmpty(), qPrintable(menu->styleSheet()));
	library.set_touch(true);
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QVERIFY(!menu->styleSheet().isEmpty());
}

/*
 * The search as Mixxx's and Engine DJ's are read: a column by its name,
 * a tempo or a year by number or range, a key whole, "quoted words" as
 * they stand, -word without, and a colon in a title still a word.
 */
void embed_test::the_librarys_search_reads_columns_ranges_and_quotes() {
	snurra_library library;
	library.set_view(snurra_library::list_view);
	library.show();
	struct row_t {
		const char *name, *artist, *bpm, *key, *released;
	} rows[] = {
		{ "night drive", "Kavinsky", "122.0", "8A Am", "2010-03-01" },
		{ "drive slow", "Kanye", "128.0", "11A F#m", "2004" },
		{ "Remix: Part 2", "Moby", "64.5", "1A Abm", "1999" },
		{ "untagged", "", "", "", "" },
	};
	std::vector<snurra_library_entry> entries;
	for (const row_t &row : rows) {
		snurra_library_entry one;
		one.name = QStringLiteral("host:") + QLatin1String(row.name);
		one.title = QLatin1String(row.name);
		one.artist = QLatin1String(row.artist);
		entries.push_back(one);
	}
	library.set_entries(QStringLiteral("host"), entries);
	QStandardItemModel *model = library.findChild<QStandardItemModel *>();
	QVERIFY(model);
	/* The columns as the scans fill them: BPM 2, Key 3, Released 6. */
	for (int at = 0; at < model->rowCount(); ++at) {
		const QString title = model->item(at, 0)->text();
		for (const row_t &row : rows)
			if (title == QLatin1String(row.name)) {
				model->item(at, 2)->setText(QLatin1String(row.bpm));
				model->item(at, 3)->setText(QLatin1String(row.key));
				if (*row.key) model->item(at, 3)->setData(snurra_key_parse(QLatin1String(row.key)), Qt::UserRole + 2);
				model->item(at, 6)->setText(QLatin1String(row.released));
			}
	}
	auto found = [&](const char *typed) {
		library.set_search(QString::fromUtf8(typed));
		QStringList names = library.shown();
		for (QString &name : names) name.remove(QStringLiteral("host:"));
		names.sort();
		return names.join(QLatin1Char('|'));
	};
	QCOMPARE(found("drive"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("\"night drive\""), QStringLiteral("night drive"));
	QCOMPARE(found("drive -kanye"), QStringLiteral("night drive"));
	QCOMPARE(found("artist:ka"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("artist:moby"), QStringLiteral("Remix: Part 2"));
	QCOMPARE(found("bpm:122"), QStringLiteral("night drive"));
	QCOMPARE(found("bpm:120-130"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("bpm:130-120"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("bpm:>122"), QStringLiteral("drive slow"));
	QCOMPARE(found("bpm:<=122"), QStringLiteral("Remix: Part 2|night drive"));
	QCOMPARE(found("key:8a"), QStringLiteral("night drive"));
	QCOMPARE(found("key:1A"), QStringLiteral("Remix: Part 2"));   /* not 11A */
	/* What mixes, round the wheel: 12A's are 11A and 1A. */
	QCOMPARE(found("key:~12A"), QStringLiteral("Remix: Part 2|drive slow"));
	QCOMPARE(found("key:~Am"), QStringLiteral("night drive"));
	QCOMPARE(found("released:2000-2010"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("-released:<2005"), QStringLiteral("night drive|untagged"));
	/* No column's name, or no number: words as typed. */
	QCOMPARE(found("remix:"), QStringLiteral("Remix: Part 2"));
	QCOMPARE(found("bpm:fast"), QString());
	/* The energy (#energy, column 21), 1 to 10 as Mixed In Key's: by
	 * number and range, a guess's "?" aside. */
	const char *energies[] = { "night drive", "8", "drive slow", "5", "Remix: Part 2", "2" };
	for (int at = 0; at < model->rowCount(); ++at)
		for (size_t e = 0; e < std::size(energies); e += 2)
			if (model->item(at, 0)->text() == QLatin1String(energies[e])) model->item(at, 21)->setText(QLatin1String(energies[e + 1]));
	QCOMPARE(found("energy:>=7"), QStringLiteral("night drive"));
	QCOMPARE(found("energy:5-8"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("energy:<5"), QStringLiteral("Remix: Part 2"));
	QCOMPARE(found("-energy:>=5"), QStringLiteral("Remix: Part 2|untagged"));
	library.set_search(QString());
	QCOMPARE(library.shown().size(), 4);
}

/*
 * A playlist named "Rock & Roll" is listed as that, in the playlists'
 * menu and in what is done with the one shown (qtkit_plain.h): Qt took
 * the "&" of a menu's entry for the key that chooses it and showed
 * "Rock  Roll", a line under the space.
 */
void embed_test::a_playlist_named_with_an_ampersand_is_shown_as_written() {
	const QString name = QStringLiteral("Rock & Roll %1").arg(QCoreApplication::applicationPid());
	auto clean = qScopeGuard([&] {
		QFile::remove(snurra_library::crate_file(name));
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		back.remove(QStringLiteral("library/folder"));
		back.remove(QStringLiteral("library/before_crate"));
	});
	QTemporaryDir dir;
	{
		QFile out(dir.filePath(QStringLiteral("one.wav")));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	snurra_library library(dir.path());
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 1, 5000);
	QVERIFY(library.add_to_crate(name, { dir.filePath(QStringLiteral("one.wav")) }));
	library.set_folder(snurra_library::crate_file(name), true);
	QTRY_COMPARE(library.crate(), name);
	QPushButton *button = library.findChild<QPushButton *>(QStringLiteral("snurra-crates"));
	QVERIFY(button);
	QMenu *menu = button->findChild<QMenu *>();
	QVERIFY(menu);
	QMetaObject::invokeMethod(menu, "aboutToShow");
	/* What a menu shows of an entry: its text less the key's "&". */
	QAction *listed = nullptr;
	for (QAction *one : menu->actions())
		if (one->isCheckable() && one->isChecked()) listed = one;
	QVERIFY(listed);
	QCOMPARE(listed->iconText(), name);
	QAction *rename = menu->findChild<QAction *>(QStringLiteral("snurra-rename-playlist"));
	QVERIFY(rename);
	QVERIFY2(rename->iconText().contains(name), qPrintable(rename->iconText()));
}

/*
 * A search kept by name (library.h, smart playlists): listed with the
 * playlists and not among the lists tunes are added to, shown over the
 * library's folder with its words, a tune come into the folder since
 * found in it, what is typed narrowing it, kept for the next start,
 * renamed and removed as a playlist is -- and one name for one list.
 */
void embed_test::a_search_kept_as_a_smart_playlist_finds_its_tunes_again() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QString name = QStringLiteral("snurra-test-smart-%1").arg(QCoreApplication::applicationPid());
	const QString renamed = name + QStringLiteral(" deep");
	auto clean = qScopeGuard([&] {
		for (const QString &one : { name, renamed }) {
			QFile::remove(snurra_library::smart_file(one));
			QFile::remove(snurra_library::crate_file(one));
		}
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		back.remove(QStringLiteral("library/folder"));
		back.remove(QStringLiteral("library/before_crate"));
		back.remove(QStringLiteral("library/view"));
	});
	QTemporaryDir dir;
	auto put = [&](const QString &file) {
		QFile out(dir.filePath(file));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	};
	for (const char *file : { "deep one.wav", "deep two.wav", "pop.wav" }) put(QLatin1String(file));
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 5000);
	QVERIFY(!library.keep_search(name, QString()));   /* nothing searched */
	QVERIFY(!library.keep_search(QStringLiteral("../out"), QStringLiteral("deep")));
	QVERIFY(library.keep_search(name, QStringLiteral("deep -bpm:>300")));
	QVERIFY(QFileInfo(snurra_library::smart_file(name)).isFile());
	QCOMPARE(snurra_library::smart_search(name), QStringLiteral("deep -bpm:>300"));
	QVERIFY(snurra_library::smart_playlists().contains(name));
	QVERIFY(!snurra_library::crates().contains(name));   /* tunes are not added to it */
	QVERIFY(!library.add_to_crate(name, { dir.filePath(QStringLiteral("pop.wav")) }));

	library.set_folder(snurra_library::smart_file(name), true);
	QCOMPARE(library.smart(), name);
	QCOMPARE(library.folder(), QDir(dir.path()).absolutePath());
	QTRY_COMPARE(library.shown().size(), 2);
	QLabel *status = library.findChild<QLabel *>(QStringLiteral("snurra-library-status"));
	QTRY_VERIFY2(status->text().contains(QStringLiteral("smart playlist ") + name), qPrintable(status->text()));
	/* Listed with the playlists, ticked; renamed and removed from there. */
	QPushButton *button = library.findChild<QPushButton *>(QStringLiteral("snurra-crates"));
	QMenu *menu = button->findChild<QMenu *>();
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QAction *line = menu->findChild<QAction *>(QStringLiteral("snurra-smart-") + name);
	QVERIFY(line && line->isChecked());
	QVERIFY(menu->findChild<QAction *>(QStringLiteral("snurra-rename-playlist")));
	QVERIFY(menu->findChild<QAction *>(QStringLiteral("snurra-remove-playlist")));

	/* A tune come into the folder is in it, found as the folder is. */
	put(QStringLiteral("deep three.wav"));
	QTRY_VERIFY_WITH_TIMEOUT((library.look_again(), library.shown().size() == 3), 10000);
	/* What is typed narrows it further. */
	library.set_search(QStringLiteral("two"));
	QCOMPARE(library.shown(), QStringList{ dir.filePath(QStringLiteral("deep two.wav")) });
	library.set_search(QString());

	/* Started again, in it. */
	{
		snurra_library again;
		again.set_view(snurra_library::list_view);
		QCOMPARE(again.smart(), name);
		QTRY_VERIFY_WITH_TIMEOUT(!again.loading() && again.shown().size() == 3, 5000);
	}
	/* Renamed: the new name's, shown still and started in; a name taken
	 * by a playlist refused. */
	QVERIFY(library.add_to_crate(renamed, {}));
	QVERIFY(!library.rename_playlist(name, renamed));
	QVERIFY(!library.keep_search(renamed, QStringLiteral("deep")));
	QVERIFY(library.remove_playlist(renamed));
	QVERIFY(!QFileInfo(snurra_library::crate_file(renamed)).exists());
	QVERIFY(library.rename_playlist(name, renamed));
	QVERIFY(!QFileInfo(snurra_library::smart_file(name)).exists());
	QCOMPARE(library.smart(), renamed);
	QCOMPARE(settings.value(QStringLiteral("library/folder")).toString(), snurra_library::smart_file(renamed));
	QTRY_COMPARE(library.shown().size(), 3);
	/* Back out of it, to the whole folder. */
	QVERIFY(library.go_back());
	QVERIFY(library.smart().isEmpty());
	QTRY_COMPARE(library.shown().size(), 4);
	library.set_folder(snurra_library::smart_file(renamed));
	QTRY_COMPARE(library.shown().size(), 3);
	/* Removed while shown: the folder again. */
	QVERIFY(library.remove_playlist(renamed));
	QVERIFY(!snurra_library::smart_playlists().contains(renamed));
	QVERIFY(library.smart().isEmpty());
	QTRY_COMPARE(library.shown().size(), 4);
}

/*
 * "Do I have these?" (library.h, #song-list): a CSV read, each song looked
 * for by name in the folder, the answers shown; the playlist made has
 * those here, in the list's order, and one ticked by hand; the others are
 * copied as text.
 */
void embed_test::a_list_of_songs_becomes_a_playlist_of_those_here() {
	const QString name = QStringLiteral("found %1").arg(QCoreApplication::applicationPid());
	auto clean = qScopeGuard([&] {
		QFile::remove(snurra_library::crate_file(name));
		QFile::remove(snurra_library::crate_file(name + QStringLiteral(" 2")));
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		back.remove(QStringLiteral("library/folder"));
		back.remove(QStringLiteral("library/before_crate"));
	});
	QTemporaryDir dir, lists;
	for (const char *file : { "Velvet Harbour - Low Tide (Extended Mix).wav", "Orrin Vale - Paper Moons (Tessa Quill Remix).wav", "Brass Lantern - Undertow.wav" }) {
		QFile out(dir.filePath(QLatin1String(file)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	const QString list = lists.filePath(name + QStringLiteral(".csv"));
	{
		QFile out(list);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write("Index,Title,Artist\n1,Undertow,Brass Lantern\n2,\"Paper Moons\",Orrin Vale\n3,Nowhere Near,Brass Lantern\n4,Low Tide (Radio Edit),Velvet Harbour\n");
	}
	snurra_library library(dir.path());
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 5000);
	/* A file with no songs is said to have none, and nothing opens. */
	const QString none = lists.filePath(QStringLiteral("none.txt"));
	{
		QFile out(none);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write("a letter to nobody\n");
	}
	QVERIFY(!library.look_for_songs(none));

	auto open_list = [&]() -> snurra_song_list * {
		if (!library.look_for_songs(list)) return nullptr;
		for (int i = 0; i < 200; ++i) {
			for (snurra_song_list *one : library.findChildren<snurra_song_list *>())
				if (one->isVisible()) return one;
			QTest::qWait(25);
		}
		return nullptr;
	};
	QPointer<snurra_song_list> shown = open_list();
	QVERIFY(shown);
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) shown->grab().save(qEnvironmentVariable("SNURRA_SHOTS") + QStringLiteral("/song-list.png"));
	const QString tide = dir.filePath(QStringLiteral("Velvet Harbour - Low Tide (Extended Mix).wav")), undertow = dir.filePath(QStringLiteral("Brass Lantern - Undertow.wav"));
	const QString remix = dir.filePath(QStringLiteral("Orrin Vale - Paper Moons (Tessa Quill Remix).wav"));
	QCOMPARE(shown->ticked(), QStringList({ undertow, tide }));
	QCOMPARE(shown->others(), QStringLiteral("Orrin Vale - Paper Moons\nBrass Lantern - Nowhere Near"));
	/* The remix will do. */
	QTableWidget *table = shown->findChild<QTableWidget *>();
	QVERIFY(table);
	QVERIFY(!(table->item(2, 0)->flags() & Qt::ItemIsUserCheckable));
	table->item(1, 0)->setCheckState(Qt::Checked);
	shown->findChild<QPushButton *>(QStringLiteral("snurra-song-list-make"))->click();
	QTRY_COMPARE(library.crate(), name);
	QCOMPARE(snurra_playlist(snurra_library::crate_file(name), 100), QStringList({ undertow, remix, tide }));
	QTRY_VERIFY(!shown);

	/* Asked with a playlist shown: the folder is looked in, not the
	 * playlist, and the next playlist is one of its own. */
	QVERIFY(library.remove_from_crate(name, { undertow }));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 5000);
	shown = open_list();
	QVERIFY(shown);
	QCOMPARE(shown->ticked(), QStringList({ undertow, tide }));
	shown->findChild<QPushButton *>(QStringLiteral("snurra-song-list-make"))->click();
	QTRY_COMPARE(library.crate(), name + QStringLiteral(" 2"));
	QCOMPARE(snurra_playlist(snurra_library::crate_file(name), 100), QStringList({ remix, tide }));
}

/*
 * Plays, last played and added (library.h, marks.h): a tune counted as
 * played is one more of its plays, a mark by hand is not; the three are
 * columns hidden until asked for, sorted by their numbers -- never played
 * after those played -- and searched by: plays:>1, played:<1d, -played,
 * added:<1d, added by its year.
 */
void embed_test::the_library_counts_plays_and_says_when_played_and_added() {
	QTemporaryDir dir;
	for (const char *file : { "often.wav", "once.wav", "never.wav" }) {
		QFile out(dir.filePath(QLatin1String(file)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	const QString often = dir.filePath(QStringLiteral("often.wav")), once = dir.filePath(QStringLiteral("once.wav"));
	auto clean = qScopeGuard([&] {
		for (const QString &path : { often, once }) {
			snurra_clear_mark(path, QStringLiteral("played"));
			snurra_clear_mark(path, QStringLiteral("plays"));
		}
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/fields"));
	});
	snurra_mark_played(often);
	snurra_mark_played(often);
	snurra_mark_played(often);
	snurra_mark_played(once);
	QCOMPARE(snurra_plays_of(snurra_marks_of(often)), 3);
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 5000);
	/* By hand: played, not one more play. */
	library.mark_played({ once }, true);
	QCOMPARE(snurra_plays_of(snurra_marks_of(once)), 1);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	enum { PLAYS = 11, PLAYED = 12, ADDED = 13 };
	QCOMPARE(model->headerData(PLAYS, Qt::Horizontal).toString(), QStringLiteral("Plays"));
	QCOMPARE(model->headerData(PLAYED, Qt::Horizontal).toString(), QStringLiteral("Last played"));
	QCOMPARE(model->headerData(ADDED, Qt::Horizontal).toString(), QStringLiteral("Added"));
	for (int column : { PLAYS, PLAYED, ADDED }) QVERIFY(view->header()->isSectionHidden(column));
	auto cell = [&](const QString &path, int column) {
		for (int row = 0; row < model->rowCount(); ++row)
			if (model->index(row, 0).data(Qt::UserRole + 1).toString() == path) return model->index(row, column).data().toString();
		return QStringLiteral("(not listed)");
	};
	QCOMPARE(cell(often, PLAYS), QStringLiteral("3"));
	QCOMPARE(cell(once, PLAYS), QStringLiteral("1"));
	QCOMPARE(cell(dir.filePath(QStringLiteral("never.wav")), PLAYS), QString());
	QVERIFY(!cell(often, PLAYED).isEmpty());
	QVERIFY(cell(dir.filePath(QStringLiteral("never.wav")), PLAYED).isEmpty());
	QTRY_VERIFY(!cell(often, ADDED).isEmpty());
	auto names = [&] {
		QStringList all = library.shown();
		for (QString &one : all) one = QFileInfo(one).completeBaseName();
		return all.join(QLatin1Char('|'));
	};
	/* Sorted by plays, most first; never played last either way. */
	view->sortByColumn(PLAYS, Qt::DescendingOrder);
	QCOMPARE(names(), QStringLiteral("often|once|never"));
	view->sortByColumn(PLAYS, Qt::AscendingOrder);
	QCOMPARE(names(), QStringLiteral("once|often|never"));
	view->sortByColumn(0, Qt::AscendingOrder);
	auto found = [&](const char *typed) {
		library.set_search(QString::fromUtf8(typed));
		QStringList all = library.shown();
		for (QString &one : all) one = QFileInfo(one).completeBaseName();
		all.sort();
		return all.join(QLatin1Char('|'));
	};
	QCOMPARE(found("plays:>1"), QStringLiteral("often"));
	QCOMPARE(found("plays:0"), QStringLiteral("never"));
	QCOMPARE(found("plays:1-5"), QStringLiteral("often|once"));
	QCOMPARE(found("played:<1d"), QStringLiteral("often|once"));
	QCOMPARE(found("played:>1d"), QString());
	QCOMPARE(found("-played:<30d"), QStringLiteral("never"));
	const QString today = QDate::currentDate().toString(Qt::ISODate);
	QCOMPARE(found(qPrintable(QStringLiteral("played:") + today)), QStringLiteral("often|once"));
	QCOMPARE(found("added:<1d"), QStringLiteral("never|often|once"));
	QCOMPARE(found("added:>2w"), QString());
	QCOMPARE(found(qPrintable(QStringLiteral("added:>=") + today.left(4))), QStringLiteral("never|often|once"));
	QCOMPARE(found("added:<2000"), QString());
	QCOMPARE(found("added:soon"), QString());   /* no moment: a word, found nowhere */
	library.set_search(QString());
}

/*
 * A person's stars and colour tag for a tune (library.h, beside.h): set by
 * hand and by the keys, shown in their columns and the colour before the
 * name, written beside the tunes and not into them, found again by a list
 * opened anew, sorted and searched by -- rating:>=4, colour:red, -colour.
 */
void embed_test::a_tunes_stars_and_colour_are_kept_beside_it_and_searched_by() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	auto clean = qScopeGuard([beside] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
	});
	QTemporaryDir dir;
	for (const char *file : { "a.wav", "b.wav", "c.wav" }) {
		QFile out(dir.filePath(QLatin1String(file)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	const QString a = dir.filePath(QStringLiteral("a.wav")), b = dir.filePath(QStringLiteral("b.wav")), c = dir.filePath(QStringLiteral("c.wav"));
	const QByteArray before = [&a] {
		QFile file(a);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	}();
	enum { RATING = 14, COLOUR = 15 };
	auto cell = [](snurra_library &library, const QString &path, int column, int role = Qt::DisplayRole) {
		QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
		for (int row = 0; row < model->rowCount(); ++row)
			if (model->index(row, 0).data(Qt::UserRole + 1).toString() == path) return model->index(row, column).data(role);
		return QVariant();
	};
	auto sign = [&](snurra_library &library, const QString &path) { return cell(library, path, 0, Qt::DecorationRole).value<QPixmap>().toImage(); };
	{
		snurra_library library(dir.path());
		library.set_view(snurra_library::list_view);
		library.resize(1200, 500);
		library.show();
		QVERIFY(QTest::qWaitForWindowExposed(&library));
		QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 5000);
		QTreeView *view = library.findChild<QTreeView *>();
		QCOMPARE(view->model()->headerData(RATING, Qt::Horizontal).toString(), QStringLiteral("Rating"));
		QCOMPARE(view->model()->headerData(COLOUR, Qt::Horizontal).toString(), QStringLiteral("Colour"));
		QVERIFY(!view->header()->isSectionHidden(RATING));   /* where there is room */
		QVERIFY(view->header()->isSectionHidden(COLOUR));    /* before the name already */
		const QImage plain = sign(library, a);
		library.set_rating({ a }, 4);
		library.set_colour({ a, b }, QStringLiteral("red"));
		QCOMPARE(cell(library, a, RATING).toString(), QString(4, QChar(0x2605)) + QChar(0x2606));
		QVERIFY(cell(library, c, RATING).toString().isEmpty());
		QCOMPARE(cell(library, a, COLOUR).toString(), QStringLiteral("Red"));
		QVERIFY(sign(library, a) != plain);
		QVERIFY(sign(library, c) == plain);
		QCOMPARE(snurra_read_rating_beside(a), 4);
		QCOMPARE(snurra_read_colour_beside(b), QStringLiteral("red"));
		QVERIFY(QFileInfo(dir.filePath(QLatin1String(SNURRA_BESIDE_NAME))).isFile());
		/* By the keys, on the tune chosen. */
		library.activateWindow();
		QVERIFY(QTest::qWaitForWindowActive(&library));
		view->setFocus();
		library.show_tune(c);
		QCOMPARE(library.chosen(), QStringList{ c });
		QTest::keyClick(view, Qt::Key_2, Qt::AltModifier);
		QTRY_COMPARE(snurra_read_rating_beside(c), 2);
		QTest::keyClick(view, Qt::Key_7, Qt::ControlModifier | Qt::AltModifier);
		QTRY_COMPARE(snurra_read_colour_beside(c), QStringLiteral("blue"));
		QTest::keyClick(view, Qt::Key_0, Qt::ControlModifier | Qt::AltModifier);
		QTRY_VERIFY(snurra_read_colour_beside(c).isEmpty());
		auto found = [&](const char *typed) {
			library.set_search(QString::fromUtf8(typed));
			QStringList all = library.shown();
			for (QString &one : all) one = QFileInfo(one).completeBaseName();
			all.sort();
			return all.join(QLatin1Char('|'));
		};
		QCOMPARE(found("rating:>=4"), QStringLiteral("a"));
		QCOMPARE(found("rating:1-3"), QStringLiteral("c"));
		QCOMPARE(found("rating:0"), QStringLiteral("b"));
		QCOMPARE(found("colour:red"), QStringLiteral("a|b"));
		QCOMPARE(found("color:Red"), QStringLiteral("a|b"));
		QCOMPARE(found("-colour:red"), QStringLiteral("c"));
		library.set_search(QString());
		view->sortByColumn(RATING, Qt::DescendingOrder);
		QStringList order = library.shown();
		for (QString &one : order) one = QFileInfo(one).completeBaseName();
		QCOMPARE(order.join(QLatin1Char('|')), QStringLiteral("a|c|b"));
	}
	{
		snurra_library again(dir.path());
		again.set_view(snurra_library::list_view);
		again.show();
		QTRY_VERIFY_WITH_TIMEOUT(!again.loading() && again.shown().size() == 3, 5000);
		QTRY_COMPARE(cell(again, a, RATING).toString(), QString(4, QChar(0x2605)) + QChar(0x2606));
		QCOMPARE(cell(again, b, COLOUR).toString(), QStringLiteral("Red"));
		/* Taken away: gone from beside them too. */
		again.set_rating({ a }, 0);
		again.set_colour({ a, b }, QString());
		QVERIFY(cell(again, a, RATING).toString().isEmpty());
		QCOMPARE(snurra_read_rating_beside(a), 0);
		QVERIFY(snurra_read_colour_beside(b).isEmpty());
	}
	QFile file(a);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), before);
}

/*
 * A smart playlist of what is known of the tunes rather than their names
 * (library.h): started in, its rows come before their stars, and must be
 * found again as those come -- it said 0 of 6 -- and a play counted
 * while it is shown brings a tune into "played:<1d". Its words above the
 * list.
 */
void embed_test::a_smart_playlist_started_in_waits_for_its_tunes_tags() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	const QString starred = QStringLiteral("snurra-test-starred-%1").arg(QCoreApplication::applicationPid());
	const QString lately = QStringLiteral("snurra-test-lately-%1").arg(QCoreApplication::applicationPid());
	QTemporaryDir dir;
	const QString a = dir.filePath(QStringLiteral("a.wav")), b = dir.filePath(QStringLiteral("b.wav"));
	auto clean = qScopeGuard([&] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
		back.remove(QStringLiteral("library/folder"));
		back.remove(QStringLiteral("library/before_crate"));
		for (const QString &one : { starred, lately }) QFile::remove(snurra_library::smart_file(one));
		for (const QString &path : { a, b }) {
			snurra_clear_mark(path, QStringLiteral("played"));
			snurra_clear_mark(path, QStringLiteral("plays"));
		}
	});
	for (const QString &path : { a, b }) {
		QFile out(path);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	{
		snurra_library library(dir.path());
		library.set_view(snurra_library::list_view);
		library.show();
		QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 5000);
		library.set_rating({ a }, 4);
		QVERIFY(library.keep_search(starred, QStringLiteral("rating:>=3")));
		QVERIFY(library.keep_search(lately, QStringLiteral("played:<1d")));
		library.set_folder(snurra_library::smart_file(starred), true);
		QTRY_COMPARE(library.shown(), QStringList{ a });
		QLabel *where = library.findChild<QLabel *>(QStringLiteral("snurra-folder-where"));
		QVERIFY2(where->text().contains(QStringLiteral("rating:>=3")), qPrintable(where->text()));
	}
	{
		snurra_library again;
		again.set_view(snurra_library::list_view);
		again.show();
		QCOMPARE(again.smart(), starred);
		QTRY_VERIFY_WITH_TIMEOUT(!again.loading(), 5000);
		QTRY_COMPARE(again.shown(), QStringList{ a });
		/* Its way up, and its words, from the start. */
		QWidget *bar = again.findChild<QWidget *>(QStringLiteral("snurra-folder-bar"));
		QVERIFY(bar && bar->isVisible());
		QVERIFY(again.findChild<QLabel *>(QStringLiteral("snurra-folder-where"))->text().contains(QStringLiteral("rating:>=3")));
		again.set_folder(snurra_library::smart_file(lately));
		QTRY_VERIFY(again.shown().isEmpty());
		snurra_mark_played(b);
		again.show_marks();
		QCOMPARE(again.shown(), QStringList{ b });
	}
}

/*
 * The related tunes (#related-pane), rekordbox's Related Tracks: under
 * the list, those listed that mix with the one chosen -- a key round the
 * wheel, a tempo within 6 % or its half or double -- nearest first by
 * tempo, key, genre and year; with none chosen, the deck heard. Shown
 * for a mouse and hidden for a finger until chosen, and the choice kept
 * only once made.
 */
void embed_test::the_library_lists_the_tunes_that_mix_with_the_one_chosen() {
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/related"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/related")); });
	snurra_library library;
	library.set_view(snurra_library::list_view);
	library.resize(900, 600);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	struct row_t {
		const char *name, *bpm, *key, *genre, *released;
	} rows[] = {
		{ "anchor", "124.0", "8A Am", "House", "2010" },
		{ "same key near", "125.0", "8A Am", "House", "2011" },
		{ "next key", "122.0", "9A Em", "House", "2009" },
		{ "half time", "62.5", "8A Am", "Dub", "2015" },
		{ "relative", "126.0", "8B C", "Pop", "1990" },
		{ "wrong key", "124.0", "3A Bbm", "House", "2010" },
		{ "too fast", "140.0", "8A Am", "House", "2010" },
		{ "no tempo", "", "8A Am", "House", "2010" },
	};
	std::vector<snurra_library_entry> entries;
	for (const row_t &row : rows) {
		snurra_library_entry one;
		one.name = QStringLiteral("host:") + QLatin1String(row.name);
		one.title = QLatin1String(row.name);
		entries.push_back(one);
	}
	library.set_entries(QStringLiteral("host"), entries);
	QStandardItemModel *model = library.findChild<QStandardItemModel *>();
	QVERIFY(model);
	/* As the scans and tags fill them: BPM 2, Key 3, Released 6, Genre 8. */
	for (int at = 0; at < model->rowCount(); ++at)
		for (const row_t &row : rows)
			if (model->item(at, 0)->text() == QLatin1String(row.name)) {
				model->item(at, 2)->setText(QLatin1String(row.bpm));
				model->item(at, 3)->setText(QLatin1String(row.key));
				model->item(at, 3)->setData(snurra_key_parse(QLatin1String(row.key)), Qt::UserRole + 2);
				model->item(at, 6)->setText(QLatin1String(row.released));
				model->item(at, 8)->setText(QLatin1String(row.genre));
			}
	QWidget *pane = library.findChild<QWidget *>(QStringLiteral("snurra-library-related"));
	QLabel *title = library.findChild<QLabel *>(QStringLiteral("snurra-related-title"));
	QTableWidget *list = library.findChild<QTableWidget *>(QStringLiteral("snurra-related-list"));
	QVERIFY(pane && title && list);
	/* For a mouse, shown, and nothing written for it. */
	QVERIFY(library.related_visible() && pane->isVisible());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("library/related")));
	QTRY_VERIFY2(title->text().contains(QLatin1String("Choose a tune")), qPrintable(title->text()));
	QVERIFY(library.related().isEmpty());
	/* The list's own first QTreeView still the list, not the pane. */
	QCOMPARE(static_cast<QWidget *>(library.findChild<QTreeView *>()), library.list());

	/* A tune chosen: what mixes with it, nearest first. */
	QVERIFY(library.show_tune(QStringLiteral("host:anchor")));
	const QStringList expected{ QStringLiteral("host:same key near"), QStringLiteral("host:half time"), QStringLiteral("host:next key"), QStringLiteral("host:relative") };
	QTRY_COMPARE(library.related(), expected);
	QCOMPARE(library.related_to(), QStringLiteral("host:anchor"));
	QVERIFY2(title->text().contains(QLatin1String("anchor")) && title->text().contains(QLatin1String("124.0 BPM")), qPrintable(title->text()));
	QVERIFY2(list->item(1, 0)->toolTip().contains(QLatin1String("double")), qPrintable(list->item(1, 0)->toolTip()));
	QCOMPARE(library.related_words(), QStringLiteral("key:~8A bpm:116.5-131.5"));
	/* Their energy known (#energy, column 21), in place of how catchy:
	 * the half-time tune's 2 against the anchor's 8 puts it after the
	 * next key's, which has as much as the anchor. */
	for (int at = 0; at < model->rowCount(); ++at)
		model->item(at, 21)->setText(model->item(at, 0)->text() == QLatin1String("half time") ? QStringLiteral("2") : QStringLiteral("8"));
	const QStringList by_energy{ QStringLiteral("host:same key near"), QStringLiteral("host:next key"), QStringLiteral("host:half time"), QStringLiteral("host:relative") };
	QTRY_COMPARE(library.related(), by_energy);
	QVERIFY2(list->item(0, 0)->toolTip().contains(QLatin1String("energy 8")), qPrintable(list->item(0, 0)->toolTip()));
	for (int at = 0; at < model->rowCount(); ++at) model->item(at, 21)->setText(QString());
	QTRY_COMPARE(library.related(), expected);
	/* Double-clicked, asked to play as the list's are. */
	QSignalSpy asked(&library, &snurra_library::play_requested);
	const QRect first = list->visualRect(list->model()->index(0, 0));
	QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, first.center());
	QTest::mouseDClick(list->viewport(), Qt::LeftButton, {}, first.center());
	QCOMPARE(asked.size(), 1);
	QCOMPARE(asked.first().first().toString(), QStringLiteral("host:same key near"));
	/* And dragged as the list's are: the snurra files type. */
	{
		std::unique_ptr<QMimeData> mime(snurra_library::mime_for({ library.related().first() }));
		QCOMPARE(snurra_dropped(mime.get()), QStringList{ QStringLiteral("host:same key near") });
	}

	/* None chosen: the deck heard's, 3A at 124. */
	library.list()->setFocus();
	static_cast<QTreeView *>(library.list())->selectionModel()->clear();
	QVERIFY(library.current().isEmpty());
	library.set_match(snurra_key_parse(QStringLiteral("3A")), 124, QStringLiteral("Deck A"));
	QTRY_COMPARE(library.related(), QStringList{ QStringLiteral("host:wrong key") });
	QCOMPARE(library.related_to(), QStringLiteral("Deck A"));
	QVERIFY2(title->text().contains(QLatin1String("Deck A")), qPrintable(title->text()));
	/* Its words are the search's: the same one found. */
	library.set_search(library.related_words());
	QCOMPARE(library.shown(), QStringList{ QStringLiteral("host:wrong key") });
	library.set_search(QString());

	/* Hidden for a finger while followed; shown once chosen, from "More". */
	library.set_touch(true);
	QVERIFY(!library.related_visible() && !pane->isVisible());
	QPushButton *more = library.findChild<QPushButton *>(QStringLiteral("snurra-library-more"));
	QVERIFY(more && more->isVisible());
	emit more->menu()->aboutToShow();
	QAction *followed = more->menu()->findChild<QAction *>(QStringLiteral("snurra-related-default"));
	QVERIFY(followed && followed->isChecked() && followed->text().contains(QLatin1String("hidden")));
	more->menu()->findChild<QAction *>(QStringLiteral("snurra-related-shown"))->trigger();
	QVERIFY(pane->isVisible());
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("library/related")).toString(), QStringLiteral("shown"));
	library.set_touch(false);
	library.set_related_choice(snurra_library::related_off);
	QVERIFY(!pane->isVisible());
	{
		snurra_library next;
		QCOMPARE(next.related_choice(), snurra_library::related_off);
	}
	/* Back to following: nothing kept, and shown for the mouse. */
	library.set_related_choice(snurra_library::related_follow);
	QVERIFY(pane->isVisible());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("library/related")));
}

/*
 * The preparation list (library.h, #prepare-list): Ctrl+P on the tunes
 * chosen, and "Prepare" on their right-click, put them at its end in the
 * order put in; shown from the Playlists menu as a playlist, those
 * played stay, marked, until "Take out those played" takes them, the
 * rest in their order.
 */
void embed_test::the_preparation_list_is_filled_by_a_key_and_keeps_its_order() {
	const QString file = snurra_library::crate_file(snurra_library::prepare_crate());
	QByteArray had;
	const bool there = QFileInfo(file).isFile();
	if (there) {
		QFile in(file);
		QVERIFY(in.open(QIODevice::ReadOnly));
		had = in.readAll();
		in.close();
		QFile::remove(file);
	}
	QTemporaryDir dir;
	for (const char *one : { "a.wav", "b.wav", "c.wav", "d.wav" }) {
		QFile out(dir.filePath(QLatin1String(one)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	auto at = [&](const char *one) { return dir.filePath(QLatin1String(one)); };
	auto clean = qScopeGuard([&] {
		for (const char *one : { "a.wav", "b.wav", "c.wav", "d.wav" }) snurra_clear_mark(at(one), QStringLiteral("played"));
		QFile::remove(file);
		if (there) {
			QFile out(file);
			if (out.open(QIODevice::WriteOnly)) out.write(had);
		}
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/folder"));
	});
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 4, 5000);
	QTreeView *view = library.findChild<QTreeView *>();
	library.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&library));
	view->setFocus();
	/* By the key: c, then a -- in the order put in, not the list's. */
	library.show_tune(at("c.wav"));
	QTest::keyClick(view, Qt::Key_P, Qt::ControlModifier);
	library.show_tune(at("a.wav"));
	QTest::keyClick(view, Qt::Key_P, Qt::ControlModifier);
	QCOMPARE(snurra_playlist(file, 100), QStringList({ at("c.wav"), at("a.wav") }));
	/* Put in again: left where it is. */
	QTest::keyClick(view, Qt::Key_P, Qt::ControlModifier);
	QCOMPARE(snurra_playlist(file, 100).size(), 2);
	/* By the right-click: d, ticked there once in. */
	auto right_click = [&](const QString &path, const std::function<void(QMenu *)> &does) {
		library.show_tune(path);
		bool seen = false;
		QTimer::singleShot(100, [&] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu) return;
			seen = true;
			does(menu);
			menu->close();
		});
		emit view->customContextMenuRequested(view->visualRect(view->currentIndex()).center());
		QTRY_VERIFY(seen);
	};
	right_click(at("d.wav"), [](QMenu *menu) {
		QAction *line = menu->findChild<QAction *>(QStringLiteral("snurra-prepare"));
		QVERIFY(line && !line->isChecked());
		line->trigger();
	});
	QCOMPARE(snurra_playlist(file, 100), QStringList({ at("c.wav"), at("a.wav"), at("d.wav") }));
	right_click(at("a.wav"), [](QMenu *menu) {
		QAction *line = menu->findChild<QAction *>(QStringLiteral("snurra-prepare"));
		QVERIFY(line && line->isChecked());
	});
	/* Shown from the Playlists menu, first there with its count, in its
	 * order. */
	QPushButton *button = library.findChild<QPushButton *>(QStringLiteral("snurra-crates"));
	QMenu *menu = button->findChild<QMenu *>();
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QAction *line = menu->findChild<QAction *>(QStringLiteral("snurra-prepare-line"));
	QVERIFY(line);
	QCOMPARE(menu->actions().value(0), line);
	QCOMPARE(line->text(), QStringLiteral("Prepare (3)"));
	QVERIFY(!menu->findChild<QAction *>(QStringLiteral("snurra-take-out-played")));
	line->trigger();
	QCOMPARE(library.crate(), snurra_library::prepare_crate());
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 5000);
	QCOMPARE(library.shown(), QStringList({ at("c.wav"), at("a.wav"), at("d.wav") }));
	/* One played: still there, marked; then taken out with the others'
	 * order kept. */
	snurra_mark_played(at("a.wav"));
	library.show_marks();
	QCOMPARE(library.shown().size(), 3);
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QAction *out = menu->findChild<QAction *>(QStringLiteral("snurra-take-out-played"));
	QVERIFY(out && out->isEnabled());
	out->trigger();
	QCOMPARE(snurra_playlist(file, 100), QStringList({ at("c.wav"), at("d.wav") }));
	QTRY_COMPARE(library.shown(), QStringList({ at("c.wav"), at("d.wav") }));
}

/*
 * Comment, label, remixer, bitrate and type (library.h, source.h): read
 * from the tags as album is -- an ID3 chunk in a WAV here, COMM, TPUB and
 * TPE4 -- the type from the file's name; hidden until asked for, searched
 * by comment:, label:, remixer:, bitrate:>256, type:wav, and the first
 * three by a word anywhere.
 */
void embed_test::the_library_reads_comment_label_remixer_bitrate_and_type() {
	/* An ID3v2.4 tag, frames of UTF-8 text, as a WAV's "id3 " chunk. */
	auto tagged = [](const QByteArray &comment, const QByteArray &label, const QByteArray &remixer, quint32 rate) {
		auto synchsafe = [](quint32 n) {
			QByteArray out(4, '\0');
			for (int i = 0; i < 4; ++i) out[3 - i] = char((n >> (7 * i)) & 0x7f);
			return out;
		};
		auto frame = [&](const char *id, const QByteArray &body) { return QByteArray(id) + synchsafe(quint32(body.size())) + QByteArray(2, '\0') + body; };
		QByteArray frames = frame("COMM", QByteArray("\x03" "eng", 4) + QByteArray(1, '\0') + comment) + frame("TPUB", QByteArray(1, '\x03') + label)
		                    + frame("TPE4", QByteArray(1, '\x03') + remixer);
		const QByteArray id3 = QByteArray("ID3\x04\x00\x00", 6) + synchsafe(quint32(frames.size())) + frames;
		QByteArray wav = make_wav(4800);
		/* The sound's rate and its bytes a second, 16 bits and two
		 * channels: 48000 is 1536 kbit/s, 8000 256. */
		const quint32 bytes = rate * 4;
		std::memcpy(wav.data() + 24, &rate, 4);
		std::memcpy(wav.data() + 28, &bytes, 4);
		const quint32 size = quint32(id3.size());
		wav += "id3 ";
		wav.append(reinterpret_cast<const char *>(&size), 4);
		wav += id3;
		if (id3.size() % 2) wav += '\0';
		const quint32 riff = quint32(wav.size() - 8);
		std::memcpy(wav.data() + 4, &riff, 4);
		return wav;
	};
	QTemporaryDir dir;
	const struct {
		const char *file, *comment, *label, *remixer;
		quint32 rate;
	} tunes[] = {
		{ "one.wav", "Peak time, big room", "Warp", "Aphex Twin", 48000 },
		{ "two.wav", "Warm up", "Ninja Tune", "Bonobo", 8000 },
		{ "three.wav", "", "", "", 48000 },
	};
	for (const auto &tune : tunes) {
		QFile out(dir.filePath(QLatin1String(tune.file)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(*tune.comment ? tagged(tune.comment, tune.label, tune.remixer, tune.rate) : make_wav(4800));
	}
	const snurra_tags read = snurra_read_tags(dir.filePath(QStringLiteral("one.wav")));
	QCOMPARE(read.comment, QStringLiteral("Peak time, big room"));
	QCOMPARE(read.label, QStringLiteral("Warp"));
	QCOMPARE(read.remixer, QStringLiteral("Aphex Twin"));
	QCOMPARE(read.bitrate_kbps, 1536);
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(1000, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 5000);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	enum { COMMENT = 16, LABEL = 17, REMIXER = 18, BITRATE = 19, TYPE = 20 };
	const QStringList heads{ QStringLiteral("Comment"), QStringLiteral("Label"), QStringLiteral("Remixer"), QStringLiteral("Bitrate"), QStringLiteral("Type") };
	for (int column = COMMENT; column <= TYPE; ++column) {
		QCOMPARE(model->headerData(column, Qt::Horizontal).toString(), heads.at(column - COMMENT));
		QVERIFY(view->header()->isSectionHidden(column));
	}
	auto cell = [&](const char *file, int column) {
		const QString path = dir.filePath(QLatin1String(file));
		for (int row = 0; row < model->rowCount(); ++row)
			if (model->index(row, 0).data(Qt::UserRole + 1).toString() == path) return model->index(row, column).data().toString();
		return QStringLiteral("(not listed)");
	};
	QTRY_COMPARE(cell("two.wav", LABEL), QStringLiteral("Ninja Tune"));
	QCOMPARE(cell("one.wav", COMMENT), QStringLiteral("Peak time, big room"));
	QCOMPARE(cell("one.wav", REMIXER), QStringLiteral("Aphex Twin"));
	QCOMPARE(cell("two.wav", BITRATE), QStringLiteral("256"));
	QCOMPARE(cell("three.wav", TYPE), QStringLiteral("WAV"));
	auto found = [&](const char *typed) {
		library.set_search(QString::fromUtf8(typed));
		QStringList all = library.shown();
		for (QString &one : all) one = QFileInfo(one).completeBaseName();
		all.sort();
		return all.join(QLatin1Char('|'));
	};
	QCOMPARE(found("label:warp"), QStringLiteral("one"));
	QCOMPARE(found("remixer:bonobo"), QStringLiteral("two"));
	QCOMPARE(found("comment:\"warm up\""), QStringLiteral("two"));
	QCOMPARE(found("ninja"), QStringLiteral("two"));   /* a word anywhere */
	QCOMPARE(found("bitrate:>256"), QStringLiteral("one|three"));
	QCOMPARE(found("bitrate:<=256"), QStringLiteral("two"));
	QCOMPARE(found("type:wav"), QStringLiteral("one|three|two"));
	QCOMPARE(found("type:flac"), QString());
	library.set_search(QString());
	/* Sorted by the rate as a number. */
	view->sortByColumn(BITRATE, Qt::AscendingOrder);
	QCOMPARE(QFileInfo(library.shown().value(0)).completeBaseName(), QStringLiteral("two"));
	/* Asked for from the header's menu, kept by name. */
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/fields")); });
	bool seen = false;
	QTimer::singleShot(100, [&] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		seen = true;
		if (QAction *label = menu->findChild<QAction *>(QStringLiteral("snurra-field-label"))) label->trigger();
		menu->close();
	});
	emit view->header()->customContextMenuRequested(QPoint(5, 5));
	QTRY_VERIFY(seen);
	QVERIFY(!view->header()->isSectionHidden(LABEL));
	QVERIFY(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("library/fields")).toString().contains(QLatin1String("label")));
}

/*
 * Folders of playlists (library.h, #playlist-folders): directories under
 * the playlists' folder, shown as menus of their own in the Playlists
 * menu and in "Add to playlist", made, renamed and removed -- what was in
 * one going up a folder -- and a playlist moved between them, the one
 * shown and the one to start in following it.
 */
/* Traktor's tree has its Playlists above its folders (#playlist-folders):
 * a playlist in a folder of them listed there under its folder, chosen
 * shown in the browser, and tunes dropped on it added to it. */
void embed_test::the_playlists_tree_shows_a_playlist_and_takes_a_drop() {
	const QString gigs = QStringLiteral("snurra-test-tree-gigs-%1").arg(QCoreApplication::applicationPid());
	auto clean = qScopeGuard([&] {
		QDir made(snurra_library::crates_folder() + QLatin1Char('/') + gigs);
		if (!gigs.isEmpty() && made.exists()) made.removeRecursively();
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/folder"));
	});
	QTemporaryDir dir;
	for (const char *one : { "deep.wav", "pop.wav" }) {
		QFile out(dir.filePath(QLatin1String(one)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	const QString deep = dir.filePath(QStringLiteral("deep.wav"));
	const QString pop = dir.filePath(QStringLiteral("pop.wav"));
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 5000);
	QVERIFY(library.make_playlist_folder(gigs));
	const QString friday = gigs + QStringLiteral("/Friday");
	QVERIFY(library.add_to_crate(friday, { deep }));
	const QString words = gigs + QStringLiteral("/Deep ones");
	QVERIFY(library.keep_search(words, QStringLiteral("deep")));

	snurra_library_places places(&library);
	places.resize(300, 600);
	places.show();
	QVERIFY(QTest::qWaitForWindowExposed(&places));
	QTreeWidget *tree = places.findChild<QTreeWidget *>(QStringLiteral("snurra-playlists-tree"));
	QVERIFY(tree);
	QVERIFY(!tree->accessibleName().isEmpty());
	/* The folder under Playlists, its playlist and its smart one in it. */
	auto find = [tree](int kind, const QString &name) -> QTreeWidgetItem * {
		for (QTreeWidgetItemIterator it(tree); *it; ++it)
			if ((*it)->data(0, Qt::UserRole).toInt() == kind && (*it)->data(0, Qt::UserRole + 1).toString() == name) return *it;
		return nullptr;
	};
	QTRY_VERIFY(find(snurra_library_playlists::folder_kind, gigs));
	QTreeWidgetItem *folder = find(snurra_library_playlists::folder_kind, gigs);
	QCOMPARE(folder->parent(), tree->topLevelItem(0));
	QVERIFY(find(snurra_library_playlists::prepare_kind, snurra_library::prepare_crate()));
	QTreeWidgetItem *line = find(snurra_library_playlists::playlist_kind, friday);
	QVERIFY(line);
	QCOMPARE(line->parent(), folder);
	QCOMPARE(line->text(0), QStringLiteral("Friday"));
	QVERIFY(!line->data(0, Qt::AccessibleTextRole).toString().isEmpty());
	QTreeWidgetItem *smart = find(snurra_library_playlists::smart_kind, words);
	QVERIFY(smart);
	QCOMPARE(smart->parent(), folder);
	QVERIFY(smart->text(0).contains(QStringLiteral("(search)")));
	QVERIFY(smart->data(0, Qt::AccessibleTextRole).toString().contains(QStringLiteral("deep")));

	/* Chosen, shown in the browser as the Playlists menu shows it. */
	folder->setExpanded(true);
	tree->scrollToItem(line);
	QTRY_VERIFY(tree->visualItemRect(line).isValid());
	QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(line).center());
	QTRY_COMPARE(library.crate(), friday);
	QTRY_COMPARE(library.shown(), QStringList{ deep });
	QTRY_COMPARE(tree->currentItem() ? tree->currentItem()->data(0, Qt::UserRole + 1).toString() : QString(), friday);

	/* A tune dropped on it: at its end, the list shown again. */
	line = find(snurra_library_playlists::playlist_kind, friday);
	QVERIFY(line);
	const QPoint at = tree->visualItemRect(line).center();
	QMimeData *mime = snurra_library::mime_for({ pop });
	QDragEnterEvent enter(at, Qt::CopyAction | Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(tree->viewport(), &enter);
	QVERIFY(enter.isAccepted());
	QDragMoveEvent move(at, Qt::CopyAction | Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(tree->viewport(), &move);
	QVERIFY(move.isAccepted());
	QDropEvent drop(at, Qt::CopyAction | Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(tree->viewport(), &drop);
	QVERIFY(drop.isAccepted());
	QCOMPARE(drop.dropAction(), Qt::CopyAction);
	QCOMPARE(snurra_playlist(snurra_library::crate_file(friday), 100), (QStringList{ deep, pop }));
	QTRY_COMPARE(library.shown().size(), 2);
	/* On a smart one nothing is taken: what is in it is its search's. */
	smart = find(snurra_library_playlists::smart_kind, words);
	QVERIFY(smart);
	QDropEvent refused(QPointF(tree->visualItemRect(smart).center()), Qt::CopyAction, mime, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(tree->viewport(), &refused);
	QVERIFY(!refused.isAccepted());
	delete mime;

	/* A folder of playlists made from the menu is there after it. */
	QVERIFY(library.make_playlist_folder(gigs + QStringLiteral("/2026")));
	QTRY_VERIFY(find(snurra_library_playlists::folder_kind, gigs + QStringLiteral("/2026")));
}

/*
 * A host tells its whole list again as each thing comes (the estate, a
 * program embedding snurra): the rows of what is as it was stand, with
 * what is chosen among them; one come is put in, one gone taken out, one
 * renamed shown as it is now.
 */
void embed_test::a_hosts_list_told_again_touches_only_what_changed() {
	QTemporaryDir dir;
	snurra_library library(dir.path());
	library.resize(600, 400);
	library.show();
	QTRY_VERIFY(!library.loading());
	std::vector<snurra_library_entry> all(300);
	for (size_t i = 0; i < all.size(); ++i) {
		all[i].name = QStringLiteral("snurra-test:%1").arg(i);
		all[i].title = QStringLiteral("tune %1").arg(i, 3, 10, QLatin1Char('0'));
	}
	library.set_entries(QStringLiteral("host"), all);
	QCOMPARE(library.shown().size(), 300);
	QTreeView *list = qobject_cast<QTreeView *>(library.list());
	QVERIFY(list);
	auto row_named = [list](const QString &title) {
		const QAbstractItemModel *rows = list->model();
		for (int row = 0; row < rows->rowCount(); ++row)
			if (rows->index(row, 0).data().toString() == title) return QPersistentModelIndex(rows->index(row, 0));
		return QPersistentModelIndex();
	};
	const QPersistentModelIndex chosen = row_named(QStringLiteral("tune 120")), gone = row_named(QStringLiteral("tune 007"));
	QVERIFY(chosen.isValid() && gone.isValid());
	list->setCurrentIndex(chosen);
	/* One come, one gone, one renamed. */
	all.erase(all.begin() + 7);
	all[200].title = QStringLiteral("another name");
	all.push_back({ QStringLiteral("snurra-test:new"), QStringLiteral("a new one"), QString(), QString() });
	library.set_entries(QStringLiteral("host"), all);
	QCOMPARE(library.shown().size(), 300);
	QVERIFY2(chosen.isValid(), "a row as it was, taken out");
	QCOMPARE(list->currentIndex(), QModelIndex(chosen));
	QCOMPARE(chosen.data().toString(), QStringLiteral("tune 120"));
	QVERIFY(!gone.isValid());
	QVERIFY(row_named(QStringLiteral("a new one")).isValid());
	QVERIFY(row_named(QStringLiteral("another name")).isValid());
	QVERIFY(!row_named(QStringLiteral("tune 201")).isValid());
	library.set_entries(QStringLiteral("host"), {});
	QCOMPARE(library.shown().size(), 0);
}
