#include "step_back.h"

#include <QApplication>
#include <QWidget>

#include "snurra/library.h"

bool snurra_step_back(const QWidget *player) {
	QWidget *window = QApplication::activeWindow();
	if (!window) return false;
	/* Out of a folder, as a file manager's Back (the holder, 2026-12-13:
	 * "the folder view has no back entry/button?"): of the list in the
	 * window, or the window itself. */
	QList<snurra_library *> libraries = window->findChildren<snurra_library *>();
	if (snurra_library *alone = qobject_cast<snurra_library *>(window)) libraries.prepend(alone);
	for (snurra_library *library : libraries)
		if (library->go_back()) return true;
	/* A picture full screen, its own window. */
	return player && window != player->window() && window->close();
}
