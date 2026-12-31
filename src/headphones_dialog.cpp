/*
 * The headphones chosen on screen (headphones_dialog.h).
 */
#include "snurra/headphones_dialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>

#include <cmath>

#include "snurra/controls.h"
#include "snurra/embed.h"
#include "snurra/output.h"
#include "snurra/tile.h"
#include "qtkit/qtkit_wrapping_label.h"

snurra_headphones_dialog::snurra_headphones_dialog(snurra_dj *decks, bool touch, QWidget *parent) : QDialog(parent), m_decks(decks) {
	setObjectName(QStringLiteral("snurra-headphones"));
	setWindowTitle(tr("Headphones"));
	auto *column = new QVBoxLayout(this);
	column->addWidget(new qtkit_wrapping_label(tr("Hear a deck before the room does: \"listen\" on a deck puts it in the headphones. With one output, a splitter cable "
	                                              "gives the mix one side of it and the headphones the other, each in mono."),
	                                           this));
	auto *form = new QFormLayout;
	form->setRowWrapPolicy(QFormLayout::WrapLongRows);
	column->addLayout(form);
	m_where = new snurra_choice(this);
	m_where->setObjectName(QStringLiteral("snurra-headphones-where"));
	m_where->setAccessibleName(tr("Where the headphones are"));
	m_where->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_where->setMinimumContentsLength(18);
	m_where->addItem(tr("None"), QString());
	m_where->addItem(tr("This output's right side, the mix on its left"), QStringLiteral("split:right"));
	m_where->addItem(tr("This output's left side, the mix on its right"), QStringLiteral("split:left"));
	for (const snurra_output_device &one : snurra_output_devices()) m_where->addItem(one.name, one.spec);
	const QString now = m_decks->headphones();
	if (m_where->findData(now) < 0) m_where->addItem(now, now);   /* one unplugged since */
	form->addRow(tr("On"), m_where);
	auto slider = [this, form](const QString &name, const QString &said, const char *object) {
		auto *made = new QSlider(Qt::Horizontal, this);
		made->setObjectName(QLatin1String(object));
		made->setRange(0, 100);
		made->setAccessibleName(said);
		made->setToolTip(said);
		form->addRow(name, made);
		return made;
	};
	m_level = slider(tr("Level"), tr("How loud the headphones are"), "snurra-headphones-level");
	m_mix = slider(tr("Mix"), tr("What the headphones hear: the deck alone at the left, the room's mix alone at the right"), "snurra-headphones-mix");
	m_said = new qtkit_wrapping_label(QString(), this);
	m_said->hide();
	column->addWidget(m_said);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	column->addWidget(buttons);
	if (touch) {
		m_where->set_touch(true);
		for (QWidget *one : { static_cast<QWidget *>(m_where), static_cast<QWidget *>(m_level), static_cast<QWidget *>(m_mix),
		                      static_cast<QWidget *>(buttons->button(QDialogButtonBox::Close)) })
			one->setMinimumHeight(snurra_tile::TOUCH);
	}
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_where, &QComboBox::activated, this, [this](int index) {
		QString why;
		const bool taken = m_decks->set_headphones(m_where->itemData(index).toString(), &why);
		m_said->setText(why);
		m_said->setVisible(!taken);
		show_chosen();
	});
	connect(m_level, &QSlider::valueChanged, this, [this](int at) { m_decks->set_headphones_level(float(at) / 100); });
	connect(m_mix, &QSlider::valueChanged, this, [this](int at) { m_decks->set_headphones_mix(float(at) / 100); });
	show_chosen();
}

void snurra_headphones_dialog::show_chosen() {
	m_where->setCurrentIndex(std::max(0, m_where->findData(m_decks->headphones())));
	const float level = m_decks->headphones_level();
	m_level->setEnabled(level >= 0);
	m_mix->setEnabled(level >= 0);
	const QSignalBlocker still(m_level), still_too(m_mix);
	m_level->setValue(level < 0 ? 100 : int(std::lround(level * 100)));
	m_mix->setValue(int(std::lround(std::max(0.0f, m_decks->headphones_mix()) * 100)));
}
