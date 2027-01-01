#ifndef SNURRA_SEXPR_H
#define SNURRA_SEXPR_H

#include <QByteArray>
#include <QJsonValue>
#include <QString>

#include <vector>

/*
 * S-expressions, the form snurra's notes of a tune are written in (the
 * holder, 2027-01-01: "why are we storing them as json? why not s-expr?").
 * hull's readable syntax: lists, symbols, "strings" and ; comments, UTF-8.
 * A number is a symbol that reads as one.
 *
 * From a file anybody may have made: bounded in size and depth, and what
 * is not a whole document is none.
 */
struct snurra_form {
	enum kind_t { LIST, SYMBOL, STRING };
	kind_t kind = LIST;
	QString text;                     /* a symbol's name, a string's characters */
	std::vector<snurra_form> items;   /* a list's */

	static snurra_form list(std::vector<snurra_form> items = {}) { return { LIST, {}, std::move(items) }; }
	static snurra_form symbol(const QString &name) { return { SYMBOL, name, {} }; }
	static snurra_form string(const QString &text) { return { STRING, text, {} }; }
	/* As few digits as read back the same. */
	static snurra_form number(double value);
	/* (name rest...) */
	static snurra_form named(const QString &name, std::vector<snurra_form> rest = {});

	bool is(const char *name) const { return kind == SYMBOL && text == QLatin1String(name); }
	/* A list's first symbol, empty where it opens with none. */
	QString head() const;
	/* The first list in this one that opens with `name`, or null; and
	 * what stands after that name in it, or null. */
	const snurra_form *field(const char *name) const;
	const snurra_form *value(const char *name) const;
	double to_number(double otherwise = 0) const;

	bool operator==(const snurra_form &other) const { return kind == other.kind && text == other.text && items == other.items; }
	bool operator!=(const snurra_form &other) const { return !(*this == other); }
};

constexpr int SNURRA_SEXPR_DEPTH = 32;
constexpr qsizetype SNURRA_SEXPR_LARGEST = 4 << 20;

/* The one form `bytes` hold, comments and space around it aside. False
 * with where and why it is not one. */
bool snurra_read_form(const QByteArray &bytes, snurra_form &form, QString &why);
/* On one line; or for a person, a list that is long a line for each list
 * in it, by tabs. */
QByteArray snurra_write_form(const snurra_form &form, bool lines = false);

/* JSON's values, and back the same: an object's are its fields, (name
 * value), a field that is an object itself with its own fields after its
 * name; an array is (list ...). A name that is no symbol, or is one of
 * list, true, false and null, is a string. */
std::vector<snurra_form> snurra_fields_of(const QJsonObject &object);
snurra_form snurra_form_of(const QJsonValue &value);
/* The fields among a form's items from `from` on; what is none is left. */
QJsonObject snurra_object_of(const snurra_form &form, size_t from = 0);
QJsonValue snurra_json_of(const snurra_form &form);

#endif
