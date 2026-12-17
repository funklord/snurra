#include "snurra/layout.h"

#include <QBoxLayout>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QSet>
#include <QSplitter>
#include <QStyle>
#include <QXmlStreamReader>

#include <memory>
#include <vector>

namespace {
/* A .ui file as a tree: an element, its attributes, its text, its own. */
struct node {
	QString tag;
	QHash<QString, QString> attributes;
	QString text;
	std::vector<std::unique_ptr<node>> children;

	const node *child(const QString &name) const {
		for (const auto &one : children)
			if (one->tag == name) return one.get();
		return nullptr;
	}
	/* <property name="..."> -> its value's element (<number>, <enum>, <size>, ...). */
	const node *property(const QString &name) const {
		for (const auto &one : children)
			if (one->tag == QLatin1String("property") && one->attributes.value(QStringLiteral("name")) == name)
				return one->children.empty() ? nullptr : one->children.front().get();
		return nullptr;
	}
};

std::unique_ptr<node> read(const QByteArray &ui, QString *error) {
	QXmlStreamReader reader(ui);
	std::unique_ptr<node> root;
	std::vector<node *> open;
	int depth = 0;
	while (!reader.atEnd()) {
		reader.readNext();
		if (reader.isStartElement()) {
			/* A layout is a few dozen elements deep at most; a file nesting
			 * past that is not one, and each level is a call below. */
			if (++depth > 64) {
				if (error) *error = QStringLiteral("nested too deep to be a layout");
				return nullptr;
			}
			auto made = std::make_unique<node>();
			made->tag = reader.name().toString();
			for (const QXmlStreamAttribute &one : reader.attributes()) made->attributes.insert(one.name().toString(), one.value().toString());
			node *at = made.get();
			if (open.empty()) root = std::move(made);
			else open.back()->children.push_back(std::move(made));
			open.push_back(at);
		} else if (reader.isEndElement()) {
			--depth;
			if (!open.empty()) open.pop_back();
		} else if (reader.isCharacters() && !open.empty()) {
			open.back()->text += reader.text();
		}
	}
	if (reader.hasError()) {
		if (error) *error = QStringLiteral("not a .ui file: %1 (line %2)").arg(reader.errorString()).arg(reader.lineNumber());
		return nullptr;
	}
	if (!root || root->tag != QLatin1String("ui") || !root->child(QStringLiteral("widget"))) {
		if (error) *error = QStringLiteral("not a layout: a .ui file whose top widget has a layout is");
		return nullptr;
	}
	return root;
}

/* The widget whose layout is the one laid out: the top one, or the one
 * named `inside` wherever it is -- none where it has no layout. */
const node *top_of(const node &at, const QString &inside) {
	if (inside.isEmpty()) {
		const node *top = at.child(QStringLiteral("widget"));
		return top && top->child(QStringLiteral("layout")) ? top : nullptr;
	}
	if (at.tag == QLatin1String("widget") && at.attributes.value(QStringLiteral("name")) == inside)
		return at.child(QStringLiteral("layout")) ? &at : nullptr;
	for (const auto &one : at.children)
		if (const node *found = top_of(*one, inside)) return found;
	return nullptr;
}

const node *top_or_say(const node *root, const QString &inside, QString *error) {
	if (!root) return nullptr;
	const node *top = top_of(*root, inside);
	if (!top && error)
		*error = inside.isEmpty() ? QStringLiteral("not a layout: a .ui file whose top widget has a layout is")
		                          : QStringLiteral("nothing laid out inside \"%1\"").arg(inside);
	return top;
}

/* The slots `widget` and what it holds name, each once. */
bool collect(const node &at, const QHash<QString, QWidget *> &named, QStringList &found, QString *error) {
	if (at.tag == QLatin1String("widget")) {
		const QString name = at.attributes.value(QStringLiteral("name"));
		if (named.contains(name)) {
			if (found.contains(name)) {
				if (error) *error = QStringLiteral("the slot \"%1\" is placed twice").arg(name);
				return false;
			}
			found << name;
			return true;   /* a slot is a slot: what Designer put inside it is not read */
		}
	}
	for (const auto &one : at.children)
		if (!collect(*one, named, found, error)) return false;
	return true;
}

QSize size_of(const node *value) {
	if (!value || value->tag != QLatin1String("size")) return QSize(-1, -1);
	const node *w = value->child(QStringLiteral("width"));
	const node *h = value->child(QStringLiteral("height"));
	return QSize(w ? w->text.toInt() : -1, h ? h->text.toInt() : -1);
}

Qt::Alignment alignment_of(const QString &text) {
	Qt::Alignment found;
	for (const QString &part : text.split(QLatin1Char('|'), Qt::SkipEmptyParts)) {
		const QString word = part.trimmed().section(QStringLiteral("::"), -1);
		if (word == QLatin1String("AlignLeft")) found |= Qt::AlignLeft;
		else if (word == QLatin1String("AlignRight")) found |= Qt::AlignRight;
		else if (word == QLatin1String("AlignHCenter")) found |= Qt::AlignHCenter;
		else if (word == QLatin1String("AlignTop")) found |= Qt::AlignTop;
		else if (word == QLatin1String("AlignBottom")) found |= Qt::AlignBottom;
		else if (word == QLatin1String("AlignVCenter")) found |= Qt::AlignVCenter;
		else if (word == QLatin1String("AlignCenter")) found |= Qt::AlignCenter;
	}
	return found;
}

QList<int> numbers(const QString &text) {
	QList<int> out;
	for (const QString &part : text.split(QLatin1Char(','), Qt::SkipEmptyParts)) out << part.trimmed().toInt();
	return out;
}

class builder {
public:
	builder(const QHash<QString, QWidget *> &named, QList<QPointer<QWidget>> &made) : m_slots(named), m_made(made) {}
	QSet<QString> placed;
	QList<QPair<QString, QPointer<QWidget>>> sections;
	QList<QPair<QStringList, QPointer<QWidget>>> absent;

	QWidget *widget(const node &at, QWidget *parent) {
		const QString name = at.attributes.value(QStringLiteral("name"));
		if (QWidget *slot = m_slots.value(name)) {
			placed.insert(name);
			return slot;
		}
		const QString kind = at.attributes.value(QStringLiteral("class"));
		QWidget *made = nullptr;
		if (kind == QLatin1String("QSplitter")) {
			const node *orientation = at.property(QStringLiteral("orientation"));
			QSplitter *splitter = new QSplitter(orientation && orientation->text.contains(QLatin1String("Vertical")) ? Qt::Vertical : Qt::Horizontal,
			                                    parent);
			splitter->setChildrenCollapsible(false);
			for (const auto &one : at.children)
				if (one->tag == QLatin1String("widget")) splitter->addWidget(widget(*one, splitter));
			made = splitter;
		} else {
			QFrame *frame = new QFrame(parent);
			if (kind == QLatin1String("QFrame") || kind == QLatin1String("QGroupBox")) frame->setFrameShape(QFrame::StyledPanel);
			if (const node *inner = at.child(QStringLiteral("layout"))) frame->setLayout(layout(*inner, frame));
			made = frame;
		}
		made->setObjectName(name);
		const QSize least = size_of(at.property(QStringLiteral("minimumSize")));
		const QSize most = size_of(at.property(QStringLiteral("maximumSize")));
		if (least.width() >= 0) made->setMinimumSize(least);
		if (most.width() >= 0) made->setMaximumSize(most);
		if (const node *section = at.property(QStringLiteral("section"))) sections.append({ section->text.trimmed(), made });
		if (const node *hidden = at.property(QStringLiteral("not_in"))) absent.append({ hidden->text.split(QLatin1Char(' '), Qt::SkipEmptyParts), made });
		m_made << made;
		return made;
	}

	QLayout *layout(const node &at, QWidget *parent) {
		const QString kind = at.attributes.value(QStringLiteral("class"));
		QLayout *made = nullptr;
		QBoxLayout *box = nullptr;
		QGridLayout *grid = nullptr;
		if (kind == QLatin1String("QHBoxLayout")) made = box = new QHBoxLayout;
		else if (kind == QLatin1String("QVBoxLayout")) made = box = new QVBoxLayout;
		else made = grid = new QGridLayout;   /* QGridLayout, and a QFormLayout read as its grid */
		made->setObjectName(at.attributes.value(QStringLiteral("name")));
		if (const node *spacing = at.property(QStringLiteral("spacing"))) made->setSpacing(spacing->text.toInt());
		if (grid) {
			if (const node *across = at.property(QStringLiteral("horizontalSpacing"))) grid->setHorizontalSpacing(across->text.toInt());
			if (const node *down = at.property(QStringLiteral("verticalSpacing"))) grid->setVerticalSpacing(down->text.toInt());
		}
		/* Margins only as the file sets them: a layout's own are the
		 * style's, resolved once it is on its widget, and setting what a
		 * fresh layout reports set them to nothing. */
		const node *sides[4] = { at.property(QStringLiteral("leftMargin")), at.property(QStringLiteral("topMargin")),
		                         at.property(QStringLiteral("rightMargin")), at.property(QStringLiteral("bottomMargin")) };
		if (sides[0] || sides[1] || sides[2] || sides[3]) {
			const int fallback = parent ? parent->style()->pixelMetric(QStyle::PM_LayoutLeftMargin) : 9;
			auto side = [&](int i) { return sides[i] ? sides[i]->text.toInt() : fallback; };
			made->setContentsMargins(side(0), side(1), side(2), side(3));
		}
		const QList<int> stretch = numbers(at.attributes.value(QStringLiteral("stretch")));
		int index = 0;
		for (const auto &item : at.children) {
			if (item->tag != QLatin1String("item") || item->children.empty()) continue;
			const node &inside = *item->children.front();
			const int factor = index < stretch.size() ? stretch[index] : 0;
			const Qt::Alignment align = alignment_of(item->attributes.value(QStringLiteral("alignment")));
			const int row = item->attributes.value(QStringLiteral("row")).toInt();
			const int column = item->attributes.value(QStringLiteral("column")).toInt();
			const int rows = std::max(1, item->attributes.value(QStringLiteral("rowspan"), QStringLiteral("1")).toInt());
			const int columns = std::max(1, item->attributes.value(QStringLiteral("colspan"), QStringLiteral("1")).toInt());
			if (inside.tag == QLatin1String("widget")) {
				QWidget *one = widget(inside, parent);
				if (box) box->addWidget(one, factor, align);
				else grid->addWidget(one, row, column, rows, columns, align);
			} else if (inside.tag == QLatin1String("layout")) {
				QLayout *one = layout(inside, parent);
				if (box) box->addLayout(one, factor);
				else grid->addLayout(one, row, column, rows, columns, align);
			} else if (inside.tag == QLatin1String("spacer")) {
				const node *orientation = inside.property(QStringLiteral("orientation"));
				const bool vertical = orientation && orientation->text.contains(QLatin1String("Vertical"));
				QSize hint = size_of(inside.property(QStringLiteral("sizeHint")));
				if (hint.width() < 0) hint = QSize(0, 0);
				/* Designer's spacers expand along their own direction. */
				QSpacerItem *space = new QSpacerItem(hint.width(), hint.height(), vertical ? QSizePolicy::Minimum : QSizePolicy::Expanding,
				                                     vertical ? QSizePolicy::Expanding : QSizePolicy::Minimum);
				if (box) {
					box->addItem(space);
					if (factor > 0) box->setStretch(box->count() - 1, factor);
				} else {
					grid->addItem(space, row, column, rows, columns);
				}
			}
			++index;
		}
		if (grid) {
			const QList<int> rows = numbers(at.attributes.value(QStringLiteral("rowstretch")));
			const QList<int> columns = numbers(at.attributes.value(QStringLiteral("columnstretch")));
			for (int i = 0; i < rows.size(); ++i) grid->setRowStretch(i, rows[i]);
			for (int i = 0; i < columns.size(); ++i) grid->setColumnStretch(i, columns[i]);
		}
		return made;
	}

private:
	const QHash<QString, QWidget *> &m_slots;
	QList<QPointer<QWidget>> &m_made;
};
}   // namespace

QStringList snurra_layout::placed(const QByteArray &ui, const QHash<QString, QWidget *> &named, QString *error, const QString &inside) {
	std::unique_ptr<node> root = read(ui, error);
	QStringList found;
	const node *top = top_or_say(root.get(), inside, error);
	if (!top) return found;
	/* What the top widget's own layout holds: a slot named `inside` is
	 * the frame, not one of its own slots. */
	for (const auto &one : top->children)
		if (!collect(*one, named, found, error)) return QStringList();
	return found;
}

bool snurra_layout::apply(QWidget *host, const QByteArray &ui, const QHash<QString, QWidget *> &named, QString *error, const QString &inside) {
	std::unique_ptr<node> root = read(ui, error);
	QStringList found;
	const node *top = top_or_say(root.get(), inside, error);
	if (!top) return false;
	for (const auto &one : top->children)
		if (!collect(*one, named, found, error)) return false;
	/* Each slot back on the host -- hidden by the move, so whether it was
	 * hidden by its own choice is kept -- and the old arrangement gone. */
	QHash<QWidget *, bool> hidden;
	for (QWidget *slot : named) {
		/* Hidden because the last layout left it out is not its own
		 * choice: compact, without the waveforms, then snurra's had
		 * kept them hidden (2026-12-08). */
		bool ours = false;
		for (const QPointer<QWidget> &one : std::as_const(m_left_out)) ours = ours || one == slot;
		hidden.insert(slot, slot->isHidden() && !ours);
		slot->setParent(host);
	}
	m_left_out.clear();
	delete host->layout();
	for (const QPointer<QWidget> &one : std::as_const(m_made))
		if (one) delete one.data();
	m_made.clear();
	builder build(named, m_made);
	QLayout *made = build.layout(*top->child(QStringLiteral("layout")), host);
	made->setSizeConstraint(m_free ? QLayout::SetNoConstraint : QLayout::SetDefaultConstraint);
	if (m_free) host->setMinimumSize(0, 0);   /* the last one's */
	host->setLayout(made);
	/* Shown now, not at Qt's next turn of the event loop: a layout
	 * switched is whole when this returns. */
	for (const QPointer<QWidget> &one : std::as_const(m_made))
		if (one) one->show();
	m_sections = build.sections;
	m_absent = build.absent;
	const node *touch = root->child(QStringLiteral("widget"))->property(QStringLiteral("touch"));
	m_touch = touch && touch->text.trimmed() == QLatin1String("true");
	for (auto it = named.constBegin(); it != named.constEnd(); ++it) {
		const bool placed = build.placed.contains(it.key());
		it.value()->setVisible(placed && !hidden.value(it.value()));
		if (!placed && !hidden.value(it.value())) m_left_out << it.value();
	}
	/* And laid out now: a host whose size the switch did not change is
	 * sent nothing that would, and a deck switched from Traktor's to
	 * compact kept Traktor's places in two runs of six (2026-12-08). */
	host->layout()->activate();
	return true;
}

QStringList snurra_layout::sections() const {
	QStringList found;
	for (const auto &one : m_sections)
		if (!found.contains(one.first)) found << one.first;
	return found;
}

void snurra_layout::show_section(const QString &name) {
	for (const auto &one : std::as_const(m_sections))
		if (one.second) one.second->setVisible(one.first == name);
	for (const auto &one : std::as_const(m_absent))
		if (one.second) one.second->setVisible(!one.first.contains(name));
}
