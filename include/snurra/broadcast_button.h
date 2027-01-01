#ifndef SNURRA_BROADCAST_BUTTON_H
#define SNURRA_BROADCAST_BUTTON_H

#include <QDialog>
#include <QToolButton>

#include <functional>

class QCheckBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;
class snurra_broadcast;
class snurra_choice;
class snurra_engine;
struct snurra_broadcast_to;

/*
 * The button that puts the main output on air (broadcast.h): pressed with a
 * server set it goes on, and it says for how long; pressed again, off. With
 * none set it asks where to, as its menu does -- a right-click, or a finger
 * held.
 */
class snurra_broadcast_button : public QToolButton {
	Q_OBJECT

public:
	/* `engine` asked at each use, as a deck view's is made at its first;
	 * `title` is what plays, "" for nothing. */
	snurra_broadcast_button(std::function<snurra_engine *(bool make)> engine, std::function<QString()> title, QWidget *parent = nullptr);

	void set_touch(bool touch) { m_touch = touch; }
	/* As a press. */
	void toggle();
	void ask();
	void go();
	const snurra_broadcast *broadcast() const;   /* null until the first */
	QSize sizeHint() const override;

protected:
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	void show_state();
	std::function<snurra_engine *(bool make)> m_engine;
	std::function<QString()> m_title;
	QTimer *m_titles;
	int m_shown = -1;
	bool m_touch = false, m_told = true;   /* that it failed */
};

/* Where the broadcast goes, and how. */
class snurra_broadcast_dialog : public QDialog {
	Q_OBJECT

public:
	snurra_broadcast_dialog(snurra_broadcast_button *button, bool touch, QWidget *parent = nullptr);

private:
	bool taken();   /* what is written, kept; false where it says what is wrong */
	void show_state();
	snurra_broadcast_button *m_button;
	QLineEdit *m_server, *m_password, *m_name, *m_genre;
	snurra_choice *m_format, *m_rate;
	QCheckBox *m_titles;
	QLabel *m_said;
	QPushButton *m_go;
};

#endif
