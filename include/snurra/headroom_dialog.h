#ifndef SNURRA_HEADROOM_DIALOG_H
#define SNURRA_HEADROOM_DIALOG_H

#include <QDialog>
#include <QList>

class QCheckBox;
class QVBoxLayout;
class snurra_engine;

/*
 * The headroom's keeper set up (headroom.h, project.md #headroom): on or
 * off, and the stages after snurra in the order the sound goes through
 * them -- an ALSA control chosen from those the machine has, or a command
 * -- each with how far it may be turned up. Opened from the master's
 * LIMIT button's menu. OK writes them and makes the keeper again, the old
 * one first giving back what it turned up.
 */
class snurra_headroom_dialog : public QDialog {
	Q_OBJECT
public:
	explicit snurra_headroom_dialog(snurra_engine *engine, QWidget *parent = nullptr);
	/* A stage's row added, as by its button: "alsa" or "command". */
	QWidget *add_stage(const QString &kind);
	/* What OK does: written, and the keeper made again. */
	void save();

private:
	snurra_engine *m_engine;
	QCheckBox *m_on = nullptr;
	QVBoxLayout *m_rows = nullptr;
	QList<QWidget *> m_stages;
};

#endif
