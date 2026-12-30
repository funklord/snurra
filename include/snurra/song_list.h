#ifndef SNURRA_SONG_LIST_H
#define SNURRA_SONG_LIST_H

#include <QDialog>
#include <QString>
#include <QStringList>

#include <vector>

#include "snurra/song_match.h"

class QLabel;
class QPushButton;
class QTableWidget;

/*
 * A list of songs beside what the library has of them (project.md
 * #song-list): a row a song, whether it is here, and the file that says
 * so, since names alone can be wrong. Those here are ticked; a playlist is
 * made of the ticked ones, and the others are copied as text, to look for.
 */
class snurra_song_list : public QDialog {
	Q_OBJECT
public:
	struct row_t {
		snurra_song song;
		snurra_song_answer answer;
	};
	snurra_song_list(const QString &name, const std::vector<row_t> &rows, QWidget *parent = nullptr);
	/* The files of the rows ticked, in the list's order, each once. */
	QStringList ticked() const;
	/* "Artist - Title" of the others, a line each. */
	QString others() const;

signals:
	void playlist_wanted(const QString &name, const QStringList &paths);

private:
	void count();
	std::vector<row_t> m_rows;
	QTableWidget *m_table = nullptr;
	QPushButton *m_make = nullptr;
	QPushButton *m_copy = nullptr;
};

#endif
