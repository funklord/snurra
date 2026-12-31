#ifndef SNURRA_SCAN_BADGES_H
#define SNURRA_SCAN_BADGES_H

#include <QStyledItemDelegate>
#include <QWidget>

#include <functional>

#include "snurra/scan.h"

class QMenu;
class QPainter;

/*
 * A small sign for each thing the scans find of a tune (project.md
 * #scan-badges; the holder, 2026-12-31: "tiny little icons/badges for each
 * thing that has been scanned about a track", "pressed to do a rescan of
 * that type or to object to the result"): drawn in the text's own colour,
 * whole where it was scanned in full, dimmed where only at a glance, faint
 * where not yet, struck through where a person said it is wrong. The same
 * in the library's Scanned column and on a deck.
 */
enum snurra_badge { SNURRA_BADGE_BEATS, SNURRA_BADGE_KEY, SNURRA_BADGE_PARTS, SNURRA_BADGE_STEMS, SNURRA_BADGE_LYRICS, SNURRA_BADGE_YEAR,
	            SNURRA_BADGE_GENRE, SNURRA_BADGE_CATCHY, SNURRA_BADGE_ENERGY, SNURRA_BADGES };
enum snurra_badge_state { SNURRA_BADGE_NONE, SNURRA_BADGE_NOTHING, SNURRA_BADGE_GLANCE, SNURRA_BADGE_FULL, SNURRA_BADGE_HAND, SNURRA_BADGE_REFUSED };

/* The scans' own name for it (scan.h). */
QString snurra_badge_name(int badge);
/* Every badge's state in one number, three bits each. */
int snurra_badges_of(const snurra_scans &known);
snurra_badge_state snurra_badge_of(int badges, int badge);
/* How many have something found: what the column sorts by. */
int snurra_badges_found(int badges);
/* "Beats: 124.0 BPM", with how it was found, a line under it. */
QString snurra_badge_said(int badge, const snurra_scans &known);

/* Drawn from the left of `in`, `size` pixels each, those that fit. */
void snurra_paint_badges(QPainter *painter, const QRect &in, int size, int badges, const QColor &text);
int snurra_badges_wide(int size);
/* The one at `at`, -1 none. */
int snurra_badge_at(const QRect &in, int size, const QPoint &at);

/* What is said of it, and its two lines: scanned again, and wrong or right
 * after all; into `menu`. */
void snurra_fill_badge_menu(QMenu *menu, const QString &path, int badge, const snurra_scans &known);
void snurra_open_badge_menu(QWidget *by, const QPoint &global, const QString &path, int badge);

/* A list's cell of them: a press opens its menu. The cell's `badges_role`
 * is the number, `path_role` of the row's first column the tune. */
class snurra_badge_delegate : public QStyledItemDelegate {
	Q_OBJECT
public:
	snurra_badge_delegate(QObject *parent, int badges_role, int path_role);
	void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
	bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index) override;
	bool helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option, const QModelIndex &index) override;
	static int size_in(const QStyleOptionViewItem &option);

private:
	int m_badges_role, m_path_role;
	int m_pressed = -1;
	QString m_pressed_path;
};

/* A tune's by themselves, on a deck: read off this thread, and again as
 * the scanner finds more. Asks no width of its own. */
class snurra_badge_strip : public QWidget {
	Q_OBJECT
public:
	explicit snurra_badge_strip(QWidget *parent = nullptr);
	/* A file; empty, or anything else, none shown. */
	void set_path(const QString &path);
	QString path() const { return m_path; }   /* as asked for */
	int badges() const { return m_badges; }
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override { return QSize(0, 0); }

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	bool event(QEvent *event) override;

private:
	void read();
	int side() const;
	QString m_path;
	bool m_file = false;   /* m_path is one */
	int m_badges = 0;
	int m_pressed = -1;
};

#endif
