#ifndef SNURRA_ESTATE_PAGE_H
#define SNURRA_ESTATE_PAGE_H

#include <QDialog>
#include <QString>
#include <QStringList>

#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QWidget;
class snurra_estate_node;
class snurra_library;

/*
 * The estate as a phone's person sets it up: the other hosts' music on or
 * off, and this phone joined to them, by finding a host on this network or
 * by a code from one. The words are those of fuzznet's own page for it
 * (its gui/devices_view.cpp), which the other hosts show; that page itself
 * would bring fuzznet's whole client into the player (project.md
 * #estate-on-a-phone).
 *
 * `cannot`: why there can be no node here, said in place of the rest.
 * `beside`: another app of the person's on this phone with a node of its
 * own, whose hosts are joined at a press.
 */
struct snurra_estate_beside {
	QString app;                     /* its name; empty for none */
	std::function<QString()> code;   /* a code of its node's, empty for none: waits, so never on the window's thread */
};
class snurra_estate_page : public QDialog {
	Q_OBJECT
public:
	snurra_estate_page(snurra_estate_node *node, const QString &cannot, QWidget *parent = nullptr, const snurra_estate_beside &beside = {});

private:
	void show_state();
	void join(const QString &code);
	void say(const QString &words);

	snurra_estate_node *m_node;
	QLabel *m_state;
	QWidget *m_joining;        /* all that joins, usable while the node is up */
	QPushButton *m_beside;
	bool m_has_beside;         /* offered until this phone has joined */
	bool m_asking_beside = false;
	QPushButton *m_look;
	QListWidget *m_found;
	QPushButton *m_ask;
	QLineEdit *m_code;
	QPushButton *m_paste;
	QPushButton *m_join;
	QPushButton *m_leave;
	bool m_leave_told = false;   /* pressed once: what it does is said */
	QLabel *m_said;
	QStringList m_codes;       /* a found host's each */
};

/* Whether the other hosts' music is wanted: kept only once chosen, and off
 * until then. */
bool snurra_estate_wanted();

/*
 * The estate for a player with a node of its own: `browser`'s "More" has
 * the page, the node runs while it is wanted and the program is not at
 * rest (app_state.h), and `list` is called when there may be more to list.
 * It is in snurra_estate_folder(), which holds its keys and is kept out of
 * Android's backup by name (android/res/xml/).
 */
QString snurra_estate_folder();
void snurra_estate_of_its_own(snurra_library *browser, std::function<void()> list);

#endif
