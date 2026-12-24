#include "snurra/follower_drawer.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QSettings>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include "snurra/controls.h"

#include <QPointer>
#include "snurra/follower_panel.h"
#include "snurra/follower_rack.h"
#include "snurra/mixer.h"

namespace {
QSettings settings() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")); }
const QString OPEN = QStringLiteral("followers/drawer");

/* Two views of one value: either moved moves the other, and the second
 * setting, to the same value, says nothing more. */
void together(QAbstractSlider *a, QAbstractSlider *b) {
	b->setValue(a->value());
	QObject::connect(a, &QAbstractSlider::valueChanged, b, &QAbstractSlider::setValue);
	QObject::connect(b, &QAbstractSlider::valueChanged, a, &QAbstractSlider::setValue);
}
}

snurra_follower_drawer::snurra_follower_drawer(snurra_follower_rack *rack, snurra_mixer *mixer, QWidget *view)
        : QFrame(view), m_rack(rack), m_mixer(mixer) {
	setObjectName(QStringLiteral("snurra-follower-drawer"));
	setFrameShape(QFrame::StyledPanel);
	setFrameShadow(QFrame::Raised);
	setAutoFillBackground(true);
	QVBoxLayout *all = new QVBoxLayout(this);
	all->setContentsMargins(4, 0, 4, 0);
	m_scroll = new QScrollArea(this);
	m_scroll->setFrameShape(QFrame::NoFrame);
	m_scroll->setWidgetResizable(true);
	m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	all->addWidget(m_scroll);
	m_handle = new QToolButton(mixer);
	m_handle->setObjectName(QStringLiteral("snurra-follower-drawer-handle"));
	m_handle->setAccessibleName(tr("The followers' faders"));
	m_handle->setToolTip(tr("The followers' levels, pulled out beside the channels' faders"));
	m_handle->setCheckable(true);
	m_handle->setAutoRaise(true);
	m_handle->setFixedWidth(fontMetrics().height());
	m_handle->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
	mixer->set_handle(m_handle);
	hide();
	fill();
	connect(rack, &snurra_follower_rack::devices_changed, this, &snurra_follower_drawer::fill);
	connect(m_handle, &QToolButton::toggled, this, [this](bool open) {
		if (open) settings().setValue(OPEN, true);
		else settings().remove(OPEN);
		place();
	});
	mixer->installEventFilter(this);
	view->installEventFilter(this);
	m_handle->setChecked(settings().value(OPEN, false).toBool());
	place();
}

bool snurra_follower_drawer::open() const { return m_handle->isChecked(); }

void snurra_follower_drawer::set_open(bool open) { m_handle->setChecked(open); }

/* A strip a device, anew for each change of them. */
void snurra_follower_drawer::fill() {
	m_controls.clear();
	m_body = new QWidget;
	QHBoxLayout *row = new QHBoxLayout(m_body);
	row->setContentsMargins(0, 0, 0, 0);
	row->setSpacing(2);
	const int size = fontMetrics().height() * 7 / 4;   /* a strip's knob (mixer.cpp) */
	/* A fill by them all, where a hand is as they play. */
	if (!m_rack->devices().isEmpty()) {
		QToolButton *fill = new QToolButton(m_body);
		fill->setObjectName(QStringLiteral("snurra-fill-strip"));
		fill->setText(tr("FILL"));
		fill->setAccessibleName(m_rack->fill_button()->accessibleName());
		fill->setToolTip(m_rack->fill_button()->toolTip());
		fill->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
		connect(fill, &QToolButton::pressed, m_rack, [rack = m_rack] { rack->fill(); });
		row->addWidget(fill);
		m_controls.append({ QStringLiteral("fill"), fill });
	}
	for (const QString &word : m_rack->devices()) {
		snurra_follower_panel *panel = m_rack->panel(word);
		QWidget *strip = new QWidget(m_body);
		strip->setObjectName(QStringLiteral("snurra-%1-strip").arg(word));
		QVBoxLayout *column = new QVBoxLayout(strip);
		column->setContentsMargins(0, 0, 0, 0);
		column->setSpacing(1);
		QToolButton *on = new QToolButton(strip);
		on->setObjectName(QStringLiteral("snurra-%1-strip-on").arg(word));
		on->setText(m_rack->short_name(word));
		on->setCheckable(true);
		on->setAccessibleName(panel->on_button()->accessibleName());
		on->setToolTip(panel->on_button()->toolTip());
		snurra_show_on(on);
		on->setChecked(panel->on());
		connect(on, &QToolButton::toggled, panel->on_button(), &QToolButton::setChecked);
		connect(panel->on_button(), &QToolButton::toggled, on, &QToolButton::setChecked);
		column->addWidget(on, 0, Qt::AlignHCenter);
		QAbstractSlider *level = panel->slider("level"), *dynamics = panel->slider("dynamics");
		snurra_fader *fader = new snurra_fader(Qt::Vertical, strip);
		fader->setObjectName(QStringLiteral("snurra-%1-strip-level").arg(word));
		fader->setRange(level->minimum(), level->maximum());
		if (const snurra_fader *its = qobject_cast<const snurra_fader *>(level)) fader->set_home(its->home());
		fader->setAccessibleName(level->accessibleName());
		snurra_say_value(fader, [level = QPointer<QAbstractSlider>(level)](int value) { return level ? snurra_value_said(level) : QString::number(value); });
		fader->setToolTip(level->toolTip());
		fader->setMinimumHeight(size * 2);
		column->addWidget(fader, 1, Qt::AlignHCenter);
		QLabel *said = new QLabel(tr("dynamics").toUpper(), strip);
		QFont small = said->font();
		snurra_scale_font(small, 0.8);
		said->setFont(small);
		said->setAlignment(Qt::AlignHCenter);
		column->addWidget(said);
		snurra_knob *knob = new snurra_knob(strip);
		knob->setObjectName(QStringLiteral("snurra-%1-strip-dynamics").arg(word));
		knob->setRange(dynamics->minimum(), dynamics->maximum());
		knob->setNotchesVisible(true);
		knob->setFixedSize(size, size);
		knob->setAccessibleName(dynamics->accessibleName());
		snurra_say_value(knob, [dynamics = QPointer<QAbstractSlider>(dynamics)](int value) { return dynamics ? snurra_value_said(dynamics) : QString::number(value); });
		knob->setToolTip(dynamics->toolTip());
		column->addWidget(knob, 0, Qt::AlignHCenter);
		together(level, fader);
		together(dynamics, knob);
		row->addWidget(strip);
		m_controls.append({ word + QStringLiteral("_on"), on });
		m_controls.append({ word + QStringLiteral("_level"), fader });
		m_controls.append({ word + QStringLiteral("_dynamics"), knob });
	}
	if (m_rack->devices().isEmpty()) row->addWidget(new QLabel(tr("No followers: FOLLOWERS adds them"), m_body));
	m_scroll->setWidget(m_body);   /* the last one deleted */
	place_soon();
}

/* Beside the mixer, as tall as it, over the decks: as wide as its strips, or as that room. */
void snurra_follower_drawer::place() {
	QWidget *view = parentWidget();
	const bool out = open() && m_mixer->isVisibleTo(view);
	const QRect mixer(m_mixer->mapTo(view, QPoint(0, 0)), m_mixer->size());
	const int left = mixer.left(), right = view->width() - mixer.right() - 1;
	/* To the right unless the mixer is near that edge: there it covers a
	 * deck's empty side, where to the left it took deck A's play button. */
	const bool rightward = 2 * right >= left;
	m_mixer->set_handle(m_handle, !rightward);
	m_handle->setArrowType(rightward == open() ? Qt::LeftArrow : Qt::RightArrow);
	if (!out) {
		hide();
		return;
	}
	const QMargins around = layout()->contentsMargins();
	const int wanted = m_body->sizeHint().width() + around.left() + around.right() + 2 * frameWidth();
	const int wide = std::min(wanted, rightward ? right : left);
	setGeometry(rightward ? mixer.right() + 1 : mixer.left() - wide, mixer.top(), wide, mixer.height());
	show();
	raise();
}

/* Once what moves the mixer has finished laying out. */
void snurra_follower_drawer::place_soon() {
	if (m_placing) return;
	m_placing = true;
	QTimer::singleShot(0, this, [this] {
		m_placing = false;
		place();
	});
}

bool snurra_follower_drawer::eventFilter(QObject *watched, QEvent *event) {
	switch (event->type()) {
	case QEvent::Resize:
	case QEvent::Move:
	case QEvent::Show:
	case QEvent::Hide:
	case QEvent::ParentChange:
	case QEvent::LayoutRequest: place_soon(); break;
	default: break;
	}
	return QFrame::eventFilter(watched, event);
}
