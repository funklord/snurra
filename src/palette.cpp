#include "snurra/palette.h"

#include "snurra/controls.h"

#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QLoggingCategory>
#include <QPalette>
#include <QWidget>

Q_LOGGING_CATEGORY(palette_log, "snurra.palette", QtInfoMsg)

void snurra_mute(QWidget *label) {
	QPalette palette = label->palette();
	const QColor text = palette.color(QPalette::WindowText);
	const QColor ground = palette.color(QPalette::Window);
	palette.setColor(QPalette::WindowText, QColor((2 * text.red() + ground.red()) / 3, (2 * text.green() + ground.green()) / 3,
	                                              (2 * text.blue() + ground.blue()) / 3));
	label->setPalette(palette);
}

QPalette snurra_readable(const QPalette &palette) {
	QPalette readable = palette;
	for (const QPalette::ColorGroup group : { QPalette::Active, QPalette::Inactive }) {
		const QColor words = palette.color(group, QPalette::HighlightedText), under = palette.color(group, QPalette::Highlight);
		if (snurra_contrast(words, under) < 4.5) {
			const QColor moved = snurra_mark_on(under, words, 4.5);
			qCInfo(palette_log, "the highlight %s under its words %s read %.2f to 1: %s, %.2f", qPrintable(under.name()), qPrintable(words.name()),
			       snurra_contrast(words, under), qPrintable(moved.name()), snurra_contrast(words, moved));
			readable.setColor(group, QPalette::Highlight, moved);
		}
		const QColor field = palette.color(group, QPalette::Base), hint = palette.color(group, QPalette::PlaceholderText);
		const QColor seen = snurra_mark_on(hint, field, 4.5);
		if (seen != hint) {
			qCInfo(palette_log, "the placeholder %s (alpha %.2f) on %s read short of 4.5 to 1: %s", qPrintable(hint.name()), hint.alphaF(), qPrintable(field.name()),
			       qPrintable(seen.name()));
			readable.setColor(group, QPalette::PlaceholderText, seen);
		}
	}
	return readable;
}

namespace {
/* Each palette the application is given, made readable in turn; one that
 * reads already is left alone, which ends the round its own change sets
 * off. */
class readable_filter : public QObject {
public:
	using QObject::QObject;
	bool eventFilter(QObject *watched, QEvent *event) override {
		if (watched == qApp && event->type() == QEvent::ApplicationPaletteChange) keep();
		return false;
	}
	static void keep() {
		const QPalette now = QApplication::palette();
		const QPalette readable = snurra_readable(now);
		if (readable != now) QApplication::setPalette(readable);
	}
};
}

void snurra_keep_readable(QApplication &application) {
	application.installEventFilter(new readable_filter(&application));
	readable_filter::keep();
}
