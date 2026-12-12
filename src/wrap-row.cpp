/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "wrap-row.hpp"

#include <QEvent>
#include <QResizeEvent>
#include <QSizePolicy>

#include <algorithm>

static constexpr int kSpacing = 4;

WrapRow::WrapRow(QWidget *parent) : QWidget(parent)
{
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void WrapRow::addWidget(QWidget *w)
{
	w->setParent(this);
	m_items.append(w);
	m_cols = (int)m_items.size();
	updateGeometry();
	place();
}

QSize WrapRow::cellSize() const
{
	int w = 0, h = 0;
	for (const QWidget *item : m_items) {
		const QSize s = item->sizeHint();
		w = std::max(w, s.width());
		h = std::max(h, s.height());
	}
	return {w, h};
}

int WrapRow::columnsFor(int width) const
{
	const int n = (int)m_items.size();
	if (n == 0)
		return 1;
	const int cell = std::max(1, cellSize().width());
	int cols = std::clamp((width + kSpacing) / (cell + kSpacing), 1, n);
	// Only full rows, never an orphan: 4 items with room for 3 show 2x2,
	// 3 items with room for 2 show 1x3.
	while (n % cols != 0)
		cols--;
	return cols;
}

void WrapRow::setColumns(int cols)
{
	cols = std::clamp(cols, 1, std::max(1, (int)m_items.size()));
	if (cols == m_cols)
		return;
	m_cols = cols;
	updateGeometry(); // height (row count) changed
	place();
}

int WrapRow::rows() const
{
	const int n = (int)m_items.size();
	return n == 0 ? 0 : (n + m_cols - 1) / m_cols;
}

void WrapRow::place()
{
	const int width = this->width();
	if (m_items.isEmpty() || width <= 0)
		return;

	const int cellH = cellSize().height();
	const int cellW = std::max(1, (width - (m_cols - 1) * kSpacing) / m_cols);
	for (int i = 0; i < m_items.size(); i++) {
		const int r = i / m_cols, c = i % m_cols;
		// The last column absorbs the rounding remainder so the row is flush.
		const int x = c * (cellW + kSpacing);
		const int w = (c == m_cols - 1) ? width - x : cellW;
		m_items[i]->setGeometry(x, r * (cellH + kSpacing), w, cellH);
	}
}

QSize WrapRow::sizeHint() const
{
	const QSize cell = cellSize();
	const int r = rows();
	return {m_cols * cell.width() + (m_cols - 1) * kSpacing, r * cell.height() + std::max(0, r - 1) * kSpacing};
}

QSize WrapRow::minimumSizeHint() const
{
	// Never force a horizontal scrollbar: the owner shrinks the column count
	// as the dock narrows, down to one widest item.
	return {cellSize().width(), sizeHint().height()};
}

bool WrapRow::event(QEvent *event)
{
	switch (event->type()) {
	case QEvent::ChildPolished: // a child got its real style (OBS theme)
	case QEvent::LayoutRequest: // a child's size hint changed
	case QEvent::StyleChange:
	case QEvent::FontChange:
		updateGeometry();
		place();
		break;
	default:
		break;
	}
	return QWidget::event(event);
}

void WrapRow::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	place();
}
