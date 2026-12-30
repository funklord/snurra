#ifndef SNURRA_IN_WINDOW_H
#define SNURRA_IN_WINDOW_H

#include <QMessageBox>
#include <QString>

#include <functional>

class QAbstractButton;
class QAction;
class QCoreApplication;
class QDialog;
class QMenu;
class QPoint;
class QWidget;

/*
 * What is shown over the player: a window of its own on a desktop, and
 * inside the player's on Android, where Qt 6.12 ends a program that makes
 * a second window while a screen reader runs (project.md #in-window;
 * measured here 2026-12-17, the first menu opened under TalkBack). Which
 * of the two is qtkit's to say; its sheets are the menus and the lists to
 * choose from, and what is here the rest. A host that links this library
 * without qtkit, or with one before its sheets, has windows as before: no
 * other file of the library names qtkit.
 */
bool snurra_in_window();
void snurra_set_in_window(bool on);   /* a test asks */
/* Whether a screen reader runs. A test says so by the application's
 * property "snurra_read_aloud": its platform has none to ask. */
bool snurra_read_aloud();
/* What is open over the window, for Back to close; null for nothing. */
QWidget *snurra_open_over();
/* As QMenu's popup() and exec(). `by` is a widget of the window. */
void snurra_popup_menu(QMenu *menu, QWidget *by, const QPoint &global);
QAction *snurra_exec_menu(QMenu *menu, QWidget *by, const QPoint &global);

/* What a panel's window is made as: over its player's, as a dialog is.
 * Never Qt::Tool: X11 calls that a utility window, and TDE's and KDE's
 * window managers take those of a program down while another is in front
 * (HideUtilityWindowsForInactive, on by default; the holder, 2026-12-31:
 * "Why do the windows close when snurra isn't active?"). */
constexpr Qt::WindowFlags SNURRA_PANEL_WINDOW = Qt::Dialog;
/* `panel` -- a dialog, or a panel's window -- shown or put away. Inside the
 * window it has its title and a button to close it, what is behind it
 * dimmed, and Back closes it; its own signals are as they were. */
void snurra_show_over(QWidget *panel, bool on);
/* A picture that fills all there is, with nothing round it. Inside the
 * window only while a screen reader runs, since without one its own window
 * also has the place of the system's bars. `over` is whose window. */
void snurra_fill_over(QWidget *picture, QWidget *over);
bool snurra_fills_inside();
/* A dialog asked, as open() does: never waited for. */
void snurra_open(QDialog *dialog);
/* Something said, with an OK, waiting for nobody. */
QMessageBox *snurra_say(QWidget *context, QMessageBox::Icon icon, const QString &title, const QString &text, const QString &name = QString());
/* A line asked for; `given` is told it, and nothing when it is cancelled. */
void snurra_ask_line(QWidget *context, const QString &title, const QString &label, const QString &text,
                     std::function<void(const QString &)> given);
/* A word or two beside a place, gone by itself: a tooltip shown now. */
void snurra_hint(const QPoint &global, const QString &text, QWidget *by = nullptr, int ms = -1);
/* The windows Qt makes by itself: a tooltip, which is not shown, since "?"
 * says the same (controls.h); a text field's own menu and that of a
 * widget's actions, which are sheets.
 * And a screen reader told of nothing behind what is open. Once, for the
 * application. */
void snurra_keep_in_window(QCoreApplication &application);
/* In place of setMenu(), of either kind of button. */
void snurra_attach_menu(QAbstractButton *button, QMenu *menu);

#endif
