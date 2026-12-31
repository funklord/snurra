#ifndef SNURRA_SCAN_H
#define SNURRA_SCAN_H

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

/*
 * What is worked out about a tune (project.md #scans; the holder,
 * 2026-12-17: "two versions, the batched version which offers unfailing
 * accuracy (and trumping by better versions), and is exported to other
 * software, and a realtime very fast scanner that fills in when scans
 * haven't been done yet. Replaced by a slow scan when it completes", "a
 * pipeline so that steps that depend on others come out right"): its
 * beats, its key, its stems, the year it sounds like -- each a value with
 * a name, made by a step.
 *
 * A step says which values it needs, and which it only uses where they are
 * there, and has up to two ways of making its own: a quick one, a second at
 * the most, and the full one. The steps are put in order once, so every
 * step is run after those it takes from.
 *
 * A value kept says how it was made: quick or full, the version of that way
 * (raised when it would come out differently), and from what -- a stamp of
 * the values it took, each with its own tier, version and stamp. So what is
 * kept is as good as it can be exactly while its version is the step's and
 * its stamp is what its inputs are now; a better beat grid makes the cues
 * found on the old one stale, by itself, however far down the line they
 * are. Stale, it is shown still, until what takes its place is there.
 */
enum snurra_scan_tier { SNURRA_SCAN_NONE, SNURRA_SCAN_QUICK, SNURRA_SCAN_FULL };

struct snurra_scanned {
	snurra_scan_tier tier = SNURRA_SCAN_NONE;
	int version = 0;
	QString from;        /* the stamp of what it was made from; "" of the file alone */
	QJsonObject value;
	/* What was here and a person said is wrong (snurra_scanner::refuse):
	 * the value is without it then, as where nothing was found, and the
	 * same found again is left out again. */
	QJsonObject refused;
	bool known() const { return tier != SNURRA_SCAN_NONE; }
};
using snurra_scans = QHash<QString, snurra_scanned>;   /* a tune's, by name */

/* What a step is run with: the file, and what it takes from, as kept. */
struct snurra_scan_input {
	QString path;
	const snurra_scans &known;
	std::function<bool()> stop;
	/* Asked for again by a person, by name: made, whatever is kept. */
	QStringList anew;
	/* The value `name`, empty where it is not there. */
	QJsonObject value(const QString &name) const { return known.value(name).value; }
};

struct snurra_scan_step {
	using make_t = std::function<bool(const snurra_scan_input &input, QHash<QString, QJsonObject> &made)>;
	struct given_t {
		QString name;
		int quick = 0, full = 0;   /* the versions of the two ways, 0 for none */
	};
	QString name;
	QList<given_t> gives;
	QStringList needs;   /* not run without: in full, only on these in full */
	QStringList uses;    /* taken where they are there, and made again once they come */
	/* False where nothing could be made: not asked again until what it
	 * is made from changes, or its version. */
	make_t quick, full;
	/* The quick way looks at the file alone, whatever the full one needs. */
	bool quick_alone = false;
	/* Long, or an outside program's: only where asked by name. */
	bool asked_only = false;
};

class snurra_scan_pipeline {
public:
	/* The steps, in an order in which each comes after what it takes from.
	 * A step that needs a value none gives, or two that wait for each
	 * other, are left out, and `why` says so. */
	explicit snurra_scan_pipeline(const std::vector<snurra_scan_step> &steps, QString *why = nullptr);
	const std::vector<snurra_scan_step> &steps() const { return m_steps; }
	/* The step giving `name`, null for none. */
	const snurra_scan_step *step_for(const QString &name) const;

	/* The stamp `step`'s values would have, made of `known` as it is. */
	static QString stamp(const snurra_scan_step &step, const snurra_scans &known);
	/* As good as it can now be made: in full, of this version, of these
	 * inputs. */
	bool fresh(const QString &name, const snurra_scans &known) const;
	/* Whether `made` takes `was`'s place: anything where nothing was; full
	 * over quick, never the other way; of the same tier, no older version. */
	static bool better(const snurra_scanned &made, const snurra_scanned &was);
	/* `value` with what a person said is wrong of it taken out: all, but
	 * of the year the numbers it was told by, which the genre and the
	 * energy are made of too. */
	static QJsonObject without(const QString &name, const QJsonObject &value);
	/* `made` where `was` was refused: found the same or nothing, it is
	 * refused still; found otherwise, it stands. True where refused. */
	static bool refused_still(const QString &name, snurra_scanned &made, const snurra_scanned &was);

	/*
	 * Brings `known` as far as `tier` goes: each step in order whose values
	 * are missing, or in full not fresh, and whose needs are met -- the ones
	 * `wanted`, and all they take from; none named, every step that is not
	 * asked_only. `told` is called after each that made something. True
	 * where something was made. `anew` are made again however good what is
	 * there, one a person refused too.
	 */
	bool run(const QString &path, snurra_scans &known, snurra_scan_tier tier, const QStringList &wanted = {},
	         const std::function<void(const QStringList &names)> &told = nullptr, const std::function<bool()> &stop = nullptr,
	         const QStringList &anew = {}) const;

private:
	QStringList reaching(const QStringList &wanted) const;
	std::vector<snurra_scan_step> m_steps;
};

/* A tune's values as kept: a file each in the cache ("scans/"), by its
 * path, good while its size and time are the same. */
snurra_scans snurra_kept_scans(const QString &path);
void snurra_keep_scans(const QString &path, const snurra_scans &scans);
/* In what is written out, and the other way: {"beats": {"tier": "full",
 * "version": 1, "from": "...", "value": {...}}, ...}. */
QJsonObject snurra_scans_to_json(const snurra_scans &scans);
snurra_scans snurra_scans_from_json(const QJsonObject &json);

#endif
