#ifndef SNURRA_LIBRARY_H
#define SNURRA_LIBRARY_H

#include <QPoint>
#include <QStringList>
#include <QHash>
#include <QSet>
#include <QMap>
#include <QPixmap>
#include <QDateTime>
#include <QElapsedTimer>
#include <QSplitter>
#include <QTreeView>
#include <QTreeWidget>
#include <QWidget>

#include <atomic>
#include <functional>
#include <thread>
#include <utility>
#include <vector>

#include "snurra/source.h"

class QPushButton;
class QLabel;
class QLineEdit;
class QMimeData;
class QStandardItem;
class QTimer;
class QStandardItemModel;
class QTreeView;
class library_filter;
class library_folders_model;
class QToolButton;
class QSplitter;
class QTableWidget;

/*
 * The music library (project.md sec 3b): what snurra opens started with
 * no file, in place of a tile with nothing to play. The audio and video
 * under a folder -- the desktop's music folder, or one chosen and then
 * remembered -- listed by name and folder and narrowed by every word
 * typed, as a DJ program's library is. A tune double-clicked (or Enter)
 * is asked to play; dragged, it carries the snurra files type, which a
 * snurra window takes as a drop and a desktop does not, so a drag let go
 * over nothing opens it as a tile of its own there.
 */
/* A row a host lists beside the folder's (the player's estate, a host's
 * own catalogue): `name` as a tile opens it, `title` shown as its name,
 * `where` in the Folder column. */
struct snurra_library_entry {
	QString name;
	QString title;
	QString artist;
	QString where;
};

class snurra_library : public QWidget {
	Q_OBJECT

public:
	/* `folder` empty: the one chosen last, else the music folder. */
	explicit snurra_library(const QString &folder = QString(), QWidget *parent = nullptr);
	~snurra_library() override;
	/* A host's widget under the list, above the status line: the deck
	 * view's preview strip. */
	void add_under_list(QWidget *widget);

	QString folder() const { return m_folder; }
	/* The one it opens with: chosen last, else the desktop's for music. */
	static QString usual_folder();

	/* How the tunes are shown, switched in one press by the buttons
	 * before the search -- where those are folded, the first lines of
	 * "more" -- or Ctrl+1, 2, 3, the choice kept: every one in
	 * a row of its own (a DJ's library); under their folders, one folder
	 * at a time, entered by a double-click or Enter and left by the
	 * button above the list or Backspace (a file manager's); or as a tree
	 * of the folders, each opened in place (Traktor's). The search and a
	 * column's sort hold in all three. */
	enum view_t { list_view, folder_view, tree_view };
	view_t view() const { return m_view_mode; }
	void set_view(view_t view, bool remember = false);
	/* The folder entered in folder_view, as names from the top folder
	 * ("live/2024"); empty at the top. */
	QString open_folder() const { return m_open; }
	void enter_folder(const QString &names);
	void leave_folder();
	/* A Back -- a phone's, a mouse's back button -- out of the folder
	 * entered, or a crate's top back to its folder, where the list shows;
	 * false where there is nothing to go back out of. */
	bool go_back();
	/* Looked through again; `remember` keeps it for the next start. */
	void set_folder(const QString &folder, bool remember = false);
	void set_search(const QString &words);

	/* Crates (Serato's; rekordbox's playlists): lists of tunes, kept by
	 * name as .m3u8 files -- a path a line, which other programs read too
	 * -- in snurra's own data folder. One set as the folder lists what it
	 * names. */
	static QString crates_folder();
	static QStringList crates();   /* their names, as people count */
	static QString crate_file(const QString &name);
	/* Added at its end, those there already left where they are; a crate
	 * not there yet is made. The list again where it is the one shown. */
	bool add_to_crate(const QString &name, const QStringList &paths);
	bool remove_from_crate(const QString &name, const QStringList &paths);
	/* At a place in it, -1 its end: new ones put in there, those already in
	 * it moved. And one place up (-1) or down (1) in the one shown. */
	bool put_in_crate(const QString &name, const QStringList &paths, int at);
	void move_in_crate(const QStringList &paths, int by);
	/* The crate shown, or empty for a folder. */
	QString crate() const;
	/*
	 * Smart playlists (rekordbox's Intelligent Playlists, Serato's Smart
	 * Crates): a search kept by name (#browser-search's words), listed
	 * with the playlists, its tunes found again in the library's folder
	 * whenever it is shown, so what comes into the folder later is in it.
	 * Each a small file of its own beside the playlists, NAME.snurra-search
	 * -- which other programs need not read -- shown by set_folder(its
	 * file), as a playlist is. What is typed in the search then narrows it
	 * further.
	 */
	static QStringList smart_playlists();   /* their names, as people count */
	static QString smart_file(const QString &name);
	static QString smart_search(const QString &name);   /* its words; empty where none is kept */
	/* `search` kept as `name`, made or written over; false where the name
	 * cannot be a file's, or is a playlist's already. */
	bool keep_search(const QString &name, const QString &search);
	/* The smart playlist shown, or empty. */
	QString smart() const { return m_smart; }
	/* A playlist or a smart one renamed, or removed; false where there is
	 * none so called, or the new name is taken or cannot be a file's. */
	bool rename_playlist(const QString &name, const QString &to);
	bool remove_playlist(const QString &name);
	/*
	 * Folders of playlists (#playlist-folders; Serato's subcrates,
	 * rekordbox's and Traktor's playlist folders): folders under the
	 * playlists' own, so a playlist in one is named with it, "Gigs/Friday"
	 * -- `to` in rename_playlist stays a name alone, in its folder. Made,
	 * renamed and removed from the Playlists menu, and a playlist moved
	 * between them; removed, what was in a folder goes up into the one
	 * above it, no list lost.
	 */
	static QStringList playlist_folders();   /* every one, "Gigs", "Gigs/2026" */
	bool make_playlist_folder(const QString &name);
	bool rename_playlist_folder(const QString &name, const QString &to);
	bool remove_playlist_folder(const QString &name);
	/* A playlist or a smart one into `folder`, "" the top. */
	bool move_playlist(const QString &name, const QString &folder);
	/* The night's history, Serato's and rekordbox's: a crate a deck
	 * adds each tune to as it is marked played, "History 2026-12-12",
	 * dated by the evening it began (a set past midnight is still that
	 * night's: the date six hours before). */
	static QString history_crate(const QDateTime &at);
	/* `started`, when it came into the mix, kept with it (#history-export);
	 * invalid, now. */
	static bool add_to_history(const QString &path, const QDateTime &started = QDateTime());
	/* What INPUT named that night (#heard-list), "Heard 2026-12-12",
	 * dated and timed as the history is. */
	static QString heard_crate(const QDateTime &at);
	static bool add_to_heard(const QString &path, const QDateTime &started);
	/*
	 * A playlist written for others (#history-export; Serato's and
	 * rekordbox's history export): a tracklist to post, each tune's time
	 * started -- where its playlist keeps one, as the history does -- and
	 * its artist and title, as text, as CSV, or as an .m3u8 with those.
	 */
	enum tracklist_t { tracklist_text, tracklist_csv, tracklist_m3u8 };
	static bool write_tracklist(const QString &name, const QString &file, tracklist_t kind);
	/*
	 * "Do I have these?" (#song-list): the songs a file lists -- Shazam's
	 * CSV, a playlist, "Artist - Title" on a line -- looked for by name in
	 * the library's folder on a thread, then shown with what answers each
	 * (snurra_song_list), to make a playlist of. False where the file has
	 * none, or the folder is still being read.
	 */
	bool look_for_songs(const QString &file);
	/* When each of its tunes started, where kept: by path. */
	static QHash<QString, QDateTime> started_times(const QString &name);
	/*
	 * The preparation list (#prepare-list; Serato's Prepare, rekordbox's
	 * Tag List, Traktor's Preparation): the tunes meant for the set, a
	 * playlist of its own named "Prepare", kept until taken out. Filled by
	 * Ctrl+P on the list or "Prepare" on the right-click, in the order
	 * put in; those played stay, marked as every played tune is, until
	 * "Take out those played" -- one press empties it as Serato's does.
	 */
	static QString prepare_crate();
	bool prepare(const QStringList &paths);
	/* Those of the playlist `name` played tonight (snurra_played_lately)
	 * taken out of it, the rest in their order; how many went. */
	int take_out_played(const QString &name);
	/* `source`'s rows, in place of any it gave before, kept across a change
	 * of folder; played, dragged and analysed by `name` as any other. */
	void set_entries(const QString &source, const std::vector<snurra_library_entry> &entries);
	/* Every tune listed scanned in full where it is not yet (scanner.h):
	 * asked for, since it holds some cores a while. What is in sight and
	 * unknown is glanced at by itself, scan/quick turned off or not. */
	void find_tempos();
	bool finding_tempos() const { return m_finding; }
	/* AcoustID's names for `paths` (fingerprint.h): fingerprinted one after
	 * another on a thread of their own, asked of AcoustID -- which is sent
	 * their fingerprints, so only when asked -- shown and kept, never
	 * written into a file or its name. */
	void identify(const QStringList &paths);
	/* Given up, what is still to be asked of it. */
	void stop_identify();
#ifdef CONFIG_SNURRA_KNOWN
	/* The person's own tunes in these files (known_tunes.h), one after
	 * another on a thread: a set, or an edit made of several, then opens
	 * into its tracks, as one with a tracklist does; what is a part of one
	 * has that said in the line below. Those that have a tracklist of
	 * their own are left. */
	void find_tunes_in(const QStringList &sets);
	void stop_finding_tunes();
	bool finding_tunes() const { return m_hunting > 0; }
#endif
	bool identifying() const { return m_identifying; }
	/* Each tune's marks (marks.h) as a small sign before its name -- a
	 * check for one played tonight -- read again whenever another process
	 * marks one (the file looked at every two seconds). */
	void show_marks();
	/* `paths` marked played now, or their played mark cleared: by hand,
	 * from a right-click on the chosen tunes -- one previewed and not
	 * played, or played somewhere else. */
	void mark_played(const QStringList &paths, bool played);

	/* The tunes chosen in the list, as full paths. */
	QStringList chosen() const;
	/* The first of them, or with none chosen the one last pressed, which
	 * looks no different. */
	QString current() const;
	/* Where the one chosen is a mix's track, its stretch of current()'s
	 * file: false for a whole tune. */
	bool current_part(qint64 &from_us, qint64 &to_us) const;
	/* All that is chosen, a mix's tracks each by itself; beside the whole
	 * mix, they are in it. */
	QList<struct snurra_part> chosen_parts() const;
	/* Rows as high as a finger asks (a phone's layout). */
	void set_touch(bool touch);
	/*
	 * The list's text size (#browser-zoom; rekordbox's, Serato's and
	 * VirtualDJ's browser zoom): in per cent of the desktop's, by
	 * Ctrl++ and Ctrl+- in steps, Ctrl+0 back to following the
	 * desktop's, and from "Text size" in "More" and the header's menu.
	 * Kept only once changed: following, nothing is written, so a
	 * desktop's larger letters are followed still.
	 */
	int zoom() const { return m_zoom; }
	bool zoom_chosen() const { return m_zoom_chosen; }
	void zoom_by(int steps);
	void follow_zoom();
	/* What a double click does here, as the status says it: the deck view's
	 * loads a deck, a player's plays. */
	void set_double_click_loads(bool loads);
	QSize minimumSizeHint() const override;
	/* A button of the host's own in its row, before "Folder...". */
	QPushButton *add_button(const QString &text, const QString &tip);
	/* The choice moved `by` rows down the list (up where negative), or to
	 * row `at` of what is shown: a controller's browse knob. */
	void step_choice(int by);
	/* What mixes with the deck heard, as a DJ's browser marks it: a key
	 * that mixes (snurra_keys_mix) and a tempo within reach, each tinted
	 * and said in its tooltip, `deck` naming what it mixes with. -1 and
	 * 0 mark nothing. */
	void set_match(int key, double bpm, const QString &deck);
	/* Whether the listed tune at `row` is marked so, by its key, by its
	 * tempo. */
	bool key_matches(int row) const;
	bool bpm_matches(int row) const;
	/*
	 * Related tunes (#related-pane; rekordbox's Related Tracks, Engine
	 * DJ's Similar): under the list, those listed that mix with the tune
	 * chosen -- or, with none chosen, with the deck heard (set_match):
	 * a key that mixes, a tempo within 6 % or its half or double, ranked
	 * nearest first by tempo, key, genre, year and catchiness where
	 * known. Double-clicked or Enter, asked to play as the list's are;
	 * dragged, as the list's are. Shown or hidden from "More" and the
	 * header's right-click; followed, shown for a mouse and hidden for a
	 * finger, until chosen.
	 */
	enum related_t { related_follow, related_on, related_off };
	related_t related_choice() const { return m_related_choice; }
	void set_related_choice(related_t choice);
	bool related_visible() const;
	/* What it lists, as paths, nearest first; and what they mix with, a
	 * tune's path or the deck's name, empty for nothing. */
	QStringList related() const;
	QString related_to() const { return m_related_to; }
	/* The search's words for what it lists, key:~ and bpm: (#browser-search),
	 * without the half and double, which one range cannot say. */
	QString related_words() const { return m_related_words; }
	void choose_row(int at);
	/* `path` chosen and in sight, its folder entered where folders are
	 * shown, a search that hides it taken away; false, and said, where
	 * it is not listed. */
	bool show_tune(const QString &path);
	QWidget *list() const;
	/* What is listed, as full paths, in the list's order -- in a folder
	 * entered, its own tunes; in the tree, every one in its order -- and
	 * whether the folder is still being looked through. */
	QStringList shown() const;
	/* Every tune it has read, whatever a search hides: the folder's or
	 * the playlist's it is in. */
	QStringList tunes() const { return m_items.keys(); }
	/* Rows the search has matched its words against, so far: each looked
	 * at again only where it changed (#browser-search). */
	qint64 rows_searched() const;
	bool scanning() const { return m_scanning; }
	/* Until the tags of all it lists are read as well. */
	bool loading() const { return m_scanning || m_filling; }
	/* What has come into the folder, or gone, since it was read: looked
	 * for by itself while the list is in sight. */
	void look_again();

	/* A drag's data: the snurra files type, a path a line. */
	static QMimeData *mime_for(const QStringList &paths);
	/* A drag let go: over nothing, `on_dropped_nowhere`; else nothing,
	 * the drop being the window's. By default a new snurra there. */
	void dragged_out(const QStringList &paths, bool taken, const QPoint &global);
	std::function<void(const QStringList &paths, const QPoint &global)> on_dropped_nowhere;
	/* The host's own entries in the right-click menu on the chosen tunes,
	 * after the list's: given the menu and the tunes. */
	std::function<void(class QMenu &menu, const QStringList &paths)> on_menu;
	/* And at the end of "More", which is there under a finger and where
	 * the window is too narrow for the buttons: asked each time it opens. */
	std::function<void(class QMenu &menu)> on_more;

signals:
	void play_requested(const QString &path);
	/* A mix's track, double-clicked under it: from `from_us` to `to_us` of
	 * the file, -1 its end. */
	void track_requested(const QString &path, qint64 from_us, qint64 to_us);
	/* Its folder, chosen anywhere (set_folder). */
	void folder_changed(const QString &folder);
	/* A playlist, a smart one or a folder of them made, renamed, moved or
	 * removed here: what lists them is to read them again. */
	void playlists_changed();

protected:
	void resizeEvent(class QResizeEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;
	bool event(QEvent *event) override;

private:
	void fit_columns();
	void scan();
	void stop_scan();
	void found(const QStringList &paths, bool last);
	void tagged(const std::vector<std::pair<QString, snurra_tags>> &told);
	void say();
	void add_entries(const std::vector<snurra_library_entry> &entries);
	QHash<QString, std::vector<snurra_library_entry>> m_entries;   /* by source */

	QString m_folder;
	QLineEdit *m_search = nullptr;
	QTreeView *m_view = nullptr;
	QLabel *m_status;
	QStandardItemModel *m_model;
	library_filter *m_filter;
	library_folders_model *m_folders = nullptr;
	view_t m_view_mode = list_view;
	QString m_open;                 /* folder_view's folder entered */
	quint64 m_tapped_ms = 0;        /* when a finger last opened a folder, by its event */
	int m_indentation = 20;         /* the view's own, for a mouse */
	QStringList m_opened_mixes;     /* mixes opened into their tracks, by path */
	bool m_mixes = false;           /* there is one listed: rows can be opened */
	QStringList m_opened;           /* tree_view's folders open, kept across a remake */
	QString m_keep_current;         /* the row chosen, kept across a remake */
	QStringList m_keep_chosen;      /* all chosen, kept across a remake */
	QPersistentModelIndex m_current_settled;   /* the current row, a turn after it was made so (reader_chose) */
	int m_keep_scrolled = 0;        /* where it was scrolled, kept across a remake */
	QWidget *m_folder_bar = nullptr;   /* folder_view's way up, and where it is */
	QToolButton *m_up = nullptr;
	QLabel *m_where = nullptr;
	QToolButton *m_view_button[3] = {};
	void show_open(bool reveal = true);   /* reveal: scrolled to the row chosen */
	void show_where();
	std::thread m_thread;
	QSet<QString> m_wanted;         /* asked to be scanned in full, and not yet */
	int m_asked = 0, m_found = 0;
	void scan_ahead();
	void add_ahead_menu(class QMenu *into);
	bool m_finding = false;
	/* Sorted again at most each 1.5 s while tags come (tagged). */
	QTimer *m_resort = nullptr;
	bool m_resort_wanted = false;
	int m_searches = 0;   /* set_search's, counted: the box's words come back to it */
	bool m_filling = false;   /* a folder's first rows and names coming in: sorted as they come */
	void filled();
	void sort_now();
	void keep_listing();
public:
	/* `genre` given these by hand, beside them (beside.h); empty, the
	 * file's own again. */
	void set_genre(const QStringList &paths, const QString &genre);
	/* Their stars, 0 to 5, 0 none; their colour tag by its word
	 * (snurra_colours), empty none: beside them, shown at once. Also from
	 * the right-click, and Alt+0 to Alt+5, Ctrl+Alt+0 to Ctrl+Alt+8 on the
	 * list. */
	void set_rating(const QStringList &paths, int stars);
	void set_colour(const QStringList &paths, const QString &colour);
private:
	class QPushButton *m_find = nullptr;
	/* Tab as it is read: the row of buttons left to right, the way out of
	 * a folder, the list, the related tunes -- made in another order. */
	void tab_in_order();
	void stop_tempos();
	void set_margins();
	void reader_chose(const class QItemSelection &on, const QItemSelection &off);
	void take_anchor();
	void hold_anchor();
	QString m_anchor;               /* the row held at the top, "/" before a folder's; empty none */
	int m_anchor_at = 0;            /* where its top was */
	void tune_scanned(const QString &path);
	void glance_at_rows();
	void write_scans(const QStringList &paths, bool xml);
	std::thread m_prints;
	std::atomic<bool> m_prints_stop{ false };
	std::thread m_lookup;   /* look_for_songs */
	std::atomic<bool> m_lookup_stop{ false };
	void stop_lookup();
	std::thread m_hunt;
	std::atomic<bool> m_hunt_stop{ false };
	int m_hunting = 0, m_hunted = 0;   /* sets being looked through; a hundredth of one each */
	bool m_identifying = false;
	int m_asking = 0;   /* answers still to come */
	int m_identify_run = 0;   /* which Identify is under way: answers of an earlier one are not counted */
	int m_identify_asked = 0;
	class QPushButton *m_identify = nullptr;
	QPushButton *m_lyrics = nullptr;   /* fetched from LRCLIB; none without the part */
	QPushButton *m_folder_button = nullptr;
	QPushButton *m_more = nullptr;   /* those three in a menu, where narrow or for a finger */
	QPushButton *m_crates = nullptr;   /* into "more" too, where the search would be left too short */
	QSplitter *m_split = nullptr;   /* the list over the related tunes */
	QWidget *m_related = nullptr;
	class QLabel *m_related_title = nullptr;
	QTableWidget *m_related_list = nullptr;
	QTimer *m_related_timer = nullptr;   /* coalesces what asks for it again */
	related_t m_related_choice = related_follow;
	QString m_related_to;
	QString m_related_words;
	int m_match_key = -1;   /* the deck heard's, set_match */
	double m_match_bpm = 0;
	QString m_match_deck;
	void relate_soon();
	void relate();
	void place_related();
	void add_related_menu(class QMenu *into);
	/* "Sort by" and the columns shown, the one sorted by ticked: as a
	 * click on the header sorts, and on the list's own menu, which the
	 * keyboard opens -- the header takes no focus (#accessibility). */
	void add_sort_menu(class QMenu *into);
	bool m_touch = false;
	int m_zoom = 100;
	bool m_zoom_chosen = false;
	void set_zoom(int percent);
	void apply_zoom();
	void add_zoom_menu(class QMenu *into);
	bool m_double_click_loads = false;
	void fold_buttons();
	class QNetworkAccessManager *m_network = nullptr;
	std::atomic<bool> m_stop{ false };
	bool m_scanning = false;
	void changed_under(const QHash<QString, qint64> &folders, const QStringList &come, const QStringList &gone);
	std::thread m_looker;   /* look_again's */
	std::atomic<bool> m_look_stop{ false };
	bool m_looking = false;
	QElapsedTimer m_looked;
	QHash<QString, qint64> m_seen_folders;   /* each read, and when it was last changed */
	/* Which scan is the folder's now: what an earlier one had already
	 * handed over, still queued when it was stopped, is let fall. */
	int m_generation = 0;
	bool m_narrow = false;   /* Folder hidden and Artist narrowed, for the name's sake */
	bool m_columns_set = false;   /* a width dragged: kept, not fitted */
	bool m_header_held = false;   /* the header pressed: a width changing is the person's */
	bool m_fitting = false;
	void fit_columns_again();
	QList<int> m_fields;   /* the columns chosen, in their order; none, the usual */
	QList<int> fields_shown() const;
	void choose_fields(const QList<int> &fields);
	void place_fields();
	QHash<QString, QStandardItem *> m_items;   /* by path: the name's item */
	int m_view_before = -1;   /* the folders' view, while a playlist is shown as a list */
	QString m_last_folder;   /* the folder before a crate was shown */
	QString m_smart;         /* the smart playlist shown over m_folder, or empty */
	void ask_keep_search();
	/* The playlists in `folder` ("" the top) into `menu`: its folders as
	 * menus of their own, each with its own made, renamed and removed
	 * there; then its playlists, then its smart ones. */
	void fill_playlists(class QMenu *menu, const QString &folder);
	/* The same, each playlist a place `paths` are added to. */
	void fill_add_to(class QMenu *menu, const QString &folder, const QStringList &paths);
	/* A playlist's file or a folder of them moved from `from` to `to`: the
	 * one kept to start in, and the one shown, follow it. */
	void playlists_moved(const QString &from, const QString &to);
	void ask_rename_playlist(const QString &name);
	void ask_write_tracklist(const QString &name, tracklist_t kind);
	void ask_remove_playlist(const QString &name);
	QDateTime m_marks_seen;                     /* the marks file's time when last read */
	void show_marks_of(QStandardItem *name, const QHash<QString, QMap<QString, QString>> &all);
	QPixmap sign_of(int kind, bool played, const QColor &colour) const;
	void kept_by_hand(const QStringList &paths, const char *what);
	void set_status(const QString &text);   /* the line under the list, whole in its tooltip */
	/* The bar over the list: `done` of `total`, going with no end known
	 * where that is 0, and away where it is under it. */
	void set_loading(int done, int total);
	void place_loading();
	void show_loading();
	class QProgressBar *m_loading = nullptr;
};

/*
 * The folders beside a library, as Traktor's browser has its tree (the
 * holder, 2026-12-08: "at least one of the layouts to look like
 * traktor"): the file system's folders, the library's own shown and
 * opened to; one pressed becomes the library's folder, kept for the next
 * start as "Folder..." keeps it. Under the playlists in the deck view's
 * "folders" slot (snurra_library_places), placed by the layouts that
 * want it.
 */
class snurra_library_folders : public QTreeView {
public:
	explicit snurra_library_folders(snurra_library *library, QWidget *parent = nullptr);
	QSize sizeHint() const override;
	/* A folder it waits for is still being read: a bar runs along its top. */
	bool loading() const { return !m_reading.isEmpty(); }

protected:
	void showEvent(QShowEvent *event) override;
	void paintEvent(QPaintEvent *event) override;

private:
	void show_folder(const QString &folder);
	void wait_for(const QString &folder);
	void read(const QString &folder);
	snurra_library *m_library;
	class QFileSystemModel *m_model = nullptr;
	QString m_showing;   /* the folder opened to, as the model reads its way there */
	/* The folders waited for, and since when (ms of the clock); one the
	 * model never tells of is given up after 20 s. */
	QHash<QString, qint64> m_reading;
	class QTimer *m_moving = nullptr;
};

/*
 * The playlists beside a library, as Traktor's tree has its Playlists
 * above its Explorer (#playlist-folders): the preparation list, the
 * folders of playlists, the playlists and the smart ones, each chosen
 * shown in the browser as the Playlists menu shows it, and tunes dropped
 * on a playlist added to it as the list's own drop adds them. Read from
 * the playlists' folder by name alone: no file is opened to draw it.
 */
class snurra_library_playlists : public QTreeWidget {
public:
	explicit snurra_library_playlists(snurra_library *library, QWidget *parent = nullptr);
	QSize sizeHint() const override;
	/* Read again from the playlists' folder, what was open kept open. */
	void refill();
	/* The same once this turn is over, however often asked in it. */
	void refill_soon();
	/* What an item is, under Qt::UserRole; its playlist's or folder's name
	 * under Qt::UserRole + 1. */
	enum kind_t { top_kind, folder_kind, playlist_kind, smart_kind, prepare_kind };

protected:
	void showEvent(QShowEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	QTreeWidgetItem *taking_drop(const QPointF &at) const;
	void show_current();
	snurra_library *m_library;
	bool m_filled = false;
	bool m_refilling = false;
};

/*
 * The "folders" slot of the deck view: the playlists above the file
 * system's folders, in a splitter of their own.
 */
class snurra_library_places : public QSplitter {
public:
	explicit snurra_library_places(snurra_library *library, QWidget *parent = nullptr);
	snurra_library_playlists *playlists() const { return m_playlists; }
	snurra_library_folders *folders() const { return m_folders; }
	QSize sizeHint() const override;

private:
	snurra_library_playlists *m_playlists;
	snurra_library_folders *m_folders;
};

#endif
