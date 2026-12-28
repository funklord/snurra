#include "snurra/name_order.h"

namespace {
/* A letter as it is looked for: small, and without its marks. */
char32_t plain(QChar one) {
	if (one.unicode() >= 0x80) {
		const QString parts = one.decomposition();
		if (!parts.isEmpty() && one.decompositionTag() == QChar::Canonical) one = parts.at(0);
	}
	return one.toCaseFolded().unicode();
}
}

int snurra_plain_name_order(const QString &a, const QString &b) {
	qsizetype i = 0, j = 0;
	while (i < a.size() && j < b.size()) {
		if (a.at(i).isDigit() && b.at(j).isDigit()) {
			/* As long a number is the greater: no digits are too many. */
			while (i < a.size() && a.at(i).digitValue() == 0) ++i;
			while (j < b.size() && b.at(j).digitValue() == 0) ++j;
			qsizetype m = i, n = j;
			while (m < a.size() && a.at(m).isDigit()) ++m;
			while (n < b.size() && b.at(n).isDigit()) ++n;
			if (m - i != n - j) return m - i < n - j ? -1 : 1;
			for (; i < m; ++i, ++j)
				if (a.at(i).digitValue() != b.at(j).digitValue()) return a.at(i).digitValue() < b.at(j).digitValue() ? -1 : 1;
			continue;
		}
		const char32_t x = plain(a.at(i)), y = plain(b.at(j));
		if (x != y) return x < y ? -1 : 1;
		++i;
		++j;
	}
	const qsizetype left = a.size() - i, right = b.size() - j;
	return left == right ? 0 : left < right ? -1 : 1;
}

snurra_name_order::snurra_name_order() {
	m_collator.setNumericMode(true);
	m_collator.setCaseSensitivity(Qt::CaseInsensitive);
}

int snurra_name_order::compare(const QString &a, const QString &b) const {
#ifdef Q_OS_ANDROID
	return snurra_plain_name_order(a, b);
#else
	return m_collator.compare(a, b);
#endif
}

snurra_name_key snurra_name_order::key(const QString &name) const {
	snurra_name_key made;
	made.m_order = this;
#ifndef Q_OS_ANDROID
	if (m_collator.locale().language() != QLocale::C) {
		made.m_key.emplace(m_collator.sortKey(name));
		return made;
	}
#endif
	made.m_name = name;
	return made;
}

int snurra_name_key::compare(const snurra_name_key &other) const {
	if (m_key && other.m_key) return m_key->compare(*other.m_key);
	if (!m_order) return other.m_order ? -1 : 0;
	return m_order->compare(m_name, other.m_name);
}
