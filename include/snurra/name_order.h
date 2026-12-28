#ifndef SNURRA_NAME_ORDER_H
#define SNURRA_NAME_ORDER_H

#include <QCollator>
#include <QString>

#include <optional>

/*
 * Names in the order people look for them: the case of a letter no matter,
 * 2 before 10. Qt's collator where it can; on Android Qt is built with the
 * plain one of the C library, which can do neither ("Case insensitive
 * sorting unsupported in the posix collation implementation"), and put every
 * capital before every small letter (the holder, 2026-12-19: "files aren't
 * sorted in alphabetical order?"). There by snurra's own.
 */
class snurra_name_key;

class snurra_name_order {
public:
	snurra_name_order();
	int compare(const QString &a, const QString &b) const;
	/* `name` made ready to be compared many times, as a sort does. */
	snurra_name_key key(const QString &name) const;

private:
	QCollator m_collator;
};

/*
 * A name with the collator's work done once, not again at each of the
 * comparisons a sort makes of it: ten thousand paths sorted are some
 * 140,000 comparisons, and the list sorted again for every letter typed
 * took 170 ms of each (project.md #browser-search). Ordered as
 * snurra_name_order::compare orders the names.
 */
class snurra_name_key {
public:
	snurra_name_key() = default;
	int compare(const snurra_name_key &other) const;

private:
	friend class snurra_name_order;
	/* The collator's key where it has one that orders as it does; else
	 * the name, compared by `m_order` -- in the C locale a key tells the
	 * case apart, which compare does not. */
	std::optional<QCollatorSortKey> m_key;
	QString m_name;
	const snurra_name_order *m_order = nullptr;
};

/* Its own: digits by their number, letters without their case or marks. */
int snurra_plain_name_order(const QString &a, const QString &b);

#endif
