#ifndef SNURRA_NAME_ORDER_H
#define SNURRA_NAME_ORDER_H

#include <QCollator>
#include <QString>

/*
 * Names in the order people look for them: the case of a letter no matter,
 * 2 before 10. Qt's collator where it can; on Android Qt is built with the
 * plain one of the C library, which can do neither ("Case insensitive
 * sorting unsupported in the posix collation implementation"), and put every
 * capital before every small letter (the holder, 2026-12-19: "files aren't
 * sorted in alphabetical order?"). There by snurra's own.
 */
class snurra_name_order {
public:
	snurra_name_order();
	int compare(const QString &a, const QString &b) const;

private:
	QCollator m_collator;
};

/* Its own: digits by their number, letters without their case or marks. */
int snurra_plain_name_order(const QString &a, const QString &b);

#endif
