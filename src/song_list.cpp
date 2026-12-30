/*
 * A list of songs beside what the library has of them (song_list.h).
 */
#include "snurra/song_list.h"

#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QGuiApplication>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "snurra/names.h"

namespace {
QString said_of(const snurra_song &song) {
	return song.artist.isEmpty() ? song.title : song.artist + QStringLiteral(" - ") + song.title;
}
}

snurra_song_list::snurra_song_list(const QString &name, const std::vector<row_t> &rows, QWidget *parent) : QDialog(parent), m_rows(rows) {
	setObjectName(QStringLiteral("snurra-song-list"));
	setWindowTitle(tr("Songs of %1").arg(name));
	auto *column = new QVBoxLayout(this);
	int counts[4] = {};
	for (const row_t &row : m_rows) ++counts[row.answer.have];
	QStringList parts{ tr("%1 of %2 are here").arg(counts[snurra_song_answer::held]).arg(m_rows.size()) };
	if (const int other = counts[snurra_song_answer::other_version]) parts << tr("%1 in another version only").arg(other);
	if (const int unsure = counts[snurra_song_answer::unsure]) parts << tr("%1 not sure").arg(unsure);
	auto *said = new QLabel(parts.join(QStringLiteral(", ")), this);
	said->setObjectName(QStringLiteral("snurra-song-list-said"));
	said->setWordWrap(true);
	said->setToolTip(tr("Told by names and tags, not by ear: look at the file beside a song. A radio edit, an extended mix and the original count as one song; a remix is its own"));
	column->addWidget(said);

	m_table = new QTableWidget(int(m_rows.size()), 3, this);
	m_table->setObjectName(QStringLiteral("snurra-song-list-table"));
	m_table->setAccessibleName(windowTitle());
	m_table->setHorizontalHeaderLabels({ tr("Song"), tr("Here"), tr("File") });
	m_table->verticalHeader()->hide();
	m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->setTabKeyNavigation(false);   /* Tab goes on to the buttons */
	for (int i = 0; i < int(m_rows.size()); ++i) {
		const row_t &row = m_rows[size_t(i)];
		auto *song = new QTableWidgetItem(said_of(row.song));
		song->setToolTip(song->text());
		/* A missing one has no file to tick. */
		Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
		if (!row.answer.path.isEmpty()) {
			flags |= Qt::ItemIsUserCheckable;
			song->setCheckState(row.answer.have == snurra_song_answer::held ? Qt::Checked : Qt::Unchecked);
		}
		song->setFlags(flags);
		m_table->setItem(i, 0, song);
		const QString have = row.answer.have == snurra_song_answer::held            ? tr("Yes")
		                     : row.answer.have == snurra_song_answer::other_version ? tr("Another version")
		                     : row.answer.have == snurra_song_answer::unsure        ? tr("Not sure")
		                                                                            : tr("No");
		m_table->setItem(i, 1, new QTableWidgetItem(have));
		auto *file = new QTableWidgetItem(row.answer.path.isEmpty() ? QString() : snurra_shown_name(row.answer.path));
		file->setToolTip(QDir::toNativeSeparators(row.answer.path));
		m_table->setItem(i, 2, file);
	}
	m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
	column->addWidget(m_table, 1);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	m_make = buttons->addButton(tr("Make a playlist"), QDialogButtonBox::ActionRole);
	m_make->setObjectName(QStringLiteral("snurra-song-list-make"));
	m_make->setToolTip(tr("A playlist of the songs ticked, in the list's order"));
	m_copy = buttons->addButton(tr("Copy the others"), QDialogButtonBox::ActionRole);
	m_copy->setObjectName(QStringLiteral("snurra-song-list-copy"));
	m_copy->setToolTip(tr("The songs not ticked, as text, a line each"));
	column->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_make, &QPushButton::clicked, this, [this, name] {
		emit playlist_wanted(name, ticked());
		accept();
	});
	connect(m_copy, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(others()); });
	connect(m_table, &QTableWidget::itemChanged, this, [this] { count(); });
	count();
	resize(fontMetrics().averageCharWidth() * 110, fontMetrics().height() * 32);
}

void snurra_song_list::count() {
	const int many = int(ticked().size());
	m_make->setEnabled(many > 0);
	m_copy->setEnabled(!others().isEmpty());
}

QStringList snurra_song_list::ticked() const {
	QStringList paths;
	for (int i = 0; i < m_table->rowCount(); ++i) {
		const QString &path = m_rows[size_t(i)].answer.path;
		if (!path.isEmpty() && m_table->item(i, 0)->checkState() == Qt::Checked) paths << path;
	}
	paths.removeDuplicates();
	return paths;
}

QString snurra_song_list::others() const {
	QStringList lines;
	for (int i = 0; i < m_table->rowCount(); ++i)
		if (m_rows[size_t(i)].answer.path.isEmpty() || m_table->item(i, 0)->checkState() != Qt::Checked) lines << said_of(m_rows[size_t(i)].song);
	return lines.join(QLatin1Char('\n'));
}
