#ifndef SNURRA_RECORD_BUTTON_H
#define SNURRA_RECORD_BUTTON_H

#include <QToolButton>

#include <functional>

class snurra_engine;

/*
 * The record button (recording.h): pressed, the main output goes into a
 * file from that moment, and it says for how long; pressed again, it is
 * done, and says where it is. No question first, which would lose the
 * moment: the file is named by the time it began, in the folder of
 * recordings. Its right-click menu opens that folder or chooses another.
 * Any number of them may show the one engine: each shows what it does.
 */
class snurra_record_button : public QToolButton {
	Q_OBJECT

public:
	/* `engine` asked at each use, as a deck view's is made at its first. */
	snurra_record_button(std::function<snurra_engine *(bool make)> engine, QWidget *parent = nullptr);

	/* $MUSIC/snurra, or the one chosen (record/folder, written only then). */
	static QString folder();
	/* As a press. */
	void toggle_recording();
	QSize sizeHint() const override;

protected:
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	void show_state();
	void said(const QString &what, bool wrong);
	std::function<snurra_engine *(bool make)> m_engine;
	bool m_shown_going = false;
	bool m_told = false;   /* that it failed */
	QString m_last;        /* the last file made */
};

#endif
