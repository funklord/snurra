#include "snurra/sexpr.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QStringDecoder>

#include <cmath>

namespace {
bool space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
bool ends_symbol(char c) { return space(c) || c == '(' || c == ')' || c == '"' || c == ';' || uchar(c) < 0x20 || c == 0x7f; }

bool a_symbol(const QString &name) {
	if (name.isEmpty()) return false;
	const QByteArray bytes = name.toUtf8();
	for (const char c : bytes)
		if (ends_symbol(c) || c == '#') return false;
	return true;
}

class reader {
public:
	explicit reader(const QByteArray &bytes) : m_bytes(bytes) {}

	bool whole(snurra_form &form, QString &why) {
		if (m_bytes.size() > SNURRA_SEXPR_LARGEST) return said(why, "larger than any is");
		QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
		const QString checked = utf8(m_bytes);
		if (utf8.hasError()) return said(why, "not UTF-8");
		if (!one(form, 0, why)) return false;
		pass();
		return m_at == m_bytes.size() || said(why, "more than one form");
	}

private:
	bool said(QString &why, const char *what) {
		why = QStringLiteral("%1 at byte %2").arg(QLatin1String(what)).arg(m_at);
		return false;
	}
	/* Space and comments. */
	void pass() {
		while (m_at < m_bytes.size()) {
			if (m_bytes[m_at] == ';') {
				while (m_at < m_bytes.size() && m_bytes[m_at] != '\n') ++m_at;
			} else if (space(m_bytes[m_at])) {
				++m_at;
			} else {
				return;
			}
		}
	}
	bool one(snurra_form &form, int depth, QString &why) {
		pass();
		if (m_at >= m_bytes.size()) return said(why, "ended early");
		const char c = m_bytes[m_at];
		if (c == '(') {
			if (depth >= SNURRA_SEXPR_DEPTH) return said(why, "too deep");
			++m_at;
			form = snurra_form::list();
			for (;;) {
				pass();
				if (m_at >= m_bytes.size()) return said(why, "a list not closed");
				if (m_bytes[m_at] == ')') {
					++m_at;
					return true;
				}
				snurra_form item;
				if (!one(item, depth + 1, why)) return false;
				form.items.push_back(std::move(item));
			}
		}
		if (c == '"') return string(form, why);
		const qsizetype from = m_at;
		while (m_at < m_bytes.size() && !ends_symbol(m_bytes[m_at])) ++m_at;
		if (m_at == from || c == '#') return said(why, "no form");
		form = snurra_form::symbol(QString::fromUtf8(m_bytes.constData() + from, m_at - from));
		return true;
	}
	bool string(snurra_form &form, QString &why) {
		QByteArray text;
		for (++m_at; m_at < m_bytes.size(); ++m_at) {
			const char c = m_bytes[m_at];
			if (c == '"') {
				++m_at;
				form = snurra_form::string(QString::fromUtf8(text));
				return true;
			}
			if (c != '\\') {
				text += c;
				continue;
			}
			if (++m_at >= m_bytes.size()) break;
			switch (m_bytes[m_at]) {
			case 'n': text += '\n'; break;
			case 't': text += '\t'; break;
			case 'r': text += '\r'; break;
			case '"':
			case '\\': text += m_bytes[m_at]; break;
			case 'x': {
				bool ok = false;
				const int value = m_bytes.mid(m_at + 1, 2).toInt(&ok, 16);
				/* A control character only; the rest stands as it is. */
				if (!ok || m_at + 2 >= m_bytes.size() || value >= 0x80) return said(why, "no such escape");
				text += char(value);
				m_at += 2;
				break;
			}
			default: return said(why, "no such escape");
			}
		}
		return said(why, "a string not closed");
	}

	const QByteArray &m_bytes;
	qsizetype m_at = 0;
};

void write_string(const QString &text, QByteArray &out) {
	out += '"';
	const QByteArray bytes = text.toUtf8();
	for (const char c : bytes) {
		if (c == '"' || c == '\\') {
			out += '\\';
			out += c;
		} else if (c == '\n') {
			out += "\\n";
		} else if (c == '\t') {
			out += "\\t";
		} else if (c == '\r') {
			out += "\\r";
		} else if (uchar(c) < 0x20 || c == 0x7f) {
			out += "\\x" + QByteArray(1, c).toHex();
		} else {
			out += c;
		}
	}
	out += '"';
}

void write(const snurra_form &form, QByteArray &out) {
	if (form.kind == snurra_form::STRING) return write_string(form.text, out);
	if (form.kind == snurra_form::SYMBOL) {
		out += form.text.toUtf8();
		return;
	}
	out += '(';
	for (size_t i = 0; i < form.items.size(); ++i) {
		if (i > 0) out += ' ';
		write(form.items[i], out);
	}
	out += ')';
}

constexpr int WIDE = 100;
void write_lines(const snurra_form &form, int depth, QByteArray &out) {
	QByteArray flat;
	write(form, flat);
	bool lists = false;
	for (const snurra_form &item : form.items) lists = lists || item.kind == snurra_form::LIST;
	if (!lists || (depth > 0 && flat.size() <= WIDE)) {
		out += flat;
		return;
	}
	out += '(';
	for (size_t i = 0; i < form.items.size(); ++i) {
		if (form.items[i].kind == snurra_form::LIST && i > 0) out += '\n' + QByteArray(depth + 1, '\t');
		else if (i > 0) out += ' ';
		write_lines(form.items[i], depth + 1, out);
	}
	out += ')';
}

bool reserved(const QString &name) { return name == QLatin1String("list") || name == QLatin1String("true") || name == QLatin1String("false") || name == QLatin1String("null"); }

/* Whether it is (name ...), as a field is. */
bool a_field(const snurra_form &form) {
	if (form.kind != snurra_form::LIST || form.items.empty()) return false;
	const snurra_form &name = form.items[0];
	return name.kind == snurra_form::STRING || (name.kind == snurra_form::SYMBOL && !reserved(name.text));
}
}

snurra_form snurra_form::number(double value) {
	/* None of JSON's, nor of any use here. */
	if (!std::isfinite(value)) return number(0);
	if (value == std::floor(value) && std::abs(value) < 1e15) return symbol(QString::number(qint64(value)));
	return symbol(QString::number(value, 'g', QLocale::FloatingPointShortest));
}

snurra_form snurra_form::named(const QString &name, std::vector<snurra_form> rest) {
	rest.insert(rest.begin(), a_symbol(name) && !reserved(name) ? symbol(name) : string(name));
	return list(std::move(rest));
}

QString snurra_form::head() const { return kind == LIST && !items.empty() && items[0].kind == SYMBOL ? items[0].text : QString(); }

const snurra_form *snurra_form::field(const char *name) const {
	for (const snurra_form &item : items)
		if (item.kind == LIST && !item.items.empty() && item.items[0].is(name)) return &item;
	return nullptr;
}

const snurra_form *snurra_form::value(const char *name) const {
	const snurra_form *const found = field(name);
	return found && found->items.size() > 1 ? &found->items[1] : nullptr;
}

double snurra_form::to_number(double otherwise) const {
	bool ok = false;
	const double value = kind == SYMBOL ? text.toDouble(&ok) : 0;
	return ok && std::isfinite(value) ? value : otherwise;
}

bool snurra_read_form(const QByteArray &bytes, snurra_form &form, QString &why) {
	snurra_form read;
	if (!reader(bytes).whole(read, why)) return false;
	form = std::move(read);
	return true;
}

QByteArray snurra_write_form(const snurra_form &form, bool lines) {
	QByteArray out;
	if (lines) write_lines(form, 0, out);
	else write(form, out);
	return out;
}

std::vector<snurra_form> snurra_fields_of(const QJsonObject &object) {
	std::vector<snurra_form> fields;
	for (auto it = object.constBegin(); it != object.constEnd(); ++it)
		fields.push_back(snurra_form::named(it.key(), it.value().isObject() ? snurra_fields_of(it.value().toObject()) : std::vector<snurra_form>{ snurra_form_of(it.value()) }));
	return fields;
}

snurra_form snurra_form_of(const QJsonValue &value) {
	switch (value.type()) {
	case QJsonValue::Bool: return snurra_form::symbol(value.toBool() ? QStringLiteral("true") : QStringLiteral("false"));
	case QJsonValue::Double: return snurra_form::number(value.toDouble());
	case QJsonValue::String: return snurra_form::string(value.toString());
	case QJsonValue::Object: return snurra_form::list(snurra_fields_of(value.toObject()));
	case QJsonValue::Array: {
		std::vector<snurra_form> items{ snurra_form::symbol(QStringLiteral("list")) };
		const QJsonArray all = value.toArray();
		for (const QJsonValue &one : all) items.push_back(snurra_form_of(one));
		return snurra_form::list(std::move(items));
	}
	default: return snurra_form::symbol(QStringLiteral("null"));
	}
}

QJsonObject snurra_object_of(const snurra_form &form, size_t from) {
	QJsonObject object;
	for (size_t i = from; i < form.items.size(); ++i) {
		const snurra_form &one = form.items[i];
		if (!a_field(one)) continue;
		/* One value after the name; or its fields, be they none. */
		const bool value = one.items.size() == 2 && !a_field(one.items[1]);
		object.insert(one.items[0].text, value ? snurra_json_of(one.items[1]) : QJsonValue(snurra_object_of(one, 1)));
	}
	return object;
}

QJsonValue snurra_json_of(const snurra_form &form) {
	if (form.kind == snurra_form::STRING) return form.text;
	if (form.kind == snurra_form::SYMBOL) {
		if (form.is("true") || form.is("false")) return form.is("true");
		if (form.is("null")) return QJsonValue();
		bool ok = false;
		const double value = form.text.toDouble(&ok);
		return ok && std::isfinite(value) ? QJsonValue(value) : QJsonValue(form.text);
	}
	if (form.items.empty() || !form.items[0].is("list")) return snurra_object_of(form);
	QJsonArray all;
	for (size_t i = 1; i < form.items.size(); ++i) all.append(snurra_json_of(form.items[i]));
	return all;
}
