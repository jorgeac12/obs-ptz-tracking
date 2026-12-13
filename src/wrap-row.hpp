/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QWidget>
#include <QList>

// A row of equally sized widgets (e.g. the Figure or Position buttons) shown as
// a grid with a given number of columns. The owner picks the column count from
// the width it has (columnsFor), so 4 buttons go 4x1 -> 2x2 -> 1x4 and 3 go
// 3x1 -> 1x3, never leaving an orphan. The count is pushed from outside on
// purpose instead of using heightForWidth: Qt caches heightForWidth per width
// and QFormLayout can ask for one width and then assign another, which left
// clipped rows. A fixed column count gives plain, cache-safe size hints.
class WrapRow : public QWidget {
	Q_OBJECT

public:
	explicit WrapRow(QWidget *parent = nullptr);

	void addWidget(QWidget *w);

	// Columns that fit in `width` (only counts that divide the item count).
	int columnsFor(int width) const;
	void setColumns(int cols);

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

protected:
	bool event(QEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

private:
	QSize cellSize() const;
	int rows() const;
	void place();

	QList<QWidget *> m_items;
	int m_cols = 1;
};
