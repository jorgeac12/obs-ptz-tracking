/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "camera-panel.hpp"
#include "tracking-camera.hpp"
#include "wrap-row.hpp"

#include <obs-module.h>

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QBoxLayout>
#include <QFormLayout>
#include <QEvent>
#include <QResizeEvent>
#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QCheckBox>
#include <QButtonGroup>
#include <QSlider>
#include <QFrame>
#include <QSignalBlocker>
#include <QFont>
#include <QFontMetrics>
#include <QTimer>

#include <algorithm>

using namespace ptztrack;

static QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

CameraPanel::CameraPanel(TrackingCamera *camera, QWidget *parent) : QWidget(parent), m_camera(camera)
{
	buildUi();

	connect(m_camera, &TrackingCamera::stateChanged, this, &CameraPanel::syncFromState);
	connect(m_camera, &TrackingCamera::onlineChanged, this, &CameraPanel::syncOnline);
	connect(m_camera, &TrackingCamera::busyChanged, this, &CameraPanel::syncBusy);
	connect(m_camera, &TrackingCamera::commandFinished, this, &CameraPanel::onCommandFinished);
	connect(m_camera, &TrackingCamera::onAirChanged, this, &CameraPanel::syncOnAir);

	syncOnline(m_camera->online());
	syncOnAir(m_camera->onAir());
	syncFromState();
}

// Live operation is mouse-only. Controls never take keyboard focus, so:
//  - disabling a control while a command is in flight cannot make Qt move the
//    focus to the next camera's panel (which made the scroll area jump there);
//  - a stray Space/arrow key in the dock can never toggle tracking or nudge a
//    setting on a live camera.
static void mouseOnly(QWidget *w)
{
	w->setFocusPolicy(Qt::NoFocus);
}

// Sliders commit only on release of a drag. A click on the groove (page step)
// would change the value without a drag, so the panel would show a value the
// camera never got; committing it instead is worse, because Qt keeps
// auto-repeating the step (the slider gets disabled mid-click and never sees
// the release) and that would fire a burst of commands. A zero page step makes
// groove clicks inert: drag the handle to change the value.
static void noGrooveStep(QSlider *s)
{
	s->setPageStep(0);
}

// Eats wheel events on combos and sliders and lets them reach the scroll area,
// so scrolling the dock never changes the mode (which would send a command) or
// moves a slider to a value that is never committed.
class WheelToParent : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *obj, QEvent *event) override
	{
		if (event->type() == QEvent::Wheel) {
			event->ignore();
			return true;
		}
		return QObject::eventFilter(obj, event);
	}
};

void CameraPanel::buildUi()
{
	auto *wheelGuard = new WheelToParent(this);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(6);

	// --- header: status dot + name | big track toggle ---
	// Side by side when there is room, stacked (toggle full width) when narrow.
	m_header = new QBoxLayout(QBoxLayout::LeftToRight);
	m_header->setSpacing(6);

	auto *nameRow = new QHBoxLayout();
	nameRow->setSpacing(4);
	m_statusDot = new QLabel(QStringLiteral("●"));
	m_statusDot->setToolTip(T("Camera.Status"));
	m_nameLabel = new QLabel(m_camera->config().name);
	QFont nameFont = m_nameLabel->font();
	nameFont.setBold(true);
	m_nameLabel->setFont(nameFont);
	m_nameLabel->setMinimumWidth(0);
	m_nameLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	// "NO AR" tag: this camera is in OBS's program, so detection boxes are kept
	// off for it whatever the dock checkbox says.
	m_onAirLabel = new QLabel(T("OnAir"));
	m_onAirLabel->setToolTip(T("OnAir.Tooltip"));
	m_onAirLabel->setStyleSheet("QLabel{background:#c62828;color:white;font-weight:bold;padding:0 4px;border-radius:3px;}");
	m_onAirLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	nameRow->addWidget(m_statusDot);
	nameRow->addWidget(m_onAirLabel);
	nameRow->addWidget(m_nameLabel, 1);

	m_trackButton = new QPushButton(T("Track.Off"));
	m_trackButton->setCheckable(true);
	m_trackButton->setMinimumHeight(34);
	m_trackButton->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	mouseOnly(m_trackButton);
	connect(m_trackButton, &QPushButton::clicked, this, [this]() {
		if (m_syncing)
			return;
		// Do NOT let the button commit to the clicked state: a live operator
		// must never see "ON" unless the camera confirmed it. Snap the button
		// back to the last confirmed state and fire the command; syncFromState
		// will turn it green only once a poll confirms the camera changed.
		bool desired = m_trackButton->isChecked();
		{
			QSignalBlocker b(m_trackButton);
			m_trackButton->setChecked(m_camera->state().track);
		}
		m_camera->setTrack(desired);
	});

	m_header->addLayout(nameRow, 1);
	m_header->addWidget(m_trackButton);
	root->addLayout(m_header);

	// --- settings form: label beside the field, or above it when narrow ---
	m_form = new QFormLayout();
	m_form->setHorizontalSpacing(8);
	m_form->setVerticalSpacing(6);
	m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	m_form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	m_form->setRowWrapPolicy(QFormLayout::DontWrapRows);

	// --- mode ---
	m_modeCombo = new QComboBox();
	m_modeCombo->addItem(T("Mode.Presenter"), (int)Mode::Presenter);
	m_modeCombo->addItem(T("Mode.Zone"), (int)Mode::Zone);
	m_modeCombo->addItem(T("Mode.AutoFrame"), (int)Mode::AutoFrame);
	m_modeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_modeCombo->setMinimumContentsLength(6);
	mouseOnly(m_modeCombo);
	m_modeCombo->installEventFilter(wheelGuard);
	connect(m_modeCombo, &QComboBox::currentIndexChanged, this, [this](int) {
		if (m_syncing)
			return;
		m_camera->setMode((Mode)m_modeCombo->currentData().toInt());
	});
	m_form->addRow(T("Mode"), m_modeCombo);

	// --- figure size (+ threshold slider, shown only for Custom) ---
	auto *figBox = new QWidget();
	auto *figLayout = new QVBoxLayout(figBox);
	figLayout->setContentsMargins(0, 0, 0, 0);
	figLayout->setSpacing(4);
	auto *figRow = m_figureRow = new WrapRow();
	m_figureGroup = new QButtonGroup(this);
	struct FigDef {
		Figure f;
		const char *key;
	};
	const FigDef figs[] = {{Figure::Full, "Figure.Full"},
			       {Figure::Upper, "Figure.Upper"},
			       {Figure::Close, "Figure.Close"},
			       {Figure::Custom, "Figure.Custom"}};
	for (const auto &fd : figs) {
		auto *b = new QPushButton(T(fd.key));
		b->setCheckable(true);
		mouseOnly(b);
		m_figureGroup->addButton(b, (int)fd.f);
		figRow->addWidget(b);
	}
	connect(m_figureGroup, &QButtonGroup::idClicked, this, [this](int id) {
		if (m_syncing)
			return;
		Figure f = (Figure)id;
		// Re-clicking the active size (to check it) must not resend it.
		if (m_camera->state().valid && f == m_camera->state().figure)
			return;
		m_figureSlider->setVisible(f == Figure::Custom);
		m_camera->setFigure(f, m_figureSlider->value());
	});
	figLayout->addWidget(figRow);

	m_figureSlider = new QSlider(Qt::Horizontal);
	m_figureSlider->setRange(FigureThreshMin, FigureThreshMax);
	noGrooveStep(m_figureSlider);
	m_figureSlider->setVisible(false);
	mouseOnly(m_figureSlider);
	m_figureSlider->installEventFilter(wheelGuard);
	connect(m_figureSlider, &QSlider::sliderReleased, this, [this]() {
		if (m_syncing)
			return;
		const TrackingState &st = m_camera->state();
		if (!commitableRelease(m_figureSlider) ||
		    (st.valid && st.figure == Figure::Custom && m_figureSlider->value() == st.figureThresh))
			return;
		m_camera->setFigure(Figure::Custom, m_figureSlider->value());
	});
	connect(m_figureSlider, &QSlider::valueChanged, this, [this](int) { revertIfUncommitable(m_figureSlider); });

	figLayout->addWidget(m_figureSlider);
	// --- auto zoom / auto tilt ---
	auto *autoRow = m_autoRow = new WrapRow();
	m_autoZoom = new QCheckBox(T("AutoZoom"));
	m_autoTilt = new QCheckBox(T("AutoTilt"));
	mouseOnly(m_autoZoom);
	mouseOnly(m_autoTilt);
	connect(m_autoZoom, &QCheckBox::toggled, this, [this](bool on) {
		if (m_syncing)
			return;
		m_camera->setAutoZoom(on);
	});
	connect(m_autoTilt, &QCheckBox::toggled, this, [this](bool on) {
		if (m_syncing)
			return;
		m_camera->setAutoTilt(on);
	});
	autoRow->addWidget(m_autoZoom);
	autoRow->addWidget(m_autoTilt);
	figLayout->addWidget(autoRow); // field column, aligned with the buttons
	m_form->addRow(T("Figure"), figBox);

	// --- character position ---
	auto *posRow = m_positionRow = new WrapRow();
	m_positionGroup = new QButtonGroup(this);
	struct PosDef {
		Position p;
		const char *key;
	};
	const PosDef poss[] = {{Position::Left, "Position.Left"},
			       {Position::Middle, "Position.Middle"},
			       {Position::Right, "Position.Right"}};
	for (const auto &pd : poss) {
		auto *b = new QPushButton(T(pd.key));
		b->setCheckable(true);
		mouseOnly(b);
		m_positionGroup->addButton(b, (int)pd.p);
		posRow->addWidget(b);
	}
	connect(m_positionGroup, &QButtonGroup::idClicked, this, [this](int id) {
		if (m_syncing)
			return;
		if (m_camera->state().valid && (Position)id == m_camera->state().position)
			return; // already active: do not resend
		m_camera->setPosition((Position)id);
	});
	m_form->addRow(T("Position"), posRow);

	// --- target retention time ---
	auto *retBox = new QWidget();
	auto *retRow = new QHBoxLayout(retBox);
	retRow->setContentsMargins(0, 0, 0, 0);
	m_retentionSlider = new QSlider(Qt::Horizontal);
	m_retentionSlider->setRange(RetentionMin, RetentionMax);
	noGrooveStep(m_retentionSlider);
	m_retentionSlider->setMinimumWidth(40);
	mouseOnly(m_retentionSlider);
	m_retentionSlider->installEventFilter(wheelGuard);
	m_retentionValue = new QLabel();
	m_retentionValue->setMinimumWidth(32);
	m_retentionValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	connect(m_retentionSlider, &QSlider::valueChanged, this,
		[this](int v) { m_retentionValue->setText(QStringLiteral("%1s").arg(v)); });
	connect(m_retentionSlider, &QSlider::sliderReleased, this, [this]() {
		if (m_syncing)
			return;
		const TrackingState &st = m_camera->state();
		if (!commitableRelease(m_retentionSlider) || (st.valid && m_retentionSlider->value() == st.retention))
			return;
		m_camera->setRetention(m_retentionSlider->value());
	});
	connect(m_retentionSlider, &QSlider::valueChanged, this,
		[this](int) { revertIfUncommitable(m_retentionSlider); });

	retRow->addWidget(m_retentionSlider, 1);
	retRow->addWidget(m_retentionValue);
	m_form->addRow(T("Retention"), retBox);

	root->addLayout(m_form);
}

void CameraPanel::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	applyCompactLayout(event->size().width());
}

void CameraPanel::changeEvent(QEvent *event)
{
	QWidget::changeEvent(event);
	// OBS theme or font changes alter button widths without resizing the dock.
	// Deferred: children may be repolished after the panel gets the event.
	if (event->type() == QEvent::StyleChange || event->type() == QEvent::FontChange)
		QTimer::singleShot(0, this, [this]() { applyCompactLayout(width()); });
}

void CameraPanel::applyCompactLayout(int width)
{
	// Header: stack the track toggle under the name when both do not fit on one
	// line. The thresholds depend only on size hints (not on the current
	// direction), so switching cannot oscillate.
	const QMargins m = layout()->contentsMargins();
	const int inner = width - m.left() - m.right();
	// Measure the longest text the name can show ("name  (offline)") so a camera
	// dropping offline and back never flips the header and shifts the other
	// camera's panel under the operator's mouse.
	const QString longestName = m_camera->config().name + "  " + T("Offline");
	// Same for the toggle: size it for its widest look (bold, longest label),
	// whatever the tracking state is right now.
	QFont bold = m_trackButton->font();
	bold.setBold(true);
	const QFontMetrics bfm(bold);
	const int padding = m_trackButton->sizeHint().width() -
			    m_trackButton->fontMetrics().horizontalAdvance(m_trackButton->text());
	const int trackNeed =
		padding + std::max(bfm.horizontalAdvance(T("Track.On")), bfm.horizontalAdvance(T("Track.Off")));
	const int headerNeed = m_statusDot->sizeHint().width() + 4 +
			       m_nameLabel->fontMetrics().horizontalAdvance(longestName) + m_header->spacing() +
			       std::max(trackNeed, m_trackButton->sizeHint().width());
	const auto dir = inner < headerNeed ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
	if (m_header->direction() != dir)
		m_header->setDirection(dir);

	// Form: put each label above its field when the side-by-side form would
	// leave the field column too narrow for two buttons per row.
	const auto wrap = inner < kCompactWidth ? QFormLayout::WrapAllRows : QFormLayout::DontWrapRows;
	if (m_form->rowWrapPolicy() != wrap)
		m_form->setRowWrapPolicy(wrap);

	// Button rows: pick their column count from the field width we will give
	// them (all of it when labels sit above, the rest after the label column
	// otherwise). Depends only on our own width, so it converges in one pass.
	int fieldWidth = inner;
	if (wrap == QFormLayout::DontWrapRows) {
		int labelWidth = 0;
		for (QWidget *field : {(QWidget *)m_modeCombo, m_figureRow->parentWidget(), (QWidget *)m_positionRow,
				       m_retentionSlider->parentWidget()})
			if (QWidget *label = m_form->labelForField(field))
				labelWidth = std::max(labelWidth, label->sizeHint().width());
		fieldWidth = inner - labelWidth - m_form->horizontalSpacing();
	}
	for (WrapRow *row : {m_figureRow, m_autoRow, m_positionRow})
		row->setColumns(row->columnsFor(fieldWidth));
}

bool CameraPanel::commitableRelease(QSlider *slider)
{
	// Qt also emits sliderReleased when a slider is disabled mid-drag (another
	// command or a hotkey made the camera busy, or it went offline). That is
	// not the operator letting go: send nothing and show the confirmed value.
	if (!slider->isEnabled()) {
		QTimer::singleShot(0, this, &CameraPanel::syncFromState);
		return false;
	}
	return true;
}

void CameraPanel::revertIfUncommitable(QSlider *slider)
{
	// A value change outside a drag can never be committed (groove clicks are
	// inert, wheel and keys are blocked; e.g. a drag that lost its press when
	// the slider was disabled and re-enabled). Snap back to the camera's value.
	if (m_syncing || slider->isSliderDown())
		return;
	QTimer::singleShot(0, this, &CameraPanel::syncFromState);
}

void CameraPanel::syncFromState()
{
	const TrackingState &s = m_camera->state();
	if (!s.valid)
		return;

	m_syncing = true;
	QSignalBlocker b1(m_trackButton), b2(m_modeCombo), b3(m_autoZoom), b4(m_autoTilt), b5(m_retentionSlider);

	// track button
	m_trackButton->setChecked(s.track);
	m_trackButton->setText(s.track ? T("Track.On") : T("Track.Off"));
	m_trackButton->setStyleSheet(s.track ? "QPushButton{background:#2e7d32;color:white;font-weight:bold;}" : "");

	// mode
	int mi = m_modeCombo->findData((int)s.mode);
	if (mi >= 0)
		m_modeCombo->setCurrentIndex(mi);

	// figure
	if (auto *fb = m_figureGroup->button((int)s.figure)) {
		QSignalBlocker fb1(fb);
		fb->setChecked(true);
	}
	m_figureSlider->setVisible(s.figure == Figure::Custom);
	{
		QSignalBlocker fs(m_figureSlider);
		if (!m_figureSlider->isSliderDown()) // never yank a handle mid-drag
			m_figureSlider->setValue(s.figureThresh);
	}

	// auto zoom/tilt
	m_autoZoom->setChecked(s.autoZoom);
	m_autoTilt->setChecked(s.autoTilt);

	// position
	if (auto *pb = m_positionGroup->button((int)s.position)) {
		QSignalBlocker pb1(pb);
		pb->setChecked(true);
	}

	// retention
	if (!m_retentionSlider->isSliderDown()) {
		m_retentionSlider->setValue(s.retention);
		m_retentionValue->setText(QStringLiteral("%1s").arg(s.retention));
	}

	m_syncing = false;
}

void CameraPanel::syncOnline(bool online)
{
	m_statusDot->setStyleSheet(online ? "color:#2e7d32;" : "color:#9e9e9e;");
	m_statusDot->setToolTip(T("Camera.Status")); // clears a failure tooltip
	m_nameLabel->setText(online ? m_camera->config().name : m_camera->config().name + "  " + T("Offline"));
	// Never re-enable mid-command (e.g. from the failure flash timer).
	setControlsEnabled(online && !m_camera->busy());
}

void CameraPanel::syncOnAir(bool onAir)
{
	// Keep its space so the header never shifts under the mouse: hide by
	// making it transparent, not by removing it from the layout.
	QSizePolicy sp = m_onAirLabel->sizePolicy();
	sp.setRetainSizeWhenHidden(true);
	m_onAirLabel->setSizePolicy(sp);
	m_onAirLabel->setVisible(onAir);
}

void CameraPanel::syncBusy(bool busy)
{
	// While a command is in flight, briefly disable this camera's controls so
	// the user can't stack conflicting writes (mirrors the web UI).
	if (m_camera->online())
		setControlsEnabled(!busy);
}

void CameraPanel::onCommandFinished(bool ok)
{
	if (ok)
		return;
	// A command the camera rejected must be visible, not silent. Flash the
	// status dot red with a tooltip; the next poll restores it via syncOnline.
	m_statusDot->setStyleSheet("color:#c62828;");
	m_statusDot->setToolTip(T("Command.Failed"));
	// Controls changed optimistically on click: put them back to what the
	// camera last confirmed, so a rejected value is not left on screen.
	syncFromState();
	QTimer::singleShot(1500, this, [this]() { syncOnline(m_camera->online()); });
}

void CameraPanel::setControlsEnabled(bool enabled)
{
	// Safety net for the scroll jump: if something inside this panel still
	// holds keyboard focus, park it on the panel itself before disabling the
	// controls. Otherwise Qt hands focus to the next enabled widget (the other
	// camera) and the dock's scroll area scrolls to it.
	if (!enabled) {
		QWidget *fw = QApplication::focusWidget();
		if (fw && fw != this && isAncestorOf(fw))
			setFocus(Qt::OtherFocusReason);
	}
	m_trackButton->setEnabled(enabled);
	m_modeCombo->setEnabled(enabled);
	for (auto *b : m_figureGroup->buttons())
		b->setEnabled(enabled);
	m_figureSlider->setEnabled(enabled);
	m_autoZoom->setEnabled(enabled);
	m_autoTilt->setEnabled(enabled);
	for (auto *b : m_positionGroup->buttons())
		b->setEnabled(enabled);
	m_retentionSlider->setEnabled(enabled);
}
